#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapSize.hpp"

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declaration for com.unciv.logic.map.mapgenerator.MapResourceSetting
// (default underlying type `int`, matching the codebase convention).
namespace unciv::logic::map::mapgenerator {
enum class MapResourceSetting;
} // namespace unciv::logic::map::mapgenerator

namespace unciv::logic::map {

/** Map geometry shapes mirroring com.unciv.logic.map.MapShape. */
struct MapShape {
    static constexpr const char* rectangular = "Rectangular";
    static constexpr const char* hexagonal = "Hexagonal";
    static constexpr const char* flatEarth = "Flat Earth Hexagonal";

    static const std::vector<std::string>& allValues();
};

/** High-level map source categories mirroring com.unciv.logic.map.MapGeneratedMainType. */
struct MapGeneratedMainType {
    static constexpr const char* generated = "Generated";
    /** Randomly choose a generated map type. */
    static constexpr const char* randomGenerated = "Random Generated";
    /** Non-generated maps. */
    static constexpr const char* custom = "Custom";
    static constexpr const char* scenario = "Scenario";
};

/** Built-in map generation algorithms mirroring com.unciv.logic.map.MapType. */
struct MapType {
    static constexpr const char* pangaea = "Pangaea";
    static constexpr const char* smallContinents = "Small Continents";
    static constexpr const char* perlin = "Perlin";
    static constexpr const char* fractal = "Fractal";
    static constexpr const char* continentAndIslands = "Continent and Islands";
    static constexpr const char* archipelago = "Archipelago";
    static constexpr const char* twoContinents = "Two Continents";
    static constexpr const char* threeContinents = "Three Continents";
    static constexpr const char* innerSea = "Inner Sea";
    static constexpr const char* lakes = "Lakes";
    static constexpr const char* fourCorners = "Four Corners";
    static constexpr const char* boreal = "Boreal";
    static constexpr const char* spiral = "Spiral";

    /** Ordered based on popularity poll (spiral precedes boreal, matching upstream). */
    static const std::vector<std::string>& allValues();

    /** All ocean tiles. */
    static constexpr const char* empty = "Empty";
};

/** Map symmetry mirroring modes mirroring com.unciv.logic.map.MirroringType. */
struct MirroringType {
    static constexpr const char* none = "None";
    static constexpr const char* leftright = "Left-right";
    static constexpr const char* topbottom = "Top-bottom";
    static constexpr const char* fourway = "Four-way";
    static constexpr const char* aroundCenterTile = "Around center tile";
};

/**
 * Serializable configuration for generating, editing, and loading Unciv maps.
 *
 * Mirrors com.unciv.logic.map.MapParameters 1:1.
 * Default values must not be altered because save files rely on prototype defaults.
 */
class MapParameters {
public:
    /** Marker corresponding to com.unciv.logic.IsPartOfGameInfoSerialization. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Canonical MapResourceSetting labels referenced directly by MapParameters. */
    static constexpr const char* kDefaultMapResourcesLabel = "Default";
    static constexpr const char* kStrategicBalanceLabel = "Strategic Balance";
    static constexpr const char* kLegendaryStartLabel = "Legendary Start";

    /**
     * Optional runtime callbacks decoupling MapParameters from complete
     * MapResourceSetting definitions.
     */
    struct RuntimeHooks {
        /** Mirrors MapResourceSetting.safeValueOf(label). */
        std::function<mapgenerator::MapResourceSetting(std::string_view label)>
            safeValueOfMapResourceSetting;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Registers MapParameters integration hooks on GameSetupInfo and RulesetCache
     * so higher-layer callers interact with live MapParameters instances automatically.
     */
    static void registerIntegrationHooks();

    std::string name;
    std::string type = MapType::pangaea;
    // Do not change defaults since that changes all existing games to new defaults.
    std::string shape = MapShape::hexagonal;
    MapSize mapSize = MapSize::Medium();
    std::string mapResources = kDefaultMapResourcesLabel;
    std::string mirroring = MirroringType::none;
    bool noRuins = false;
    bool noNaturalWonders = false;
    // Do not change defaults since that changes all existing games to new defaults.
    bool worldWrap = false;
    bool strategicBalance = false;
    bool legendaryStart = false;

    /** Used mainly for the map editor so a map continues under the same ruleset it started with. */
    gdx::OrderedSet<std::string> mods;
    std::string baseRuleset;

    /** Unciv version at creation time for support cases. */
    std::string createdWithVersion;

    std::int64_t seed = 0;
    int tilesPerBiomeArea = 6;
    int maxCoastExtension = 3;
    float elevationExponent = 0.7f;
    float temperatureintensity = 0.6f;
    float vegetationRichness = 0.4f;
    float rareFeaturesRichness = 0.05f;
    float resourceRichness = 0.1f;
    float waterThreshold = 0.0f;

    /** Shifts temperature (after random, latitude, and temperatureintensity). */
    float temperatureShift = 0.0f;

    MapParameters();
    MapParameters(const MapParameters&) = default;
    MapParameters& operator=(const MapParameters&) = default;
    MapParameters(MapParameters&&) noexcept = default;
    MapParameters& operator=(MapParameters&&) noexcept = default;
    ~MapParameters() = default;

    MapParameters clone() const;

    void reseed();
    void resetAdvancedSettings();

    mapgenerator::MapResourceSetting getMapResources() const;
    bool getStrategicBalance() const;
    bool getLegendaryStart() const;

    int getArea() const;
    int numberOfTiles() const;

    /** For debugging and MapGenerator console output. */
    std::string toString() const;

    bool operator==(const MapParameters& other) const;
    bool operator!=(const MapParameters& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static MapParameters fromJson(const nlohmann::json& j);

private:
    std::string displayMapDimensions() const;
    static std::string niceToString(float value, int maxPrecision);
};

std::ostream& operator<<(std::ostream& os, const MapParameters& params);

void to_json(nlohmann::json& j, const MapParameters& params);
void from_json(const nlohmann::json& j, MapParameters& params);

} // namespace unciv::logic::map
