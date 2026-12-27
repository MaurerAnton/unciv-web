#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::logic {

/**
 * Wrapper for a release version.
 *
 * - An instance holding current values is created as `UncivGame::VERSION`.
 * - [toNiceString] formats the localized version string.
 * - [text] corresponds to BuildConfig.appVersion; [number] corresponds to BuildConfig.appCodeNumber.
 *
 * Mirrors `com.unciv.logic.Version : IsPartOfGameInfoSerialization` 1:1.
 */
class Version {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::string text;
    int number = -1;

    /** Default constructor used by JSON deserialization (`Version("", -1)`). */
    Version() = default;
    Version(std::string versionText, int versionNumber)
        : text(std::move(versionText)), number(versionNumber) {}

    /** Returns the localized display string `"[$text] (Build [$number])".tr()`. */
    std::string toNiceString() const;

    /** Returns the non-localized serialization display string `"$text (Build $number)"`. */
    std::string toSerializeString() const;

    /** Kotlin data class `toString()` representation. */
    std::string toString() const;

    std::int32_t hashCode() const noexcept;

    bool operator==(const Version& other) const noexcept = default;
    bool operator!=(const Version& other) const noexcept = default;

    nlohmann::json toJson() const;
    static Version fromJson(const nlohmann::json& j);
};

class CompatibilityVersion;

/**
 * Interface for objects exposing a GameInfo serialization [CompatibilityVersion].
 *
 * Mirrors `com.unciv.logic.HasGameInfoSerializationVersion` 1:1.
 */
class HasGameInfoSerializationVersion {
public:
    virtual ~HasGameInfoSerializationVersion() = default;
    virtual const CompatibilityVersion& getVersion() const = 0;
};

/**
 * Tracks the save-file compatibility version alongside the [Version] that created the save.
 *
 * Ordering (`compareTo`, `<`, `<=`, `>`, `>=`) compares strictly by [number],
 * while equality (`==`, `!=`) compares both [number] and [createdWith], matching Kotlin.
 *
 * Mirrors `com.unciv.logic.CompatibilityVersion : IsPartOfGameInfoSerialization, Comparable<CompatibilityVersion>` 1:1.
 */
class CompatibilityVersion {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Current compatibility version of GameInfo. Incremented whenever save structure changes
     * prevent older game versions from loading or playing a save normally.
     */
    static constexpr int CURRENT_COMPATIBILITY_NUMBER = 4;

    /** Snapshot constant matching `CompatibilityVersion(CURRENT_COMPATIBILITY_NUMBER, UncivGame.VERSION)`. */
    static const CompatibilityVersion CURRENT_COMPATIBILITY_VERSION;

    /** Version just before the version field was introduced; saves lacking a version use this. */
    static const CompatibilityVersion FIRST_WITHOUT;

    /** Optional hook allowing `UncivGame` to provide its active `VERSION` dynamically. */
    using GameVersionProvider = std::function<Version()>;

    /** Upstream default game version (`Version("5.0.10", 1295)`). */
    static const Version& defaultGameVersion();

    /** Returns the active game [Version] from the registered provider or [defaultGameVersion]. */
    static Version currentGameVersion();

    /** Initialization-order-safe current [CompatibilityVersion]. */
    static CompatibilityVersion currentCompatibilityVersion();

    /** Initialization-order-safe [FIRST_WITHOUT] constant (`CompatibilityVersion(1, Version("4.1.14", 731))`). */
    static const CompatibilityVersion& firstWithout();

    static void setGameVersionProvider(GameVersionProvider provider);
    static void resetGameVersionProvider();

    /**
     * Serialization version of GameInfo. When unequal to [CURRENT_COMPATIBILITY_NUMBER],
     * the save was created by a different version of the game.
     */
    int number = -1;

    /** The release version that saved the game (not necessarily the one that started it). */
    Version createdWith;

    /** Default constructor used by JSON deserialization (`CompatibilityVersion(-1, Version())`). */
    CompatibilityVersion() = default;
    CompatibilityVersion(int compatNumber, Version createdWithVersion)
        : number(compatNumber), createdWith(std::move(createdWithVersion)) {}

    /** Compares strictly by [number], mirroring `override operator fun compareTo`. */
    int compareTo(const CompatibilityVersion& other) const noexcept;

    bool operator<(const CompatibilityVersion& other) const noexcept { return number < other.number; }
    bool operator<=(const CompatibilityVersion& other) const noexcept { return number <= other.number; }
    bool operator>(const CompatibilityVersion& other) const noexcept { return number > other.number; }
    bool operator>=(const CompatibilityVersion& other) const noexcept { return number >= other.number; }

    bool operator==(const CompatibilityVersion& other) const noexcept {
        return number == other.number && createdWith == other.createdWith;
    }
    bool operator!=(const CompatibilityVersion& other) const noexcept {
        return !(*this == other);
    }

    std::string toString() const;
    std::int32_t hashCode() const noexcept;

    nlohmann::json toJson() const;
    static CompatibilityVersion fromJson(const nlohmann::json& j);
};

/**
 * Lightweight target class for deserializing only the serialization [version] field
 * from a saved GameInfo JSON document.
 *
 * Mirrors `com.unciv.logic.GameInfoSerializationVersion : HasGameInfoSerializationVersion` 1:1.
 */
class GameInfoSerializationVersion : public HasGameInfoSerializationVersion {
public:
    CompatibilityVersion version;

    GameInfoSerializationVersion();
    explicit GameInfoSerializationVersion(CompatibilityVersion serializationVersion)
        : version(std::move(serializationVersion)) {}
    ~GameInfoSerializationVersion() override = default;

    const CompatibilityVersion& getVersion() const override { return version; }

    bool operator==(const GameInfoSerializationVersion& other) const noexcept {
        return version == other.version;
    }
    bool operator!=(const GameInfoSerializationVersion& other) const noexcept {
        return !(*this == other);
    }

    nlohmann::json toJson() const;
    static GameInfoSerializationVersion fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL hooks.
void to_json(nlohmann::json& j, const Version& version);
void from_json(const nlohmann::json& j, Version& version);
void to_json(nlohmann::json& j, const CompatibilityVersion& compatVersion);
void from_json(const nlohmann::json& j, CompatibilityVersion& compatVersion);
void to_json(nlohmann::json& j, const GameInfoSerializationVersion& infoVersion);
void from_json(const nlohmann::json& j, GameInfoSerializationVersion& infoVersion);

} // namespace unciv::logic

namespace std {

template <>
struct hash<unciv::logic::Version> {
    std::size_t operator()(const unciv::logic::Version& version) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(version.hashCode()));
    }
};

template <>
struct hash<unciv::logic::CompatibilityVersion> {
    std::size_t operator()(const unciv::logic::CompatibilityVersion& compat) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(compat.hashCode()));
    }
};

} // namespace std
