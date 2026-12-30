#include "unciv/logic/map/mapunit/UnitTurnManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::map::mapunit {

namespace {

using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

void runTimed(std::string_view spanName, const std::function<void()>& body) {
    const auto hooks = MapUnit::getRuntimeHooks();
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    const auto uniqueHooks = Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        uniqueHooks.timeThis(spanName, body);
        return;
    }
    body();
}

bool resolveIsCivCityState(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivCityState) {
        return baseUnitHooks.isCivCityState(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    return false;
}

bool resolveCanCivPassThroughTiles(const MapUnit::RuntimeHooks& hooks,
                                   const civilization::Civilization& passingCiv,
                                   const civilization::Civilization& tileOwner) {
    if (hooks.canCivPassThroughTiles) {
        return hooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.canCivPassThroughTiles) {
        return tileHooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    return false;
}

bool resolveIsCivAtWarWith(const MapUnit::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

bool resolveCivViewableTilesContains(const MapUnit::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     const tile::Tile& tile) {
    if (hooks.civViewableTilesContains) {
        return hooks.civViewableTilesContains(civ, tile);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.civViewableTilesContains) {
        return tileHooks.civViewableTilesContains(civ, tile);
    }
    return false;
}

void resolveMarkCityShouldReassignPopulation(const MapUnit::RuntimeHooks& hooks,
                                             city::City& city) {
    if (hooks.setCityShouldReassignPopulation) {
        hooks.setCityShouldReassignPopulation(city);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.cityReassignPopulationDeferred) {
        tileHooks.cityReassignPopulationDeferred(city);
    }
}

void resolveAddNotification(const MapUnit::RuntimeHooks& hooks,
                            civilization::Civilization& civ,
                            const std::string& text,
                            const std::vector<TriggerNotificationAction>& actions,
                            TriggerNotificationCategory category,
                            const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, actions, category, icons);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        std::vector<HexCoord> locations;
        locations.reserve(actions.size());
        for (const auto& action : actions) {
            locations.emplace_back(action.location.x, action.location.y);
        }
        tileHooks.addCivNotification(civ, text, locations, category, icons);
    }
}

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

TriggerNotificationAction makeMapUnitAction(const MapUnit& unit) noexcept {
    if (unit.hasTile()) {
        const HexCoord& pos = unit.currentTile->position;
        return TriggerNotificationAction::makeMapUnit(TriggerHexCoord(pos.x, pos.y), unit.id);
    }
    return TriggerNotificationAction::makeMapUnit(TriggerHexCoord(0, 0), unit.id);
}

} // namespace

void UnitTurnManager::endTurn() {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    const auto hooks = MapUnit::getRuntimeHooks();

    unit.movement.clearPathfindingCache();

    for (const Unique* unique : unit.getTriggeredUniques(UniqueType::TriggerUponTurnEnd)) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, unit);
        }
    }

    if (unit.hasMovement() && unit.hasTile()) {
        tile::Tile& tile = unit.getTile();
        if (tile.getImprovementInProgress().has_value()) {
            if (const auto* improvementInProgress = tile.getTileImprovementInProgress()) {
                if (unit.canBuildImprovement(*improvementInProgress)) {
                    if (tile.doWorkerTurn(unit)) {
                        if (city::City* city = tile.getCity()) {
                            resolveMarkCityShouldReassignPopulation(hooks, *city);
                        }
                    }
                }
            }
        }
    }

    if (!unit.hasUnitMovedThisTurn() &&
        (unit.isFortified() || (unit.isGuarding() && unit.canFortify())) &&
        unit.turnsFortified < 2) {
        unit.turnsFortified++;
    }
    if (!unit.isFortified() && !unit.isGuarding()) {
        unit.turnsFortified = 0;
    }

    if ((!unit.hasUnitMovedThisTurn() && unit.attacksThisTurn == 0) ||
        unit.hasUnique(UniqueType::HealsEvenAfterAction)) {
        healUnit();
    }

    if (unit.isPreparingParadrop() || unit.isPreparingAirSweep()) {
        unit.action.reset();
    }

    if (unit.hasUnique(UniqueType::ReligiousUnit) && unit.hasTile() && unit.civ != nullptr) {
        if (civilization::Civilization* tileOwner = unit.getTile().getOwner()) {
            if (!resolveIsCivCityState(hooks, *tileOwner) &&
                !resolveCanCivPassThroughTiles(hooks, *unit.civ, *tileOwner)) {
                std::optional<int> lostReligiousStrength;
                unit.forEachMatchingUnique(
                    UniqueType::CanEnterForeignTilesButLosesReligiousStrength,
                    [&](const Unique& unique) {
                        if (unique.params.empty()) {
                            return;
                        }
                        if (const auto val = gdx::str::toIntOrNull(unique.params[0])) {
                            if (!lostReligiousStrength.has_value() ||
                                *val < *lostReligiousStrength) {
                                lostReligiousStrength = *val;
                            }
                        }
                    });
                if (lostReligiousStrength.has_value()) {
                    unit.religiousStrengthLost += *lostReligiousStrength;
                }
                if (unit.hasBaseUnit() &&
                    unit.religiousStrengthLost >= unit.getBaseUnit().religiousStrength) {
                    resolveAddNotification(
                        hooks,
                        *unit.civ,
                        "Your [" + unit.name +
                            "] lost its faith after spending too long inside enemy territory!",
                        {makeLocationAction(unit.getTile().position)},
                        TriggerNotificationCategory::Units,
                        {unit.name});
                    unit.destroy();
                }
            }
        }
    }

    if (unit.hasTile()) {
        doCitadelDamage();
        if (unit.isDestroyed) {
            return;
        }
        doTerrainDamage();
        if (unit.isDestroyed) {
            return;
        }
        unit.addMovementMemory();
    }

    for (const Unique* unique : unit.getTriggeredUniques(
             UniqueType::TriggerUponEndingTurnInTile,
             unit.cache.state,
             [&](const Unique& u) {
                 return unit.hasTile() && !u.params.empty() &&
                        unit.getTile().matchesFilter(u.params[0], unit.civ);
             })) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, unit);
        }
    }
}

void UnitTurnManager::healUnit() {
    if (!unit.hasTile()) {
        return;
    }
    const int amountToHealBy = unit.getHealAmountForCurrentTile();
    if (amountToHealBy == 0) {
        return;
    }
    unit.healBy(amountToHealBy);
}

void UnitTurnManager::doCitadelDamage() {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    if (!unit.hasTile() || unit.civ == nullptr) {
        return;
    }
    const auto hooks = MapUnit::getRuntimeHooks();

    // Check for Citadel damage - note: 'Damage does not stack with other Citadels'
    tile::Tile* citadelTile = nullptr;
    int damage = 0;
    bool foundCandidate = false;

    for (tile::Tile* neighbor : unit.currentTile->neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        civilization::Civilization* neighborOwner = neighbor->getOwner();
        if (neighborOwner == nullptr ||
            !neighbor->getUnpillagedImprovement().has_value() ||
            !resolveIsCivAtWarWith(hooks, *unit.civ, *neighborOwner)) {
            continue;
        }
        int candidateDamage = 0;
        if (const auto* tileImp = neighbor->getTileImprovement()) {
            for (const Unique* unique : tileImp->getMatchingUniques(
                     UniqueType::DamagesAdjacentEnemyUnits, neighbor->stateThisTile)) {
                if (unique != nullptr && !unique->params.empty()) {
                    if (const auto val = gdx::str::toIntOrNull(unique->params[0])) {
                        candidateDamage += *val;
                    }
                }
            }
        }
        if (!foundCandidate || candidateDamage > damage) {
            foundCandidate = true;
            citadelTile = neighbor;
            damage = candidateDamage;
        }
    }

    if (!foundCandidate || citadelTile == nullptr || damage == 0) {
        return;
    }

    unit.takeDamage(damage);
    const std::string improvementName = citadelTile->improvement.value_or("");
    const std::string improvementIcon = "ImprovementIcons/" + improvementName;
    const std::vector<TriggerNotificationAction> locations = {
        makeLocationAction(citadelTile->position),
        makeLocationAction(unit.currentTile->position)
    };

    if (unit.health <= 0) {
        resolveAddNotification(
            hooks,
            *unit.civ,
            "An enemy [" + improvementName + "] has destroyed our [" + unit.name + "]",
            locations,
            TriggerNotificationCategory::War,
            {improvementIcon, std::string(TriggerNotificationIcon::Death), unit.name});
        if (civilization::Civilization* citadelOwner = citadelTile->getOwner()) {
            resolveAddNotification(
                hooks,
                *citadelOwner,
                "Your [" + improvementName + "] has destroyed an enemy [" + unit.name + "]",
                locations,
                TriggerNotificationCategory::War,
                {improvementIcon, std::string(TriggerNotificationIcon::Death), unit.name});
        }
        unit.destroy();
    } else {
        resolveAddNotification(
            hooks,
            *unit.civ,
            "An enemy [" + improvementName + "] has attacked our [" + unit.name + "] ([-" +
                std::to_string(damage) + "] HP)",
            locations,
            TriggerNotificationCategory::War,
            {improvementIcon, std::string(TriggerNotificationIcon::War), unit.name});
        if (civilization::Civilization* citadelOwner = citadelTile->getOwner()) {
            resolveAddNotification(
                hooks,
                *citadelOwner,
                "Your [" + improvementName + "] has attacked an enemy [" + unit.name + "] ([-" +
                    std::to_string(damage) + "] HP)",
                locations,
                TriggerNotificationCategory::War,
                {improvementIcon, std::string(TriggerNotificationIcon::War), unit.name});
        }
    }
}

void UnitTurnManager::doTerrainDamage() {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    if (!unit.hasTile()) {
        return;
    }
    const int tileDamage = unit.getDamageFromTerrain();
    if (tileDamage == 0) {
        return;
    }

    unit.takeDamage(tileDamage);

    if (unit.civ == nullptr) {
        return;
    }
    const auto hooks = MapUnit::getRuntimeHooks();
    if (unit.isDestroyed) {
        resolveAddNotification(
            hooks,
            *unit.civ,
            "Our [" + unit.name + "] took [" + std::to_string(tileDamage) +
                "] tile damage and was destroyed",
            {makeLocationAction(unit.currentTile->position)},
            TriggerNotificationCategory::Units,
            {unit.name, std::string(TriggerNotificationIcon::Death)});
    } else {
        resolveAddNotification(
            hooks,
            *unit.civ,
            "Our [" + unit.name + "] took [" + std::to_string(tileDamage) + "] tile damage",
            {makeMapUnitAction(unit)},
            TriggerNotificationCategory::Units,
            {unit.name});
    }
}

void UnitTurnManager::startTurn() {
    const std::shared_ptr<MapUnit> unitGuard = unit.weak_from_this().lock();
    runTimed("UnitTurnManager.startTurn", [&]() {
        const auto hooks = MapUnit::getRuntimeHooks();

        unit.movement.clearPathfindingCache();
        unit.currentMovement = static_cast<float>(unit.getMaxMovement());
        unit.attacksThisTurn = 0;
        unit.due = true;

        for (const Unique* unique : unit.getTriggeredUniques(UniqueType::TriggerUponTurnStart)) {
            if (unique != nullptr) {
                UniqueTriggerActivation::triggerUnique(*unique, unit);
            }
        }

        // Wake sleeping units if there is an enemy in vision range:
        // military units always, civilians only if not protected.
        if (unit.isSleeping() && unit.hasTile() && unit.civ != nullptr &&
            (unit.isMilitary() ||
             (unit.currentTile->militaryUnit == nullptr && !unit.currentTile->isCityCenter()))) {
            const auto nearbyTiles = unit.currentTile->getTilesInDistance(3);
            const bool enemyNearby = std::any_of(
                nearbyTiles.begin(),
                nearbyTiles.end(),
                [&](const tile::Tile* tile) {
                    return tile != nullptr &&
                           tile->militaryUnit != nullptr &&
                           resolveCivViewableTilesContains(hooks, *unit.civ, *tile) &&
                           tile->militaryUnit->civ != nullptr &&
                           resolveIsCivAtWarWith(hooks, *tile->militaryUnit->civ, *unit.civ);
                });
            if (enemyNearby) {
                unit.action.reset();
            }
        }

        if (unit.action.has_value() && unit.health > 99 && unit.isActionUntilHealed()) {
            unit.action.reset(); // Wake up when healed
            if (unit.civ != nullptr) {
                resolveAddNotification(
                    hooks,
                    *unit.civ,
                    "[" + unit.shortDisplayName() + "] has fully healed",
                    {makeMapUnitAction(unit)},
                    TriggerNotificationCategory::Units,
                    {unit.name});
            }
        }

        if (unit.hasTile() && unit.civ != nullptr) {
            if (civilization::Civilization* tileOwner = unit.getTile().getOwner()) {
                if (!unit.cache.canEnterForeignTerrain &&
                    !resolveCanCivPassThroughTiles(hooks, *unit.civ, *tileOwner) &&
                    !resolveIsCivCityState(hooks, *tileOwner)) {
                    // If an enemy city expanded onto this tile while this unit was in it
                    unit.movement.teleportToClosestMoveableTile();
                }
            }
        }

        if (unit.hasTile()) {
            unit.addMovementMemory();
        }
        unit.attacksSinceTurnStart.clear();

        // Snapshot status keys because removeStatus mutates statusMap.
        std::vector<std::string> statusKeys = unit.statusMap.keys();
        for (const std::string& statusKey : statusKeys) {
            MapUnit::UnitStatus* status = unit.statusMap.getPtr(statusKey);
            if (status == nullptr) {
                continue;
            }
            status->turnsLeft--;
            if (status->turnsLeft <= 0) {
                const std::string statusName = status->name;
                unit.removeStatus(statusName);
            }
        }
        unit.updateUniques();
    });
}

} // namespace unciv::logic::map::mapunit
