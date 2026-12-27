#pragma once

#include <cstddef>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace unciv::models {

/**
 * Represents an Unciv Sound, either from a predefined set or custom with a specified filename.
 * Mirrors com.unciv.models.UncivSound.
 */
struct UncivSound {
    /** The base filename without extension. */
    std::string fileName;

    /** Default constructor for deserialization (empty / silent filename). */
    UncivSound() = default;

    explicit UncivSound(std::string fileName) : fileName(std::move(fileName)) {}

    /** Alias accessor returning fileName. */
    const std::string& value() const { return fileName; }

    bool operator==(const UncivSound& other) const { return fileName == other.fileName; }
    bool operator!=(const UncivSound& other) const { return fileName != other.fileName; }
    bool operator<(const UncivSound& other) const { return fileName < other.fileName; }

    std::size_t hashCode() const { return std::hash<std::string>{}(fileName); }

    std::string toString() const { return "UncivSound(fileName=" + fileName + ")"; }

    nlohmann::json toJson() const;
    static UncivSound fromJson(const nlohmann::json& j);

    static const UncivSound Bombard;
    static const UncivSound Chimes;
    static const UncivSound Choir;
    static const UncivSound Click;
    static const UncivSound Coin;
    static const UncivSound Construction;
    static const UncivSound Fire;
    static const UncivSound Fortify;
    static const UncivSound Notification1;
    static const UncivSound Notification2;
    static const UncivSound Paper;
    static const UncivSound Policy;
    static const UncivSound Promote;
    static const UncivSound Setup;
    static const UncivSound Silent;
    static const UncivSound Slider;
    static const UncivSound Swap;
    static const UncivSound Upgrade;
    static const UncivSound Whoosh;

    /** Explicit registry keeping sound discovery independent of reflection. */
    static const std::vector<UncivSound> builtInSounds;

    /** SIOF-safe accessor for the built-in sounds registry. */
    static const std::vector<UncivSound>& getBuiltInSounds();
};

void to_json(nlohmann::json& j, const UncivSound& sound);
void from_json(const nlohmann::json& j, UncivSound& sound);

} // namespace unciv::models

namespace std {

template <>
struct hash<unciv::models::UncivSound> {
    std::size_t operator()(const unciv::models::UncivSound& sound) const noexcept {
        return std::hash<std::string>{}(sound.fileName);
    }
};

} // namespace std
