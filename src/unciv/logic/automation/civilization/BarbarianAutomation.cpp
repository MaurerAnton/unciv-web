#include "unciv/logic/automation/civilization/BarbarianAutomation.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/BarbarianManager.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BarbarianAutomation::RuntimeHooks& hooksSlot() {
    static BarbarianAutomation::RuntimeHooks hooks;
    return hooks;
}

BarbarianAutomation::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

map::mapunit::movement::PathsToTilesWithinTurn getUnitDistanceToTiles(
    map::mapunit::MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return impl->getDistanceToTiles();
    }
    map::mapunit::movement::UnitMovement fallbackMovement(unit);
    return fallbackMovement.getDistanceToTiles();
}

bool isUnitVisibleToCiv(const map::mapunit::MapUnit& unit,
                        const logic::civilization::Civilization& viewer) {
    return utils::DebugUtils::VISIBLE_MAP || unit.isVisibleTo(viewer);
}

// --- Built-in 1:1 fallbacks mirroring BattleHelper.kt & UnitAutomation.kt ---

int getCityAttackValueDefault(map::mapunit::MapUnit& attacker, logic::city::City& city) {
    using models::ruleset::unique::UniqueType;

    battle::MapUnitCombatant attackerCombatant(attacker);
    battle::CityCombatant cityCombatant(city);
    const auto& baseUnit = attacker.getBaseUnit();

    const bool canCaptureCity =
        baseUnit.isMelee() && !attacker.hasUnique(UniqueType::CannotCaptureCities);
    if (city.health == 1) {
        return canCaptureCity ? 10000 : 0;
    }

    if (canCaptureCity &&
        city.health <=
            std::max(battle::BattleDamage::calculateDamageToDefender(attackerCombatant,
                                                                     cityCombatant),
                     1)) {
        return 10000;
    }

    const auto& attackerCiv = attacker.getCiv();

    if (baseUnit.isMelee()) {
        const int battleDamage =
            battle::BattleDamage::calculateDamageToAttacker(attackerCombatant, cityCombatant);
        if (attacker.health - battleDamage * 2 <= 0 &&
            !attacker.hasUnique(UniqueType::SelfDestructs)) {
            int friendlyUnitsAroundCity = 0;
            for (const map::tile::Tile* t : city.getCenterTile().getTilesInDistance(3)) {
                if (t == nullptr || !t->isExplored(attackerCiv)) {
                    continue;
                }
                if (t->militaryUnit != nullptr &&
                    isUnitVisibleToCiv(*t->militaryUnit, attackerCiv) &&
                    t->militaryUnit->civ == &attackerCiv) {
                    ++friendlyUnitsAroundCity;
                }
            }
            if (friendlyUnitsAroundCity == 0) {
                return 0;
            }
            if (friendlyUnitsAroundCity < 5) {
                const double attackerHealthModifier =
                    1.0 + 1.0 / static_cast<double>(friendlyUnitsAroundCity);
                if (static_cast<double>(attacker.health) -
                        static_cast<double>(battleDamage) * attackerHealthModifier <=
                    0.0) {
                    return 0;
                }
            }
        }
    }

    int attackValue = 100;
    if (baseUnit.isProbablySiegeUnit()) {
        attackValue += 100;
    } else if (baseUnit.isRanged()) {
        attackValue += 10;
    }
    attackValue -= (city.health - 60) / 2;

    const auto* defendingCityCiv = city.civ;
    for (const map::tile::Tile* t : city.getCenterTile().getTilesInDistance(2)) {
        if (t == nullptr || !t->isExplored(attackerCiv) || t->militaryUnit == nullptr ||
            !isUnitVisibleToCiv(*t->militaryUnit, attackerCiv)) {
            continue;
        }
        const auto* unitCiv = t->militaryUnit->civ;
        if (unitCiv == nullptr) {
            continue;
        }
        if (unitCiv->isAtWarWith(attackerCiv)) {
            attackValue -= 5;
        }
        if (defendingCityCiv != nullptr && unitCiv->isAtWarWith(*defendingCityCiv)) {
            attackValue += 15;
        }
    }

    return attackValue;
}

int getUnitAttackValueDefault(
    map::mapunit::MapUnit& attacker,
    const battle::AttackableTile& attackTile,
    const map::mapunit::movement::PathsToTilesWithinTurn& distanceToTiles) {
    using models::ruleset::unique::UniqueType;

    int attackValue = std::numeric_limits<int>::min();
    const auto& tileToAttack = attackTile.getTileToAttack();
    const auto& attackerCiv = attacker.getCiv();
    auto* militaryUnit = (tileToAttack.militaryUnit != nullptr &&
                          isUnitVisibleToCiv(*tileToAttack.militaryUnit, attackerCiv))
                             ? tileToAttack.militaryUnit.get()
                             : nullptr;
    auto* civilianUnit = (tileToAttack.civilianUnit != nullptr &&
                          isUnitVisibleToCiv(*tileToAttack.civilianUnit, attackerCiv))
                             ? tileToAttack.civilianUnit.get()
                             : nullptr;

    battle::MapUnitCombatant attackerCombatant(attacker);
    if (militaryUnit != nullptr) {
        battle::MapUnitCombatant defenderCombatant(*militaryUnit);
        attackValue =
            200 - militaryUnit->health +
            battle::BattleDamage::calculateDamageToDefender(attackerCombatant, defenderCombatant);
    } else if (civilianUnit != nullptr) {
        attackValue = 50;
        if (attacker.getBaseUnit().isMelee() || distanceToTiles.containsKey(tileToAttack)) {
            if (civilianUnit->getBaseUnit().isGreatPerson()) {
                attackValue += 150;
            }
            if (civilianUnit->hasUnique(
                    UniqueType::FoundCity,
                    models::ruleset::unique::GameContext::ignoreConditionalsContext())) {
                attackValue += 60;
            }
        } else if (attacker.getBaseUnit().isRanged() &&
                   !civilianUnit->hasUnique(UniqueType::Uncapturable)) {
            return 10; // Don't shoot civilians that we can capture
        }
    }

    attackValue += static_cast<int>(attackTile.movementLeftAfterMovingToAttackTile * 5.0f);
    return attackValue;
}

std::optional<battle::AttackableTile> chooseAttackTargetDefault(
    map::mapunit::MapUnit& unit,
    const std::vector<battle::AttackableTile>& attackableEnemies,
    const map::mapunit::movement::PathsToTilesWithinTurn& distanceToTiles) {
    int highestAttackValue = 0;
    std::optional<battle::AttackableTile> bestTile;
    for (const auto& enemy : attackableEnemies) {
        if (enemy.tileToAttack == nullptr) {
            continue;
        }
        int tempAttackValue = 0;
        if (enemy.tileToAttack->isCityCenter() && enemy.tileToAttack->getCity() != nullptr) {
            tempAttackValue = getCityAttackValueDefault(unit, *enemy.tileToAttack->getCity());
        } else {
            tempAttackValue = getUnitAttackValueDefault(unit, enemy, distanceToTiles);
        }
        if (tempAttackValue > highestAttackValue) {
            highestAttackValue = tempAttackValue;
            bestTile = enemy;
        }
    }
    return (highestAttackValue > 30) ? bestTile : std::nullopt;
}

bool tryAttackNearbyEnemyDefault(map::mapunit::MapUnit& unit, bool stayOnTile) {
    using models::ruleset::unique::UniqueType;

    if (unit.hasUnique(UniqueType::CannotAttack)) {
        return false;
    }
    const auto distanceToTiles = getUnitDistanceToTiles(unit);
    const auto& baseUnit = unit.getBaseUnit();
    const bool mustAttackFromLand =
        baseUnit.isMelee() && baseUnit.isLandUnit() &&
        !unit.hasUnique(UniqueType::CanMoveOnWater) &&
        !unit.hasUnique(UniqueType::AttackAcrossCoast);

    const auto allAttackable =
        battle::TargetHelper::getAttackableEnemies(unit, distanceToTiles, nullptr, stayOnTile);
    battle::MapUnitCombatant attackerCombatant(unit);

    std::vector<battle::AttackableTile> filteredEnemies;
    for (const auto& candidate : allAttackable) {
        if (candidate.tileToAttackFrom == nullptr || candidate.tileToAttack == nullptr) {
            continue;
        }
        if (mustAttackFromLand && !candidate.tileToAttackFrom->isLand) {
            continue;
        }
        auto defender = battle::Battle::getMapCombatantOfTile(*candidate.tileToAttack);
        const bool safeOrSelfDestruct =
            unit.hasUnique(UniqueType::SelfDestructs) ||
            (defender != nullptr &&
             battle::BattleDamage::calculateDamageToAttacker(attackerCombatant, *defender) <
                 unit.health &&
             unit.getDamageFromTerrain(*candidate.tileToAttackFrom) <= 0);
        if (safeOrSelfDestruct) {
            filteredEnemies.push_back(candidate);
        }
    }

    const auto enemyTileToAttack =
        chooseAttackTargetDefault(unit, filteredEnemies, distanceToTiles);
    if (enemyTileToAttack.has_value() && enemyTileToAttack->tileToAttack != nullptr) {
        auto& tileToAttack = *enemyTileToAttack->tileToAttack;
        if (tileToAttack.militaryUnit == nullptr && baseUnit.isRanged() &&
            unit.movement.canMoveTo(tileToAttack) && distanceToTiles.containsKey(tileToAttack)) {
            unit.movement.moveToTile(tileToAttack);
        } else {
            if (battle::Battle::movePreparingAttack(attackerCombatant, *enemyTileToAttack, true)) {
                battle::Battle::attackOrNuke(attackerCombatant, *enemyTileToAttack);
            }
        }
    }
    return !unit.hasMovement();
}

bool tryDisembarkUnitToAttackPositionDefault(map::mapunit::MapUnit& unit) {
    const auto& baseUnit = unit.getBaseUnit();
    if (!baseUnit.isMelee() || !baseUnit.isLandUnit() || !unit.isEmbarked()) {
        return false;
    }

    const auto distanceToTiles = getUnitDistanceToTiles(unit);
    const auto allAttackable =
        battle::TargetHelper::getAttackableEnemies(unit, distanceToTiles, nullptr, false);
    battle::MapUnitCombatant attackerCombatant(unit);

    std::vector<battle::AttackableTile> attackableNextTurn;
    for (const auto& candidate : allAttackable) {
        if (candidate.tileToAttackFrom == nullptr || candidate.tileToAttack == nullptr) {
            continue;
        }
        if (!candidate.tileToAttackFrom->isLand) {
            continue;
        }
        auto defender = battle::Battle::getMapCombatantOfTile(*candidate.tileToAttack);
        if (defender != nullptr &&
            battle::BattleDamage::calculateDamageToAttacker(attackerCombatant, *defender) <
                unit.health) {
            attackableNextTurn.push_back(candidate);
        }
    }

    const auto enemyTile = chooseAttackTargetDefault(unit, attackableNextTurn, distanceToTiles);
    if (enemyTile.has_value() && enemyTile->tileToAttackFrom != nullptr) {
        unit.movement.moveToTile(*enemyTile->tileToAttackFrom);
        return true;
    }
    return false;
}

void wanderDefault(map::mapunit::MapUnit& unit,
                   bool stayInTerritory,
                   const std::unordered_set<const map::tile::Tile*>& tilesToAvoid) {
    if (!unit.hasMovement() || !unit.hasTile() || !unit.hasCiv()) {
        return;
    }
    const auto& unitTile = unit.getTile();
    const auto& civ = unit.getCiv();
    const auto distanceToTiles = getUnitDistanceToTiles(unit);

    std::vector<map::tile::Tile*> reachableTiles;
    for (map::tile::Tile* candidate : unitTile.getTilesAtDistance(1)) {
        if (candidate == nullptr || !candidate->isExplored(civ)) {
            continue;
        }
        if (tilesToAvoid.contains(candidate)) {
            continue;
        }
        if (!unit.movement.canMoveTo(*candidate) || !distanceToTiles.containsKey(*candidate)) {
            continue;
        }
        if (unit.getDamageFromTerrain(*candidate) > 0) {
            continue;
        }
        if (stayInTerritory && candidate->getOwner() != &civ && unitTile.getOwner() == &civ) {
            continue;
        }
        reachableTiles.push_back(candidate);
    }

    auto rng = unit.cache.state.stateBasedRandom("UnitAutomation.wander");
    if (!reachableTiles.empty()) {
        map::tile::Tile* dest = reachableTiles[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(reachableTiles.size())))];
        unit.movement.moveToTile(*dest);
    }
}

bool tryUpgradeUnitDefault(map::mapunit::MapUnit& unit) {
    if (!unit.hasCiv()) {
        return false;
    }
    const auto& civ = unit.getCiv();
    if (civ.isHuman() && UncivGame::isCurrentInitialized() &&
        !UncivGame::current().settings.automatedUnitsCanUpgrade) {
        const auto giHooks = GameInfo::getRuntimeHooks();
        const bool isAutoPlaying = giHooks.isAutoPlaying ? giHooks.isAutoPlaying() : false;
        if (!isAutoPlaying) {
            return false;
        }
    }

    const auto upgrades = unit.upgrade.getUpgradesOfKind(false);
    std::optional<map::mapunit::PossibleUpgrade> bestUpgrade;
    for (const auto& candidate : upgrades) {
        if (candidate.upgradedUnit == nullptr) {
            continue;
        }
        if (candidate.availability != map::mapunit::UpgradeAvailability::Available) {
            continue;
        }
        if (civ.isBarbarian &&
            candidate.upgradedUnit->hasUnique(
                models::ruleset::unique::UniqueType::CannotBeBarbarian)) {
            continue;
        }
        if (!bestUpgrade.has_value() ||
            candidate.upgradedUnit->cost < bestUpgrade->upgradedUnit->cost) {
            bestUpgrade = candidate;
        }
    }
    if (!bestUpgrade.has_value()) {
        return false;
    }

    bool requiresNewResources = false;
    for (const auto& [resName, amount] : bestUpgrade->newResourceRequirements) {
        (void)resName;
        if (amount > 0) {
            requiresNewResources = true;
            break;
        }
    }
    if (requiresNewResources &&
        !Automation::allowSpendingResource(civ, *bestUpgrade->upgradedUnit)) {
        return false;
    }

    if (!unit.upgrade.canPerformUpgrade(*bestUpgrade, false)) {
        return false;
    }
    unit.upgrade.performUpgrade(*bestUpgrade, false);
    return true;
}

bool tryPillageImprovementDefault(map::mapunit::MapUnit& unit, bool onlyPillageToHeal) {
    if (unit.isCivilian() || !unit.hasCiv() || !unit.hasTile()) {
        return false;
    }
    const auto& civ = unit.getCiv();
    const auto distanceToTiles = getUnitDistanceToTiles(unit);

    std::vector<map::tile::Tile*> candidates;
    for (const auto& [tilePtr, moveInfo] : distanceToTiles) {
        if (tilePtr == nullptr || moveInfo.totalMovement >= unit.currentMovement) {
            continue;
        }
        if (!unit.movement.canMoveTo(*tilePtr) ||
            !map::mapunit::actions::UnitActionsPillage::canPillage(unit, *tilePtr)) {
            continue;
        }
        const auto* roadOwner = tilePtr->getRoadOwner();
        const bool canPillageForGoal =
            tilePtr->canPillageTileImprovement() ||
            (!onlyPillageToHeal && tilePtr->canPillageRoad() && roadOwner != nullptr &&
             civ.isAtWarWith(*roadOwner));
        if (canPillageForGoal) {
            candidates.push_back(tilePtr);
        }
    }

    if (candidates.empty()) {
        return false;
    }

    map::tile::Tile* tileToPillage = candidates.front();
    float bestDefensiveBonus = tileToPillage->getDefensiveBonus(false, &unit);
    for (std::size_t i = 1; i < candidates.size(); ++i) {
        const float bonus = candidates[i]->getDefensiveBonus(false, &unit);
        if (bonus > bestDefensiveBonus) {
            bestDefensiveBonus = bonus;
            tileToPillage = candidates[i];
        }
    }

    if (&unit.getTile() != tileToPillage) {
        unit.movement.moveToTile(*tileToPillage);
    }
    if (!unit.hasTile() || &unit.getTile() != tileToPillage) {
        return false;
    }

    return map::mapunit::actions::UnitActions::invokeUnitAction(
        unit, map::mapunit::actions::UnitActionType::Pillage);
}

} // namespace

// --- RuntimeHooks ---

void BarbarianAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

BarbarianAutomation::RuntimeHooks BarbarianAutomation::getRuntimeHooks() {
    return currentHooks();
}

void BarbarianAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

// --- Automation Pipeline ---

void BarbarianAutomation::automate() {
    // Snapshot owning shared_ptrs so units destroyed in combat stay valid for !isDestroyed checks.
    std::vector<std::shared_ptr<map::mapunit::MapUnit>> units;
    for (map::mapunit::MapUnit* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr) {
            auto sp = unit->weak_from_this().lock();
            if (!sp) sp = std::shared_ptr<map::mapunit::MapUnit>(unit, [](map::mapunit::MapUnit*) {});
            units.push_back(std::move(sp));
        }
    }

    // Ranged go first, then melee, and then everyone else
    for (const auto& unit : units) {
        if (unit != nullptr && !unit->isDestroyed && unit->civ == &civInfo && unit->hasTile() &&
            unit->getBaseUnit().isRanged()) {
            automateUnit(*unit);
        }
    }
    for (const auto& unit : units) {
        if (unit != nullptr && !unit->isDestroyed && unit->civ == &civInfo && unit->hasTile() &&
            unit->getBaseUnit().isMelee()) {
            automateUnit(*unit);
        }
    }
    for (const auto& unit : units) {
        if (unit != nullptr && !unit->isDestroyed && unit->civ == &civInfo && unit->hasTile() &&
            !unit->getBaseUnit().isRanged() && !unit->getBaseUnit().isMelee()) {
            automateUnit(*unit);
        }
    }

    // Fix buildup of alerts - to shrink saves and ease debugging
    civInfo.popupAlerts.clear();
}

void BarbarianAutomation::automateUnit(map::mapunit::MapUnit& unit) {
    if (unit.isCivilian()) {
        automateCapturedCivilian(unit);
    } else if (unit.getTile().isBarbarianEncampment()) {
        automateUnitOnEncampment(unit);
    } else {
        automateCombatUnit(unit);
    }
}

void BarbarianAutomation::automateCapturedCivilian(map::mapunit::MapUnit& unit) {
    const auto& currentTile = unit.getTile();
    // 1 - Stay on current encampment
    if (currentTile.isBarbarianEncampment()) {
        return;
    }

    map::tile::Tile* bestCamp = nullptr;
    if (civInfo.gameInfo != nullptr) {
        if (const auto* barbarianManager = BarbarianManager::fromGameInfo(*civInfo.gameInfo)) {
            auto campTiles = barbarianManager->getEncampmentTiles();
            std::stable_sort(
                campTiles.begin(), campTiles.end(),
                [&](const map::tile::Tile* a, const map::tile::Tile* b) {
                    return currentTile.aerialDistanceTo(*a) < currentTile.aerialDistanceTo(*b);
                });
            for (map::tile::Tile* campTile : campTiles) {
                if (campTile != nullptr && campTile->civilianUnit == nullptr &&
                    unit.movement.canReach(*campTile)) {
                    bestCamp = campTile;
                    break;
                }
            }
        }
    }

    if (bestCamp != nullptr) {
        unit.movement.headTowards(*bestCamp); // 2 - Head towards an encampment
    } else {
        invokeWander(unit); // 3 - Can't find a reachable encampment, wander aimlessly
    }
}

void BarbarianAutomation::automateUnitOnEncampment(map::mapunit::MapUnit& unit) {
    // 1 - Try to upgrade
    if (invokeTryUpgradeUnit(unit)) {
        return;
    }

    // 2 - Try to attack somebody - but don't leave the encampment
    if (invokeTryAttackNearbyEnemy(unit, true)) {
        return;
    }

    // 3 - At least fortify
    unit.fortifyIfCan();
}

void BarbarianAutomation::automateCombatUnit(map::mapunit::MapUnit& unit) {
    // 1 - Try pillaging to restore health (barbs don't auto-heal)
    if (unit.health < 50 && invokeTryPillageImprovement(unit, true) && !unit.hasMovement()) {
        return;
    }

    // 2 - Try to upgrade
    if (invokeTryUpgradeUnit(unit)) {
        return;
    }

    // 3 - Try to attack enemy
    // If an embarked melee unit can land and attack next turn, do not attack from water.
    if (invokeTryDisembarkUnitToAttackPosition(unit)) {
        return;
    }
    if (!unit.isCivilian() && invokeTryAttackNearbyEnemy(unit, false)) {
        return;
    }

    // 4 - Try to pillage tile or route
    while (invokeTryPillageImprovement(unit, false)) {
        if (!unit.hasMovement()) {
            return;
        }
    }

    // 5 - Wander
    invokeWander(unit);
}

// --- Hook Dispatchers ---

void BarbarianAutomation::invokeWander(map::mapunit::MapUnit& unit) {
    const auto hooks = currentHooks();
    if (hooks.wander) {
        static const std::unordered_set<const map::tile::Tile*> kEmptyAvoid;
        hooks.wander(unit, false, kEmptyAvoid);
        return;
    }
    wanderDefault(unit, false, {});
}

bool BarbarianAutomation::invokeTryUpgradeUnit(map::mapunit::MapUnit& unit) {
    const auto hooks = currentHooks();
    if (hooks.tryUpgradeUnit) {
        return hooks.tryUpgradeUnit(unit);
    }
    return tryUpgradeUnitDefault(unit);
}

bool BarbarianAutomation::invokeTryPillageImprovement(map::mapunit::MapUnit& unit,
                                                      bool onlyPillageToHeal) {
    const auto hooks = currentHooks();
    if (hooks.tryPillageImprovement) {
        return hooks.tryPillageImprovement(unit, onlyPillageToHeal);
    }
    return tryPillageImprovementDefault(unit, onlyPillageToHeal);
}

bool BarbarianAutomation::invokeTryAttackNearbyEnemy(map::mapunit::MapUnit& unit,
                                                     bool stayOnTile) {
    const auto hooks = currentHooks();
    if (hooks.tryAttackNearbyEnemy) {
        return hooks.tryAttackNearbyEnemy(unit, stayOnTile);
    }
    return tryAttackNearbyEnemyDefault(unit, stayOnTile);
}

bool BarbarianAutomation::invokeTryDisembarkUnitToAttackPosition(map::mapunit::MapUnit& unit) {
    const auto hooks = currentHooks();
    if (hooks.tryDisembarkUnitToAttackPosition) {
        return hooks.tryDisembarkUnitToAttackPosition(unit);
    }
    return tryDisembarkUnitToAttackPositionDefault(unit);
}

} // namespace unciv::logic::automation::civilization
