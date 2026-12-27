#include "unciv/logic/automation/unit/SpecificUnitAutomation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/unit/CityLocationTileRanker.hpp"
#include "unciv/logic/automation/unit/CivilianUnitAutomation.hpp"
#include "unciv/logic/automation/unit/HeadTowardsEnemyCityAutomation.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/automation/unit/WorkerAutomation.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using automation::civilization::AutomationCache;
using unciv::logic::city::City;
using unciv::logic::city::CityConstructions;
using unciv::logic::civilization::diplomacy::DiplomacyManager;
using unciv::logic::civilization::diplomacy::DiplomaticModifiers;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionData;
using map::mapunit::actions::UnitActions;
using map::mapunit::actions::UnitActionType;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::tile::Terrain;
using models::ruleset::tile::TerrainType;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using models::stats::Stat;
using unciv::logic::civilization::Civilization;

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

bool isUnitVisibleTo(const MapUnit& targetUnit, const Civilization& viewer) {
    return utils::DebugUtils::VISIBLE_MAP || targetUnit.isVisibleTo(viewer);
}

MapUnit* getVisibleMilitaryUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.militaryUnit || !isUnitVisibleTo(*tile.militaryUnit, viewer)) {
        return nullptr;
    }
    return tile.militaryUnit.get();
}

MapUnit* getVisibleCivilianUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.civilianUnit || !isUnitVisibleTo(*tile.civilianUnit, viewer)) {
        return nullptr;
    }
    return tile.civilianUnit.get();
}

std::vector<MapUnit*> getVisibleUnits(const Tile& tile, const Civilization& viewer) {
    std::vector<MapUnit*> visible;
    for (MapUnit* u : tile.getUnits()) {
        if (u != nullptr && isUnitVisibleTo(*u, viewer)) {
            visible.push_back(u);
        }
    }
    return visible;
}

const TileResource* getViewableResource(const Tile& tile, const Civilization& viewingCiv) {
    const TileResource* resource = tile.getTileResource();
    if (resource == nullptr) {
        return nullptr;
    }
    return viewingCiv.canSeeResource(resource) ? resource : nullptr;
}

bool canInvokeUnitAction(MapUnit& unit, UnitActionType actionType, Tile& tile) {
    const std::vector<UnitActionData> actions = UnitActions::getUnitActions(unit, actionType, tile);
    for (const UnitActionData& actionData : actions) {
        if (actionData.isEnabled()) {
            return true;
        }
    }
    return false;
}

/** Matches Kotlin `Float.roundToInt()` (Java `Math.round(float)` = `floor(x + 0.5)`). */
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(static_cast<double>(value) + 0.5));
}

} // namespace

bool SpecificUnitAutomation::automateGreatGeneral(MapUnit& unit) {
    // Try to follow nearby units; do not garrison in city if possible
    Tile* maxAffectedTroopsTile = getBestAffectedTroopsTile(unit);
    if (maxAffectedTroopsTile == nullptr) {
        return false;
    }

    getUnitMovement(unit).headTowards(*maxAffectedTroopsTile);
    return true;
}

Tile* SpecificUnitAutomation::getBestAffectedTroopsTile(MapUnit& general) {
    const Civilization& civ = general.getCiv();
    UnitMovement& movement = getUnitMovement(general);
    const auto distanceToTiles = movement.getDistanceToTiles();

    std::vector<Tile*> militaryUnitTilesInDistance;
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        (void)entry;
        if (tilePtr == nullptr) {
            continue;
        }
        const MapUnit* milUnit = getVisibleMilitaryUnit(*tilePtr, civ);
        const MapUnit* civUnit = getVisibleCivilianUnit(*tilePtr, civ);
        if (milUnit != nullptr && &milUnit->getCiv() == &civ &&
            (civUnit == nullptr || civUnit == &general)) {
            militaryUnitTilesInDistance.push_back(tilePtr);
        }
    }

    // With one candidate or none there is nothing to score, so skip path searches below
    if (militaryUnitTilesInDistance.size() <= 1) {
        return militaryUnitTilesInDistance.empty() ? nullptr : militaryUnitTilesInDistance.front();
    }

    // Send generals to the same place as our units, so they don't get stuck on the wrong side
    Tile* closestReachableEnemyCityTile = nullptr;
    for (City* enemyCity : HeadTowardsEnemyCityAutomation::getEnemyCitiesByPriority(general)) {
        if (enemyCity != nullptr && movement.canReach(enemyCity->getCenterTile())) {
            closestReachableEnemyCityTile = &enemyCity->getCenterTile();
            break;
        }
    }

    Tile* bestTile = nullptr;
    int bestScore = std::numeric_limits<int>::min();

    for (Tile* unitTile : militaryUnitTilesInDistance) {
        int ownMilitaryCount = 0;
        int nonOwnMilitaryCount = 0;
        for (const Tile* nearbyTile : unitTile->getTilesInDistance(2)) {
            if (nearbyTile == nullptr || !nearbyTile->isExplored(civ)) {
                continue;
            }
            const MapUnit* milUnit = getVisibleMilitaryUnit(*nearbyTile, civ);
            if (milUnit != nullptr && &milUnit->getCiv() == &civ) {
                ++ownMilitaryCount;
            } else {
                // Mirrors Kotlin `it.militaryUnit?.civ() != civ` (true when militaryUnit is null)
                ++nonOwnMilitaryCount;
            }
        }

        const int cityPenalty =
            (closestReachableEnemyCityTile != nullptr)
                ? 3 * unitTile->aerialDistanceTo(*closestReachableEnemyCityTile)
                : 0;
        const int score = 2 * ownMilitaryCount - nonOwnMilitaryCount - cityPenalty;
        if (bestTile == nullptr || score > bestScore) {
            bestScore = score;
            bestTile = unitTile;
        }
    }

    return bestTile;
}

bool SpecificUnitAutomation::automateCitadelPlacer(MapUnit& unit) {
    Civilization& civ = unit.getCiv();
    if (civ.gameInfo == nullptr) {
        return false;
    }
    const Ruleset& ruleset = civ.gameInfo->ruleset;

    bool canPlaceCitadel = false;
    for (const Unique* unique : unit.getMatchingUniques(UniqueType::ConstructImprovementInstantly)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const TileImprovement* imp = ruleset.tileImprovements.getPtr(unique->params[0]);
        if (imp != nullptr && imp->hasUnique(UniqueType::OneTimeTakeOverTilesInRadius)) {
            canPlaceCitadel = true;
            break;
        }
    }
    if (!canPlaceCitadel) {
        return false;
    }

    // Keep at least 2 generals alive
    if (unit.hasUnique(UniqueType::StrengthBonusInRadius)) {
        int auraGeneralCount = 0;
        for (const MapUnit* civUnit : civ.units.getCivUnits()) {
            if (civUnit != nullptr && civUnit->hasUnique(UniqueType::StrengthBonusInRadius)) {
                ++auraGeneralCount;
            }
        }
        if (auraGeneralCount < 3) {
            return false;
        }
    }

    // Try to retaliate and capture tiles from civs that stole territory from us
    std::vector<City*> enemyCities;
    for (Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const DiplomacyManager* dm = civ.getDiplomacyManager(*otherCiv);
        if (dm == nullptr || !dm->hasModifier(DiplomaticModifiers::StealingTerritory)) {
            continue;
        }
        for (const auto& cityPtr : otherCiv->cities) {
            if (cityPtr && cityPtr->getCenterTile().isExplored(civ)) {
                enemyCities.push_back(cityPtr.get());
            }
        }
    }

    // Find suitable tiles (neighbors of edge enemy city tiles)
    struct ScoredTile {
        Tile* tile = nullptr;
        int score = 0;
    };
    std::vector<ScoredTile> candidateTiles;
    const Tile& unitTile = unit.getTile();

    for (const City* enemyCity : enemyCities) {
        for (const Tile* cityTile : enemyCity->getTiles()) {
            if (cityTile == nullptr) {
                continue;
            }
            bool isEdgeTile = false;
            for (const Tile* neighbor : cityTile->neighbors()) {
                if (neighbor != nullptr && neighbor->isExplored(civ) &&
                    neighbor->getOwner() != &civ) {
                    isEdgeTile = true;
                    break;
                }
            }
            if (!isEdgeTile) {
                continue;
            }

            for (Tile* neighbor : cityTile->neighbors()) {
                if (neighbor == nullptr || !neighbor->isExplored(civ)) {
                    continue;
                }
                if (!neighbor->isVisible(civ)) {
                    continue;
                }
                bool closeToOurBorders = false;
                for (const Tile* adj : neighbor->neighbors()) {
                    if (adj != nullptr && adj->isExplored(civ) && adj->getOwner() == &civ) {
                        closeToOurBorders = true;
                        break;
                    }
                }
                if (!closeToOurBorders) {
                    continue;
                }

                const int distance = neighbor->aerialDistanceTo(unitTile);
                Civilization* owner = neighbor->getOwner();
                int score = distance;
                if (owner != nullptr) {
                    const auto ownerWorker = WorkerAutomation::getForCiv(*owner);
                    score = distance - kotlinRoundToInt(ownerWorker->getBasePriority(*neighbor, unit));
                }
                candidateTiles.push_back(ScoredTile{neighbor, score});
            }
        }
    }

    std::stable_sort(
        candidateTiles.begin(),
        candidateTiles.end(),
        [](const ScoredTile& lhs, const ScoredTile& rhs) { return lhs.score < rhs.score; });

    UnitMovement& movement = getUnitMovement(unit);
    Tile* tileToSteal = nullptr;
    for (const ScoredTile& entry : candidateTiles) {
        // canReach is performance-heavy and always a last resort
        if (entry.tile != nullptr && movement.canReach(*entry.tile)) {
            tileToSteal = entry.tile;
            break;
        }
    }

    if (tileToSteal != nullptr) {
        movement.headTowards(*tileToSteal);
        if (unit.hasMovement() && &unit.getTile() == tileToSteal) {
            UnitActions::invokeUnitAction(unit, UnitActionType::CreateImprovement);
        }
        return true;
    }

    return false;
}

void SpecificUnitAutomation::automateSettlerActions(MapUnit& unit,
                                                    const std::unordered_set<Tile*>& dangerousTiles,
                                                    AutomationCache* cache) {
    if (cache != nullptr) {
        automateSettlerActions(unit, dangerousTiles, *cache);
        return;
    }
    AutomationCache localCache;
    automateSettlerActions(unit, dangerousTiles, localCache);
}

void SpecificUnitAutomation::automateSettlerActions(MapUnit& unit,
                                                    const std::unordered_set<Tile*>& dangerousTiles,
                                                    AutomationCache& cache) {
    Civilization& civ = unit.getCiv();
    if (civ.gameInfo == nullptr) {
        return;
    }
    const GameInfo& gameInfo = *civ.gameInfo;
    const Ruleset& ruleset = gameInfo.ruleset;

    // City-state starts are predetermined by map gen / editor - trust that tile by default.
    // Mods can opt out via CityStatesSearchForFirstCitySite.
    if (civ.isCityState && civ.cities.empty() &&
        !ruleset.modOptions.hasUnique(UniqueType::CityStatesSearchForFirstCitySite)) {
        if (UnitActions::invokeUnitAction(unit, UnitActionType::FoundCity)) {
            return;
        }
        // Cannot found here (blocked / invalid) - fall through to normal search.
    }

    // At the start of the game spend at most 3 turns settling our first city, shrinking search radius
    const std::optional<int> rangeToSearch =
        (civ.cities.empty() && gameInfo.turns < 4)
            ? std::optional<int>(std::max(3 - gameInfo.turns, 1))
            : std::nullopt;

    const float minimumTileValue = ruleset.modOptions.constants.minimumCityLocationTileValue;
    CityLocationTileRanker::BestTilesToFoundCity bestTilesInfo =
        CityLocationTileRanker::getBestTilesToFoundCity(unit, rangeToSearch, minimumTileValue);
    Tile* bestCityLocation = nullptr;
    Tile& unitTile = unit.getTile();

    if (gameInfo.turns == 0 && civ.cities.empty() && bestTilesInfo.tileRankMap.contains(&unitTile)) {
        // Special case: settle in place on turn 1 (or settle the best-placed settler if multiple)
        MapUnit* bestSettlerInRange = nullptr;
        float bestSettlerRank = -std::numeric_limits<float>::infinity();
        for (MapUnit* candidate : civ.units.getCivUnits()) {
            if (candidate == nullptr || !candidate->hasMovement() ||
                candidate->getBaseUnit() != unit.getBaseUnit()) {
                continue;
            }
            const float* rankPtr = bestTilesInfo.tileRankMap.getPtr(&candidate->getTile());
            const float candidateRank = (rankPtr != nullptr) ? *rankPtr : -1.0f;
            if (bestSettlerInRange == nullptr || candidateRank > bestSettlerRank) {
                bestSettlerRank = candidateRank;
                bestSettlerInRange = candidate;
            }
        }

        if (bestSettlerInRange != nullptr && bestSettlerInRange->id == unit.id &&
            UnitActions::invokeUnitAction(unit, UnitActionType::FoundCity)) {
            return;
        }

        // Assume the best settler will found its city where it stands
        if (bestSettlerInRange != nullptr) {
            const Tile& bestSettlerTile = bestSettlerInRange->getTile();
            gdx::OrderedMap<Tile*, float> filteredRankMap;
            for (const auto& [tilePtr, rank] : bestTilesInfo.tileRankMap) {
                if (tilePtr != nullptr && tilePtr->aerialDistanceTo(bestSettlerTile) > 4) {
                    filteredRankMap.insertOrAssign(tilePtr, rank);
                }
            }
            bestTilesInfo.tileRankMap = std::move(filteredRankMap);
        }
    }

    // If the tile we are currently on is close to the best tile, settle here instead
    if (const float* currentRank = bestTilesInfo.tileRankMap.getPtr(&unitTile)) {
        if (bestTilesInfo.bestTile == nullptr ||
            *currentRank >= bestTilesInfo.bestTileRank - 2.0f) {
            bestCityLocation = &unitTile;
        }
    }

    UnitMovement& movement = getUnitMovement(unit);

    // Shortcut: if the best tile is nearby, take it
    if (bestCityLocation == nullptr && bestTilesInfo.bestTile != nullptr) {
        const std::size_t pathSize = movement.getShortestPath(*bestTilesInfo.bestTile).size();
        if (pathSize >= 1 && pathSize <= 3) {
            bestCityLocation = bestTilesInfo.bestTile;
        }
    }

    if (bestCityLocation == nullptr) {
        std::vector<std::pair<Tile*, float>> candidates;
        for (const auto& [tilePtr, rank] : bestTilesInfo.tileRankMap) {
            if (tilePtr != nullptr &&
                (bestTilesInfo.bestTile == nullptr || rank >= bestTilesInfo.bestTileRank - 5.0f)) {
                candidates.emplace_back(tilePtr, rank);
            }
        }

        std::stable_sort(
            candidates.begin(),
            candidates.end(),
            [](const std::pair<Tile*, float>& lhs, const std::pair<Tile*, float>& rhs) {
                return lhs.second > rhs.second;
            });

        for (const auto& [tilePtr, rank] : candidates) {
            (void)rank;
            if (dangerousTiles.find(tilePtr) != dangerousTiles.end() && tilePtr != &unitTile) {
                continue;
            }
            const std::size_t pathSize = movement.getShortestPath(*tilePtr).size();
            if (pathSize >= 1 && pathSize <= 3) {
                bestCityLocation = tilePtr;
                break;
            }
        }
    }

    // Still haven't found a site within 3 turns; head to the best tile if within 8 turns
    if (bestCityLocation == nullptr && bestTilesInfo.bestTile != nullptr) {
        const std::size_t pathSize = movement.getShortestPath(*bestTilesInfo.bestTile).size();
        if (pathSize >= 1 && pathSize <= 8) {
            bestCityLocation = bestTilesInfo.bestTile;
        }
    }

    // No usable city location - try to move towards the frontier, explore, or wander
    auto headTowardsFrontierOrExplore = [&]() {
        const int frontierRingDistance = ruleset.modOptions.constants.minimalCityDistance + 1;
        auto getFrontierScore = [&](const City& city) -> int {
            int frontierScore = 0;
            for (Tile* tile : city.getCenterTile().getTilesAtDistance(frontierRingDistance)) {
                if (tile != nullptr && tile->isExplored(civ) &&
                    canInvokeUnitAction(unit, UnitActionType::FoundCity, *tile)) {
                    ++frontierScore;
                }
            }
            return frontierScore;
        };

        City* frontierCity = nullptr;
        int bestFrontierScore = std::numeric_limits<int>::min();
        for (const auto& cityPtr : civ.cities) {
            if (!cityPtr) {
                continue;
            }
            const int score = getFrontierScore(*cityPtr);
            if (frontierCity == nullptr || score > bestFrontierScore) {
                bestFrontierScore = score;
                frontierCity = cityPtr.get();
            }
        }

        if (frontierCity != nullptr && bestFrontierScore > 0 &&
            movement.canReach(frontierCity->getCenterTile())) {
            movement.headTowards(frontierCity->getCenterTile());
        }
        if (UnitAutomation::tryExplore(unit, cache)) {
            return; // Try to find new areas
        }
        UnitAutomation::wander(unit, false, dangerousTiles); // Go around aimlessly
    };

    if (bestCityLocation == nullptr) {
        headTowardsFrontierOrExplore();
        return;
    }

    if (!canInvokeUnitAction(unit, UnitActionType::FoundCity, *bestCityLocation)) {
        // Tile ranking only uses what the civ knows, so the tile can be too close to an
        // undiscovered city or territory; explore to reveal it.
        if (unit.hasMovement()) {
            headTowardsFrontierOrExplore();
        }
        return;
    }

    if (&unit.getTile() == bestCityLocation) {
        UnitActions::invokeUnitAction(unit, UnitActionType::FoundCity);
        return;
    }
    if (CivilianUnitAutomation::tryRunAwayIfNeccessary(unit, cache)) {
        return;
    }
    movement.headTowards(*bestCityLocation);
    if (&unit.getTile() == bestCityLocation && unit.hasMovement()) {
        UnitActions::invokeUnitAction(unit, UnitActionType::FoundCity);
    }
}

bool SpecificUnitAutomation::automateImprovementPlacer(MapUnit& unit) {
    const std::vector<const Unique*> improvementBuildingUniques =
        unit.getMatchingUniques(UniqueType::ConstructImprovementInstantly);
    if (improvementBuildingUniques.empty() || improvementBuildingUniques.front() == nullptr ||
        improvementBuildingUniques.front()->params.empty()) {
        return false;
    }

    Civilization& civ = unit.getCiv();
    const Ruleset* rulesetPtr = unit.getTile().ruleset;
    if (rulesetPtr == nullptr && civ.gameInfo != nullptr) {
        rulesetPtr = &civ.gameInfo->ruleset;
    }
    if (rulesetPtr == nullptr) {
        return false;
    }
    const Ruleset& ruleset = *rulesetPtr;

    const std::string& improvementName = improvementBuildingUniques.front()->params[0];
    const TileImprovement* improvement = ruleset.tileImprovements.getPtr(improvementName);
    if (improvement == nullptr) {
        return false;
    }

    Stat relatedStat = Stat::Culture;
    bool hasAnyStat = false;
    float maxStatVal = -std::numeric_limits<float>::infinity();
    for (const auto& [statKey, statVal] : *improvement) {
        if (!hasAnyStat || statVal > maxStatVal) {
            hasAnyStat = true;
            maxStatVal = statVal;
            relatedStat = statKey;
        }
    }

    std::vector<City*> citiesByStatBoost = civ.getCityPointers();
    std::stable_sort(
        citiesByStatBoost.begin(),
        citiesByStatBoost.end(),
        [relatedStat](const City* lhs, const City* rhs) {
            return lhs->cityStats.statPercentBonusTree.totalStats()[relatedStat] >
                   rhs->cityStats.statPercentBonusTree.totalStats()[relatedStat];
        });

    double terrainRankSum = 0.0;
    int landTerrainCount = 0;
    for (const auto& [terrainName, terrain] : ruleset.terrains) {
        (void)terrainName;
        if (terrain.type == TerrainType::Land) {
            terrainRankSum += static_cast<double>(Automation::rankStatsValue(terrain, civ));
            ++landTerrainCount;
        }
    }
    const double averageTerrainStatsValue =
        (landTerrainCount > 0) ? (terrainRankSum / static_cast<double>(landTerrainCount))
                               : std::numeric_limits<double>::quiet_NaN();

    const bool isGreatImprovement = improvement->hasUnique(UniqueType::GreatImprovement);
    UnitMovement& movement = getUnitMovement(unit);

    for (City* city : citiesByStatBoost) {
        if (city == nullptr) {
            continue;
        }

        std::vector<Tile*> applicableTiles;
        for (Tile* tile : city->getWorkableTiles()) {
            if (tile == nullptr || !tile->isExplored(civ)) {
                continue;
            }
            if (!tile->isLand || tile->isCityCenter()) {
                continue;
            }
            const TileResource* viewableRes = getViewableResource(*tile, civ);
            if (viewableRes != nullptr && !viewableRes->isImprovedBy(improvementName)) {
                continue;
            }
            if (&unit.getTile() != tile && !movement.canMoveTo(*tile)) {
                continue;
            }
            // Okay to replace regular improvements by great improvements, but not vice versa
            if (tile->improvement.has_value()) {
                const TileImprovement* existingImp =
                    ruleset.tileImprovements.getPtr(*tile->improvement);
                if (existingImp != nullptr && existingImp->hasUnique(UniqueType::GreatImprovement)) {
                    continue;
                }
            }
            const GameContext tileUnitContext(GameContext::Params{
                .civInfo = &civ,
                .unit = &unit,
                .tile = tile});
            if (!tile->improvementFunctions.canBuildImprovement(*improvement, tileUnitContext)) {
                continue;
            }
            if (isGreatImprovement &&
                !(static_cast<double>(Automation::rankStatsValue(tile->getBaseTerrain(), civ)) >
                  averageTerrainStatsValue)) {
                continue;
            }
            applicableTiles.push_back(tile);
        }

        if (applicableTiles.empty()) {
            continue;
        }

        const std::vector<Tile*> pathToCity = movement.getShortestPath(city->getCenterTile());
        if (pathToCity.empty()) {
            continue;
        }
        if (pathToCity.size() > 2 && unit.getTile().getCity() != city) {
            // Radius 5 is an approximation for relative safety and simplicity
            bool enemyUnitsNearby = false;
            for (const Tile* tileNearby : unit.getTile().getTilesInDistance(5)) {
                if (tileNearby == nullptr || !tileNearby->isExplored(civ)) {
                    continue;
                }
                for (const MapUnit* unitOnTileNearby : getVisibleUnits(*tileNearby, civ)) {
                    if (unitOnTileNearby->isMilitary() &&
                        unitOnTileNearby->getCiv().isAtWarWith(civ)) {
                        enemyUnitsNearby = true;
                        break;
                    }
                }
                if (enemyUnitsNearby) {
                    break;
                }
            }
            // Don't move until accompanied by a military unit if enemies are nearby
            if (getVisibleMilitaryUnit(unit.getTile(), civ) == nullptr && enemyUnitsNearby) {
                return true;
            }
            movement.headTowards(city->getCenterTile());
            return true;
        }

        // We're pretty close, start looking!
        std::stable_sort(
            applicableTiles.begin(),
            applicableTiles.end(),
            [&civ](const Tile* lhs, const Tile* rhs) {
                return Automation::rankTile(*lhs, civ) > Automation::rankTile(*rhs, civ);
            });

        Tile* chosenTile = nullptr;
        for (Tile* candidate : applicableTiles) {
            if (movement.canReach(*candidate)) {
                chosenTile = candidate;
                break;
            }
        }
        if (chosenTile == nullptr) {
            continue; // Try another city
        }

        Tile* unitTileBeforeMovement = &unit.getTile();
        movement.headTowards(*chosenTile);
        if (&unit.getTile() == chosenTile) {
            if (chosenTile->improvementIsPillaged || chosenTile->roadIsPillaged) {
                UnitActions::invokeUnitAction(unit, UnitActionType::Repair);
            } else {
                UnitActions::invokeUnitAction(unit, UnitActionType::CreateImprovement);
            }
            return true;
        }
        return unitTileBeforeMovement != &unit.getTile();
    }

    // No city needs this improvement
    return false;
}

bool SpecificUnitAutomation::conductTradeMission(MapUnit& unit) {
    if (UnitActions::invokeUnitAction(unit, UnitActionType::ConductTradeMission)) {
        return true;
    }

    const Civilization& civ = unit.getCiv();
    const Tile& unitTile = unit.getTile();

    std::vector<Tile*> relevantTiles;
    for (Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr || !otherCiv->isCityState || otherCiv->isAtWarWith(civ)) {
            continue;
        }
        City* firstExploredCity = nullptr;
        for (const auto& cityPtr : otherCiv->cities) {
            if (cityPtr && cityPtr->getCenterTile().isExplored(civ)) {
                firstExploredCity = cityPtr.get();
                break;
            }
        }
        if (firstExploredCity == nullptr) {
            continue;
        }
        for (Tile* tile : firstExploredCity->getTiles()) {
            if (tile != nullptr && tile->isExplored(civ)) {
                relevantTiles.push_back(tile);
            }
        }
    }

    std::stable_sort(
        relevantTiles.begin(),
        relevantTiles.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return unitTile.aerialDistanceTo(*lhs) < unitTile.aerialDistanceTo(*rhs);
        });

    UnitMovement& movement = getUnitMovement(unit);
    Tile* closestCityStateTile = nullptr;
    for (Tile* tile : relevantTiles) {
        if (!movement.canPassThrough(*tile)) {
            continue;
        }
        const std::vector<Tile*> path = movement.getShortestPath(*tile);
        // 0 is unreachable, 10 is too far away
        if (path.size() >= 1 && path.size() <= 10) {
            closestCityStateTile = tile;
            break;
        }
    }

    if (closestCityStateTile == nullptr) {
        return false;
    }

    movement.headTowards(*closestCityStateTile);
    return &unitTile != &unit.getTile();
}

bool SpecificUnitAutomation::speedupWonderConstruction(MapUnit& unit) {
    Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);

    City* nearbyCityWithAvailableWonders = nullptr;
    std::size_t bestPathSize = std::numeric_limits<std::size_t>::max();

    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        City& city = *cityPtr;
        // Don't speed up construction in small cities (risk of failing to finish the wonder)
        if (city.population.population < 3) {
            continue;
        }
        Tile& centerTile = city.getCenterTile();
        if (!movement.canMoveTo(centerTile) && &unit.getTile() != &centerTile) {
            continue;
        }
        if (getWonderThatWouldBenefitFromBeingSpedUp(city) == nullptr) {
            continue;
        }
        const std::vector<Tile*> path = movement.getShortestPath(centerTile);
        if (!path.empty() && path.size() <= 5 && path.size() < bestPathSize) {
            bestPathSize = path.size();
            nearbyCityWithAvailableWonders = &city;
        }
    }

    if (nearbyCityWithAvailableWonders == nullptr) {
        return false;
    }

    if (&unit.getTile() == &nearbyCityWithAvailableWonders->getCenterTile()) {
        const Building* wonderToHurry =
            getWonderThatWouldBenefitFromBeingSpedUp(*nearbyCityWithAvailableWonders);
        if (wonderToHurry != nullptr) {
            nearbyCityWithAvailableWonders->cityConstructions.addToQueue(*wonderToHurry, true);
        }
        return UnitActions::invokeUnitAction(unit, UnitActionType::HurryBuilding) ||
               UnitActions::invokeUnitAction(unit, UnitActionType::HurryWonder);
    }

    // Walk towards the city
    Tile* tileBeforeMoving = &unit.getTile();
    movement.headTowards(nearbyCityWithAvailableWonders->getCenterTile());
    return tileBeforeMoving != &unit.getTile();
}

const Building* SpecificUnitAutomation::getWonderThatWouldBenefitFromBeingSpedUp(
    const City& city) {
    const CityConstructions& constructions = city.cityConstructions;
    const Building* bestWonder = nullptr;
    int bestNegativeRemainingWork = std::numeric_limits<int>::max();

    for (const Building* building : constructions.getBuildableBuildings()) {
        if (building == nullptr) {
            continue;
        }
        if (building->type() != Building::BuildingType::Wonder ||
            building->hasUnique(UniqueType::CannotBeHurried) ||
            constructions.turnsToConstruction(building->name) < 5) {
            continue;
        }
        const int negRemaining = -constructions.getRemainingWork(building->name);
        if (bestWonder == nullptr || negRemaining < bestNegativeRemainingWork) {
            bestNegativeRemainingWork = negRemaining;
            bestWonder = building;
        }
    }

    return bestWonder;
}

void SpecificUnitAutomation::automateAddInCapital(MapUnit& unit) {
    City* capital = nullptr;
    for (const auto& cityPtr : unit.getCiv().cities) {
        if (cityPtr && cityPtr->isCapital()) {
            capital = cityPtr.get();
            break;
        }
    }
    if (capital == nullptr) {
        return; // Safeguard
    }

    Tile& capitalTile = capital->getCenterTile();
    UnitMovement& movement = getUnitMovement(unit);

    if (movement.canReach(capitalTile)) {
        movement.headTowards(capitalTile);
    }
    if (movement.canUnitSwapTo(capitalTile)) {
        movement.swapMoveToTile(capitalTile);
    }
    if (&unit.getTile() == &capitalTile) {
        UnitActions::invokeUnitAction(unit, UnitActionType::AddInCapital);
    }
}

} // namespace unciv::logic::automation::unit
