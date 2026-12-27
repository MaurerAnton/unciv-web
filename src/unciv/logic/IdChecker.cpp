#include "unciv/logic/IdChecker.hpp"

#include "unciv/utils/Log.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace unciv::logic {

namespace {

int hexValue(char ch) noexcept {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

std::string percentDecode(std::string_view input, bool plusAsSpace) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (plusAsSpace && ch == '+') {
            out.push_back(' ');
            continue;
        }
        if (ch == '%') {
            if (i + 2 >= input.size()) {
                throw URLParserException("Incomplete percent-encoding in URL component");
            }
            const int hi = hexValue(input[i + 1]);
            const int lo = hexValue(input[i + 2]);
            if (hi < 0 || lo < 0) {
                throw URLParserException("Invalid percent-encoding in URL component");
            }
            out.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
            continue;
        }
        out.push_back(ch);
    }
    return out;
}

// Decodes one UTF-8 code point starting at [pos], advancing [nextPos].
// Returns false on malformed UTF-8 so callers leave invalid bytes untouched.
bool decodeUtf8Forward(std::string_view s, std::size_t pos, char32_t& outCp, std::size_t& nextPos) noexcept {
    if (pos >= s.size()) return false;
    const unsigned char b0 = static_cast<unsigned char>(s[pos]);
    if (b0 < 0x80U) {
        outCp = static_cast<char32_t>(b0);
        nextPos = pos + 1;
        return true;
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        if ((b1 & 0xC0U) != 0x80U) return false;
        const char32_t cp = (static_cast<char32_t>(b0 & 0x1FU) << 6U) |
                            static_cast<char32_t>(b1 & 0x3FU);
        if (cp < 0x80U) return false;
        outCp = cp;
        nextPos = pos + 2;
        return true;
    }
    if ((b0 & 0xF0U) == 0xE0U && pos + 2 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U) return false;
        const char32_t cp = (static_cast<char32_t>(b0 & 0x0FU) << 12U) |
                            (static_cast<char32_t>(b1 & 0x3FU) << 6U) |
                            static_cast<char32_t>(b2 & 0x3FU);
        if (cp < 0x800U) return false;
        outCp = cp;
        nextPos = pos + 3;
        return true;
    }
    if ((b0 & 0xF8U) == 0xF0U && pos + 3 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(s[pos + 3]);
        if ((b1 & 0xC0U) != 0x80U || (b2 & 0xC0U) != 0x80U || (b3 & 0xC0U) != 0x80U) return false;
        const char32_t cp = (static_cast<char32_t>(b0 & 0x07U) << 18U) |
                            (static_cast<char32_t>(b1 & 0x3FU) << 12U) |
                            (static_cast<char32_t>(b2 & 0x3FU) << 6U) |
                            static_cast<char32_t>(b3 & 0x3FU);
        if (cp < 0x10000U || cp > 0x10FFFFU) return false;
        outCp = cp;
        nextPos = pos + 4;
        return true;
    }
    return false;
}

// Decodes one UTF-8 code point ending at [endPos], writing its start offset into [prevPos].
bool decodeUtf8Backward(std::string_view s, std::size_t endPos, char32_t& outCp, std::size_t& prevPos) noexcept {
    if (endPos == 0 || endPos > s.size()) return false;
    std::size_t start = endPos - 1;
    std::size_t steps = 0;
    while (start > 0 && steps < 3 && (static_cast<unsigned char>(s[start]) & 0xC0U) == 0x80U) {
        --start;
        ++steps;
    }
    std::size_t nextPos = 0;
    if (!decodeUtf8Forward(s, start, outCp, nextPos) || nextPos != endPos) {
        return false;
    }
    prevPos = start;
    return true;
}

bool isValidScheme(std::string_view scheme) noexcept {
    if (scheme.empty()) return false;
    if (!std::isalpha(static_cast<unsigned char>(scheme.front()))) return false;
    for (char ch : scheme) {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (!std::isalnum(uc) && ch != '+' && ch != '-' && ch != '.') {
            return false;
        }
    }
    return true;
}

} // namespace

bool IdChecker::isGameDeepLink(std::string_view url) {
    return gdx::str::startsWith(url, std::string(uncivUrlPrefix) + "G/", true);
}

bool IdChecker::isFriendDeepLink(std::string_view url) {
    return gdx::str::startsWith(url, std::string(uncivUrlPrefix) + "P/", true);
}

std::optional<IdChecker::Friend> IdChecker::checkAndReturnPlayerUuid(std::string_view playerId) {
    return checkAndReturnId(playerId, "P");
}

std::optional<std::string> IdChecker::checkAndReturnUuiId(std::string_view gameId) {
    const auto friendObj = checkAndReturnId(gameId, "G");
    if (!friendObj.has_value()) return std::nullopt;
    return friendObj->playerID;
}

std::optional<IdChecker::Friend> IdChecker::checkAndReturnId(std::string_view id,
                                                             std::string_view prefix) {
    const std::string trimmedId = trimSpaceOrWrapper(id);
    if (gdx::str::startsWith(trimmedId, uncivUrlPrefix, true)) {
        return checkAndReturnIdFromUrl(trimmedId, prefix);
    }
    const auto uuid = checkAndReturnUuiId(trimmedId, prefix, trimmedId);
    if (!uuid.has_value()) return std::nullopt;
    return Friend("", *uuid);
}

IdChecker::ParsedUrl IdChecker::parseUrl(std::string_view rawUrl) {
    // Reject control characters and raw whitespace inside URLs, mirroring Ktor URLParser.
    for (char ch : rawUrl) {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc <= 0x20U || uc == 0x7FU) {
            throw URLParserException("URL contains invalid whitespace or control characters");
        }
    }

    const std::size_t schemeSep = rawUrl.find("://");
    if (schemeSep == std::string_view::npos) {
        throw URLParserException("URL is missing scheme delimiter '://'");
    }

    const std::string_view scheme = rawUrl.substr(0, schemeSep);
    if (!isValidScheme(scheme)) {
        throw URLParserException("Invalid URL scheme");
    }

    // Strip optional #fragment.
    std::string_view rest = rawUrl.substr(schemeSep + 3);
    if (const std::size_t hashPos = rest.find('#'); hashPos != std::string_view::npos) {
        rest = rest.substr(0, hashPos);
    }

    // Split optional ?query.
    std::string_view queryPart;
    bool hasQuery = false;
    if (const std::size_t queryPos = rest.find('?'); queryPos != std::string_view::npos) {
        queryPart = rest.substr(queryPos + 1);
        rest = rest.substr(0, queryPos);
        hasQuery = true;
    }

    // Split authority and path.
    std::string_view authority = rest;
    std::string_view pathPart;
    if (const std::size_t slashPos = rest.find('/'); slashPos != std::string_view::npos) {
        authority = rest.substr(0, slashPos);
        pathPart = rest.substr(slashPos);
    }

    // Strip optional userinfo@ from authority.
    if (const std::size_t atPos = authority.rfind('@'); atPos != std::string_view::npos) {
        authority = authority.substr(atPos + 1);
    }

    if (authority.empty()) {
        throw URLParserException("URL is missing host");
    }

    // Separate host and optional :port (handling IPv6 bracketed hosts).
    std::string_view hostView = authority;
    std::string_view portView;
    if (authority.front() == '[') {
        const std::size_t closeBracket = authority.find(']');
        if (closeBracket == std::string_view::npos) {
            throw URLParserException("Unclosed IPv6 host bracket in URL");
        }
        hostView = authority.substr(0, closeBracket + 1);
        if (closeBracket + 1 < authority.size()) {
            if (authority[closeBracket + 1] != ':') {
                throw URLParserException("Invalid characters after IPv6 host in URL");
            }
            portView = authority.substr(closeBracket + 2);
        }
    } else if (const std::size_t colonPos = authority.rfind(':'); colonPos != std::string_view::npos) {
        hostView = authority.substr(0, colonPos);
        portView = authority.substr(colonPos + 1);
    }

    if (hostView.empty()) {
        throw URLParserException("URL host is empty");
    }

    if (!portView.empty()) {
        const auto parsedPort = gdx::str::toIntOrNull(portView);
        if (!parsedPort.has_value() || *parsedPort < 0 || *parsedPort > 65535) {
            throw URLParserException("Invalid port in URL: " + std::string(portView));
        }
    }

    ParsedUrl parsed;
    parsed.scheme = gdx::str::toLower(scheme);
    parsed.host = std::string(hostView);

    // Split path into non-empty percent-decoded segments (matching Ktor Url.segments).
    std::size_t pos = 0;
    while (pos < pathPart.size()) {
        const std::size_t nextSlash = pathPart.find('/', pos);
        const std::string_view rawSeg = (nextSlash == std::string_view::npos)
            ? pathPart.substr(pos)
            : pathPart.substr(pos, nextSlash - pos);
        if (!rawSeg.empty()) {
            parsed.segments.push_back(percentDecode(rawSeg, false));
        }
        if (nextSlash == std::string_view::npos) break;
        pos = nextSlash + 1;
    }

    // Parse query parameters (preserving first occurrence per key, matching Ktor Parameters[key]).
    if (hasQuery && !queryPart.empty()) {
        std::size_t qPos = 0;
        while (qPos <= queryPart.size()) {
            const std::size_t ampPos = queryPart.find('&', qPos);
            const std::string_view pair = (ampPos == std::string_view::npos)
                ? queryPart.substr(qPos)
                : queryPart.substr(qPos, ampPos - qPos);
            if (!pair.empty()) {
                const std::size_t eqPos = pair.find('=');
                const std::string key = percentDecode(
                    eqPos == std::string_view::npos ? pair : pair.substr(0, eqPos), true);
                const std::string value = (eqPos == std::string_view::npos)
                    ? std::string()
                    : percentDecode(pair.substr(eqPos + 1), true);
                if (!parsed.parameters.contains(key)) {
                    parsed.parameters.insertOrAssign(key, value);
                }
            }
            if (ampPos == std::string_view::npos) break;
            qPos = ampPos + 1;
        }
    }

    return parsed;
}

std::optional<IdChecker::Friend> IdChecker::checkAndReturnIdFromUrl(std::string_view id,
                                                                    std::string_view prefix) {
    ParsedUrl url;
    try {
        url = parseUrl(id);
    } catch (const URLParserException& e) {
        utils::Log::error("invalid format for url " + std::string(id), e);
        return std::nullopt;
    }

    const std::string idStr(id);
    const std::string prefixStr(prefix);

    if (!utils::softRequire(url.segments.size() == 3U,
                            "url %s should be in \"Unciv\\G\" path",
                            idStr)) {
        return std::nullopt;
    }
    if (!utils::softRequire(gdx::str::equalsIgnoreCase(url.segments[0], "Unciv"),
                            "%s url %s is not an \"Unciv\" link",
                            idStr,
                            url.segments[0])) {
        return std::nullopt;
    }
    if (!utils::softRequire(gdx::str::equalsIgnoreCase(url.segments[1], prefix),
                            "%s url %s has incorrect prefix %s",
                            prefixStr,
                            idStr,
                            url.segments[0])) {
        return std::nullopt;
    }

    const auto gameId = checkAndReturnUuiId(url.segments[2], prefix, id);
    if (!gameId.has_value()) return std::nullopt;

    const std::string name = url.parameters.getOrDefault("name", "");
    return Friend(name, *gameId);
}

std::optional<std::string> IdChecker::checkAndReturnUuiId(std::string_view id,
                                                          std::string_view prefix,
                                                          std::string_view url) {
    const std::string trimmedPlayerId = trimSpaceOrWrapper(id);
    if (trimmedPlayerId.size() == 40U) { // length of a UUID (36) with pre- and postfix
        if (!gdx::str::startsWith(trimmedPlayerId, prefix, true)) {
            utils::Log::error(std::string(prefix) + " uuid " + std::string(url) + " has incorrect prefix");
            return std::nullopt;
        }

        const std::string checkDigit = trimmedPlayerId.substr(trimmedPlayerId.size() - 1, 1);
        // Remember, the format is: P-9e37e983-a676-4ecc-800e-ef8ec721a9b9-5
        const std::string shortenedPlayerId = trimmedPlayerId.substr(2, 36);
        const auto calculatedCheckDigit = getCheckDigit(shortenedPlayerId);
        if (!calculatedCheckDigit.has_value() ||
            std::to_string(*calculatedCheckDigit) != checkDigit) {
            utils::Log::error(std::string(prefix) + " uuid " + std::string(url) +
                              " has incorrect checkDigit " + checkDigit);
            return std::nullopt;
        }

        if (!utils::isUUID(shortenedPlayerId)) {
            utils::Log::error("invalid uuid " + std::string(url));
            return std::nullopt;
        }
        return shortenedPlayerId;
    } else if (trimmedPlayerId.size() == 36U) {
        if (!utils::isUUID(trimmedPlayerId)) {
            utils::Log::error("invalid uuid " + std::string(url));
            return std::nullopt;
        }
        return trimmedPlayerId;
    }

    utils::Log::error(std::string(prefix) + " uuid " + std::string(url) + " has incorrect length");
    return std::nullopt;
}

std::optional<int> IdChecker::getCheckDigit(std::string_view uuid) {
    // Allowable characters within identifier
    constexpr std::string_view validChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVYWXZ-";

    // Remove leading or trailing whitespace, convert to ASCII uppercase (Locale.ENGLISH).
    const std::string idWithoutCheckdigit = gdx::str::toUpper(gdx::str::trim(uuid));

    int sum = 0;

    // Loop through digits from right to left.
    const std::size_t len = idWithoutCheckdigit.size();
    for (std::size_t i = 0; i < len; ++i) {
        const char ch = idWithoutCheckdigit[len - i - 1];

        // Return nullopt for invalid characters.
        if (validChars.find(ch) == std::string_view::npos) {
            return std::nullopt;
        }

        // Our "digit" is calculated using ASCII value - 48.
        const int digit = static_cast<int>(static_cast<unsigned char>(ch)) - 48;

        int weight = 0;
        if (i % 2U == 0U) {
            // For alternating digits starting with the rightmost, this matches multiplying x2
            // and summing digits for 0..9 while gracefully weighting non-numeric characters.
            weight = (2 * digit) - (digit / 5) * 9;
        } else {
            // Even-positioned digits contribute their ASCII value minus 48.
            weight = digit;
        }

        sum += weight;
    }

    // Avoid sum less than 10 (if characters below '0' are allowed, sum can be negative).
    sum = std::abs(sum) + 10;

    // Check digit is amount needed to reach next number divisible by ten.
    return (10 - (sum % 10)) % 10;
}

bool IdChecker::isSpaceOrWrapperCodePoint(char32_t cp) noexcept {
    // Mirrors Java Character.getType categories:
    // SPACE_SEPARATOR (Zs), START_PUNCTUATION (Ps), END_PUNCTUATION (Pe),
    // INITIAL_QUOTE_PUNCTUATION (Pi), FINAL_QUOTE_PUNCTUATION (Pf),
    // OTHER_PUNCTUATION (Po), CONTROL (Cc).
    // Intentionally excludes DASH_PUNCTUATION ('-') and CONNECTOR_PUNCTUATION ('_').

    // Fast path for ASCII [0x00..0x7F].
    if (cp < 0x80U) {
        if (cp <= 0x1FU || cp == 0x7FU) return true; // CONTROL (Cc)
        if (cp == 0x20U) return true;                // SPACE_SEPARATOR (Zs)
        switch (cp) {
            // START_PUNCTUATION (Ps) & END_PUNCTUATION (Pe)
            case '(': case ')': case '[': case ']': case '{': case '}':
            // OTHER_PUNCTUATION (Po)
            case '!': case '"': case '#': case '%': case '&': case '\'':
            case '*': case ',': case '.': case '/': case ':': case ';':
            case '?': case '@': case '\\':
                return true;
            default:
                return false;
        }
    }

    // C1 CONTROL (Cc): U+0080..U+009F
    if (cp >= 0x0080U && cp <= 0x009FU) return true;

    // Non-ASCII SPACE_SEPARATOR (Zs)
    if (cp == 0x00A0U || cp == 0x1680U ||
        (cp >= 0x2000U && cp <= 0x200AU) ||
        cp == 0x202FU || cp == 0x205FU || cp == 0x3000U) {
        return true;
    }

    // Common Unicode quotes (Pi / Pf)
    if (cp == 0x00ABU || cp == 0x00BBU ||
        cp == 0x2018U || cp == 0x2019U || cp == 0x201BU ||
        cp == 0x201CU || cp == 0x201DU || cp == 0x201FU ||
        cp == 0x2039U || cp == 0x203AU ||
        cp == 0x2E02U || cp == 0x2E03U || cp == 0x2E04U || cp == 0x2E05U ||
        cp == 0x2E09U || cp == 0x2E0AU || cp == 0x2E0CU || cp == 0x2E0DU ||
        cp == 0x2E1CU || cp == 0x2E1DU || cp == 0x2E20U || cp == 0x2E21U) {
        return true;
    }

    // Common Unicode opening/closing brackets (Ps / Pe)
    if (cp == 0x201AU || cp == 0x201EU || cp == 0x2045U || cp == 0x2046U ||
        cp == 0x207DU || cp == 0x207EU || cp == 0x208DU || cp == 0x208EU ||
        (cp >= 0x2768U && cp <= 0x2775U) ||
        (cp >= 0x27E6U && cp <= 0x27EFU) ||
        (cp >= 0x2983U && cp <= 0x2998U) ||
        (cp >= 0x3008U && cp <= 0x3011U) ||
        (cp >= 0x3014U && cp <= 0x301BU) ||
        (cp >= 0x301DU && cp <= 0x301FU) ||
        cp == 0xFF08U || cp == 0xFF09U || cp == 0xFF3BU || cp == 0xFF3DU ||
        cp == 0xFF5BU || cp == 0xFF5DU || cp == 0xFF5FU || cp == 0xFF60U ||
        cp == 0xFF62U || cp == 0xFF63U) {
        return true;
    }

    // Common Unicode other punctuation (Po)
    if (cp == 0x00A1U || cp == 0x00A7U || cp == 0x00B6U || cp == 0x00B7U || cp == 0x00BFU ||
        cp == 0x2016U || cp == 0x2017U ||
        (cp >= 0x2020U && cp <= 0x2027U) ||
        (cp >= 0x2030U && cp <= 0x2038U) ||
        (cp >= 0x203BU && cp <= 0x203EU) ||
        (cp >= 0x2041U && cp <= 0x2043U) ||
        (cp >= 0x2047U && cp <= 0x2051U) ||
        cp == 0x2053U || (cp >= 0x2055U && cp <= 0x205EU) ||
        (cp >= 0x3001U && cp <= 0x3003U) ||
        cp == 0xFF01U || cp == 0xFF02U || cp == 0xFF03U || cp == 0xFF05U ||
        cp == 0xFF06U || cp == 0xFF07U || cp == 0xFF0AU || cp == 0xFF0CU ||
        cp == 0xFF0EU || cp == 0xFF0FU || cp == 0xFF1AU || cp == 0xFF1BU ||
        cp == 0xFF1FU || cp == 0xFF20U || cp == 0xFF3CU) {
        return true;
    }

    return false;
}

std::string IdChecker::trimSpaceOrWrapper(std::string_view input) {
    std::size_t start = 0;
    while (start < input.size()) {
        char32_t cp = 0;
        std::size_t nextPos = start;
        if (!decodeUtf8Forward(input, start, cp, nextPos)) break;
        if (!isSpaceOrWrapperCodePoint(cp)) break;
        start = nextPos;
    }

    std::size_t end = input.size();
    while (end > start) {
        char32_t cp = 0;
        std::size_t prevPos = end;
        if (!decodeUtf8Backward(input, end, cp, prevPos)) break;
        if (prevPos < start) break;
        if (!isSpaceOrWrapperCodePoint(cp)) break;
        end = prevPos;
    }

    return std::string(input.substr(start, end - start));
}

} // namespace unciv::logic
