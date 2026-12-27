#include "unciv/logic/UncivKtor.hpp"

#include "gdx/Gdx.hpp"

#include <cctype>
#include <exception>
#include <limits>
#include <mutex>

namespace unciv::logic {

namespace {

std::mutex& ktorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UncivKtor::HttpTransport& transportSlot() {
    static UncivKtor::HttpTransport transport;
    return transport;
}

UncivKtor::UserAgentProvider& userAgentProviderSlot() {
    static UncivKtor::UserAgentProvider provider;
    return provider;
}

std::string defaultStatusDescription(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 206: return "Partial Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 303: return "See Other";
        case 304: return "Not Modified";
        case 307: return "Temporary Redirect";
        case 308: return "Permanent Redirect";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 409: return "Conflict";
        case 410: return "Gone";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 502: return "Bad Gateway";
        case 503: return "Service Unavailable";
        case 504: return "Gateway Timeout";
        default: return "HTTP " + std::to_string(code);
    }
}

bool hasAbsoluteScheme(std::string_view url) noexcept {
    const std::size_t sep = url.find("://");
    if (sep == std::string_view::npos || sep == 0) return false;
    for (std::size_t i = 0; i < sep; ++i) {
        const char ch = url[i];
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (i == 0 && !std::isalpha(uc)) return false;
        if (!std::isalnum(uc) && ch != '+' && ch != '-' && ch != '.') return false;
    }
    return true;
}

// Replaces the host part of an absolute URL (preserving scheme, userinfo, port, path, query, fragment).
std::string applyHostOverride(std::string_view rawUrl, std::string_view newHost) {
    const std::size_t schemeSep = rawUrl.find("://");
    if (schemeSep == std::string_view::npos) {
        return "https://" + std::string(newHost) +
               (!rawUrl.empty() && rawUrl.front() == '/' ? std::string(rawUrl) : "/" + std::string(rawUrl));
    }

    const std::size_t authorityStart = schemeSep + 3;
    std::size_t authorityEnd = rawUrl.find_first_of("/?#", authorityStart);
    if (authorityEnd == std::string_view::npos) {
        authorityEnd = rawUrl.size();
    }

    const std::string_view authority = rawUrl.substr(authorityStart, authorityEnd - authorityStart);
    std::string_view userInfoPrefix;
    std::string_view hostAndPort = authority;
    if (const std::size_t atPos = authority.rfind('@'); atPos != std::string_view::npos) {
        userInfoPrefix = authority.substr(0, atPos + 1);
        hostAndPort = authority.substr(atPos + 1);
    }

    std::string_view portSuffix;
    if (!hostAndPort.empty() && hostAndPort.front() == '[') {
        const std::size_t closePos = hostAndPort.find(']');
        if (closePos != std::string_view::npos && closePos + 1 < hostAndPort.size() &&
            hostAndPort[closePos + 1] == ':') {
            portSuffix = hostAndPort.substr(closePos + 1);
        }
    } else if (const std::size_t colonPos = hostAndPort.rfind(':'); colonPos != std::string_view::npos) {
        portSuffix = hostAndPort.substr(colonPos);
    }

    std::string result;
    result.reserve(rawUrl.size() + newHost.size());
    result.append(rawUrl.substr(0, authorityStart));
    result.append(userInfoPrefix);
    result.append(newHost);
    result.append(portSuffix);
    result.append(rawUrl.substr(authorityEnd));
    return result;
}

// Resolves a redirect Location header against [currentUrl].
std::string resolveRedirectUrl(std::string_view currentUrl, std::string_view location) {
    if (hasAbsoluteScheme(location)) {
        return std::string(location);
    }

    const std::size_t schemeSep = currentUrl.find("://");
    if (schemeSep == std::string_view::npos) {
        return std::string(location);
    }

    const std::string_view scheme = currentUrl.substr(0, schemeSep);
    if (location.size() >= 2 && location[0] == '/' && location[1] == '/') {
        return std::string(scheme) + ":" + std::string(location);
    }

    const std::size_t authorityStart = schemeSep + 3;
    const std::size_t pathStart = currentUrl.find('/', authorityStart);
    const std::string_view origin = (pathStart == std::string_view::npos)
        ? currentUrl
        : currentUrl.substr(0, pathStart);

    if (!location.empty() && location.front() == '/') {
        return std::string(origin) + std::string(location);
    }

    // Relative path against current directory.
    std::string_view currentPath = (pathStart == std::string_view::npos)
        ? std::string_view("/")
        : currentUrl.substr(pathStart);
    if (const std::size_t qPos = currentPath.find_first_of("?#"); qPos != std::string_view::npos) {
        currentPath = currentPath.substr(0, qPos);
    }
    const std::size_t lastSlash = currentPath.rfind('/');
    const std::string_view dir = (lastSlash == std::string_view::npos)
        ? std::string_view("/")
        : currentPath.substr(0, lastSlash + 1);
    return std::string(origin) + std::string(dir) + std::string(location);
}

HttpResponse executeViaGdxNet(const HttpRequestBuilder& builder) {
    gdx::Net::HttpRequest gdxReq;
    gdxReq.method = builder.method;
    gdxReq.url = builder.resolvedUrl();
    gdxReq.content = builder.body;
    if (builder.requestTimeoutMillis > static_cast<std::int64_t>(std::numeric_limits<int>::max())) {
        gdxReq.timeOut = std::numeric_limits<int>::max();
    } else if (builder.requestTimeoutMillis < 0) {
        gdxReq.timeOut = 0;
    } else {
        gdxReq.timeOut = static_cast<int>(builder.requestTimeoutMillis);
    }
    for (const auto& [k, v] : builder.headers.entries()) {
        gdxReq.headers[k] = v;
    }

    bool succeeded = false;
    bool cancelled = false;
    std::string failureMessage;
    HttpResponse result;
    result.requestUrl = gdxReq.url;

    gdx::Net::HttpResponseListener listener;
    listener.handleHttpResponse = [&](const gdx::Net::HttpResponse& resp) {
        result.status = HttpStatusCode::fromValue(resp.statusCode);
        for (const auto& [hk, hv] : resp.headers) {
            result.headers.set(hk, hv);
        }
        result.bodyBytes.assign(resp.body.begin(), resp.body.end());
        succeeded = true;
    };
    listener.failed = [&](const std::string& err) {
        failureMessage = err;
    };
    listener.cancelled = [&]() {
        cancelled = true;
    };

    gdx::Gdx::net().sendHttpRequest(gdxReq, listener);

    if (cancelled) {
        throw std::runtime_error("HTTP request cancelled: " + gdxReq.url);
    }
    if (!succeeded) {
        throw std::runtime_error(failureMessage.empty()
                                     ? ("HTTP request failed: " + gdxReq.url)
                                     : failureMessage);
    }
    return result;
}

} // namespace

// ============================================================================
// HttpStatusCode
// ============================================================================

std::string HttpStatusCode::toString() const {
    return std::to_string(value) + " " + description;
}

HttpStatusCode HttpStatusCode::fromValue(int statusValue) {
    return HttpStatusCode(statusValue, defaultStatusDescription(statusValue));
}

HttpStatusCode HttpStatusCode::OK() {
    return HttpStatusCode(200, "OK");
}

HttpStatusCode HttpStatusCode::NotFound() {
    return HttpStatusCode(404, "Not Found");
}

// ============================================================================
// HttpHeadersMap
// ============================================================================

void HttpHeadersMap::set(std::string_view name, std::string value) {
    for (auto& [k, v] : entries_) {
        if (gdx::str::equalsIgnoreCase(k, name)) {
            v = std::move(value);
            return;
        }
    }
    entries_.insertOrAssign(std::string(name), std::move(value));
}

void HttpHeadersMap::append(std::string_view name, std::string value) {
    for (auto& [k, v] : entries_) {
        if (gdx::str::equalsIgnoreCase(k, name)) {
            if (!v.empty()) v.append(", ");
            v.append(value);
            return;
        }
    }
    entries_.insertOrAssign(std::string(name), std::move(value));
}

bool HttpHeadersMap::remove(std::string_view name) {
    for (const auto& [k, _] : entries_) {
        if (gdx::str::equalsIgnoreCase(k, name)) {
            return entries_.erase(k);
        }
    }
    return false;
}

bool HttpHeadersMap::contains(std::string_view name) const {
    return get(name).has_value();
}

std::optional<std::string> HttpHeadersMap::get(std::string_view name) const {
    for (const auto& [k, v] : entries_) {
        if (gdx::str::equalsIgnoreCase(k, name)) {
            return v;
        }
    }
    return std::nullopt;
}

// ============================================================================
// HttpRequestBuilder
// ============================================================================

void HttpRequestBuilder::url(std::string_view value) {
    if (value.empty()) return;
    if (urlString.empty() || hasAbsoluteScheme(value)) {
        urlString = std::string(value);
        return;
    }

    // Resolve relative path against existing default base URL (mirrors Ktor defaultRequest { url(baseUrl) }).
    if (value.front() == '/') {
        if (!urlString.empty() && urlString.back() == '/') {
            urlString.append(value.substr(1));
        } else {
            urlString.append(value);
        }
    } else {
        if (!urlString.empty() && urlString.back() != '/') {
            urlString.push_back('/');
        }
        urlString.append(value);
    }
}

void HttpRequestBuilder::setHost(std::string newHost) {
    hostOverride = std::move(newHost);
}

void HttpRequestBuilder::header(std::string_view key, std::string value) {
    headers.set(key, std::move(value));
}

void HttpRequestBuilder::userAgent(std::string value) {
    headers.set(HttpHeaders::UserAgent, std::move(value));
}

void HttpRequestBuilder::bearerAuth(std::string_view token) {
    headers.set(HttpHeaders::Authorization, "Bearer " + std::string(token));
}

void HttpRequestBuilder::onDownload(HttpProgressListener listener) {
    downloadProgressListener = std::move(listener);
}

std::string HttpRequestBuilder::resolvedUrl() const {
    if (hostOverride.has_value() && !hostOverride->empty()) {
        return applyHostOverride(urlString, *hostOverride);
    }
    return urlString;
}

// ============================================================================
// HttpResponse
// ============================================================================

std::string HttpResponse::bodyAsText() const {
    return std::string(reinterpret_cast<const char*>(bodyBytes.data()), bodyBytes.size());
}

std::optional<std::int64_t> HttpResponse::contentLength() const {
    if (const auto headerVal = headers.get(HttpHeaders::ContentLength); headerVal.has_value()) {
        if (const auto parsed = gdx::str::toLongOrNull(*headerVal); parsed.has_value() && *parsed >= 0) {
            return parsed;
        }
    }
    return static_cast<std::int64_t>(bodyBytes.size());
}

// ============================================================================
// HttpClientConfig & HttpStatement
// ============================================================================

void HttpClientConfig::defaultRequest(std::function<void(HttpRequestBuilder&)> block) {
    if (block) {
        defaultRequestBlocks.push_back(std::move(block));
    }
}

void HttpClientConfig::installRetry(int maxRetriesCount,
                                    bool enableRetryOnException,
                                    bool enableRetryOnServerErrors) {
    retryConfig.maxRetries = maxRetriesCount < 0 ? 0 : maxRetriesCount;
    retryConfig.retryOnException = enableRetryOnException;
    retryConfig.retryOnServerErrors = enableRetryOnServerErrors;
}

HttpStatement::HttpStatement(const HttpClient* client, HttpRequestBuilder builder)
    : client_(client), builder_(std::move(builder)) {}

HttpResponse HttpStatement::execute() const {
    if (client_ == nullptr) {
        throw std::runtime_error("HttpStatement has no associated HttpClient");
    }
    return client_->executeBuilder(builder_);
}

// ============================================================================
// HttpClient
// ============================================================================

HttpClient::HttpClient(HttpClientConfig clientConfig)
    : config_(std::move(clientConfig)) {}

HttpClient HttpClient::config(const std::function<void(HttpClientConfig&)>& configure) const {
    HttpClientConfig copy = config_;
    if (configure) {
        configure(copy);
    }
    return HttpClient(std::move(copy));
}

HttpRequestBuilder HttpClient::buildRequest(
    const std::function<void(HttpRequestBuilder&)>& block) const {
    HttpRequestBuilder builder;
    for (const auto& defaultBlock : config_.defaultRequestBlocks) {
        if (defaultBlock) {
            defaultBlock(builder);
        }
    }
    if (block) {
        block(builder);
    }
    return builder;
}

HttpResponse HttpClient::executeWithRedirects(HttpRequestBuilder builder) const {
    const int maxHops = config_.followRedirects ? (config_.maxRedirects < 0 ? 0 : config_.maxRedirects) : 0;
    int redirectsFollowed = 0;

    while (true) {
        HttpResponse response = UncivKtor::executeSingleHop(builder);
        if (response.requestUrl.empty()) {
            response.requestUrl = builder.resolvedUrl();
        }

        if (!config_.followRedirects || !response.status.isRedirect() || redirectsFollowed >= maxHops) {
            if (config_.bodyProgressEnabled && builder.downloadProgressListener) {
                const std::int64_t received = static_cast<std::int64_t>(response.bodyBytes.size());
                builder.downloadProgressListener(received, response.contentLength());
            }
            return response;
        }

        const auto location = response.headers.get(HttpHeaders::Location);
        if (!location.has_value() || location->empty()) {
            if (config_.bodyProgressEnabled && builder.downloadProgressListener) {
                const std::int64_t received = static_cast<std::int64_t>(response.bodyBytes.size());
                builder.downloadProgressListener(received, response.contentLength());
            }
            return response;
        }

        const std::string nextUrl = resolveRedirectUrl(builder.resolvedUrl(), *location);
        builder.urlString = nextUrl;
        builder.hostOverride.reset();
        if (response.status.value == 303 ||
            ((response.status.value == 301 || response.status.value == 302) &&
             gdx::str::equalsIgnoreCase(builder.method, "POST"))) {
            builder.method = "GET";
            builder.body.clear();
        }
        ++redirectsFollowed;
    }
}

HttpResponse HttpClient::executeBuilder(HttpRequestBuilder builder) const {
    const int maxAttempts = 1 + (config_.retryConfig.maxRetries > 0 ? config_.retryConfig.maxRetries : 0);
    std::exception_ptr lastException;

    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        const bool isLastAttempt = (attempt + 1 >= maxAttempts);
        try {
            HttpResponse response = executeWithRedirects(builder);
            if (config_.retryConfig.retryOnServerErrors &&
                response.status.isServerError() &&
                !isLastAttempt) {
                continue;
            }
            return response;
        } catch (...) {
            if (!config_.retryConfig.retryOnException || isLastAttempt) {
                throw;
            }
            lastException = std::current_exception();
        }
    }

    if (lastException) {
        std::rethrow_exception(lastException);
    }
    throw std::runtime_error("HTTP request failed after retries");
}

HttpResponse HttpClient::request(const std::function<void(HttpRequestBuilder&)>& block) const {
    return executeBuilder(buildRequest(block));
}

HttpResponse HttpClient::get(std::string_view url,
                             const std::function<void(HttpRequestBuilder&)>& block) const {
    return request([&](HttpRequestBuilder& builder) {
        builder.method = "GET";
        builder.url(url);
        if (block) block(builder);
    });
}

HttpResponse HttpClient::post(std::string_view url,
                              const std::function<void(HttpRequestBuilder&)>& block) const {
    return request([&](HttpRequestBuilder& builder) {
        builder.method = "POST";
        builder.url(url);
        if (block) block(builder);
    });
}

HttpResponse HttpClient::put(std::string_view url,
                             const std::function<void(HttpRequestBuilder&)>& block) const {
    return request([&](HttpRequestBuilder& builder) {
        builder.method = "PUT";
        builder.url(url);
        if (block) block(builder);
    });
}

HttpResponse HttpClient::httpDelete(std::string_view url,
                                    const std::function<void(HttpRequestBuilder&)>& block) const {
    return request([&](HttpRequestBuilder& builder) {
        builder.method = "DELETE";
        builder.url(url);
        if (block) block(builder);
    });
}

HttpStatement HttpClient::prepareRequest(
    const std::function<void(HttpRequestBuilder&)>& block) const {
    return HttpStatement(this, buildRequest(block));
}

// ============================================================================
// UncivKtor singleton
// ============================================================================

HttpClient& UncivKtor::client() {
    static HttpClient kClient = []() {
        HttpClientConfig cfg;
        cfg.followRedirects = true;
        cfg.installRetry(3, true, false);
        cfg.installBodyProgress();
        cfg.defaultRequest([](HttpRequestBuilder& builder) {
            builder.userAgent(UncivKtor::getUserAgent());
        });
        return HttpClient(std::move(cfg));
    }();
    return kClient;
}

std::optional<HttpResponse> UncivKtor::getOrNull(
    std::string_view url,
    const std::function<void(HttpRequestBuilder&)>& block) {
    try {
        HttpResponse resp = client().get(url, block);
        if (resp.status.isSuccess()) {
            return resp;
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

void UncivKtor::setTransport(HttpTransport transport) {
    std::lock_guard<std::mutex> lock(ktorHooksMutex());
    transportSlot() = std::move(transport);
}

UncivKtor::HttpTransport UncivKtor::getTransport() {
    std::lock_guard<std::mutex> lock(ktorHooksMutex());
    return transportSlot();
}

void UncivKtor::resetTransport() {
    std::lock_guard<std::mutex> lock(ktorHooksMutex());
    transportSlot() = nullptr;
}

void UncivKtor::setUserAgentProvider(UserAgentProvider provider) {
    std::lock_guard<std::mutex> lock(ktorHooksMutex());
    userAgentProviderSlot() = std::move(provider);
}

std::string UncivKtor::getUserAgent() {
    UserAgentProvider provider;
    {
        std::lock_guard<std::mutex> lock(ktorHooksMutex());
        provider = userAgentProviderSlot();
    }
    if (provider) {
        return provider();
    }
    // Mirrors UncivGame.getUserAgent() fallback when UncivGame.Current is not initialized.
    return "Unciv/Unknown-GNU-Terry-Pratchett";
}

void UncivKtor::resetUserAgentProvider() {
    std::lock_guard<std::mutex> lock(ktorHooksMutex());
    userAgentProviderSlot() = nullptr;
}

HttpResponse UncivKtor::executeSingleHop(const HttpRequestBuilder& builder) {
    HttpTransport transport = getTransport();
    if (transport) {
        return transport(builder);
    }
    return executeViaGdxNet(builder);
}

} // namespace unciv::logic
