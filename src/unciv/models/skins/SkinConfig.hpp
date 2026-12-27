#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <nlohmann/json.hpp>

namespace unciv::models::skins {

/**
 * Skin element read from a UI skin JSON file.
 * Represents per-UI-element styling overrides (image path, tint, alpha, font color, icon color).
 */
class SkinElement {
public:
    std::optional<std::string> image;
    std::optional<gdx::Color> tint;
    std::optional<float> alpha;
    std::optional<gdx::Color> foregroundColor;
    std::optional<gdx::Color> iconColor;

    SkinElement() = default;
    SkinElement(std::optional<std::string> image,
                std::optional<gdx::Color> tint,
                std::optional<float> alpha,
                std::optional<gdx::Color> foregroundColor,
                std::optional<gdx::Color> iconColor);

    nlohmann::json toJson() const;
    static SkinElement fromJson(const nlohmann::json& j);

    bool operator==(const SkinElement& other) const;
    bool operator!=(const SkinElement& other) const { return !(*this == other); }
};

/**
 * Configuration model for a UI skin, mirroring com.unciv.models.skins.SkinConfig.
 */
class SkinConfig {
public:
    using SkinElement = ::unciv::models::skins::SkinElement;

    static constexpr const char* DEFAULT_FALLBACK_SKIN = "Minimal";
    static constexpr std::uint32_t DEFAULT_BASE_COLOR_RGBA = 0x004085BFu;
    static constexpr std::uint32_t DEFAULT_CLEAR_COLOR_RGBA = 0x000033FFu;
    static constexpr std::size_t DEFAULT_INITIAL_CAPACITY = 16;

    gdx::Color baseColor = gdx::Color(DEFAULT_BASE_COLOR_RGBA);
    gdx::Color clearColor = gdx::Color(DEFAULT_CLEAR_COLOR_RGBA);
    std::optional<gdx::Color> defaultVariantTint = std::nullopt;
    std::optional<std::string> fallbackSkin = std::string(DEFAULT_FALLBACK_SKIN);
    gdx::OrderedMap<std::string, SkinElement> skinVariants;

    SkinConfig();
    explicit SkinConfig(std::size_t initialCapacity);

    SkinConfig clone() const;

    /**
     * Merges `other` into `this`.
     *
     * `baseColor`, `clearColor`, and `defaultVariantTint` are overwritten with clones from `other`.
     * `fallbackSkin` is overwritten with `other`'s value.
     * `skinVariants` with the same key are copied and overwritten; new `skinVariants` are added.
     */
    void updateConfig(const SkinConfig& other);

    nlohmann::json toJson() const;
    static SkinConfig fromJson(const nlohmann::json& j);
    static SkinConfig fromJsonFile(const gdx::FileHandle& file);

    bool operator==(const SkinConfig& other) const;
    bool operator!=(const SkinConfig& other) const { return !(*this == other); }
};

} // namespace unciv::models::skins
