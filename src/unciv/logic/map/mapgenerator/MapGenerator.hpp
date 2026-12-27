#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapElevationGenerator.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapgenerator {

/**
 * Individual map generation steps usable by the map editor and `MapGenerator::generateSingleStep`.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapGeneratorSteps` 1:1 in declaration order.
 */
enum class MapGeneratorSteps {
    None = 0,
    All = 1,
    Landmass = 2,
    HumidityAndTemperature = 3,
    Elevation = 4,
    LakesAndCoast = 5,
    Vegetation = 6,
    RareFeatures = 7,
    Ice = 8,
    Continents = 9,
    NaturalWonders = 10,
    Rivers = 11,
    Resources = 12,
    AncientRuins = 13
};

inline constexpr std::size_t MAP_GENERATOR_STEPS_COUNT = 14;

/** Companion utilities, labels, lookups, and JSON serialization for [MapGeneratorSteps]. */
class MapGeneratorStepsUtil {
public:
    static const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& entries();
    static const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& values();
    static const std::string& name(MapGeneratorSteps step);
    static const std::string& label(MapGeneratorSteps step);
    static int ordinal(MapGeneratorSteps step);
    static MapGeneratorSteps valueOf(std::string_view stepName);
    static std::optional<MapGeneratorSteps> safeValueOf(std::string_view stepName);
    static bool isValid(std::string_view stepName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(MapGeneratorSteps step);
    static MapGeneratorSteps fromJson(const nlohmann::json& j);
};

const std::string& mapGeneratorStepName(MapGeneratorSteps step);
const std::string& mapGeneratorStepLabel(MapGeneratorSteps step);
std::ostream& operator<<(std::ostream& os, MapGeneratorSteps step);
void to_json(nlohmann::json& j, MapGeneratorSteps step);
void from_json(const nlohmann::json& j, MapGeneratorSteps& step);

/**
 * Map generator, used by new game, map editor, and main menu background.
 *
 * Class instance keeps [ruleset] and optional coroutine scope for early abort;
 * input and output are through [generateMap] and [generateSingleStep].
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.MapGenerator` 1:1.
 */
class MapGenerator {
public:
    /** Alias mirroring nested `MapGenerator.TerrainOccursRange` without circular dependencies. */
    using TerrainOccursRange = mapgenerator::TerrainOccursRange;

    static constexpr bool consoleTimings = false;

    /**
     * Optional runtime callbacks decoupling `MapGenerator` from forward-declared
     * `UncivGame`, `GameInfo`, and `Civilization` definitions.
     * Callbacks overlapping with `Tile::RuntimeHooks`, `MapRegions::RuntimeHooks`,
     * `MinorCivPlacer::RuntimeHooks`, or `UniqueTriggerActivation::RuntimeHooks`
     * fall back to those hooks automatically when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.VERSION.toSerializeString()`. Defaults to `"5.0.10 (Build 1295)"`. */
        std::function<std::string()> getCreatedWithVersion;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<civilization::Civilization*>(const GameInfo& gameInfo)>
            getGameInfoCivilizations;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const civilization::Civilization& civ)> getCivName;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const civilization::Civilization& civ)> isMajorCiv;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const civilization::Civilization& civ)> isCityState;
    };

    /**
     * Stateless helper object mirroring `MapGenerator.Helpers`.
     */
    class Helpers {
    public:
        Helpers() = delete;

        /**
         * Applies `UniqueType::ChangesTerrain` conversions to every tile in [tiles]
         * that is adjacent to the unique's target terrain filter.
         */
        static void convertTerrains(const models::ruleset::Ruleset& ruleset,
                                    const std::vector<tile::Tile*>& tiles);
        static void convertTerrains(const models::ruleset::Ruleset& ruleset,
                                    const std::vector<std::shared_ptr<tile::Tile>>& tiles);
        static void convertTerrains(const models::ruleset::Ruleset& ruleset,
                                    const std::unordered_set<tile::Tile*>& tiles);
    };

    const models::ruleset::Ruleset& ruleset;

    /**
     * @param rulesetRef The Ruleset supplying terrain and resource definitions.
     * @param coroutineScope Enables early abort if `coroutineScope->isActive()` returns `false`.
     */
    explicit MapGenerator(const models::ruleset::Ruleset& rulesetRef,
                          const utils::CoroutineScope* coroutineScope = nullptr);

    MapGenerator(const models::ruleset::Ruleset& rulesetRef,
                 utils::CoroutineScope coroutineScope);

    MapGenerator(const MapGenerator&) = default;
    MapGenerator& operator=(const MapGenerator&) = delete;
    MapGenerator(MapGenerator&&) noexcept = default;
    MapGenerator& operator=(MapGenerator&&) = delete;
    ~MapGenerator() = default;

    /**
     * @return Radius in range 0.0 (center of map) to 1.0 (edge of map).
     * Mirrors `MapGenerator.Companion.getTileRadius(tile, tileMap)`.
     */
    static double getTileRadius(const tile::Tile& tile, const TileMap& tileMap);

    /**
     * Generates a complete [TileMap] from [mapParameters], updating `mapParameters.seed`,
     * `mapParameters.createdWithVersion`, and auto map size dimensions in place.
     */
    TileMap generateMap(MapParameters& mapParameters,
                        const models::metadata::GameParameters& gameParameters =
                            models::metadata::GameParameters(),
                        GameInfo* gameInfo = nullptr);

    /** Convenience overload accepting const/rvalue [MapParameters]. */
    TileMap generateMap(const MapParameters& mapParameters,
                        const models::metadata::GameParameters& gameParameters =
                            models::metadata::GameParameters(),
                        GameInfo* gameInfo = nullptr);

    /** Executes a single map generation step on [map] (used by the map editor). */
    void generateSingleStep(TileMap& map, MapGeneratorSteps step);

    /** Applies `UniqueType::ChangesTerrain` conversions using this generator's [ruleset]. */
    void convertTerrains(const std::vector<tile::Tile*>& tiles) const;
    void convertTerrains(const std::vector<std::shared_ptr<tile::Tile>>& tiles) const;
    void convertTerrains(const std::unordered_set<tile::Tile*>& tiles) const;

    /**
     * Registers `MapGenerator::Helpers::convertTerrains` on `Tile::RuntimeHooks` and ensures
     * all map generation / region / resource-placement runtime hooks are installed.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initializeTerrainPickers();

    MapSize resolveAutoMapSize(MapParameters& mapParameters,
                               const models::metadata::GameParameters& gameParameters,
                               GameInfo* gameInfo) const;

    static HexCoord flipTopBottom(const HexCoord& vector) noexcept;
    static HexCoord flipLeftRight(const HexCoord& vector) noexcept;
    void mirror(TileMap& map);

    void runAndMeasure(std::string_view text, const std::function<void()>& action) const;

    void spreadCoast(TileMap& map, const std::vector<TerrainOccursRange>& coasts);
    void spawnLakesAndCoasts(TileMap& map);
    void spreadAncientRuins(TileMap& map);

    void spreadResources(TileMap& tileMap);
    void spreadStrategicResources(TileMap& tileMap,
                                  int mapRadius,
                                  const std::vector<TerrainOccursRange>& snowTerrains);
    void spreadResources(TileMap& tileMap,
                         int mapRadius,
                         models::ruleset::tile::ResourceType resourceType,
                         const std::vector<TerrainOccursRange>& snowTerrains);

    void applyHumidityAndTemperature(TileMap& tileMap);
    void spawnVegetation(TileMap& tileMap);
    void spawnRareFeatures(TileMap& tileMap);
    void spawnIce(TileMap& tileMap);

    void spawnFlatEarthIceWalls(TileMap& tileMap,
                                const std::vector<TerrainOccursRange>& iceTerrains,
                                const std::vector<TerrainOccursRange>& oceanTerrains);
    void spawnBestIce(tile::Tile& tile,
                      const std::vector<TerrainOccursRange>& iceTerrains,
                      const std::vector<TerrainOccursRange>& mountainTerrains,
                      const std::vector<TerrainOccursRange>& oceanTerrains);
    void spawnFlatEarthCenterIceWall(tile::Tile& tile,
                                     const std::vector<TerrainOccursRange>& iceTerrains,
                                     const std::vector<TerrainOccursRange>& mountainTerrains,
                                     const std::vector<TerrainOccursRange>& oceanTerrains);
    void spawnRandomIce(tile::Tile& tile,
                        const TerrainOccursRange& arcticTerrain,
                        const std::vector<TerrainOccursRange>& iceTerrains);
    void spawnFlatEarthEdgeIceWall(tile::Tile& tile,
                                   const std::vector<TerrainOccursRange>& arcticTerrains,
                                   const std::vector<TerrainOccursRange>& iceTerrains);

    std::optional<utils::CoroutineScope> coroutineScope_;
    MapGenerationRandomness randomness_;
    std::vector<TerrainOccursRange> terrainConditions_;
    std::vector<TerrainOccursRange> baseTerrainPicker_;
    std::vector<TerrainOccursRange> terrainFeaturePicker_;
};

} // namespace unciv::logic::map::mapgenerator
