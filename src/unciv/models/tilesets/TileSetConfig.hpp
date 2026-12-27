#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::tilesets {

/**
 * Configuration model for a map tileset, mirroring com.unciv.models.tilesets.TileSetConfig.
 */
class TileSetConfig {
public:
    static constexpr const char* DEFAULT_FALLBACK_TILESET = "FantasyHex";
    static constexpr std::uint32_t DEFAULT_FOG_OF_WAR_COLOR_RGBA = 0x111111FFu;

    bool useColorAsBaseTerrain = false;
    bool useSummaryImages = false;
    gdx::Color fogOfWarColor = gdx::Color(DEFAULT_FOG_OF_WAR_COLOR_RGBA);

    /** Name of the tileset to use when this one is missing images. std::nullopt to disable. */
    std::optional<std::string> fallbackTileSet = std::string(DEFAULT_FALLBACK_TILESET);

    /** Scale factor for hex images, with hex center as origin. */
    float tileScale = 1.0f;

    gdx::OrderedMap<std::string, float> tileScales;
    gdx::OrderedMap<std::string, std::vector<std::string>> ruleVariants;

    TileSetConfig() = default;

    TileSetConfig clone() const;
    void updateConfig(const TileSetConfig& other);

    nlohmann::json toJson() const;
    static TileSetConfig fromJson(const nlohmann::json& j);
    static TileSetConfig fromJsonFile(const gdx::FileHandle& file);

    bool operator==(const TileSetConfig& other) const;
    bool operator!=(const TileSetConfig& other) const { return !(*this == other); }
};

} // namespace unciv::models::tilesets
