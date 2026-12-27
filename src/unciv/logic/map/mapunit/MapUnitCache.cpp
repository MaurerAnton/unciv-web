#include "unciv/logic/map/mapunit/MapUnitCache.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <ostream>
#include <string>

namespace unciv::logic::map::mapunit {

namespace {

bool resolveNationIgnoreHillMovementCost(const MapUnit& mapUnit) {
    if (mapUnit.civ == nullptr) {
        return false;
    }
    const auto hooks = MapUnit::getRuntimeHooks();
    if (hooks.civIgnoreHillMovementCost) {
        return hooks.civIgnoreHillMovementCost(*mapUnit.civ);
    }
    if (hooks.getCivNation) {
        if (const auto* nation = hooks.getCivNation(*mapUnit.civ)) {
            return nation->ignoreHillMovementCost;
        }
    }
    return false;
}

} // namespace

MapUnitCache::MapUnitCache(MapUnit& mapUnitRef) noexcept : mapUnit_(&mapUnitRef) {}

MapUnitCache::MapUnitCache(MapUnit* mapUnitPtr) noexcept : mapUnit_(mapUnitPtr) {}

void MapUnitCache::updateUniques() {
    if (mapUnit_ == nullptr) {
        return;
    }
    MapUnit& mapUnit = *mapUnit_;
    using models::ruleset::tile::Terrain;
    using models::ruleset::tile::TerrainType;
    using models::ruleset::tile::TerrainTypeUtil;
    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueType;

    state = GameContext(mapUnit_);
    allTilesCosts1 = mapUnit.hasUnique(UniqueType::AllTilesCost1Move);
    canPassThroughImpassableTiles = mapUnit.hasUnique(UniqueType::CanPassImpassable);
    ignoresTerrainCost = mapUnit.hasUnique(UniqueType::IgnoresTerrainCost);
    ignoresZoneOfControl = mapUnit.hasUnique(UniqueType::IgnoresZOC);
    roughTerrainPenalty = mapUnit.hasUnique(UniqueType::RoughTerrainPenalty);
    cannotMove = mapUnit.hasUnique(UniqueType::CannotMove) ||
                 (mapUnit.hasBaseUnit() && mapUnit.getBaseUnit().movement == 0);
    canMoveOnWater = mapUnit.hasUnique(UniqueType::CanMoveOnWater);

    const models::ruleset::Ruleset* ruleset = mapUnit.getRulesetOrNull();

    doubleMovementInTerrain.clear();
    mapUnit.forEachMatchingUnique(
        UniqueType::DoubleMovementOnTerrain,
        GameContext::ignoreConditionalsContext(),
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (unique.params.empty()) {
                return;
            }
            const std::string& param = unique.params[0];
            const Terrain* terrain = ruleset != nullptr ? ruleset->terrains.getPtr(param) : nullptr;
            DoubleMovementTerrainTarget target = DoubleMovementTerrainTarget::Filter;
            if (terrain == nullptr) {
                target = DoubleMovementTerrainTarget::Filter;
            } else if (terrain->isHill()) {
                target = DoubleMovementTerrainTarget::Hill;
            } else if (terrain->type == TerrainType::TerrainFeature) {
                target = DoubleMovementTerrainTarget::Feature;
            } else if (TerrainTypeUtil::isBaseTerrain(terrain->type)) {
                target = DoubleMovementTerrainTarget::Base;
            } else {
                target = DoubleMovementTerrainTarget::Filter;
            }
            doubleMovementInTerrain.insert_or_assign(param, DoubleMovement(target, unique));
        });

    // Init shortcut flags
    const bool nationIgnoreHillMovementCost = resolveNationIgnoreHillMovementCost(mapUnit);
    noTerrainMovementUniques =
        doubleMovementInTerrain.empty() && !roughTerrainPenalty && !nationIgnoreHillMovementCost;
    noBaseTerrainOrHillDoubleMovementUniques = std::none_of(
        doubleMovementInTerrain.begin(),
        doubleMovementInTerrain.end(),
        [](const auto& entry) {
            return entry.second.terrainTarget != DoubleMovementTerrainTarget::Feature;
        });
    noFilteredDoubleMovementUniques = std::none_of(
        doubleMovementInTerrain.begin(),
        doubleMovementInTerrain.end(),
        [](const auto& entry) {
            return entry.second.terrainTarget == DoubleMovementTerrainTarget::Filter;
        });

    costToDisembark.reset();
    mapUnit.forEachMatchingUnique(
        UniqueType::ReducedDisembarkCost,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (unique.params.empty()) {
                return;
            }
            if (const auto val = gdx::str::toFloatOrNull(unique.params[0])) {
                if (!costToDisembark.has_value() || *val < *costToDisembark) {
                    costToDisembark = *val;
                }
            }
        });

    costToEmbark.reset();
    mapUnit.forEachMatchingUnique(
        UniqueType::ReducedEmbarkCost,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (unique.params.empty()) {
                return;
            }
            if (const auto val = gdx::str::toFloatOrNull(unique.params[0])) {
                if (!costToEmbark.has_value() || *val < *costToEmbark) {
                    costToEmbark = *val;
                }
            }
        });

    canEnterIceTiles = mapUnit.hasUnique(UniqueType::CanEnterIceTiles);
    cannotEmbark = mapUnit.hasUnique(UniqueType::CannotEmbark);
    cannotEnterOceanTiles = mapUnit.hasUnique(UniqueType::CannotEnterOcean, state);

    hasUniqueToBuildImprovements = mapUnit.hasUnique(UniqueType::BuildImprovements);
    hasUniqueToCreateWaterImprovements = mapUnit.hasUnique(UniqueType::CreateWaterImprovements);

    canEnterForeignTerrain =
        mapUnit.hasUnique(UniqueType::CanEnterForeignTiles) ||
        mapUnit.hasUnique(UniqueType::CanEnterForeignTilesButLosesReligiousStrength);

    canEnterCityStates =
        mapUnit.hasUnique(UniqueType::CanTradeWithCityStateForGoldAndInfluence) ||
        mapUnit.hasUnique(UniqueType::OneTimeUnitTakeOverCityState);

    hasStrengthBonusInRadiusUnique = mapUnit.hasUnique(
        UniqueType::StrengthBonusInRadius, GameContext::ignoreConditionalsContext());

    hasCitadelPlacementUnique = false;
    if (ruleset != nullptr) {
        mapUnit.forEachMatchingUnique(
            UniqueType::ConstructImprovementInstantly,
            [&](const Unique& unique) {
                if (hasCitadelPlacementUnique || unique.params.empty()) {
                    return;
                }
                if (const auto* imp = ruleset->tileImprovements.getPtr(unique.params[0])) {
                    if (imp->hasUnique(UniqueType::OneTimeTakeOverTilesInRadius)) {
                        hasCitadelPlacementUnique = true;
                    }
                }
            });
    }
}

const gdx::OrderedSet<models::ruleset::unique::UniqueType>& MapUnitCache::unitMovementUniques() {
    using models::ruleset::unique::UniqueType;
    static const gdx::OrderedSet<UniqueType> kUnitMovementUniques = {
        UniqueType::AllTilesCost1Move,
        UniqueType::CanPassImpassable,
        UniqueType::IgnoresTerrainCost,
        UniqueType::IgnoresZOC,
        UniqueType::RoughTerrainPenalty,
        UniqueType::CannotMove,
        UniqueType::CanMoveOnWater,
        UniqueType::DoubleMovementOnTerrain,
        UniqueType::ReducedDisembarkCost,
        UniqueType::ReducedEmbarkCost,
        UniqueType::CanEnterIceTiles,
        UniqueType::CanEnterForeignTiles,
        UniqueType::CanEnterForeignTilesButLosesReligiousStrength,
        // Special - applied in Nation and not here, still affects unit movement caching
        UniqueType::ForestsAndJunglesAreRoads,
        UniqueType::IgnoreHillMovementCost,
        // Movement algorithm avoids damage on route, meaning terrain damage requires caching
        UniqueType::DamagesContainingUnits,
        UniqueType::LandUnitEmbarkation,
        UniqueType::LandUnitsCrossTerrainAfterUnitGained,
        UniqueType::EnemyUnitsSpendExtraMovement
    };
    return kUnitMovementUniques;
}

const gdx::OrderedSet<models::ruleset::unique::UniqueType> MapUnitCache::UnitMovementUniques =
    MapUnitCache::unitMovementUniques();

const std::string& MapUnitCache::doubleMovementTerrainTargetName(
    DoubleMovementTerrainTarget target) {
    static const std::string kFeature = "Feature";
    static const std::string kBase = "Base";
    static const std::string kHill = "Hill";
    static const std::string kFilter = "Filter";
    switch (target) {
        case DoubleMovementTerrainTarget::Feature:
            return kFeature;
        case DoubleMovementTerrainTarget::Base:
            return kBase;
        case DoubleMovementTerrainTarget::Hill:
            return kHill;
        case DoubleMovementTerrainTarget::Filter:
            return kFilter;
    }
    return kFilter;
}

std::ostream& operator<<(std::ostream& os, MapUnitCache::DoubleMovementTerrainTarget target) {
    return os << MapUnitCache::doubleMovementTerrainTargetName(target);
}

} // namespace unciv::logic::map::mapunit
