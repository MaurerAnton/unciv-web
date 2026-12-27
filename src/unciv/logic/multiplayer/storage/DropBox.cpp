#include "unciv/logic/multiplayer/storage/DropBox.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/HolidayDates.hpp"
#include "unciv/utils/Log.hpp"

#include <cmath>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer::storage {

namespace {

constexpr const char* kDropboxAuthHeader =
    "Bearer LTdBbopPUQ0AAAAAAAACxh4_Qd1eVMM7IBK3ULV3BgxzWZDMfhmgFbuUNF_rXQWb";

std::mutex& dropboxTransportMutex() {
    static std::mutex mtx;
    return mtx;
}

logic::UncivKtor::HttpTransport& dropboxTransportSlot() {
    static logic::UncivKtor::HttpTransport transport;
    return transport;
}

int parseDigits(std::string_view text, std::size_t pos, std::size_t count) {
    if (pos + count > text.size()) {
        throw std::invalid_argument("Truncated UTC timestamp: " + std::string(text));
    }
    int value = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const char c = text[pos + i];
        if (c < '0' || c > '9') {
            throw std::invalid_argument("Invalid digit in UTC timestamp: " + std::string(text));
        }
        value = value * 10 + (c - '0');
    }
    return value;
}

} // namespace

// ============================================================================
// DropBox::MetaData & DropBox::ErrorResponse
// ============================================================================

DropBox::MetaData::~MetaData() = default;

std::optional<gdx::Instant> DropBox::MetaData::getLastModified() const {
    return DropBox::parseUtcDate(server_modified);
}

nlohmann::json DropBox::MetaData::toJson() const {
    return nlohmann::json{{"server_modified", server_modified}};
}

DropBox::MetaData DropBox::MetaData::fromJson(const nlohmann::json& j) {
    MetaData meta;
    if (!j.is_object()) {
        throw json::SerializationException("Expected JSON object for DropBox::MetaData");
    }
    if (j.contains("server_modified") && j.at("server_modified").is_string()) {
        meta.server_modified = j.at("server_modified").get<std::string>();
    }
    return meta;
}

nlohmann::json DropBox::ErrorResponse::Details::toJson() const {
    return nlohmann::json{{"retry_after", retry_after}};
}

DropBox::ErrorResponse::Details DropBox::ErrorResponse::Details::fromJson(
    const nlohmann::json& j) {
    Details details;
    if (!j.is_object()) {
        return details;
    }
    if (j.contains("retry_after")) {
        const nlohmann::json& val = j.at("retry_after");
        if (val.is_string()) {
            details.retry_after = val.get<std::string>();
        } else if (val.is_number_integer()) {
            details.retry_after = std::to_string(val.get<std::int64_t>());
        }
    }
    return details;
}

nlohmann::json DropBox::ErrorResponse::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["error_summary"] = error_summary;
    if (error.has_value()) {
        j["error"] = error->toJson();
    }
    return j;
}

DropBox::ErrorResponse DropBox::ErrorResponse::fromJson(const nlohmann::json& j) {
    ErrorResponse resp;
    if (!j.is_object()) {
        throw json::SerializationException("Expected JSON object for DropBox::ErrorResponse");
    }
    if (j.contains("error_summary") && j.at("error_summary").is_string()) {
        resp.error_summary = j.at("error_summary").get<std::string>();
    }
    if (j.contains("error") && j.at("error").is_object()) {
        resp.error = Details::fromJson(j.at("error"));
    }
    return resp;
}

// ============================================================================
// DropBox singleton & FileStorage implementation
// ============================================================================

DropBox& DropBox::instance() {
    static DropBox singleton;
    return singleton;
}

gdx::Instant DropBox::parseUtcDate(std::string_view isoUtc) {
    // Matches UncivDateFormat utcFormat: "yyyy-MM-dd'T'HH:mm:ss'Z'"
    if (isoUtc.size() < 20 || isoUtc[4] != '-' || isoUtc[7] != '-' || isoUtc[10] != 'T' ||
        isoUtc[13] != ':' || isoUtc[16] != ':') {
        throw std::invalid_argument("Invalid UTC date format: " + std::string(isoUtc));
    }
    const int year = parseDigits(isoUtc, 0, 4);
    const int month = parseDigits(isoUtc, 5, 2);
    const int day = parseDigits(isoUtc, 8, 2);
    const int hour = parseDigits(isoUtc, 11, 2);
    const int minute = parseDigits(isoUtc, 14, 2);
    const int second = parseDigits(isoUtc, 17, 2);
    if (hour > 23 || minute > 59 || second > 59) {
        throw std::invalid_argument("Time field out of range in UTC date: " + std::string(isoUtc));
    }

    std::size_t pos = 19;
    std::int64_t millis = 0;
    if (pos < isoUtc.size() && isoUtc[pos] == '.') {
        ++pos;
        std::int64_t scale = 100;
        while (pos < isoUtc.size() && isoUtc[pos] >= '0' && isoUtc[pos] <= '9') {
            if (scale > 0) {
                millis += (isoUtc[pos] - '0') * scale;
                scale /= 10;
            }
            ++pos;
        }
    }
    if (pos >= isoUtc.size() || (isoUtc[pos] != 'Z' && isoUtc[pos] != 'z')) {
        throw std::invalid_argument("Missing trailing 'Z' in UTC date: " + std::string(isoUtc));
    }

    const std::int64_t epochDays = logic::LocalDate::of(year, month, day).toEpochDay();
    const std::int64_t totalSeconds =
        epochDays * 86400LL + static_cast<std::int64_t>(hour) * 3600LL +
        static_cast<std::int64_t>(minute) * 60LL + static_cast<std::int64_t>(second);
    return gdx::Instant(std::chrono::seconds(totalSeconds) + std::chrono::milliseconds(millis));
}

int DropBox::getRemainingRateLimitSeconds() const {
    std::lock_guard<std::mutex> lock(rateLimitMutex_);
    if (!rateLimitActive_) {
        return 0;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= rateLimitUntil_) {
        return 0;
    }
    const auto remainingMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(rateLimitUntil_ - now).count();
    return static_cast<int>((remainingMs + 999) / 1000);
}

void DropBox::resetRateLimit() {
    std::lock_guard<std::mutex> lock(rateLimitMutex_);
    rateLimitActive_ = false;
    rateLimitUntil_ = {};
}

std::string DropBox::getLocalGameLocation(const std::string& fileName) {
    return "/MultiplayerGames/" + fileName;
}

void DropBox::triggerRateLimit(const ErrorResponse& response) {
    int remaining = 300;
    if (response.error.has_value()) {
        if (const auto parsed = gdx::str::toIntOrNull(response.error->retry_after);
            parsed.has_value() && *parsed > 0) {
            remaining = *parsed;
        }
    }
    {
        std::lock_guard<std::mutex> lock(rateLimitMutex_);
        rateLimitActive_ = true;
        rateLimitUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(remaining);
    }
    throw FileStorageRateLimitReached(remaining);
}

std::unique_ptr<std::istream> DropBox::dropboxApi(const std::string& url,
                                                  const std::string& data,
                                                  const std::string& contentType,
                                                  const std::string& dropboxApiArg) {
    const int remainingSeconds = getRemainingRateLimitSeconds();
    if (remainingSeconds > 0) {
        throw FileStorageRateLimitReached(remainingSeconds);
    }

    logic::HttpRequestBuilder req;
    req.method = "POST";
    req.url(url);
    req.header(logic::HttpHeaders::Authorization, kDropboxAuthHeader);
    if (!dropboxApiArg.empty()) {
        req.header("Dropbox-API-Arg", dropboxApiArg);
    }
    if (!contentType.empty()) {
        req.header(logic::HttpHeaders::ContentType, contentType);
    }
    if (!data.empty()) {
        req.setBody(data);
    }

    std::string responseString;
    std::exception_ptr transportException;
    try {
        const logic::UncivKtor::HttpTransport customTransport = getTransport();
        const logic::HttpResponse resp =
            customTransport ? customTransport(req) : logic::UncivKtor::executeSingleHop(req);
        responseString = resp.bodyAsText();
        if (resp.status.isSuccess()) {
            return std::make_unique<std::istringstream>(responseString, std::ios::binary);
        }
        // Non-2xx response mirrors HttpURLConnection throwing IOException and exposing errorStream.
        transportException = std::make_exception_ptr(
            std::runtime_error("Dropbox HTTP error " + resp.status.toString()));
    } catch (const std::exception& ex) {
        utils::debug("Dropbox exception", ex);
        return nullptr;
    } catch (...) {
        utils::Log::error("Dropbox error: unknown exception");
        return nullptr;
    }

    utils::debug("Dropbox exception", transportException);
    utils::debug("Response: %s", responseString);

    try {
        const ErrorResponse error = json::json().fromJson<ErrorResponse>(responseString);
        if (gdx::str::startsWith(error.error_summary, "too_many_requests/")) {
            triggerRateLimit(error);
        } else if (gdx::str::startsWith(error.error_summary, "path/not_found/")) {
            throw MultiplayerFileNotFoundException(transportException);
        } else if (gdx::str::startsWith(error.error_summary, "path/conflict/file")) {
            throw FileStorageConflictException();
        }
    } catch (const FileStorageRateLimitReached&) {
        throw;
    } catch (const MultiplayerFileNotFoundException&) {
        throw;
    } catch (const FileStorageConflictException&) {
        throw;
    } catch (const std::exception& parseEx) {
        utils::Log::error("Dropbox error while parsing error response", parseEx);
    }

    return nullptr;
}

void DropBox::deleteFile(const std::string& fileName) {
    dropboxApi("https://api.dropboxapi.com/2/files/delete_v2",
               "{\"path\":\"" + getLocalGameLocation(fileName) + "\"}",
               "application/json");
}

std::unique_ptr<FileMetaData> DropBox::getFileMetaData(const std::string& fileName) {
    auto stream = dropboxApi("https://api.dropboxapi.com/2/files/get_metadata",
                             "{\"path\":\"" + getLocalGameLocation(fileName) + "\"}",
                             "application/json");
    if (!stream) {
        throw std::runtime_error("Null response from Dropbox get_metadata");
    }
    std::ostringstream oss;
    oss << stream->rdbuf();
    MetaData parsed = json::json().fromJson<MetaData>(oss.str());
    return std::make_unique<MetaData>(std::move(parsed));
}

void DropBox::saveFileData(const std::string& fileName, const std::string& data) {
    auto stream = dropboxApi(
        "https://content.dropboxapi.com/2/files/upload",
        data,
        "application/octet-stream",
        "{\"path\":\"" + getLocalGameLocation(fileName) + "\",\"mode\":{\".tag\":\"overwrite\"}}");
    if (!stream) {
        throw std::runtime_error("Null response from Dropbox upload");
    }
}

std::unique_ptr<std::istream> DropBox::loadFileData(const std::string& fileName) {
    return downloadFile(getLocalGameLocation(fileName));
}

bool DropBox::authenticate(const std::string&, const std::string&) {
    throw std::logic_error("DropBox::authenticate is not implemented");
}

AuthStatus DropBox::checkAuthStatus(const std::string&, const std::string&) {
    throw std::logic_error("DropBox::checkAuthStatus is not implemented");
}

bool DropBox::setPassword(const std::string&) {
    throw std::logic_error("DropBox::setPassword is not implemented");
}

std::unique_ptr<std::istream> DropBox::downloadFile(const std::string& fileName) {
    auto response = dropboxApi("https://content.dropboxapi.com/2/files/download",
                               "",
                               "text/plain",
                               "{\"path\":\"" + fileName + "\"}");
    if (!response) {
        throw std::runtime_error("Null response from Dropbox download");
    }
    return response;
}

void DropBox::setTransport(logic::UncivKtor::HttpTransport transport) {
    std::lock_guard<std::mutex> lock(dropboxTransportMutex());
    dropboxTransportSlot() = std::move(transport);
}

logic::UncivKtor::HttpTransport DropBox::getTransport() {
    std::lock_guard<std::mutex> lock(dropboxTransportMutex());
    return dropboxTransportSlot();
}

void DropBox::resetTransport() {
    std::lock_guard<std::mutex> lock(dropboxTransportMutex());
    dropboxTransportSlot() = nullptr;
}

void to_json(nlohmann::json& j, const DropBox::MetaData& metaData) {
    j = metaData.toJson();
}

void from_json(const nlohmann::json& j, DropBox::MetaData& metaData) {
    metaData = DropBox::MetaData::fromJson(j);
}

void to_json(nlohmann::json& j, const DropBox::ErrorResponse::Details& details) {
    j = details.toJson();
}

void from_json(const nlohmann::json& j, DropBox::ErrorResponse::Details& details) {
    details = DropBox::ErrorResponse::Details::fromJson(j);
}

void to_json(nlohmann::json& j, const DropBox::ErrorResponse& errorResponse) {
    j = errorResponse.toJson();
}

void from_json(const nlohmann::json& j, DropBox::ErrorResponse& errorResponse) {
    errorResponse = DropBox::ErrorResponse::fromJson(j);
}

} // namespace unciv::logic::multiplayer::storage
