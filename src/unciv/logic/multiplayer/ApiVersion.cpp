#include "unciv/logic/multiplayer/ApiVersion.hpp"

#include "unciv/Constants.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/multiplayer/ServerFeatureSet.hpp"
#include "unciv/logic/multiplayer/apiv2/Conf.hpp"
#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"
#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"
#include "unciv/utils/Log.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer {

namespace {

std::mutex& apiVersionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ApiVersionUtil::RuntimeHooks& apiVersionHooksSlot() {
    static ApiVersionUtil::RuntimeHooks hooks;
    return hooks;
}

[[noreturn]] void throwDetectedNetworkError(const ApiVersionUtil::RuntimeHooks& hooks,
                                            std::exception_ptr cause) {
    if (hooks.throwNetworkException) {
        hooks.throwNetworkException(cause);
    }
    throw apiv2::UncivNetworkException(std::move(cause));
}

apiv2::VersionResponse parseVersionResponse(const std::string& bodyText) {
    const nlohmann::json parsed = json::json().parse(bodyText);
    return apiv2::VersionResponse::fromJson(parsed);
}

logic::HttpResponse performGet(const logic::HttpClient& client,
                               const ApiVersionUtil::RuntimeHooks& hooks,
                               const std::string& fixedBaseUrl,
                               std::int64_t connectTimeoutMs,
                               std::string_view relativePath) {
    if (hooks.httpTransport) {
        logic::HttpRequestBuilder builder;
        builder.method = "GET";
        builder.url(fixedBaseUrl);
        builder.url(relativePath);
        builder.timeout(connectTimeoutMs);
        return hooks.httpTransport(builder);
    }
    return client.get(relativePath);
}

} // namespace

const std::array<ApiVersion, API_VERSION_COUNT>& ApiVersionUtil::entries() {
    static const std::array<ApiVersion, API_VERSION_COUNT> kEntries = {
        ApiVersion::APIv0,
        ApiVersion::APIv1,
        ApiVersion::APIv2
    };
    return kEntries;
}

const std::array<ApiVersion, API_VERSION_COUNT>& ApiVersionUtil::values() {
    return entries();
}

const std::string& ApiVersionUtil::name(ApiVersion version) {
    static const std::string kApiV0 = "APIv0";
    static const std::string kApiV1 = "APIv1";
    static const std::string kApiV2 = "APIv2";
    switch (version) {
        case ApiVersion::APIv0: return kApiV0;
        case ApiVersion::APIv1: return kApiV1;
        case ApiVersion::APIv2: return kApiV2;
    }
    return kApiV0;
}

int ApiVersionUtil::ordinal(ApiVersion version) noexcept {
    return static_cast<int>(version);
}

ApiVersion ApiVersionUtil::valueOf(std::string_view versionName) {
    if (const auto parsed = safeValueOf(versionName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("No ApiVersion constant named '" + std::string(versionName) + "'");
}

std::optional<ApiVersion> ApiVersionUtil::safeValueOf(std::string_view versionName) {
    for (const ApiVersion entry : entries()) {
        if (name(entry) == versionName) {
            return entry;
        }
    }
    return std::nullopt;
}

bool ApiVersionUtil::isValid(std::string_view versionName) {
    return safeValueOf(versionName).has_value();
}

const gdx::OrderedSet<std::string>& ApiVersionUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = {"APIv0", "APIv1", "APIv2"};
    return kNames;
}

std::optional<ApiVersion> ApiVersionUtil::detect(const std::string& baseUrl,
                                                 bool suppress,
                                                 std::optional<std::int64_t> timeout) {
    if (baseUrl == Constants::dropboxMultiplayerServer) {
        return ApiVersion::APIv0;
    }
    const std::string fixedBaseUrl =
        gdx::str::endsWith(baseUrl, "/") ? baseUrl : (baseUrl + "/");
    const std::int64_t connectTimeoutMs = timeout.value_or(apiv2::DEFAULT_CONNECT_TIMEOUT);
    const RuntimeHooks hooks = getRuntimeHooks();

    logic::HttpClientConfig clientConfig;
    clientConfig.followRedirects = true;
    clientConfig.defaultRequest([fixedBaseUrl, connectTimeoutMs](logic::HttpRequestBuilder& req) {
        req.url(fixedBaseUrl);
        req.timeout(connectTimeoutMs);
    });
    const logic::HttpClient client(std::move(clientConfig));

    // Try to connect to an APIv1 server first.
    std::optional<logic::HttpResponse> response1;
    try {
        response1 = performGet(client, hooks, fixedBaseUrl, connectTimeoutMs, "isalive");
    } catch (const std::exception& e) {
        utils::Log::debug("Failed to fetch '/isalive' at %s: %s",
                          fixedBaseUrl,
                          e.what() ? e.what() : "");
        if (!suppress) {
            throwDetectedNetworkError(hooks, std::current_exception());
        }
        response1.reset();
    } catch (...) {
        utils::Log::debug("Failed to fetch '/isalive' at %s: unknown error", fixedBaseUrl);
        if (!suppress) {
            throwDetectedNetworkError(hooks, std::current_exception());
        }
        response1.reset();
    }

    if (response1.has_value() && response1->status.isSuccess()) {
        const std::string bodyText = response1->bodyAsText();
        // Some APIv1 implementations simply return plain text "true" on /isalive.
        if (gdx::str::startsWith(bodyText, "true")) {
            utils::Log::debug("Detected APIv1 at %s (no feature set)", fixedBaseUrl);
            return ApiVersion::APIv1;
        }
        try {
            const ServerFeatureSet serverFeatureSet =
                json::json().fromJson<ServerFeatureSet>(bodyText);
            utils::Log::debug("Detected APIv1 at %s: %s",
                              fixedBaseUrl,
                              serverFeatureSet.toString());
            return ApiVersion::APIv1;
        } catch (const std::exception& e) {
            utils::Log::debug(
                "Failed to de-serialize OK response body of '/isalive' at %s: %s",
                fixedBaseUrl,
                e.what() ? e.what() : "");
        }
    }

    // Then try to connect to an APIv2 server.
    std::optional<logic::HttpResponse> response2;
    try {
        response2 = performGet(client, hooks, fixedBaseUrl, connectTimeoutMs, "api/version");
    } catch (const std::exception& e) {
        utils::Log::debug("Failed to fetch '/api/version' at %s: %s",
                          fixedBaseUrl,
                          e.what() ? e.what() : "");
        if (!suppress) {
            throwDetectedNetworkError(hooks, std::current_exception());
        }
        response2.reset();
    } catch (...) {
        utils::Log::debug("Failed to fetch '/api/version' at %s: unknown error", fixedBaseUrl);
        if (!suppress) {
            throwDetectedNetworkError(hooks, std::current_exception());
        }
        response2.reset();
    }

    if (response2.has_value() && response2->status.isSuccess()) {
        try {
            const apiv2::VersionResponse serverVersion =
                parseVersionResponse(response2->bodyAsText());
            utils::Log::debug("Detected APIv2 at %s: %s", fixedBaseUrl, serverVersion.toString());
            return ApiVersion::APIv2;
        } catch (const std::exception& e) {
            utils::Log::debug(
                "Failed to de-serialize OK response body of '/api/version' at %s: %s",
                fixedBaseUrl,
                e.what() ? e.what() : "");
        }
    }

    return std::nullopt;
}

void ApiVersionUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(apiVersionHooksMutex());
    apiVersionHooksSlot() = std::move(hooks);
}

ApiVersionUtil::RuntimeHooks ApiVersionUtil::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(apiVersionHooksMutex());
    return apiVersionHooksSlot();
}

void ApiVersionUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(apiVersionHooksMutex());
    apiVersionHooksSlot() = RuntimeHooks{};
}

nlohmann::json ApiVersionUtil::toJson(ApiVersion version) {
    return nlohmann::json(name(version));
}

ApiVersion ApiVersionUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw json::SerializationException("Expected string while deserializing ApiVersion");
    }
    const auto parsed = safeValueOf(j.get_ref<const std::string&>());
    if (!parsed.has_value()) {
        throw json::SerializationException("Unknown ApiVersion value: " + j.get<std::string>());
    }
    return *parsed;
}

std::optional<ApiVersion> detectApiVersion(const std::string& baseUrl,
                                           bool suppress,
                                           std::optional<std::int64_t> timeout) {
    return ApiVersionUtil::detect(baseUrl, suppress, timeout);
}

std::ostream& operator<<(std::ostream& os, ApiVersion version) {
    return os << ApiVersionUtil::name(version);
}

void to_json(nlohmann::json& j, ApiVersion version) {
    j = ApiVersionUtil::toJson(version);
}

void from_json(const nlohmann::json& j, ApiVersion& version) {
    version = ApiVersionUtil::fromJson(j);
}

} // namespace unciv::logic::multiplayer
