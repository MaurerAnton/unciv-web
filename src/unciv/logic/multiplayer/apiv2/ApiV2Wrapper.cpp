#include "unciv/logic/multiplayer/apiv2/ApiV2Wrapper.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

bool isSecureScheme(std::string_view scheme) noexcept {
    return gdx::str::equalsIgnoreCase(scheme, "https") ||
           gdx::str::equalsIgnoreCase(scheme, "wss");
}

} // namespace

ApiException::ApiException(ApiErrorResponse errorResponse)
    : unciv::logic::UncivShowableException(apiStatusCodeMessage(errorResponse.statusCode)),
      error(std::move(errorResponse)) {}

std::string extractBaseServerUrl(std::string_view rawUrl) {
    const std::size_t schemeSep = rawUrl.find("://");
    if (schemeSep == std::string_view::npos) {
        const std::size_t cut = rawUrl.find_first_of("/?#");
        return std::string(cut == std::string_view::npos ? rawUrl : rawUrl.substr(0U, cut));
    }
    const std::size_t authorityStart = schemeSep + 3U;
    const std::size_t authorityEnd = rawUrl.find_first_of("/?#", authorityStart);
    if (authorityEnd == std::string_view::npos) {
        return std::string(rawUrl);
    }
    return std::string(rawUrl.substr(0U, authorityEnd));
}

std::string buildWebSocketUrl(std::string_view baseUrl, std::string_view pathSegment) {
    std::string_view scheme = "http";
    std::string_view rest = baseUrl;
    if (const std::size_t schemeSep = baseUrl.find("://"); schemeSep != std::string_view::npos) {
        scheme = baseUrl.substr(0U, schemeSep);
        rest = baseUrl.substr(schemeSep + 3U);
    }

    const bool secure = isSecureScheme(scheme);
    const std::string wsScheme = secure ? "wss" : "ws";

    // Separate authority, existing path, query, and fragment.
    const std::size_t authorityEnd = rest.find_first_of("/?#");
    const std::string_view authority =
        (authorityEnd == std::string_view::npos) ? rest : rest.substr(0U, authorityEnd);

    std::string_view existingPath;
    if (authorityEnd != std::string_view::npos && rest[authorityEnd] == '/') {
        const std::size_t pathEnd = rest.find_first_of("?#", authorityEnd);
        existingPath = (pathEnd == std::string_view::npos)
            ? rest.substr(authorityEnd)
            : rest.substr(authorityEnd, pathEnd - authorityEnd);
    }

    // Strip redundant default port (:80 for ws, :443 for wss) to match Ktor URLBuilder.
    std::string_view cleanAuthority = authority;
    std::size_t colonPos = std::string_view::npos;
    if (!authority.empty() && authority.front() == '[') {
        const std::size_t closeBracket = authority.find(']');
        if (closeBracket != std::string_view::npos && closeBracket + 1U < authority.size() &&
            authority[closeBracket + 1U] == ':') {
            colonPos = closeBracket + 1U;
        }
    } else {
        colonPos = authority.rfind(':');
    }
    if (colonPos != std::string_view::npos) {
        const std::string_view portStr = authority.substr(colonPos + 1U);
        if ((!secure && portStr == "80") || (secure && portStr == "443")) {
            cleanAuthority = authority.substr(0U, colonPos);
        }
    }

    std::string out;
    out.reserve(wsScheme.size() + 3U + cleanAuthority.size() + existingPath.size() +
                pathSegment.size() + 2U);
    out.append(wsScheme);
    out.append("://");
    out.append(cleanAuthority);

    if (!existingPath.empty()) {
        out.append(existingPath);
    }
    if (!pathSegment.empty()) {
        const bool segStartsWithSlash = pathSegment.front() == '/';
        const bool outEndsWithSlash = !out.empty() && out.back() == '/';
        if (segStartsWithSlash && outEndsWithSlash) {
            out.append(pathSegment.substr(1U));
        } else if (!segStartsWithSlash && !outEndsWithSlash) {
            out.push_back('/');
            out.append(pathSegment);
        } else {
            out.append(pathSegment);
        }
    }
    return out;
}

unciv::logic::HttpClient ApiV2Wrapper::buildHttpClient(const std::string& baseUrlWithSlash) {
    unciv::logic::HttpClientConfig cfg;
    cfg.followRedirects = true;
    cfg.defaultRequest([baseUrlWithSlash](unciv::logic::HttpRequestBuilder& builder) {
        builder.url(baseUrlWithSlash);
        builder.timeout(DEFAULT_REQUEST_TIMEOUT);
        builder.userAgent(UncivGame::getUserAgent("Multiplayer-v2"));
    });
    return unciv::logic::HttpClient(std::move(cfg));
}

ApiV2Wrapper::ApiV2Wrapper(std::string baseUrl)
    : baseUrlImpl_(gdx::str::endsWith(baseUrl, "/") ? baseUrl : (baseUrl + "/")),
      baseServer_(extractBaseServerUrl(baseUrl)),
      client(buildHttpClient(baseUrlImpl_)),
      account(client, authHelper_),
      auth(
          client,
          authHelper_,
          [this]() { this->afterLogin(); },
          [this](bool success) { this->afterLogout(success); }),
      chat(client, authHelper_),
      friendApi(client, authHelper_),
      game(client, authHelper_),
      invite(client, authHelper_),
      lobby(client, authHelper_) {}

void ApiV2Wrapper::addWebSocketJob(utils::Job job) {
    std::lock_guard<std::mutex> lock(websocketJobsMutex_);
    websocketJobs_.push_back(std::move(job));
}

std::deque<utils::Job> ApiV2Wrapper::snapshotWebSocketJobs() const {
    std::lock_guard<std::mutex> lock(websocketJobsMutex_);
    return websocketJobs_;
}

bool ApiV2Wrapper::websocket(std::function<void(std::shared_ptr<ClientWebSocketSession>)> handler,
                             std::function<void(utils::Job)> jobCallback) {
    utils::Log::debug("Starting a new WebSocket connection ...");

    try {
        const std::string wsUrl = buildWebSocketUrl(baseServer_, "api/v2/ws");
        std::shared_ptr<ClientWebSocketSession> session =
            uncivWebSocketRawSession(client, [&](unciv::logic::HttpRequestBuilder& req) {
                authHelper_.add(req);
                req.url(wsUrl);
            });

        utils::Job job = utils::Concurrency::runOnNonDaemonThreadPool(
            [handler = std::move(handler), session = std::move(session)]() {
                if (handler) {
                    handler(session);
                }
            });
        addWebSocketJob(job);
        utils::Log::debug("A new WebSocket has been created, running in job");
        if (jobCallback) {
            jobCallback(job);
        }
        return true;
    } catch (const unciv::json::SerializationException& e) {
        utils::Log::debug("Failed to create a WebSocket: %s", e.what());
        return false;
    } catch (const std::exception& e) {
        utils::Log::debug("Failed to establish WebSocket connection: %s", e.what());
        return false;
    }
}

VersionResponse ApiV2Wrapper::version() const {
    const auto startTime = std::chrono::steady_clock::now();
    const unciv::logic::HttpResponse resp = client.get("api/version");
    const auto endTime = std::chrono::steady_clock::now();
    const auto elapsedMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
    const std::string logUrl = resp.requestUrl.empty() ? (baseUrlImpl_ + "api/version") : resp.requestUrl;
    utils::Log::debug(
        "'GET %s': %s (%d ms%s)",
        logUrl,
        resp.status.toString(),
        static_cast<std::int64_t>(elapsedMs),
        gdx::str::startsWith(logUrl, "https://", true) ? "" : ", insecure!");

    const nlohmann::json parsed = nlohmann::json::parse(resp.bodyAsText());
    return VersionResponse::fromJson(parsed);
}

} // namespace unciv::logic::multiplayer::apiv2
