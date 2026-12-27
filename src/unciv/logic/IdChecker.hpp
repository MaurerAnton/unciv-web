#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic {

/**
 * Exception thrown when parsing a malformed URL, mirroring `io.ktor.http.URLParserException`.
 */
class URLParserException : public std::runtime_error {
public:
    explicit URLParserException(const std::string& message) : std::runtime_error(message) {}
};

/**
 * Checks whether a Game-ID or Player-ID matches the legacy 36-character UUID format,
 * the prefixed 40-character checksummed format (`G-UUID-CheckDigit` / `P-UUID-CheckDigit`),
 * or an Unciv deep-link URL (`https://yairm210.github.io/Unciv/G/...` or `/P/...`).
 *
 * All input is returned trimmed of surrounding spaces and wrapper punctuation
 * (without dropping hyphens or connector underscores).
 *
 * Mirrors `com.unciv.logic.IdChecker` 1:1.
 */
class IdChecker {
public:
    /** Canonical Friend struct shared with `GameSettings::GameSettingsMultiplayer::Friend`. */
    using Friend = models::metadata::GameSettings::GameSettingsMultiplayer::Friend;

    static constexpr const char* uncivUrlPrefix = "https://yairm210.github.io/Unciv/";

    /** Returns true if [url] starts with `https://yairm210.github.io/Unciv/G/` (case-insensitive). */
    static bool isGameDeepLink(std::string_view url);

    /** Returns true if [url] starts with `https://yairm210.github.io/Unciv/P/` (case-insensitive). */
    static bool isFriendDeepLink(std::string_view url);

    /** Validates a Player-ID or friend deep-link URL and returns the parsed [Friend] or std::nullopt. */
    static std::optional<Friend> checkAndReturnPlayerUuid(std::string_view playerId);

    /** Validates a Game-ID or game deep-link URL and returns the extracted UUID string or std::nullopt. */
    static std::optional<std::string> checkAndReturnUuiId(std::string_view gameId);

    /**
     * Computes the OpenMRS Luhn-mod-N check digit for [uuid].
     * Adapted from https://wiki.openmrs.org/display/docs/Check+Digit+Algorithm.
     *
     * @return Check digit in [0..9], or std::nullopt if [uuid] contains invalid characters.
     */
    static std::optional<int> getCheckDigit(std::string_view uuid);

private:
    struct ParsedUrl {
        std::string scheme;
        std::string host;
        std::vector<std::string> segments;
        gdx::OrderedMap<std::string, std::string> parameters;
    };

    static ParsedUrl parseUrl(std::string_view rawUrl);
    static std::optional<Friend> checkAndReturnId(std::string_view id, std::string_view prefix);
    static std::optional<Friend> checkAndReturnIdFromUrl(std::string_view id, std::string_view prefix);
    static std::optional<std::string> checkAndReturnUuiId(std::string_view id,
                                                          std::string_view prefix,
                                                          std::string_view url);
    static std::string trimSpaceOrWrapper(std::string_view input);
    static bool isSpaceOrWrapperCodePoint(char32_t cp) noexcept;
};

} // namespace unciv::logic
