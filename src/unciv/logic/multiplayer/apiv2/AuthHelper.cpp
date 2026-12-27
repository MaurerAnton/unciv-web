#include "unciv/logic/multiplayer/apiv2/AuthHelper.hpp"

#include "unciv/utils/Log.hpp"

#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

constexpr char kUpperHexDigits[16] = {
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};

constexpr char kBase64Alphabet[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

bool isCookieDelimiterOrControl(unsigned char ch) noexcept {
    if (ch <= 0x1FU || ch == 0x7FU) return true;
    return ch == ' ' || ch == '\t' || ch == ',' || ch == ';';
}

bool shouldQuoteCookieValue(std::string_view value) noexcept {
    if (value.empty()) return false;
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') return false;
    for (char c : value) {
        if (isCookieDelimiterOrControl(static_cast<unsigned char>(c)) || c == '"') {
            return true;
        }
    }
    return false;
}

bool isUriUnreserved(unsigned char ch) noexcept {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') || ch == '-' || ch == '.' ||
           ch == '_' || ch == '~';
}

std::string encodeBase64(std::string_view input) {
    std::string out;
    out.reserve(((input.size() + 2U) / 3U) * 4U);

    std::size_t i = 0;
    while (i + 3U <= input.size()) {
        const std::uint32_t triple =
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i])) << 16U) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i + 1U])) << 8U) |
            static_cast<std::uint32_t>(static_cast<unsigned char>(input[i + 2U]));
        out.push_back(kBase64Alphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 12U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 6U) & 0x3FU]);
        out.push_back(kBase64Alphabet[triple & 0x3FU]);
        i += 3U;
    }

    const std::size_t rem = input.size() - i;
    if (rem == 1U) {
        const std::uint32_t v =
            static_cast<std::uint32_t>(static_cast<unsigned char>(input[i])) << 16U;
        out.push_back(kBase64Alphabet[(v >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(v >> 12U) & 0x3FU]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2U) {
        const std::uint32_t v =
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i])) << 16U) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(input[i + 1U])) << 8U);
        out.push_back(kBase64Alphabet[(v >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(v >> 12U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(v >> 6U) & 0x3FU]);
        out.push_back('=');
    }

    return out;
}

std::string unquoteCookieValue(std::string_view raw) {
    std::string trimmed = gdx::str::trim(raw);
    if (trimmed.size() >= 2U && trimmed.front() == '"' && trimmed.back() == '"') {
        return trimmed.substr(1U, trimmed.size() - 2U);
    }
    return trimmed;
}

// Checks whether a comma at [pos] lies inside an HTTP date attribute such as "Expires=Wed, 21 Oct 2015 ...".
bool isCommaInsideExpiresDate(std::string_view headerValue, std::size_t commaPos) noexcept {
    // Look backwards to the most recent ';' or start of string.
    std::size_t attrStart = headerValue.rfind(';', commaPos);
    attrStart = (attrStart == std::string_view::npos) ? 0U : attrStart + 1U;
    std::string_view attr = headerValue.substr(attrStart, commaPos - attrStart);
    while (!attr.empty() && std::isspace(static_cast<unsigned char>(attr.front()))) {
        attr.remove_prefix(1U);
    }
    if (gdx::str::startsWith(attr, "expires=", true)) {
        return true;
    }
    return false;
}

std::vector<std::string> splitSetCookieEntries(std::string_view headerValue) {
    std::vector<std::string> entries;
    std::size_t start = 0;
    for (std::size_t i = 0; i < headerValue.size(); ++i) {
        if (headerValue[i] == ',' && !isCommaInsideExpiresDate(headerValue, i)) {
            std::string entry = gdx::str::trim(headerValue.substr(start, i - start));
            if (!entry.empty()) {
                entries.push_back(std::move(entry));
            }
            start = i + 1U;
        }
    }
    if (start < headerValue.size()) {
        std::string entry = gdx::str::trim(headerValue.substr(start));
        if (!entry.empty()) {
            entries.push_back(std::move(entry));
        }
    }
    return entries;
}

std::optional<ParsedCookie> parseSingleSetCookie(std::string_view entry) {
    const std::vector<std::string> parts = gdx::str::split(entry, ';');
    if (parts.empty()) return std::nullopt;

    const std::string nameValue = gdx::str::trim(parts[0]);
    const std::size_t eqPos = nameValue.find('=');
    if (eqPos == std::string::npos || eqPos == 0U) {
        return std::nullopt;
    }

    ParsedCookie cookie;
    cookie.name = gdx::str::trim(std::string_view(nameValue).substr(0U, eqPos));
    cookie.value = unquoteCookieValue(std::string_view(nameValue).substr(eqPos + 1U));
    if (cookie.name.empty()) {
        return std::nullopt;
    }

    for (std::size_t i = 1U; i < parts.size(); ++i) {
        const std::string attr = gdx::str::trim(parts[i]);
        if (attr.empty()) continue;

        const std::size_t attrEq = attr.find('=');
        if (attrEq == std::string::npos) {
            if (gdx::str::equalsIgnoreCase(attr, "Secure")) {
                cookie.secure = true;
            } else if (gdx::str::equalsIgnoreCase(attr, "HttpOnly")) {
                cookie.httpOnly = true;
            }
            continue;
        }

        const std::string attrName = gdx::str::trim(std::string_view(attr).substr(0U, attrEq));
        const std::string attrVal = gdx::str::trim(std::string_view(attr).substr(attrEq + 1U));

        if (gdx::str::equalsIgnoreCase(attrName, "Max-Age")) {
            if (const auto parsed = gdx::str::toIntOrNull(attrVal); parsed.has_value()) {
                cookie.maxAge = *parsed;
            }
        } else if (gdx::str::equalsIgnoreCase(attrName, "Path")) {
            cookie.path = attrVal;
        } else if (gdx::str::equalsIgnoreCase(attrName, "Domain")) {
            cookie.domain = attrVal;
        }
    }

    return cookie;
}

} // namespace

std::string encodeCookieValue(std::string_view value, CookieEncoding encoding) {
    switch (encoding) {
        case CookieEncoding::Raw: {
            for (char c : value) {
                if (isCookieDelimiterOrControl(static_cast<unsigned char>(c))) {
                    throw std::invalid_argument(
                        "The cookie value contains characters that cannot be encoded in RAW mode");
                }
            }
            return std::string(value);
        }
        case CookieEncoding::Dquotes: {
            if (!shouldQuoteCookieValue(value)) {
                return std::string(value);
            }
            std::string out;
            out.reserve(value.size() + 2U);
            out.push_back('"');
            for (char c : value) {
                if (c == '"' || c == '\\') {
                    out.push_back('\\');
                }
                out.push_back(c);
            }
            out.push_back('"');
            return out;
        }
        case CookieEncoding::UriEncoding: {
            std::string out;
            out.reserve(value.size());
            for (char c : value) {
                const unsigned char uc = static_cast<unsigned char>(c);
                if (isUriUnreserved(uc)) {
                    out.push_back(c);
                } else {
                    out.push_back('%');
                    out.push_back(kUpperHexDigits[(uc >> 4U) & 0x0FU]);
                    out.push_back(kUpperHexDigits[uc & 0x0FU]);
                }
            }
            return out;
        }
        case CookieEncoding::Base64Encoding:
            return encodeBase64(value);
    }
    return std::string(value);
}

std::string ParsedCookie::toString() const {
    std::ostringstream oss;
    oss << "Cookie(name=" << name << ", value=" << value;
    if (maxAge.has_value()) {
        oss << ", maxAge=" << *maxAge;
    }
    if (path.has_value()) {
        oss << ", path=" << *path;
    }
    if (domain.has_value()) {
        oss << ", domain=" << *domain;
    }
    if (secure) {
        oss << ", secure=true";
    }
    if (httpOnly) {
        oss << ", httpOnly=true";
    }
    oss << ")";
    return oss.str();
}

std::vector<ParsedCookie> parseSetCookieHeader(std::string_view headerValue) {
    std::vector<ParsedCookie> cookies;
    for (const std::string& entry : splitSetCookieEntries(headerValue)) {
        if (auto parsed = parseSingleSetCookie(entry); parsed.has_value()) {
            cookies.push_back(std::move(*parsed));
        }
    }
    return cookies;
}

std::optional<ParsedCookie> findSetCookie(const unciv::logic::HttpHeadersMap& headers,
                                          std::string_view name) {
    const auto headerVal = headers.get(SET_COOKIE_HEADER);
    if (!headerVal.has_value() || headerVal->empty()) {
        return std::nullopt;
    }
    for (const ParsedCookie& cookie : parseSetCookieHeader(*headerVal)) {
        if (cookie.name == name) {
            return cookie;
        }
    }
    return std::nullopt;
}

void AuthHelper::setCookie(const std::string& value,
                           std::optional<int> maxAge,
                           std::optional<std::pair<std::string, std::string>> credentials) {
    cookie_.set(std::make_pair(value, maxAge));
    lastSuccessfulAuthentication_.set(std::chrono::system_clock::now());
    lastSuccessfulCredentials.set(std::move(credentials));
}

void AuthHelper::unset() {
    cookie_.set(std::nullopt);
    lastSuccessfulCredentials.set(std::nullopt);
}

void AuthHelper::add(unciv::logic::HttpRequestBuilder& request) const {
    const auto value = cookie_.get();
    if (value.has_value()) {
        const auto lastAuth = lastSuccessfulAuthentication_.get();
        const auto now = std::chrono::system_clock::now();
        const std::int64_t maxAgeSeconds = static_cast<std::int64_t>(value->second.value_or(0));
        const bool maybeExpired =
            !lastAuth.has_value() || (*lastAuth + std::chrono::seconds(maxAgeSeconds) < now);
        if (maybeExpired) {
            utils::Log::debug("Session cookie might have already expired");
        }
        // Using the raw cookie encoding ensures that valid base64 characters are not re-url-encoded.
        request.header(
            COOKIE_HEADER,
            encodeCookieValue(std::string(SESSION_COOKIE_NAME) + "=" + value->first,
                              CookieEncoding::Raw));
    } else {
        utils::Log::debug("Session cookie is not available");
    }
}

} // namespace unciv::logic::multiplayer::apiv2
