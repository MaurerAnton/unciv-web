#include "unciv/logic/multiplayer/storage/SimpleHttp.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/utils/Log.hpp"

#include <cctype>
#include <cstring>
#include <mutex>
#include <sstream>
#include <utility>

#if defined(_WIN32) && defined(_MSC_VER)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#elif (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace unciv::logic::multiplayer::storage {

namespace {

std::mutex& simpleHttpHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

SimpleHttp::StreamTransport& streamTransportSlot() {
    static SimpleHttp::StreamTransport transport;
    return transport;
}

SimpleHttp::IpAddressProvider& ipAddressProviderSlot() {
    static SimpleHttp::IpAddressProvider provider;
    return provider;
}

SimpleHttp::HeaderMap toOrderedHeaderMap(const std::unordered_map<std::string, std::string>& map) {
    SimpleHttp::HeaderMap ordered;
    for (const auto& [k, v] : map) {
        ordered.insertOrAssign(k, v);
    }
    return ordered;
}

// Normalizes and validates a URL string matching Java's:
//   var uri = URI(url)
//   if (uri.host == null) uri = URI("http://$url")
//   val urlObj = uri.toURL()
std::optional<std::string> normalizeAndValidateHttpUrl(const std::string& rawUrl) {
    if (rawUrl.empty()) {
        return std::nullopt;
    }
    for (const char ch : rawUrl) {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc <= 0x20 || uc == 0x7F) {
            return std::nullopt;
        }
    }

    std::string candidate = rawUrl;
    const std::size_t schemeSep = candidate.find("://");
    if (schemeSep == std::string::npos) {
        // Reject unsupported explicit schemes without "://" such as "mailto:foo" unless it looks
        // like host:port (digits immediately following ':').
        const std::size_t colonPos = candidate.find(':');
        const std::size_t slashPos = candidate.find('/');
        if (colonPos != std::string::npos && (slashPos == std::string::npos || colonPos < slashPos)) {
            const std::size_t afterColon = colonPos + 1;
            const bool isPort =
                afterColon < candidate.size() &&
                std::isdigit(static_cast<unsigned char>(candidate[afterColon])) != 0;
            if (!isPort) {
                return std::nullopt;
            }
        }
        candidate = "http://" + candidate;
    }

    const std::size_t finalSchemeSep = candidate.find("://");
    if (finalSchemeSep == std::string::npos || finalSchemeSep == 0) {
        return std::nullopt;
    }

    const std::string scheme = gdx::str::toLower(candidate.substr(0, finalSchemeSep));
    if (scheme != "http" && scheme != "https") {
        return std::nullopt;
    }

    const std::size_t authorityStart = finalSchemeSep + 3;
    std::size_t authorityEnd = candidate.find_first_of("/?#", authorityStart);
    if (authorityEnd == std::string::npos) {
        authorityEnd = candidate.size();
    }
    const std::string authority = candidate.substr(authorityStart, authorityEnd - authorityStart);
    if (authority.empty()) {
        return std::nullopt;
    }

    // Strip optional userinfo before '@' and port after ':'.
    std::string hostPort = authority;
    if (const std::size_t atPos = hostPort.rfind('@'); atPos != std::string::npos) {
        hostPort = hostPort.substr(atPos + 1);
    }
    if (hostPort.empty()) {
        return std::nullopt;
    }

    std::string host = hostPort;
    if (hostPort.front() == '[') {
        const std::size_t closeBracket = hostPort.find(']');
        if (closeBracket == std::string::npos || closeBracket <= 1) {
            return std::nullopt;
        }
        host = hostPort.substr(1, closeBracket - 1);
        if (closeBracket + 1 < hostPort.size()) {
            if (hostPort[closeBracket + 1] != ':') {
                return std::nullopt;
            }
            const std::string portStr = hostPort.substr(closeBracket + 2);
            if (portStr.empty() || !gdx::str::toIntOrNull(portStr).has_value()) {
                return std::nullopt;
            }
        }
    } else if (const std::size_t colonPos = hostPort.rfind(':'); colonPos != std::string::npos) {
        host = hostPort.substr(0, colonPos);
        const std::string portStr = hostPort.substr(colonPos + 1);
        if (portStr.empty()) {
            return std::nullopt;
        }
        const auto parsedPort = gdx::str::toIntOrNull(portStr);
        if (!parsedPort.has_value() || *parsedPort < 0 || *parsedPort > 65535) {
            return std::nullopt;
        }
    }

    if (host.empty()) {
        return std::nullopt;
    }

    return candidate;
}

void setHeaderCaseInsensitive(SimpleHttp::HeaderMap& headers,
                              const std::string& key,
                              const std::string& value) {
    for (auto& [existingKey, existingValue] : headers) {
        if (gdx::str::equalsIgnoreCase(existingKey, key)) {
            existingValue = value;
            return;
        }
    }
    headers.insertOrAssign(key, value);
}

std::optional<std::string> detectSystemIpAddress() {
#if defined(_WIN32) && defined(_MSC_VER)
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return std::nullopt;
    }
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        WSACleanup();
        return std::nullopt;
    }

    sockaddr_in remoteAddr{};
    remoteAddr.sin_family = AF_INET;
    remoteAddr.sin_port = htons(10002);
    if (inet_pton(AF_INET, "8.8.8.8", &remoteAddr.sin_addr) != 1 ||
        connect(sock, reinterpret_cast<const sockaddr*>(&remoteAddr), sizeof(remoteAddr)) != 0) {
        closesocket(sock);
        WSACleanup();
        return std::nullopt;
    }

    sockaddr_in localAddr{};
    int localLen = sizeof(localAddr);
    std::optional<std::string> result;
    if (getsockname(sock, reinterpret_cast<sockaddr*>(&localAddr), &localLen) == 0) {
        char buf[INET_ADDRSTRLEN] = {};
        if (inet_ntop(AF_INET, &localAddr.sin_addr, buf, sizeof(buf)) != nullptr) {
            result = std::string(buf);
        }
    }
    closesocket(sock);
    WSACleanup();
    return result;
#elif (defined(__unix__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
    const int sock = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) {
        return std::nullopt;
    }

    sockaddr_in remoteAddr{};
    remoteAddr.sin_family = AF_INET;
    remoteAddr.sin_port = htons(10002);
    if (::inet_pton(AF_INET, "8.8.8.8", &remoteAddr.sin_addr) != 1 ||
        ::connect(sock, reinterpret_cast<const sockaddr*>(&remoteAddr), sizeof(remoteAddr)) != 0) {
        ::close(sock);
        return std::nullopt;
    }

    sockaddr_in localAddr{};
    socklen_t localLen = sizeof(localAddr);
    std::optional<std::string> result;
    if (::getsockname(sock, reinterpret_cast<sockaddr*>(&localAddr), &localLen) == 0) {
        char buf[INET_ADDRSTRLEN] = {};
        if (::inet_ntop(AF_INET, &localAddr.sin_addr, buf, sizeof(buf)) != nullptr) {
            result = std::string(buf);
        }
    }
    ::close(sock);
    return result;
#else
    return std::nullopt;
#endif
}

} // namespace

SimpleHttp::HttpStatusException::HttpStatusException(std::optional<int> statusCode,
                                                     std::string errorMessage)
    : std::runtime_error(errorMessage),
      code(statusCode),
      message_(std::move(errorMessage)) {}

SimpleHttp::HttpStatusException::~HttpStatusException() noexcept = default;

void SimpleHttp::sendGetRequest(const std::string& url,
                                int timeout,
                                const std::optional<HeaderMap>& header,
                                const SendRequestCallback& action) {
    sendRequest(kMethodGet, url, "", timeout, header, action);
}

void SimpleHttp::sendRequest(const std::string& method,
                             const std::string& url,
                             const std::string& content,
                             int timeout,
                             const std::optional<HeaderMap>& header,
                             const SendRequestCallback& action) {
    HttpResponse response;
    try {
        response = openStream(method, url, content, timeout, header);
    } catch (const HttpStatusException& ex) {
        utils::debug("Returning error message [%s]", ex.message());
        if (action) {
            action(false, ex.message(), ex.code);
        }
        return;
    }

    std::string text;
    try {
        if (response.body) {
            std::ostringstream oss;
            oss << response.body->rdbuf();
            if (response.body->bad()) {
                throw std::runtime_error("I/O error while reading HTTP response stream");
            }
            text = oss.str();
        }
    } catch (const std::exception& ex) {
        utils::debug("Error while reading HTTP response", ex);
        if (action) {
            const std::string msg =
                (ex.what() && ex.what()[0] != '\0') ? std::string(ex.what()) : std::string("Unknown error");
            action(false, msg, response.code);
        }
        return;
    }

    if (action) {
        action(true, text, response.code);
    }
}

void SimpleHttp::sendGetRequest(const std::string& url,
                                int timeout,
                                const std::unordered_map<std::string, std::string>& header,
                                const SendRequestCallback& action) {
    sendGetRequest(url, timeout, std::optional<HeaderMap>(toOrderedHeaderMap(header)), action);
}

void SimpleHttp::sendRequest(const std::string& method,
                             const std::string& url,
                             const std::string& content,
                             int timeout,
                             const std::unordered_map<std::string, std::string>& header,
                             const SendRequestCallback& action) {
    sendRequest(method, url, content, timeout,
                std::optional<HeaderMap>(toOrderedHeaderMap(header)), action);
}

SimpleHttp::HttpResponse SimpleHttp::openStream(const std::string& method,
                                                const std::string& url,
                                                const std::string& content,
                                                int timeout,
                                                const std::optional<HeaderMap>& header) {
    const std::optional<std::string> resolvedUrl = normalizeAndValidateHttpUrl(url);
    if (!resolvedUrl.has_value()) {
        utils::Log::debug("Bad URL: %s", url);
        throw HttpStatusException(std::nullopt, "Bad URL");
    }

    const std::string resolvedMethod = method.empty() ? std::string(kMethodGet) : method;

    HeaderMap mergedHeaders;
    mergedHeaders.insertOrAssign(logic::HttpHeaders::UserAgent,
                                 UncivGame::getUserAgent("Turn-Checker"));
    mergedHeaders.insertOrAssign(logic::HttpHeaders::ContentType, "text/plain");
    if (header.has_value()) {
        for (const auto& [k, v] : *header) {
            setHeaderCaseInsensitive(mergedHeaders, k, v);
        }
    }

    if (const StreamTransport customTransport = getStreamTransport()) {
        try {
            return customTransport(resolvedMethod, *resolvedUrl, content, timeout, mergedHeaders);
        } catch (const HttpStatusException&) {
            throw;
        } catch (const std::exception& ex) {
            utils::debug("Error during HTTP request", ex);
            const std::string msg =
                (ex.what() && ex.what()[0] != '\0') ? std::string(ex.what()) : std::string("Unknown error");
            throw HttpStatusException(std::nullopt, msg);
        } catch (...) {
            utils::debug("Error during HTTP request: unknown exception");
            throw HttpStatusException(std::nullopt, "Unknown error");
        }
    }

    // Default path: execute via a redirect-following logic::HttpClient (backed by UncivKtor / Gdx::net).
    logic::HttpClientConfig clientConfig;
    clientConfig.followRedirects = true;
    const logic::HttpClient httpClient(std::move(clientConfig));

    try {
        const logic::HttpResponse resp = httpClient.request([&](logic::HttpRequestBuilder& req) {
            req.method = resolvedMethod;
            req.url(*resolvedUrl);
            req.timeout(timeout);
            for (const auto& [k, v] : mergedHeaders) {
                req.header(k, v);
            }
            if (!content.empty()) {
                req.setBody(content);
            }
        });

        const std::string bodyText = resp.bodyAsText();
        if (!resp.status.isSuccess()) {
            const std::string errorMsg =
                !bodyText.empty() ? bodyText : resp.status.toString();
            throw HttpStatusException(resp.status.value, errorMsg);
        }

        auto stream = std::make_unique<std::istringstream>(bodyText, std::ios::binary);
        return HttpResponse(resp.status.value, std::move(stream));
    } catch (const HttpStatusException&) {
        throw;
    } catch (const std::exception& ex) {
        utils::debug("Error during HTTP request", ex);
        const std::string msg =
            (ex.what() && ex.what()[0] != '\0') ? std::string(ex.what()) : std::string("Unknown error");
        throw HttpStatusException(std::nullopt, msg);
    } catch (...) {
        utils::debug("Error during HTTP request: unknown exception");
        throw HttpStatusException(std::nullopt, "Unknown error");
    }
}

std::optional<std::string> SimpleHttp::getIpAddress() {
    if (const IpAddressProvider provider = getIpAddressProvider()) {
        return provider();
    }
    return detectSystemIpAddress();
}

void SimpleHttp::setStreamTransport(StreamTransport transport) {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    streamTransportSlot() = std::move(transport);
}

SimpleHttp::StreamTransport SimpleHttp::getStreamTransport() {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    return streamTransportSlot();
}

void SimpleHttp::resetStreamTransport() {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    streamTransportSlot() = nullptr;
}

void SimpleHttp::setIpAddressProvider(IpAddressProvider provider) {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    ipAddressProviderSlot() = std::move(provider);
}

SimpleHttp::IpAddressProvider SimpleHttp::getIpAddressProvider() {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    return ipAddressProviderSlot();
}

void SimpleHttp::resetIpAddressProvider() {
    std::lock_guard<std::mutex> lock(simpleHttpHooksMutex());
    ipAddressProviderSlot() = nullptr;
}

} // namespace unciv::logic::multiplayer::storage
