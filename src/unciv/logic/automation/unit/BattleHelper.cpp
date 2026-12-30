#include "unciv/logic/automation/unit/BattleHelper.hpp"

#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using battle::AttackableTile;
using battle::Battle;
using battle::BattleDamage;
using battle::CityCombatant;
using battle::ICombatant;
using battle::MapUnitCombatant;
using battle::TargetHelper;
using unciv::logic::city::City;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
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
    if (!tile.militaryUnit) {
        return nullptr;
    }
    if (!isUnitVisibleTo(*tile.militaryUnit, viewer)) {
        return nullptr;
    }
    return tile.militaryUnit.get();
}

MapUnit* getVisibleCivilianUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.civilianUnit) {
        return nullptr;
    }
    if (!isUnitVisibleTo(*tile.civilianUnit, viewer)) {
        return nullptr;
    }
    return tile.civilianUnit.get();
}

/**
 * Mirrors `TileView.getCombatant()`: returns the primary visible combatant on [tile]
 * from [viewer]'s perspective, or `nullptr` if unexplored or unoccupied by a visible target.
 */
std::shared_ptr<ICombatant> getVisibleCombatant(const Tile& tile, const Civilization& viewer) {
    if (!tile.isExplored(viewer)) {
        return nullptr;
    }
    if (tile.isCityCenter()) {
        if (City* city = tile.getCity()) {
            return std::make_shared<CityCombatant>(*city);
        }
        return nullptr;
    }
    if (MapUnit* militaryUnit = getVisibleMilitaryUnit(tile, viewer)) {
        return std::make_shared<MapUnitCombatant>(*militaryUnit);
    }
    if (MapUnit* civilianUnit = getVisibleCivilianUnit(tile, viewer)) {
        return std::make_shared<MapUnitCombatant>(*civilianUnit);
    }
    return nullptr;
}

} // namespace

bool BattleHelper::tryAttackNearbyEnemy(MapUnit& unit, bool stayOnTile) {
    if (unit.hasUnique(UniqueType::CannotAttack)) {
        return false;
    }

    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();
    const BaseUnit& baseUnit = unit.getBaseUnit();
    const Civilization& civ = unit.getCiv();

    // Melee land units are crippled when attacking from water - they should not embark to attack,
    // and if already embarked they should find a place to disembark instead
    const bool mustAttackFromLand =
        baseUnit.isMelee() && baseUnit.isLandUnit() &&
        !unit.hasUnique(UniqueType::CanMoveOnWater) &&
        !unit.hasUnique(UniqueType::AttackAcrossCoast); // No penalty for attacking from water

    const bool selfDestructs = unit.hasUnique(UniqueType::SelfDestructs);
    const MapUnitCombatant attackerCombatant(unit);

    const std::vector<AttackableTile> rawEnemies =
        TargetHelper::getAttackableEnemies(unit, distanceToTiles, nullptr, stayOnTile);

    std::vector<AttackableTile> attackableEnemies;
    attackableEnemies.reserve(rawEnemies.size());
    for (const AttackableTile& candidate : rawEnemies) {
        const Tile& tileToAttackFrom = candidate.getTileToAttackFrom();
        if (mustAttackFromLand && !tileToAttackFrom.isLand) {
            continue;
        }
        // Only take enemies we can fight without dying or are made to die
        const std::shared_ptr<ICombatant> defender =
            getVisibleCombatant(candidate.getTileToAttack(), civ);
        if (selfDestructs ||
            (defender != nullptr &&
             BattleDamage::calculateDamageToAttacker(attackerCombatant, *defender) < unit.health &&
             unit.getDamageFromTerrain(tileToAttackFrom) <= 0)) {
            // For mounted units it could be viable to attack from damaging tiles, but current
            // AI movement logic cannot reliably guarantee moving away after attacking, and AI
            // does not build tactical roads.
            attackableEnemies.push_back(candidate);
        }
    }

    const std::optional<AttackableTile> enemyTileToAttack =
        chooseAttackTarget(unit, attackableEnemies);

    if (enemyTileToAttack.has_value()) {
        Tile& tileToAttack = enemyTileToAttack->getTileToAttack();
        if (getVisibleMilitaryUnit(tileToAttack, civ) == nullptr &&
            baseUnit.isRanged() &&
            movement.canMoveTo(tileToAttack) &&
            distanceToTiles.containsKey(tileToAttack)) {
            // Since getAttackableEnemies can return a tile we attack at range but cannot reach:
            // ranged units should move to capture a civilian unit instead of attacking it.
            movement.moveToTile(tileToAttack);
        } else {
            MapUnitCombatant liveAttacker(unit);
            if (Battle::movePreparingAttack(liveAttacker, *enemyTileToAttack, true)) {
                Battle::attackOrNuke(liveAttacker, *enemyTileToAttack);
            }
        }
    }

    return !unit.hasMovement();
}

bool BattleHelper::tryDisembarkUnitToAttackPosition(MapUnit& unit) {
    const BaseUnit& baseUnit = unit.getBaseUnit();
    if (!baseUnit.isMelee() || !baseUnit.isLandUnit() || !unit.isEmbarked()) {
        return false;
    }

    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();
    const Civilization& civ = unit.getCiv();
    const MapUnitCombatant attackerCombatant(unit);

    const std::vector<AttackableTile> rawEnemies =
        TargetHelper::getAttackableEnemies(unit, distanceToTiles);

    std::vector<AttackableTile> attackableEnemiesNextTurn;
    attackableEnemiesNextTurn.reserve(rawEnemies.size());
    for (const AttackableTile& candidate : rawEnemies) {
        // Only take enemies we can fight without dying from a land tile
        if (!candidate.getTileToAttackFrom().isLand) {
            continue;
        }
        const std::shared_ptr<ICombatant> defender =
            getVisibleCombatant(candidate.getTileToAttack(), civ);
        if (defender != nullptr &&
            BattleDamage::calculateDamageToAttacker(attackerCombatant, *defender) < unit.health) {
            attackableEnemiesNextTurn.push_back(candidate);
        }
    }

    const std::optional<AttackableTile> enemyTileToAttackNextTurn =
        chooseAttackTarget(unit, attackableEnemiesNextTurn);

    if (enemyTileToAttackNextTurn.has_value()) {
        movement.moveToTile(enemyTileToAttackNextTurn->getTileToAttackFrom());
        return true;
    }
    return false;
}

std::optional<AttackableTile> BattleHelper::chooseAttackTarget(
    MapUnit& unit,
    const std::vector<AttackableTile>& attackableEnemies) {
    // Get the highest valued attackableEnemy
    int highestAttackValue = 0;
    std::optional<AttackableTile> attackTile;

    // We always have to calculate the attack value even if there is only one attackableEnemy
    for (const AttackableTile& attackableEnemy : attackableEnemies) {
        const Tile& tileToAttack = attackableEnemy.getTileToAttack();
        const int tempAttackValue =
            (tileToAttack.isCityCenter() && tileToAttack.getCity() != nullptr)
                ? getCityAttackValue(unit, *tileToAttack.getCity())
                : getUnitAttackValue(unit, attackableEnemy);
        if (tempAttackValue > highestAttackValue) {
            highestAttackValue = tempAttackValue;
            attackTile = attackableEnemy;
        }
    }

    // Air units could additionally weigh interception risk; currently all targets use the
    // unified score threshold above 30.
    if (highestAttackValue > 30) {
        return attackTile;
    }
    return std::nullopt;
}

int BattleHelper::getCityAttackValue(MapUnit& attacker, City& city) {
    const MapUnitCombatant attackerUnit(attacker);
    const CityCombatant cityUnit(city);
    const BaseUnit& baseUnit = attacker.getBaseUnit();
    const Civilization& attackerCiv = attacker.getCiv();

    const bool canCaptureCity =
        baseUnit.isMelee() && !attacker.hasUnique(UniqueType::CannotCaptureCities);
    if (city.health == 1) {
        return canCaptureCity ? 10000 // Capture the city immediately!
                              : 0;    // No reason to attack, we won't make any difference
    }

    if (canCaptureCity &&
        city.health <= std::max(BattleDamage::calculateDamageToDefender(attackerUnit, cityUnit), 1)) {
        return 10000;
    }

    if (baseUnit.isMelee()) {
        const int battleDamage = BattleDamage::calculateDamageToAttacker(attackerUnit, cityUnit);
        if (attacker.health - battleDamage * 2 <= 0 &&
            !attacker.hasUnique(UniqueType::SelfDestructs)) {
            // The more friendly units around the city, the more willing we should be to attack
            int friendlyUnitsAroundCity = 0;
            for (Tile* tile : city.getCenterTile().getTilesInDistance(3)) {
                if (tile == nullptr || !tile->isExplored(attackerCiv)) {
                    continue;
                }
                const MapUnit* militaryUnit = getVisibleMilitaryUnit(*tile, attackerCiv);
                if (militaryUnit != nullptr && &militaryUnit->getCiv() == &attackerCiv) {
                    ++friendlyUnitsAroundCity;
                }
            }
            // If we have more than 4 other units around the city, go for it
            if (friendlyUnitsAroundCity < 5) {
                if (friendlyUnitsAroundCity == 0) {
                    return 0; // Mirrors IEEE-754 (1.0 + 1.0 / 0.0 = +inf) without div-by-zero UB
                }
                const double attackerHealthModifier =
                    1.0 + 1.0 / static_cast<double>(friendlyUnitsAroundCity);
                if (static_cast<double>(attacker.health) -
                        static_cast<double>(battleDamage) * attackerHealthModifier <=
                    0.0) {
                    return 0; // We'll probably die next turn if we attack the city
                }
            }
        }
    }

    int attackValue = 100;
    // Siege units should really only attack the city
    if (baseUnit.isProbablySiegeUnit()) {
        attackValue += 100;
    }
    // Ranged units don't take damage from the city
    else if (baseUnit.isRanged()) {
        attackValue += 10;
    }
    // Lower health cities have a higher priority to attack (ranges from -20 to 30)
    attackValue -= (city.health - 60) / 2;

    // Add value based on number of units around the city
    const Civilization* defendingCityCiv = city.civ;
    for (Tile* tile : city.getCenterTile().getTilesInDistance(2)) {
        if (tile == nullptr || !tile->isExplored(attackerCiv)) {
            continue;
        }
        const MapUnit* militaryUnit = getVisibleMilitaryUnit(*tile, attackerCiv);
        if (militaryUnit == nullptr) {
            continue;
        }
        if (militaryUnit->getCiv().isAtWarWith(attackerCiv)) {
            attackValue -= 5;
        }
        if (defendingCityCiv != nullptr &&
            militaryUnit->getCiv().isAtWarWith(*defendingCityCiv)) {
            attackValue += 15;
        }
    }

    return attackValue;
}

int BattleHelper::getUnitAttackValue(MapUnit& attacker, const AttackableTile& attackTile) {
    // Base attack value when nothing is there
    int attackValue = std::numeric_limits<int>::min();

    // Prioritize attacking military
    const Tile& tileToAttack = attackTile.getTileToAttack();
    const Civilization& attackerCiv = attacker.getCiv();
    MapUnit* militaryUnit = getVisibleMilitaryUnit(tileToAttack, attackerCiv);
    MapUnit* civilianUnit = getVisibleCivilianUnit(tileToAttack, attackerCiv);

    if (militaryUnit != nullptr) {
        const MapUnitCombatant attackerCombatant(attacker);
        const MapUnitCombatant defenderCombatant(*militaryUnit);
        attackValue = 200 - militaryUnit->health + // continuously prioritize lower-health units
                      BattleDamage::calculateDamageToDefender(attackerCombatant, defenderCombatant);
    } else if (civilianUnit != nullptr) {
        attackValue = 50;
        const BaseUnit& baseUnit = attacker.getBaseUnit();
        // Only melee units should really attack/capture civilian units; ranged units may capture
        // by moving onto the tile when reachable this turn
        if (baseUnit.isMelee() ||
            getUnitMovement(attacker).getDistanceToTiles().containsKey(tileToAttack)) {
            if (civilianUnit->getBaseUnit().isGreatPerson()) {
                attackValue += 150;
            }
            if (civilianUnit->hasUnique(UniqueType::FoundCity,
                                        GameContext::ignoreConditionalsContext())) {
                attackValue += 60;
            }
        } else if (baseUnit.isRanged() && !civilianUnit->hasUnique(UniqueType::Uncapturable)) {
            return 10; // Don't shoot civilians that we can capture
        }
    }

    // Prioritize closer units as they are generally more threatening to this unit.
    // Moving around less means we are straying less into enemy territory.
    // Average should be around 2.5-5 early game and up to 35 for tanks in late game.
    const std::int64_t moveBonus =
        static_cast<std::int64_t>(static_cast<int>(attackTile.movementLeftAfterMovingToAttackTile * 5.0f));
    const std::int64_t total = static_cast<std::int64_t>(attackValue) + moveBonus;
    if (total < static_cast<std::int64_t>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    if (total > static_cast<std::int64_t>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    return static_cast<int>(total);
}

} // namespace unciv::logic::automation::unit
