#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"

#include <string>
#include <nlohmann/json.hpp>

namespace unciv::models::tilesets {

/**
 * Represents a named tileset, its active merged configuration, optional fallback tileset,
 * and cached per-mod configuration overrides, mirroring com.unciv.models.tilesets.TileSet.
 */
class TileSet {
public:
    static constexpr const char* DEFAULT = "INTERNAL";

    std::string name;
    TileSetConfig config;
    TileSet* fallback = nullptr;

    TileSet() = default;
    explicit TileSet(std::string name);

    void cacheConfigFromMod(const std::string& modName, const TileSetConfig& modConfig);
    void mergeModConfig(const std::string& modName);
    void resetConfig();

    const std::string& toString() const { return name; }

    const gdx::OrderedMap<std::string, TileSetConfig>& getModNameToConfig() const {
        return modNameToConfig_;
    }

    nlohmann::json toJson() const;
    static TileSet fromJson(const nlohmann::json& j);

    bool operator==(const TileSet& other) const;
    bool operator!=(const TileSet& other) const { return !(*this == other); }

private:
    gdx::OrderedMap<std::string, TileSetConfig> modNameToConfig_;
};

} // namespace unciv::models::tilesets
