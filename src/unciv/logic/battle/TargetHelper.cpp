#include "unciv/logic/battle/TargetHelper.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/Nuke.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using civilization::PopupAlert;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::TechManager;
using civilization::managers::quests::QuestManager;
using map::mapunit::MapUnit;
using map::mapunit::movement::PathsToTilesWithinTurn;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;

void invokeTimed(std::string_view spanName, const std::function<void()>& body) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.timeThis) {
        unitHooks.timeThis(spanName, body);
        return;
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.timeThis) {
        moveHooks.timeThis(spanName, body);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.timeThis) {
        cityHooks.timeThis(spanName, body);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    body();
}

/** Exact Java/Kotlin `Float.compareTo` ordering (strict weak ordering including NaN). */
bool floatLessThanKotlin(float a, float b) noexcept {
    if (std::isnan(a)) {
        return false;
    }
    if (std::isnan(b)) {
        return true;
    }
    return a < b;
}

bool resolveCivViewableTilesContains(const Civilization& civ, const Tile& tile) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.civViewableTilesContains) {
        return hooks.civViewableTilesContains(civ, tile);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.civViewableTilesContains) {
        return bHooks.civViewableTilesContains(civ, tile);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.civViewableTilesContains) {
        return unitHooks.civViewableTilesContains(civ, tile);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civViewableTilesContains) {
        return tileHooks.civViewableTilesContains(civ, tile);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks();
        moveHooks.civViewableTilesContains) {
        return moveHooks.civViewableTilesContains(civ, tile);
    }
    return false;
}

bool resolveIsCivAtWarWith(const Civilization& civ, const Civilization& other) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAtWarWith) {
        return cityHooks.isCivAtWarWith(civ, other);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivAtWarWith) {
        return diploHooks.isCivAtWarWith(civ, other);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, other);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.isCivAtWarWith) {
        return moveHooks.isCivAtWarWith(civ, other);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.isCivAtWarWith) {
        return questHooks.isCivAtWarWith(civ, other);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCivAtWarWith) {
        return popupHooks.isCivAtWarWith(civ, other);
    }
    return false;
}

bool resolveCivTechUnitsCanEmbark(const Civilization& civ) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.civTechUnitsCanEmbark) {
        return hooks.civTechUnitsCanEmbark(civ);
    }
    if (hooks.getCivTechManager) {
        if (const TechManager* tech = hooks.getCivTechManager(civ)) {
            return tech->unitsCanEmbark;
        }
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.civTechUnitsCanEmbark) {
        return moveHooks.civTechUnitsCanEmbark(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivTechManagerConst) {
        if (const TechManager* tech = diploHooks.getCivTechManagerConst(civ)) {
            return tech->unitsCanEmbark;
        }
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivTechManager) {
        if (const TechManager* tech = questHooks.getCivTechManager(civ)) {
            return tech->unitsCanEmbark;
        }
    }
    return false;
}

bool canEscortAlsoMoveIntoTile(MapUnit& escortingUnit, Tile& reachableTile) {
    if (UnitMovement* impl = escortingUnit.movement.getImpl()) {
        if (!impl->canReachInCurrentTurn(reachableTile)) {
            return false;
        }
        const PathsToTilesWithinTurn escortDistances = impl->getDistanceToTiles();
        const auto* entry = escortDistances.getPtr(&reachableTile);
        return entry != nullptr &&
               escortingUnit.currentMovement - entry->totalMovement > 0.0f;
    }

    UnitMovement localMovement(escortingUnit);
    if (!localMovement.canReachInCurrentTurn(reachableTile)) {
        return false;
    }
    const PathsToTilesWithinTurn escortDistances = localMovement.getDistanceToTiles();
    const auto* entry = escortDistances.getPtr(&reachableTile);
    return entry != nullptr &&
           escortingUnit.currentMovement - entry->totalMovement > 0.0f;
}

} // namespace

std::vector<AttackableTile> TargetHelper::getAttackableEnemies(
    MapUnit& unit,
    const PathsToTilesWithinTurn& unitDistanceToTiles,
    const std::vector<Tile*>* tilesToCheck,
    bool stayOnTile) {
    std::vector<AttackableTile> attackableTiles;

    invokeTimed("getAttackableEnemies", [&]() {
        const int rangeOfAttack = unit.getRange();
        const bool unitMustBeSetUp = unit.hasUnique(UniqueType::MustSetUp);

        std::vector<std::pair<Tile*, float>> tilesToAttackFrom;
        if (stayOnTile || unit.getBaseUnit().isAirUnit()) {
            tilesToAttackFrom.emplace_back(&unit.getTile(), unit.currentMovement);
        } else {
            tilesToAttackFrom =
                getTilesToAttackFromWhenUnitMoves(unitDistanceToTiles, unitMustBeSetUp, unit);
        }

        std::unordered_set<const Tile*> tilesWithEnemies;
        std::unordered_set<const Tile*> tilesWithoutEnemies;

        for (const auto& [reachableTile, movementLeft] : tilesToAttackFrom) {
            if (reachableTile == nullptr) {
                continue;
            }
            // If we are a melee unit that is escorting, we only want to be able to attack from this
            // tile if the escorted unit can also move into the tile we are attacking if we kill the enemy unit.
            if (unit.getBaseUnit().isMelee() && unit.isEscorting()) {
                MapUnit* escortingUnit = unit.getOtherEscortUnit();
                if (escortingUnit == nullptr ||
                    !canEscortAlsoMoveIntoTile(*escortingUnit, *reachableTile)) {
                    continue;
                }
            }

            // Nukes ignore line of sight when checking range, and don't require a visible enemy on the target tile.
            std::vector<Tile*> tilesInAttackRange;
            if (unit.getBaseUnit().isMelee()) {
                tilesInAttackRange = reachableTile->neighbors();
            } else if (unit.getBaseUnit().isAirUnit() ||
                       unit.isNuclearWeapon() ||
                       unit.hasUnique(UniqueType::IndirectFire, true)) {
                tilesInAttackRange = reachableTile->getTilesInDistance(rangeOfAttack);
            } else if (reachableTile->tileMap != nullptr) {
                tilesInAttackRange = reachableTile->tileMap->getViewableTiles(
                    reachableTile->position, rangeOfAttack, true);
            }

            for (Tile* tile : tilesInAttackRange) {
                if (tile == nullptr) {
                    continue;
                }
                // Since military units can technically enter tiles with enemy civilians,
                // some try to move to the tile and then attack the unit it contains, which is silly.
                if (tile == reachableTile) {
                    continue;
                }

                if (unit.isNuclearWeapon()) {
                    if (Nuke::mayUseNuke(MapUnitCombatant(unit), *tile)) {
                        attackableTiles.emplace_back(
                            reachableTile,
                            tile,
                            movementLeft,
                            Battle::getMapCombatantOfTile(*tile));
                    }
                } else if (tilesWithEnemies.contains(tile)) {
                    attackableTiles.emplace_back(
                        reachableTile,
                        tile,
                        movementLeft,
                        Battle::getMapCombatantOfTile(*tile));
                } else if (tilesWithoutEnemies.contains(tile)) {
                    continue; // avoid checking the same empty tile multiple times
                } else if (tileContainsAttackableEnemy(unit, *tile, tilesToCheck) ||
                           unit.isPreparingAirSweep()) {
                    tilesWithEnemies.insert(tile);
                    attackableTiles.emplace_back(
                        reachableTile,
                        tile,
                        movementLeft,
                        Battle::getMapCombatantOfTile(*tile));
                } else {
                    tilesWithoutEnemies.insert(tile);
                }
            }
        }
    });

    return attackableTiles;
}

std::vector<std::pair<Tile*, float>> TargetHelper::getTilesToAttackFromWhenUnitMoves(
    const PathsToTilesWithinTurn& unitDistanceToTiles,
    bool unitMustBeSetUp,
    const MapUnit& unit) {
    std::vector<std::pair<Tile*, UnitMovement::ParentTileAndTotalMovement>> sortedEntries;
    sortedEntries.reserve(unitDistanceToTiles.size());
    for (const auto& [tilePtr, distance] : unitDistanceToTiles) {
        sortedEntries.emplace_back(tilePtr, distance);
    }

    std::stable_sort(
        sortedEntries.begin(),
        sortedEntries.end(),
        [](const auto& a, const auto& b) {
            return floatLessThanKotlin(a.second.totalMovement, b.second.totalMovement);
        });

    std::vector<std::pair<Tile*, float>> result;
    result.reserve(sortedEntries.size());
    const Tile& unitTile = unit.getTile();

    for (const auto& [tile, distance] : sortedEntries) {
        if (tile == nullptr) {
            continue;
        }
        const int movementPointsToExpendAfterMovement = unitMustBeSetUp ? 1 : 0;
        const int movementPointsToExpendHere =
            (unitMustBeSetUp && !unit.isSetUpForSiege()) ? 1 : 0;
        const int movementPointsToExpendBeforeAttack =
            (tile == unit.currentTile) ? movementPointsToExpendHere
                                       : movementPointsToExpendAfterMovement;
        const float movementLeft = unit.currentMovement - distance.totalMovement -
                                   static_cast<float>(movementPointsToExpendBeforeAttack);
        // Still got leftover movement points after all that, to attack.
        if (movementLeft <= Constants::minimumMovementEpsilon) {
            continue;
        }
        if (tile == &unitTile || unit.movement.canMoveTo(*tile)) {
            result.emplace_back(tile, movementLeft);
        }
    }

    return result;
}

bool TargetHelper::tileContainsAttackableEnemy(
    MapUnit& unit,
    Tile& tile,
    const std::vector<Tile*>* tilesToCheck) {
    bool isTileChecked = false;
    if (tilesToCheck != nullptr) {
        isTileChecked = std::find(tilesToCheck->begin(), tilesToCheck->end(), &tile) !=
                        tilesToCheck->end();
    } else {
        isTileChecked = resolveCivViewableTilesContains(unit.getCiv(), tile);
    }

    if (!isTileChecked || !containsAttackableEnemy(tile, MapUnitCombatant(unit))) {
        return false;
    }

    const std::shared_ptr<ICombatant> mapCombatant = Battle::getMapCombatantOfTile(tile);
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(mapCombatant.get());
    return !unit.getBaseUnit().isMelee() ||
           unitCombatant == nullptr ||
           !unitCombatant->getUnit().isCivilian() ||
           unit.movement.canPassThrough(tile);
}

bool TargetHelper::containsAttackableEnemy(const Tile& tile, const ICombatant& combatant) {
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&combatant);

    if (unitCombatant != nullptr &&
        unitCombatant->getUnit().isEmbarked() &&
        !unitCombatant->hasUnique(UniqueType::AttackOnSea)) {
        // Can't attack water units while embarked, only land.
        if (tile.isWater || unitCombatant->isRanged()) {
            return false;
        }
    }

    const std::shared_ptr<ICombatant> tileCombatant = Battle::getMapCombatantOfTile(tile);
    if (!tileCombatant) {
        return false;
    }
    if (&tileCombatant->getCivInfo() == &combatant.getCivInfo()) {
        return false;
    }
    // If the user automates units, one may capture the city before the user had a chance to
    // decide what to do with it, and then the next unit should not attack that city.
    if (const auto* cityCombatant = dynamic_cast<const CityCombatant*>(tileCombatant.get());
        cityCombatant != nullptr && cityCombatant->getCity().hasJustBeenConquered) {
        return false;
    }
    if (!resolveIsCivAtWarWith(combatant.getCivInfo(), tileCombatant->getCivInfo())) {
        return false;
    }

    if (unitCombatant != nullptr &&
        unitCombatant->isLandUnit() &&
        unitCombatant->isMelee() &&
        tile.isWater &&
        !resolveCivTechUnitsCanEmbark(combatant.getCivInfo()) &&
        !unitCombatant->getUnit().cache.canMoveOnWater) {
        return false;
    }

    if (unitCombatant != nullptr) {
        const GameContext gameContext(GameContext::Params{
            .unit = &unitCombatant->getUnit(),
            .tile = const_cast<Tile*>(&tile),
            .ourCombatant = const_cast<MapUnitCombatant*>(unitCombatant),
            .theirCombatant = tileCombatant.get(),
            .combatAction = CombatAction::Attack
        });

        if (unitCombatant->hasUnique(UniqueType::CannotAttack, gameContext)) {
            return false;
        }

        const auto onlyAttackUnits = unitCombatant->getUnit().getMatchingUniques(
            UniqueType::CanOnlyAttackUnits, gameContext);
        if (!onlyAttackUnits.empty()) {
            const bool anyMatch = std::any_of(
                onlyAttackUnits.begin(),
                onlyAttackUnits.end(),
                [&tileCombatant](const Unique* unique) {
                    return unique != nullptr &&
                           !unique->params.empty() &&
                           tileCombatant->matchesFilter(unique->params[0]);
                });
            if (!anyMatch) {
                return false;
            }
        }

        const auto onlyAttackTiles = unitCombatant->getUnit().getMatchingUniques(
            UniqueType::CanOnlyAttackTiles, gameContext);
        if (!onlyAttackTiles.empty()) {
            const bool anyMatch = std::any_of(
                onlyAttackTiles.begin(),
                onlyAttackTiles.end(),
                [&tile, &combatant](const Unique* unique) {
                    return unique != nullptr &&
                           !unique->params.empty() &&
                           tile.matchesFilter(unique->params[0], &combatant.getCivInfo());
                });
            if (!anyMatch) {
                return false;
            }
        }
    }

    // Only units with the right unique can view submarines (or other invisible units)
    // from more than one tile away. Garrisoned invisible units can be attacked by anyone,
    // as else the city will be invincible.
    if (!tile.isCityCenter()) {
        return tileCombatant->isVisibleTo(combatant.getCivInfo());
    }

    return true;
}

std::vector<Tile*> TargetHelper::getBombardableTiles(City& city) {
    if (city.civ == nullptr) {
        return {};
    }
    const CityCombatant cityCombatant(city);
    std::vector<Tile*> result;
    for (Tile* tile : city.getCenterTile().getTilesInDistance(city.getBombardRange())) {
        if (tile != nullptr &&
            tile->isVisible(*city.civ) &&
            containsAttackableEnemy(*tile, cityCombatant)) {
            result.push_back(tile);
        }
    }
    return result;
}

} // namespace unciv::logic::battle
