#include "unciv/logic/github/GithubAPI.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/FileHandleExtensions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <limits>
#include <regex>
#include <sstream>
#include <thread>
#include <utility>

namespace unciv::logic::github {

namespace {

constexpr const char* kContentDispositionHeader = "Content-Disposition";

std::string urlEncodeComponent(std::string_view input) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 2U);
    for (unsigned char ch : input) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            out.push_back(static_cast<char>(ch));
        } else if (ch == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(kHex[(ch >> 4U) & 0x0FU]);
            out.push_back(kHex[ch & 0x0FU]);
        }
    }
    return out;
}

void appendQueryParameter(HttpRequestBuilder& builder,
                          std::string_view key,
                          std::string_view value) {
    const char sep = (builder.urlString.find('?') == std::string::npos) ? '?' : '&';
    builder.urlString.push_back(sep);
    builder.urlString.append(urlEncodeComponent(key));
    builder.urlString.push_back('=');
    builder.urlString.append(urlEncodeComponent(value));
}

// Java String.hashCode() (UTF-16 code units; exact for ASCII/BMP strings) formatted in base 16.
std::string javaHashCodeHex(std::string_view text) {
    std::uint32_t h = 0U;
    for (unsigned char ch : text) {
        h = h * 31U + static_cast<std::uint32_t>(ch);
    }
    const std::int32_t signedHash = static_cast<std::int32_t>(h);
    std::ostringstream oss;
    if (signedHash < 0) {
        oss << '-';
        const std::uint32_t mag = static_cast<std::uint32_t>(0U - h);
        oss << std::hex << mag;
    } else {
        oss << std::hex << static_cast<std::uint32_t>(signedHash);
    }
    return oss.str();
}

std::uint16_t readLe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8U);
}

std::uint32_t readLe32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8U) |
           (static_cast<std::uint32_t>(p[2]) << 16U) |
           (static_cast<std::uint32_t>(p[3]) << 24U);
}

struct ZipEntryMeta {
    std::string name;
    std::uint16_t flags = 0;
    std::uint16_t method = 0;
    std::uint32_t crc32 = 0;
    std::uint32_t compressedSize = 0;
    std::uint32_t uncompressedSize = 0;
    std::uint32_t localHeaderOffset = 0;
};

bool tryParseCentralDirectory(const std::vector<std::uint8_t>& buf,
                              std::vector<ZipEntryMeta>& entries) {
    constexpr std::uint32_t kEocdSig = 0x06054B50U;
    constexpr std::uint32_t kCentralDirSig = 0x02014B50U;

    if (buf.size() < 22U) {
        return false;
    }

    const std::size_t maxComment = std::min<std::size_t>(65535U, buf.size() - 22U);
    const std::size_t minPos = buf.size() - 22U - maxComment;
    std::optional<std::size_t> eocdPos;
    for (std::size_t pos = buf.size() - 22U;; --pos) {
        if (readLe32(buf.data() + pos) == kEocdSig) {
            const std::uint16_t commentLen = readLe16(buf.data() + pos + 20U);
            if (pos + 22U + commentLen == buf.size()) {
                eocdPos = pos;
                break;
            }
        }
        if (pos == minPos) break;
    }

    if (!eocdPos.has_value()) {
        return false;
    }

    const std::uint16_t entryCount = readLe16(buf.data() + *eocdPos + 10U);
    const std::uint32_t cdSize = readLe32(buf.data() + *eocdPos + 12U);
    const std::uint32_t cdOffset = readLe32(buf.data() + *eocdPos + 16U);

    if (static_cast<std::size_t>(cdOffset) + static_cast<std::size_t>(cdSize) > buf.size()) {
        throw ZipException("ZIP central directory extends past end of archive");
    }

    entries.clear();
    entries.reserve(entryCount);
    std::size_t pos = cdOffset;
    const std::size_t cdEnd = static_cast<std::size_t>(cdOffset) + static_cast<std::size_t>(cdSize);
    for (std::uint16_t i = 0; i < entryCount; ++i) {
        if (pos + 46U > cdEnd) {
            throw ZipException("Truncated ZIP central directory entry");
        }
        if (readLe32(buf.data() + pos) != kCentralDirSig) {
            throw ZipException("Invalid ZIP central directory signature");
        }

        ZipEntryMeta meta;
        meta.flags = readLe16(buf.data() + pos + 8U);
        meta.method = readLe16(buf.data() + pos + 10U);
        meta.crc32 = readLe32(buf.data() + pos + 16U);
        meta.compressedSize = readLe32(buf.data() + pos + 20U);
        meta.uncompressedSize = readLe32(buf.data() + pos + 24U);
        const std::uint16_t nameLen = readLe16(buf.data() + pos + 28U);
        const std::uint16_t extraLen = readLe16(buf.data() + pos + 30U);
        const std::uint16_t commentLen = readLe16(buf.data() + pos + 32U);
        meta.localHeaderOffset = readLe32(buf.data() + pos + 42U);

        const std::size_t headerTotal = 46U + nameLen + extraLen + commentLen;
        if (pos + headerTotal > cdEnd) {
            throw ZipException("Truncated ZIP central directory filename/extra fields");
        }
        meta.name.assign(reinterpret_cast<const char*>(buf.data() + pos + 46U), nameLen);
        entries.push_back(std::move(meta));
        pos += headerTotal;
    }

    return true;
}

std::vector<std::uint8_t> decompressZipPayload(const std::uint8_t* payload,
                                               std::size_t availableLen,
                                               std::uint16_t method,
                                               std::uint32_t compressedSize,
                                               std::uint32_t expectedCrc,
                                               bool hasKnownSize,
                                               std::size_t* consumedOut = nullptr) {
    std::vector<std::uint8_t> out;
    if (method == 0U) {
        if (!hasKnownSize || compressedSize > availableLen) {
            throw ZipException("Invalid stored ZIP entry length");
        }
        out.assign(payload, payload + compressedSize);
        if (consumedOut != nullptr) {
            *consumedOut = compressedSize;
        }
    } else if (method == 8U) {
        const std::size_t limit = hasKnownSize
                                      ? std::min<std::size_t>(compressedSize, availableLen)
                                      : availableLen;
        std::size_t consumed = 0;
        try {
            out = files::FileConversions::inflateRaw(payload, limit, &consumed);
        } catch (const std::exception& ex) {
            throw ZipException(std::string("Failed to inflate ZIP entry: ") + ex.what());
        }
        if (consumedOut != nullptr) {
            *consumedOut = consumed;
        }
    } else {
        throw ZipException("Unsupported ZIP compression method: " + std::to_string(method));
    }

    if (hasKnownSize) {
        const std::uint32_t actualCrc = files::FileConversions::crc32(out.data(), out.size());
        if (actualCrc != expectedCrc) {
            throw ZipException("ZIP entry CRC-32 mismatch");
        }
    }
    return out;
}

const std::vector<std::regex>& goodFolderRegexes() {
    static const std::vector<std::regex> kList = {
        std::regex("Images", std::regex::icase),
        std::regex("jsons", std::regex::icase),
        std::regex("maps", std::regex::icase),
        std::regex("music", std::regex::icase),
        std::regex("scenarios", std::regex::icase),
        std::regex("sounds", std::regex::icase),
        std::regex("voices", std::regex::icase),
        std::regex("Images\\..*", std::regex::icase),
        std::regex("\\.github", std::regex::icase),
    };
    return kList;
}

const std::vector<std::regex>& goodFileRegexes() {
    static const std::vector<std::regex> kList = {
        std::regex(".*\\.atlas", std::regex::icase),
        std::regex(".*\\.png", std::regex::icase),
        std::regex("preview.jpg", std::regex::icase),
        std::regex(".*\\.md", std::regex::icase),
        std::regex("Atlases.json", std::regex::icase),
        std::regex("\\.nomedia", std::regex::icase),
        std::regex("license", std::regex::icase),
    };
    return kList;
}

bool isMixedCase(const std::string& text) {
    return text != gdx::str::toLower(text) && text != gdx::str::toUpper(text);
}

std::string removeZipExtension(std::string_view name) {
    return gdx::str::replaceAll(gdx::str::removeSuffix(name, ".zip"), ".", " ");
}

gdx::FileHandle getModsFolderHandle() {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getModsFolder();
    }
    return gdx::Gdx::files().local("mods");
}

} // namespace

// ============================================================================
// DownloadAndExtractState
// ============================================================================

std::string downloadAndExtractStateMessage(DownloadAndExtractState state,
                                           std::optional<int> progress) {
    switch (state) {
        case DownloadAndExtractState::Downloading:
            if (!progress.has_value()) {
                return "Downloading...";
            }
            return "{Downloading...} " + std::to_string(std::clamp(*progress, 0, 100)) + "%";
        case DownloadAndExtractState::Finishing:
            return "Finishing...";
    }
    return "Downloading...";
}

// ============================================================================
// GithubAPI::RepoOwner
// ============================================================================

std::optional<GithubAPI::RepoOwner> GithubAPI::RepoOwner::query(const std::string& owner) {
    const HttpResponse resp = GithubAPI::fetchSingleRepoOwner(owner);
    if (!resp.status.isSuccess()) {
        return std::nullopt;
    }
    return unciv::json::json().fromJson<RepoOwner>(resp.bodyAsText());
}

nlohmann::json GithubAPI::RepoOwner::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["login"] = login;
    if (avatar_url.has_value()) {
        j["avatar_url"] = *avatar_url;
    }
    return j;
}

GithubAPI::RepoOwner GithubAPI::RepoOwner::fromJson(const nlohmann::json& j) {
    RepoOwner out;
    if (!j.is_object()) return out;
    if (j.contains("login") && j.at("login").is_string()) {
        out.login = j.at("login").get<std::string>();
    }
    if (j.contains("avatar_url") && j.at("avatar_url").is_string()) {
        out.avatar_url = j.at("avatar_url").get<std::string>();
    }
    return out;
}

// ============================================================================
// GithubAPI::Repo
// ============================================================================

std::string GithubAPI::Repo::getUrlForReleaseZip() const {
    return html_url + "/archive/refs/tags/" + release_tag + ".zip";
}

HttpResponse GithubAPI::Repo::fetchReleaseZip() const {
    return GithubAPI::fetchReleaseZip(*this);
}

std::optional<gdx::FileHandle> GithubAPI::Repo::downloadAndExtract(
    std::function<void(DownloadAndExtractState, std::optional<int>)> updateProgressPercent) {
    return GithubAPI::downloadAndExtract(*this, std::move(updateProgressPercent));
}

std::optional<GithubAPI::Repo> GithubAPI::Repo::parseUrl(const std::string& url) {
    Repo repo;
    return repo.parseUrlInstance(url);
}

std::optional<GithubAPI::Repo> GithubAPI::Repo::query(const std::string& owner,
                                                      const std::string& repoName) {
    const HttpResponse resp = GithubAPI::fetchSingleRepo(owner, repoName);
    if (!resp.status.isSuccess()) {
        return std::nullopt;
    }
    return unciv::json::json().fromJson<Repo>(resp.bodyAsText());
}

std::optional<GithubAPI::Repo> GithubAPI::Repo::parseUrlInstance(const std::string& url) {
    auto processMatch = [this](const std::smatch& matchResult) -> Repo& {
        html_url = matchResult[1].str();
        owner.login = matchResult[2].str();
        name = matchResult[3].str();
        default_branch = matchResult[4].str();
        return *this;
    };

    html_url = url;
    default_branch = "master";

    static const std::regex kMatchZip(R"(^(.*/(.*)/(.*))/archive/(?:.*/)?heads/([^.]+)\.zip$)");
    std::smatch match;
    if (std::regex_match(url, match, kMatchZip) && match.size() > 4) {
        return processMatch(match);
    }

    static const std::regex kMatchBranch(R"(^(.*/(.*)/(.*))/tree/(.+?)/?$)");
    if (std::regex_match(url, match, kMatchBranch) && match.size() > 4) {
        return processMatch(match);
    }

    static const std::regex kMatchTagArchive(R"(^(.*/(.*)/(.*))/archive/(?:.*/)?tags/(.+)\.zip$)");
    if (std::regex_match(url, match, kMatchTagArchive) && match.size() > 4) {
        processMatch(match);
        release_tag = default_branch;
        // Retain default_branch (even though it is a tag) so the unpacked inner folder suffix
        // is stripped identically to branch archives.
        direct_zip_url = url;
        return *this;
    }

    static const std::regex kMatchTagPage(R"(^(.*/(.*)/(.*))/releases/(?:.*/)?tag/(.+?)/?$)");
    if (std::regex_match(url, match, kMatchTagPage) && match.size() > 4) {
        processMatch(match);
        release_tag = default_branch;
        direct_zip_url = getUrlForReleaseZip();
        return *this;
    }

    static const std::regex kMatchCommit(R"(^(.*/(.*)/(.*))/archive/([0-9a-z]{40})\.zip$)");
    if (std::regex_match(url, match, kMatchCommit) && match.size() > 4) {
        processMatch(match);
        direct_zip_url = url;
        return *this;
    }

    static const std::regex kMatchRepo(R"(^.*//.*/(.+)/(.+?)/?$)");
    if (std::regex_match(url, match, kMatchRepo) && match.size() > 2) {
        if (auto queried = Repo::query(match[1].str(), match[2].str()); queried.has_value()) {
            return queried;
        }
    }

    if (!gdx::str::startsWith(url, "http://") && !gdx::str::startsWith(url, "https://")) {
        return std::nullopt;
    }

    // Treat any remaining HTTP(S) URL as a direct-downloadable zip archive (pseudo-repo).
    html_url.clear();
    direct_zip_url = url;
    owner.login = "-unknown-";
    default_branch = "master";

    static const std::regex kMatchAnyZip(R"(^.*//(?:.*/)*([^/]+\.zip)$)");
    if (std::regex_match(url, match, kMatchAnyZip) && match.size() > 1) {
        name = match[1].str();
    }
    full_name = name;
    return *this;
}

nlohmann::json GithubAPI::Repo::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["hasUpdatedSize"] = hasUpdatedSize;
    j["direct_zip_url"] = direct_zip_url;
    j["release_tag"] = release_tag;
    j["name"] = name;
    j["full_name"] = full_name;
    if (description.has_value()) {
        j["description"] = *description;
    }
    j["owner"] = owner.toJson();
    j["stargazers_count"] = stargazers_count;
    j["default_branch"] = default_branch;
    j["html_url"] = html_url;
    j["pushed_at"] = pushed_at;
    j["size"] = size;
    j["topics"] = topics;
    return j;
}

GithubAPI::Repo GithubAPI::Repo::fromJson(const nlohmann::json& j) {
    Repo out;
    if (!j.is_object()) return out;
    if (j.contains("hasUpdatedSize") && j.at("hasUpdatedSize").is_boolean()) {
        out.hasUpdatedSize = j.at("hasUpdatedSize").get<bool>();
    }
    if (j.contains("direct_zip_url") && j.at("direct_zip_url").is_string()) {
        out.direct_zip_url = j.at("direct_zip_url").get<std::string>();
    }
    if (j.contains("release_tag") && j.at("release_tag").is_string()) {
        out.release_tag = j.at("release_tag").get<std::string>();
    }
    if (j.contains("name") && j.at("name").is_string()) {
        out.name = j.at("name").get<std::string>();
    }
    if (j.contains("full_name") && j.at("full_name").is_string()) {
        out.full_name = j.at("full_name").get<std::string>();
    }
    if (j.contains("description") && j.at("description").is_string()) {
        out.description = j.at("description").get<std::string>();
    }
    if (j.contains("owner") && j.at("owner").is_object()) {
        out.owner = RepoOwner::fromJson(j.at("owner"));
    }
    if (j.contains("stargazers_count") && j.at("stargazers_count").is_number()) {
        out.stargazers_count = j.at("stargazers_count").get<int>();
    }
    if (j.contains("default_branch") && j.at("default_branch").is_string()) {
        out.default_branch = j.at("default_branch").get<std::string>();
    }
    if (j.contains("html_url") && j.at("html_url").is_string()) {
        out.html_url = j.at("html_url").get<std::string>();
    }
    if (j.contains("pushed_at") && j.at("pushed_at").is_string()) {
        out.pushed_at = j.at("pushed_at").get<std::string>();
    }
    if (j.contains("size") && j.at("size").is_number()) {
        out.size = j.at("size").get<int>();
    }
    if (j.contains("topics") && j.at("topics").is_array()) {
        for (const auto& t : j.at("topics")) {
            if (t.is_string()) {
                out.topics.push_back(t.get<std::string>());
            }
        }
    }
    return out;
}

// ============================================================================
// GithubAPI::RepoSearch
// ============================================================================

nlohmann::json GithubAPI::RepoSearch::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["total_count"] = total_count;
    j["incomplete_results"] = incomplete_results;
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& item : items) {
        arr.push_back(item.toJson());
    }
    j["items"] = std::move(arr);
    return j;
}

GithubAPI::RepoSearch GithubAPI::RepoSearch::fromJson(const nlohmann::json& j) {
    RepoSearch out;
    if (!j.is_object()) return out;
    if (j.contains("total_count") && j.at("total_count").is_number()) {
        out.total_count = j.at("total_count").get<int>();
    }
    if (j.contains("incomplete_results") && j.at("incomplete_results").is_boolean()) {
        out.incomplete_results = j.at("incomplete_results").get<bool>();
    }
    if (j.contains("items") && j.at("items").is_array()) {
        out.items.reserve(j.at("items").size());
        for (const auto& elem : j.at("items")) {
            out.items.push_back(Repo::fromJson(elem));
        }
    }
    return out;
}

// ============================================================================
// GithubAPI::TopicSearchResponse
// ============================================================================

nlohmann::json GithubAPI::TopicSearchResponse::Topic::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = name;
    if (display_name.has_value()) {
        j["display_name"] = *display_name;
    }
    j["created_at"] = created_at;
    j["updated_at"] = updated_at;
    return j;
}

GithubAPI::TopicSearchResponse::Topic GithubAPI::TopicSearchResponse::Topic::fromJson(
    const nlohmann::json& j) {
    Topic out;
    if (!j.is_object()) return out;
    if (j.contains("name") && j.at("name").is_string()) {
        out.name = j.at("name").get<std::string>();
    }
    if (j.contains("display_name") && j.at("display_name").is_string()) {
        out.display_name = j.at("display_name").get<std::string>();
    }
    if (j.contains("created_at") && j.at("created_at").is_string()) {
        out.created_at = j.at("created_at").get<std::string>();
    }
    if (j.contains("updated_at") && j.at("updated_at").is_string()) {
        out.updated_at = j.at("updated_at").get<std::string>();
    }
    return out;
}

models::metadata::GithubTopicSearchResponse
GithubAPI::TopicSearchResponse::toMetadataTopicSearchResponse() const {
    models::metadata::GithubTopicSearchResponse resp;
    resp.items.reserve(items.size());
    for (const auto& topic : items) {
        models::metadata::GithubTopic converted;
        converted.name = topic.name;
        converted.display_name = topic.display_name;
        converted.created_at = topic.created_at;
        converted.updated_at = topic.updated_at;
        resp.items.push_back(std::move(converted));
    }
    return resp;
}

nlohmann::json GithubAPI::TopicSearchResponse::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& item : items) {
        arr.push_back(item.toJson());
    }
    j["items"] = std::move(arr);
    return j;
}

GithubAPI::TopicSearchResponse GithubAPI::TopicSearchResponse::fromJson(const nlohmann::json& j) {
    TopicSearchResponse out;
    if (!j.is_object()) return out;
    if (j.contains("items") && j.at("items").is_array()) {
        out.items.reserve(j.at("items").size());
        for (const auto& elem : j.at("items")) {
            out.items.push_back(Topic::fromJson(elem));
        }
    }
    return out;
}

// ============================================================================
// GithubAPI::Tree
// ============================================================================

nlohmann::json GithubAPI::Tree::TreeFile::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["size"] = size;
    return j;
}

GithubAPI::Tree::TreeFile GithubAPI::Tree::TreeFile::fromJson(const nlohmann::json& j) {
    TreeFile out;
    if (j.is_object() && j.contains("size") && j.at("size").is_number()) {
        out.size = j.at("size").get<std::int64_t>();
    }
    return out;
}

nlohmann::json GithubAPI::Tree::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& item : tree) {
        arr.push_back(item.toJson());
    }
    j["tree"] = std::move(arr);
    j["truncated"] = truncated;
    return j;
}

GithubAPI::Tree GithubAPI::Tree::fromJson(const nlohmann::json& j) {
    Tree out;
    if (!j.is_object()) return out;
    if (j.contains("tree") && j.at("tree").is_array()) {
        out.tree.reserve(j.at("tree").size());
        for (const auto& elem : j.at("tree")) {
            out.tree.push_back(TreeFile::fromJson(elem));
        }
    }
    if (j.contains("truncated") && j.at("truncated").is_boolean()) {
        out.truncated = j.at("truncated").get<bool>();
    }
    return out;
}

// ============================================================================
// GithubAPI static HTTP & URL helpers
// ============================================================================

HttpClient& GithubAPI::client() {
    static HttpClient kClient = UncivKtor::client().config([](HttpClientConfig& cfg) {
        cfg.defaultRequest([](HttpRequestBuilder& builder) {
            builder.url(baseUrl);
            builder.header("X-GitHub-Api-Version", "2022-11-28");
            builder.header(HttpHeaders::Accept, "application/vnd.github+json");
            builder.userAgent(UncivGame::getUserAgent("Github"));
            if (!gdx::str::isBlank(bearerToken)) {
                builder.bearerAuth(bearerToken);
            }
        });
    });
    return kClient;
}

HttpResponse GithubAPI::request(int maxRateLimitedRetries,
                                const std::function<void(HttpRequestBuilder&)>& block) {
    const HttpResponse resp = client().request(block);
    const bool rateLimited = consumeRateLimit(resp);

    if (!rateLimited || maxRateLimitedRetries <= 0) {
        return resp;
    }
    return request(maxRateLimitedRetries - 1, block);
}

HttpResponse GithubAPI::request(const std::function<void(HttpRequestBuilder&)>& block) {
    return request(3, block);
}

HttpResponse GithubAPI::paginatedRequest(int page,
                                         int amountPerPage,
                                         const std::function<void(HttpRequestBuilder&)>& block) {
    return request([page, amountPerPage, &block](HttpRequestBuilder& builder) {
        if (block) {
            block(builder);
        }
        appendQueryParameter(builder, "page", std::to_string(page));
        appendQueryParameter(builder, "per_page", std::to_string(amountPerPage));
    });
}

bool GithubAPI::consumeRateLimit(const HttpResponse& resp) {
    if (resp.status.value != 403 && resp.status.value != 429) {
        return false;
    }

    const auto remainingHeader = resp.headers.get("x-ratelimit-remaining");
    const int remainingRequests =
        remainingHeader.has_value() ? gdx::str::toIntOrNull(*remainingHeader).value_or(0) : 0;
    if (remainingRequests < 1) {
        return false;
    }

    const auto resetHeader = resp.headers.get("x-ratelimit-reset");
    const std::int64_t resetEpochSec =
        resetHeader.has_value() ? gdx::str::toLongOrNull(*resetHeader).value_or(0LL) : 0LL;
    const auto now = std::chrono::system_clock::now();
    const auto resetTime = std::chrono::system_clock::time_point(std::chrono::seconds(resetEpochSec));
    if (resetTime > now) {
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
        std::this_thread::sleep_for(resetTime - now);
#endif
    }
    return true;
}

std::string GithubAPI::getUrlForBranchZip(const std::string& gitRepoUrl,
                                          const std::string& branch) {
    if (branch.size() == 40U &&
        std::all_of(branch.begin(), branch.end(), [](char c) { return isHex(c); })) {
        return gitRepoUrl + "/archive/" + branch + ".zip";
    }
    return gitRepoUrl + "/archive/refs/heads/" + branch + ".zip";
}

std::string GithubAPI::toCodeloadUrl(const std::string& url) {
    static const std::regex kGithubArchiveRegex(
        R"(^https://github\.com/([^/]+)/([^/]+)/archive/(.+)\.zip$)");
    std::smatch match;
    if (!std::regex_match(url, match, kGithubArchiveRegex) || match.size() < 4) {
        return url;
    }
    return "https://codeload.github.com/" + match[1].str() + "/" + match[2].str() + "/zip/" +
           match[3].str();
}

HttpResponse GithubAPI::fetchReleaseZip(const Repo& repo) {
    return request([&repo](HttpRequestBuilder& builder) {
        builder.url("/repos/" + repo.full_name + "/git/trees/" + repo.default_branch);
        appendQueryParameter(builder, "recursive", "true");
    });
}

HttpResponse GithubAPI::fetchGithubReposWithTopic(const std::string& search,
                                                  int page,
                                                  int amountPerPage) {
    return paginatedRequest(page, amountPerPage, [&search](HttpRequestBuilder& builder) {
        builder.url("/search/repositories");
        appendQueryParameter(builder, "sort", "stars");
        appendQueryParameter(builder, "q", search + " topic:unciv-mod fork:true");
    });
}

HttpResponse GithubAPI::fetchGithubTopics() {
    return request([](HttpRequestBuilder& builder) {
        builder.url("/search/topics");
        appendQueryParameter(builder, "sort", "name");
        appendQueryParameter(builder, "order", "asc");
        // repositories:>1 ignores unused or practically unused topics.
        appendQueryParameter(builder, "q", "unciv-mod repositories:>1");
    });
}

HttpResponse GithubAPI::fetchSingleRepo(const std::string& owner, const std::string& repoName) {
    return request([&owner, &repoName](HttpRequestBuilder& builder) {
        builder.url("/repos/" + owner + "/" + repoName);
    });
}

HttpResponse GithubAPI::fetchSingleRepoOwner(const std::string& owner) {
    return request([&owner](HttpRequestBuilder& builder) {
        builder.url("/users/" + owner);
    });
}

std::optional<HttpResponse> GithubAPI::fetchPreviewImageOrNull(const std::string& modUrl,
                                                               const std::string& branch,
                                                               const std::string& ext) {
    return UncivKtor::getOrNull(modUrl + "/" + branch + "/preview." + ext,
                                [](HttpRequestBuilder& builder) {
                                    builder.setHost("raw.githubusercontent.com");
                                });
}

// ============================================================================
// Download, extraction & zip structure resolution
// ============================================================================

std::optional<gdx::FileHandle> GithubAPI::downloadAndExtract(
    Repo& repo,
    std::function<void(DownloadAndExtractState, std::optional<int>)> updateProgressPercent) {
    const gdx::FileHandle modsFolder = getModsFolderHandle();
    std::string modNameFromFileName = repo.name;
    const std::string defaultBranch = repo.default_branch;

    std::string zipUrl;
    std::string tempName;
    if (repo.direct_zip_url.empty()) {
        const std::string& gitRepoUrl = repo.html_url;
        zipUrl = getUrlForBranchZip(gitRepoUrl, defaultBranch);
        tempName = "temp-" + javaHashCodeHex(gitRepoUrl);
    } else {
        zipUrl = repo.direct_zip_url;
        tempName = "temp-" + javaHashCodeHex(repo.toString());
    }

    // If Content-Length is missing, fall back to reported repo size (in kB) assuming 80% compression.
    const std::int64_t fallbackSize = static_cast<std::int64_t>(repo.size) * 1024LL * 4LL / 5LL;

    const gdx::FileHandle unzipDestination = modsFolder.child(tempName);
    if (unzipDestination.exists()) {
        if (unzipDestination.isDirectory()) {
            unzipDestination.deleteDirectory();
        } else {
            unzipDestination.deleteFile();
        }
    }

    UncivKtor::client()
        .prepareRequest([&](HttpRequestBuilder& builder) {
            builder.url(toCodeloadUrl(zipUrl));
            builder.timeout(std::numeric_limits<std::int64_t>::max());
            if (updateProgressPercent) {
                builder.onDownload([fallbackSize, &updateProgressPercent](
                                       std::int64_t bytesReceivedTotal,
                                       std::optional<std::int64_t> contentLength) {
                    const std::int64_t progressEndsAtSize =
                        contentLength.value_or(fallbackSize);
                    if (progressEndsAtSize <= 0LL) return;
                    const std::int64_t percent = bytesReceivedTotal * 100LL / progressEndsAtSize;
                    const DownloadAndExtractState state =
                        (percent > 101LL) ? DownloadAndExtractState::Finishing
                                          : DownloadAndExtractState::Downloading;
                    updateProgressPercent(state, static_cast<int>(percent));
                });
            }
        })
        .execute([&](const HttpResponse& resp) {
            if (resp.status.value == 404) {
                throw UncivShowableException("Mod archive not found");
            }
            if (resp.status.value == 403 && resp.headers.get("CF-RAY").has_value() &&
                resp.headers.get("cf-mitigated").value_or("") == "challenge") {
                throw UncivShowableException("Blocked by Cloudflare");
            }
            if ((resp.status.value >= 401 && resp.status.value <= 403) ||
                resp.status.value == 407) {
                throw UncivShowableException(
                    "Servers requiring authentication are not supported");
            }
            if (resp.status.value >= 300 && resp.status.value <= 499) {
                throw UncivShowableException("Unexpected response: [" + resp.bodyAsText() + "]");
            }
            if (resp.status.value >= 500 && resp.status.value <= 599) {
                throw UncivShowableException("Server failure: [" + resp.bodyAsText() + "}]");
            }
            if (!resp.status.isSuccess()) {
                throw UncivShowableException("Unknown Issue!\nStatus: " + resp.status.toString() +
                                             "\nBody:[" + resp.bodyAsText() + "}]");
            }

            const std::optional<std::string> disposition =
                resp.headers.get(kContentDispositionHeader);
            modNameFromFileName = parseNameFromDisposition(disposition, modNameFromFileName);

            extractZipBytes(resp.bodyAsBytes(), unzipDestination);
        });

    if (unzipDestination.exists() && unzipDestination.list().empty()) {
        unzipDestination.deleteDirectory();
        return std::nullopt;
    }

    const auto [innerFolder, modName] =
        resolveZipStructure(unzipDestination, modNameFromFileName);

    // Strip "-$defaultBranch" suffix and normalize repo name to local folder/display name.
    const std::string stripped =
        defaultBranch.empty() ? modName : gdx::str::replaceAll(modName, "-" + defaultBranch, "");
    const std::string finalDestinationName = Github::repoNameToFolderName(stripped);
    const gdx::FileHandle finalDestination = modsFolder.child(finalDestinationName);

    // Prevent mixing new content with old by backing up existing folder first.
    std::optional<gdx::FileHandle> tempBackup;
    if (finalDestination.exists()) {
        tempBackup = finalDestination.sibling(finalDestinationName + ".updating");
        files::renameOrMove(finalDestination, *tempBackup);
    }

    // Move unpacked content into final destination, placing `.atlas` files last so
    // texture-packing timestamp checks do not re-pack mod-supplied atlases.
    finalDestination.mkdirs();
    std::vector<gdx::FileHandle> children = innerFolder.list();
    std::stable_sort(children.begin(), children.end(),
                     [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                         const bool aAtlas = (a.extension() == "atlas");
                         const bool bAtlas = (b.extension() == "atlas");
                         return (!aAtlas && bAtlas);
                     });
    for (const auto& innerFileOrFolder : children) {
        files::renameOrMove(innerFileOrFolder, finalDestination);
    }

    // Clean up temporary extraction and backup directories.
    unzipDestination.deleteDirectory();
    if (tempBackup.has_value()) {
        if (tempBackup->isDirectory()) {
            tempBackup->deleteDirectory();
        } else {
            tempBackup->deleteFile();
        }
    }

    Github::rewriteModOptions(repo, finalDestination);
    return finalDestination;
}

void GithubAPI::extractZipBytes(const std::vector<std::uint8_t>& zipBytes,
                                const gdx::FileHandle& unzipDestination,
                                const utils::Job& job) {
    constexpr std::uint32_t kLocalHeaderSig = 0x04034B50U;
    constexpr std::uint32_t kDataDescSig = 0x08074B50U;

    try {
        if (zipBytes.size() < 4U) {
            throw ZipException("ZIP archive is too small");
        }

        std::vector<ZipEntryMeta> cdEntries;
        if (tryParseCentralDirectory(zipBytes, cdEntries)) {
            for (const auto& entry : cdEntries) {
                if (job.isValid() && !job.isActive()) {
                    break;
                }
                if (!entry.name.empty() && entry.name.back() == '/') {
                    continue;
                }
                if (isUnsafeZipEntryName(entry.name)) {
                    throw ZipException("ZIP entry points outside the destination");
                }

                const std::size_t locPos = entry.localHeaderOffset;
                if (locPos + 30U > zipBytes.size() ||
                    readLe32(zipBytes.data() + locPos) != kLocalHeaderSig) {
                    throw ZipException("Invalid ZIP local file header");
                }
                const std::uint16_t locNameLen = readLe16(zipBytes.data() + locPos + 26U);
                const std::uint16_t locExtraLen = readLe16(zipBytes.data() + locPos + 28U);
                const std::size_t dataOffset = locPos + 30U + locNameLen + locExtraLen;
                if (dataOffset > zipBytes.size()) {
                    throw ZipException("Truncated ZIP local file header");
                }

                const std::vector<std::uint8_t> extracted = decompressZipPayload(
                    zipBytes.data() + dataOffset,
                    zipBytes.size() - dataOffset,
                    entry.method,
                    entry.compressedSize,
                    entry.crc32,
                    true);

                const gdx::FileHandle dest = unzipDestination.child(entry.name);
                dest.parent().mkdirs();
                dest.writeBytes(extracted, false);
            }
            return;
        }

        // Sequential local-file-header fallback for streams without a Central Directory.
        if (readLe32(zipBytes.data()) != kLocalHeaderSig) {
            throw ZipException("Missing ZIP local file header signature");
        }

        std::size_t pos = 0U;
        while (pos + 4U <= zipBytes.size() &&
               readLe32(zipBytes.data() + pos) == kLocalHeaderSig) {
            if (job.isValid() && !job.isActive()) {
                break;
            }
            if (pos + 30U > zipBytes.size()) {
                throw ZipException("Truncated ZIP local file header");
            }
            const std::uint16_t flags = readLe16(zipBytes.data() + pos + 6U);
            const std::uint16_t method = readLe16(zipBytes.data() + pos + 8U);
            const std::uint32_t crc = readLe32(zipBytes.data() + pos + 14U);
            const std::uint32_t compSize = readLe32(zipBytes.data() + pos + 18U);
            const std::uint16_t nameLen = readLe16(zipBytes.data() + pos + 26U);
            const std::uint16_t extraLen = readLe16(zipBytes.data() + pos + 28U);
            const std::size_t dataOffset = pos + 30U + nameLen + extraLen;
            if (dataOffset > zipBytes.size()) {
                throw ZipException("Truncated ZIP local entry header");
            }

            const std::string entryName(
                reinterpret_cast<const char*>(zipBytes.data() + pos + 30U), nameLen);
            const bool hasDataDescriptor = (flags & 0x0008U) != 0U;

            std::size_t consumed = 0U;
            std::vector<std::uint8_t> extracted;
            if (entryName.empty() || entryName.back() != '/') {
                if (isUnsafeZipEntryName(entryName)) {
                    throw ZipException("ZIP entry points outside the destination");
                }
                extracted = decompressZipPayload(
                    zipBytes.data() + dataOffset,
                    zipBytes.size() - dataOffset,
                    method,
                    compSize,
                    crc,
                    !hasDataDescriptor,
                    &consumed);

                const gdx::FileHandle dest = unzipDestination.child(entryName);
                dest.parent().mkdirs();
                dest.writeBytes(extracted, false);
            } else {
                consumed = hasDataDescriptor ? 0U : compSize;
            }

            pos = dataOffset + consumed;
            if (hasDataDescriptor) {
                if (pos + 4U <= zipBytes.size() && readLe32(zipBytes.data() + pos) == kDataDescSig) {
                    pos += 4U;
                }
                if (pos + 12U > zipBytes.size()) {
                    throw ZipException("Truncated ZIP data descriptor");
                }
                const std::uint32_t descCrc = readLe32(zipBytes.data() + pos);
                if (!entryName.empty() && entryName.back() != '/') {
                    const std::uint32_t actualCrc =
                        files::FileConversions::crc32(extracted.data(), extracted.size());
                    if (actualCrc != descCrc) {
                        throw ZipException("ZIP entry CRC-32 mismatch in data descriptor");
                    }
                }
                pos += 12U;
            }
        }
    } catch (const ZipException&) {
        throw UncivShowableException("That is not a valid ZIP file", std::current_exception());
    }
}

void GithubAPI::extractZipStream(std::istream& stream,
                                 const gdx::FileHandle& unzipDestination,
                                 const utils::Job& job) {
    std::ostringstream oss;
    oss << stream.rdbuf();
    const std::string raw = oss.str();
    std::vector<std::uint8_t> bytes(raw.begin(), raw.end());
    extractZipBytes(bytes, unzipDestination, job);
}

bool GithubAPI::isUnsafeZipEntryName(std::string_view name) {
    if (name.empty() || name.find('\0') != std::string_view::npos) {
        return true;
    }
    const std::string normalized = gdx::str::replaceAll(name, "\\", "/");
    if (!normalized.empty() && normalized.front() == '/') {
        return true;
    }
    if (normalized.size() >= 2U && normalized[1] == ':' &&
        std::isalpha(static_cast<unsigned char>(normalized[0]))) {
        return true;
    }
    for (const auto& segment : gdx::str::split(normalized, '/')) {
        if (segment == "..") {
            return true;
        }
    }
    return false;
}

std::string GithubAPI::parseNameFromDisposition(const std::optional<std::string>& disposition,
                                                const std::string& defaultName) {
    if (!disposition.has_value()) {
        return removeZipExtension(defaultName);
    }

    // Mirrors `Regex("""attachment;\s*filename\s*=\s*(["'])?(.*?)\1(;|$)""").matchAt(disposition, 0)`
    // without relying on backreference behavior for unmatched optional groups.
    static const std::regex kPrefixRegex(R"(^attachment;\s*filename\s*=\s*)");
    std::smatch prefixMatch;
    if (!std::regex_search(*disposition, prefixMatch, kPrefixRegex) ||
        prefixMatch.position() != 0) {
        return removeZipExtension(defaultName);
    }

    const std::size_t start = static_cast<std::size_t>(prefixMatch.length());
    if (start >= disposition->size()) {
        return removeZipExtension(defaultName);
    }

    const char first = (*disposition)[start];
    if (first == '"' || first == '\'') {
        const std::size_t closeQuote = disposition->find(first, start + 1U);
        if (closeQuote == std::string::npos) {
            return removeZipExtension(defaultName);
        }
        const std::size_t afterQuote = closeQuote + 1U;
        if (afterQuote < disposition->size() && (*disposition)[afterQuote] != ';') {
            return removeZipExtension(defaultName);
        }
        return removeZipExtension(disposition->substr(start + 1U, closeQuote - (start + 1U)));
    }

    const std::size_t semi = disposition->find(';', start);
    const std::string filename = (semi == std::string::npos)
                                     ? disposition->substr(start)
                                     : disposition->substr(start, semi - start);
    return removeZipExtension(filename);
}

bool GithubAPI::isValidModFolder(const gdx::FileHandle& dir) {
    int good = 0;
    int bad = 0;
    for (const auto& file : dir.list()) {
        const auto& goodList = file.isDirectory() ? goodFolderRegexes() : goodFileRegexes();
        const std::string fileName = file.name();
        const bool matched = std::any_of(goodList.begin(), goodList.end(),
                                         [&fileName](const std::regex& re) {
                                             return std::regex_match(fileName, re);
                                         });
        if (matched) {
            ++good;
        } else {
            ++bad;
        }
    }
    return good > 0 && good > bad;
}

std::pair<gdx::FileHandle, std::string> GithubAPI::resolveZipStructure(
    const gdx::FileHandle& dir,
    const std::string& defaultModName) {
    if (isValidModFolder(dir)) {
        return {dir, defaultModName};
    }
    std::vector<gdx::FileHandle> subdirs;
    for (const auto& entry : dir.list()) {
        if (entry.isDirectory()) {
            subdirs.push_back(entry);
        }
    }
    if (subdirs.size() != 1U || !isValidModFolder(subdirs[0])) {
        throw UncivShowableException("Invalid Mod archive structure");
    }
    return {subdirs[0], choosePrettierName(subdirs[0].name(), defaultModName)};
}

std::string GithubAPI::choosePrettierName(const std::string& folderName,
                                          const std::string& defaultModName) {
    // Special case for commit-specific zips where defaultModName is a hex commit hash.
    if (!defaultModName.empty() &&
        std::all_of(defaultModName.begin(), defaultModName.end(),
                    [](char c) { return isHex(c); }) &&
        gdx::str::endsWith(folderName, defaultModName)) {
        return gdx::str::removeSuffix(gdx::str::removeSuffix(folderName, defaultModName), "-");
    }

    if (gdx::str::startsWith(defaultModName, folderName, true) &&
        isMixedCase(defaultModName) && !isMixedCase(folderName)) {
        return gdx::str::removeSuffix(gdx::str::removeSuffix(defaultModName, "-main"), "-master");
    }
    return folderName;
}

bool GithubAPI::isHex(char ch) noexcept {
    return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f');
}

// ============================================================================
// nlohmann::json ADL hooks
// ============================================================================

void to_json(nlohmann::json& j, const GithubAPI::RepoOwner& owner) { j = owner.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::RepoOwner& owner) {
    owner = GithubAPI::RepoOwner::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::Repo& repo) { j = repo.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::Repo& repo) {
    repo = GithubAPI::Repo::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::RepoSearch& search) { j = search.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::RepoSearch& search) {
    search = GithubAPI::RepoSearch::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::TopicSearchResponse::Topic& topic) {
    j = topic.toJson();
}
void from_json(const nlohmann::json& j, GithubAPI::TopicSearchResponse::Topic& topic) {
    topic = GithubAPI::TopicSearchResponse::Topic::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::TopicSearchResponse& resp) { j = resp.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::TopicSearchResponse& resp) {
    resp = GithubAPI::TopicSearchResponse::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::Tree::TreeFile& file) { j = file.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::Tree::TreeFile& file) {
    file = GithubAPI::Tree::TreeFile::fromJson(j);
}
void to_json(nlohmann::json& j, const GithubAPI::Tree& tree) { j = tree.toJson(); }
void from_json(const nlohmann::json& j, GithubAPI::Tree& tree) {
    tree = GithubAPI::Tree::fromJson(j);
}

} // namespace unciv::logic::github
