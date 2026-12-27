#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::logic::map::mapgenerator::resourceplacement {

/**
 * Places major strategic deposits (land and water), modern city-state strategic deposits,
 * minor land strategic deposits, guaranteed minimum strategic deposits per civ,
 * rule-based / fallback bonus resources, and third-ring start bonuses.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.resourceplacement.StrategicBonusResourcePlacementLogic` 1:1.
 */
class StrategicBonusResourcePlacementLogic {
public:
    StrategicBonusResourcePlacementLogic() = delete;

    /**
     * Optional runtime callbacks decoupling strategic/bonus placement from forward-declared
     * `GameInfo` and `Civilization` definitions.
     * Falls back automatically to `LuxuryResourcePlacementLogic::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `Tile::RuntimeHooks`, and `ruleset.nations`.
     */
    struct RuntimeHooks {
        /** Mirrors `gameInfo.getCivilization(civName).isCityState`. */
        std::function<bool(const GameInfo& gameInfo, const std::string& civName)> isCityState;
    };

    using RuleListsMap = gdx::OrderedMap<models::ruleset::unique::Unique, std::vector<tile::Tile*>>;

    /**
     * Places major deposits, city-state modern strategic deposits, minor land deposits,
     * water major deposits, minimum per-civ strategic deposits, bonus resources, and
     * third-ring start bonuses across [tileMap].
     *
     * Mirrors `internal fun placeStrategicAndBonuses(tileMap, regions, tileData)`.
     */
    static void placeStrategicAndBonuses(TileMap& tileMap,
                                         const std::vector<mapregions::Region*>& regions,
                                         mapregions::TileDataMap& tileData);

    static void placeStrategicAndBonuses(
        TileMap& tileMap,
        const std::vector<std::shared_ptr<mapregions::Region>>& regions,
        mapregions::TileDataMap& tileData);

    /**
     * Registers `StrategicBonusResourcePlacementLogic` callback on `MapRegions::RuntimeHooks`
     * (and ensures `MapRegionResources::registerRuntimeHooks()`) while preserving any
     * hooks already installed.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void placeBonusInThirdRingOfStart(const std::vector<mapregions::Region*>& regions,
                                             const models::ruleset::Ruleset& ruleset,
                                             TileMap& tileMap,
                                             mapregions::TileDataMap& tileData);

    static void placeBonusResources(const models::ruleset::Ruleset& ruleset,
                                    const RuleListsMap& ruleLists,
                                    mapregions::TileDataMap& tileData,
                                    float bonusMultiplier,
                                    TileMap& tileMap);

    /** Place up to 2 extra deposits of each resource type if there is < 1 per civ. */
    static void ensureMinimumResourcesPerCiv(
        const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
        const std::vector<mapregions::Region*>& regions,
        const std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
        const models::ruleset::Ruleset& ruleset,
        const std::vector<tile::Tile*>& landList,
        TileMap& tileMap,
        mapregions::TileDataMap& tileData);

    /** Extra impact because we do not want them too clustered and there is usually lots to go around. */
    static void placeMajorDepositsOnWater(
        const models::ruleset::Ruleset& ruleset,
        const RuleListsMap& ruleLists,
        std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
        mapregions::TileDataMap& tileData,
        bool fallbackStrategic);

    static void placeMinorDepositsOnLand(
        float bonusMultiplier,
        const std::vector<tile::Tile*>& landList,
        mapregions::TileDataMap& tileData,
        const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
        bool fallbackStrategic,
        std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced);

    static void placeSmallDepositsOfModernStrategicResourcesOnCityStates(
        const models::ruleset::Ruleset& ruleset,
        const std::vector<const models::ruleset::tile::TileResource*>& strategicResources,
        TileMap& tileMap,
        std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
        mapregions::TileDataMap& tileData);

    static void placeMajorDepositsOnLand(
        const models::ruleset::Ruleset& ruleset,
        const RuleListsMap& ruleLists,
        std::unordered_map<const models::ruleset::tile::TileResource*, int>& totalPlaced,
        mapregions::TileDataMap& tileData,
        bool fallbackStrategic);

    static RuleListsMap buildRuleLists(
        const models::ruleset::Ruleset& ruleset,
        const TileMap& tileMap,
        const std::vector<mapregions::Region*>& regions,
        bool fallbackStrategic,
        const std::vector<const models::ruleset::tile::TileResource*>& strategicResources);
};

} // namespace unciv::logic::map::mapgenerator::resourceplacement
