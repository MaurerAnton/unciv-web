#include "unciv/logic/battle/AirInterception.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using civilization::LocationAction;
using civilization::NotificationAction;
using civilization::NotificationCategory;
using civilization::NotificationCategoryUtil;
using civilization::NotificationIcon;
using civilization::PopupAlert;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::TechManager;
using civilization::managers::UnitManager;
using civilization::managers::quests::QuestManager;
using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

GameInfo* resolveCivGameInfo(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getCivGameInfo) {
        return bHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivGameInfo) {
        return diploHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const Civilization& civ) {
    const GameInfo* gi = resolveCivGameInfo(civ);
    if (gi == nullptr) {
        return {};
    }
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(*gi);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getGameInfoCivilizations) {
        return bHooks.getGameInfoCivilizations(*gi);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilizations) {
        return cityHooks.getGameInfoCivilizations(*gi);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getGameInfoCivilizations) {
        return diploHooks.getGameInfoCivilizations(*gi);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(*gi);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks();
        techHooks.getGameInfoCivilizations) {
        return techHooks.getGameInfoCivilizations(*gi);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks();
        questHooks.getGameInfoCivilizations) {
        return questHooks.getGameInfoCivilizations(*gi);
    }
    return {};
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
    return false;
}

std::vector<MapUnit*> resolveCivUnits(Civilization& civ) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.getCivUnits) {
        return hooks.getCivUnits(civ);
    }
    if (hooks.getCivUnitManager) {
        if (UnitManager* unitManager = hooks.getCivUnitManager(civ)) {
            return unitManager->getCivUnits();
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivUnits) {
        return diploHooks.getCivUnits(civ);
    } else if (diploHooks.getCivUnitManager) {
        if (UnitManager* unitManager = diploHooks.getCivUnitManager(civ)) {
            return unitManager->getCivUnits();
        }
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        return tileHooks.getCivUnits(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivUnits) {
        return questHooks.getCivUnits(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivUnits) {
        return triggerHooks.getCivUnits(&civ);
    }
    return {};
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

void resolveAddCivNotification(
    Civilization& civ,
    const std::string& text,
    const std::vector<std::shared_ptr<NotificationAction>>& actions,
    NotificationCategory category,
    const std::vector<std::string>& icons) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivNotification) {
        cityHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.addCivNotification) {
        diploHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.addCivNotification) {
        popupHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto unitMgrHooks = UnitManager::getRuntimeHooks(); unitMgrHooks.addCivNotification) {
        unitMgrHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.addCivNotification) {
        std::vector<TriggerNotificationAction> triggerActions;
        triggerActions.reserve(actions.size());
        for (const auto& action : actions) {
            if (const auto* locAction = dynamic_cast<const LocationAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeLocation(
                    TriggerHexCoord{locAction->location().x, locAction->location().y}));
            }
        }
        unitHooks.addCivNotification(
            civ,
            text,
            triggerActions,
            NotificationCategoryUtil::toTriggerCategory(category),
            icons);
    }
}

} // namespace

// Should draw an Interception if available on the tile from any Civ.
// Land Units deal 0 damage, and no XP for either party.
// Air Interceptors do Air Combat as if Melee (mutual damage) but using Ranged Strength. 5XP to both.
// Does not use the Interception mechanic bonuses/promotions.
// Counts as an Attack for both units.
// Will always draw out an Interceptor's attack (they cannot miss).
// Random Civ at War will Intercept, prioritizing Air Units,
// sorted by highest Intercept chance (same as regular Intercept).
void AirInterception::airSweep(const MapUnitCombatant& attacker, Tile& attackedTile) {
    MapUnit& attackerUnit = attacker.getUnit();

    // Air Sweep counts as an attack, even if nothing else happens
    attackerUnit.attacksThisTurn++;

    // Copied and modified from reduceAttackerMovementPointsAndAttacks(): use up movement
    if (attackerUnit.hasUnique(UniqueType::CanMoveAfterAttacking) ||
        attackerUnit.maxAttacksPerTurn() > attackerUnit.attacksThisTurn) {
        // If it was a melee attack and we won, then the unit ALREADY got movement points deducted,
        // for the movement to the enemy's tile; and if it's an air unit, it only has 1 movement anyway.
        if (!attackerUnit.getBaseUnit().isAirUnit()) {
            attackerUnit.useMovementPoints(1.0f);
        }
    } else {
        attackerUnit.currentMovement = 0.0f;
    }

    const std::string attackerName = attacker.getName();

    // Make sequence of all potential Interceptors from all Civs we are at war with
    std::vector<MapUnit*> potentialInterceptors;
    for (Civilization* interceptingCiv : resolveGameInfoCivilizations(attacker.getCivInfo())) {
        if (interceptingCiv == nullptr ||
            !resolveIsCivAtWarWith(attacker.getCivInfo(), *interceptingCiv)) {
            continue;
        }
        for (MapUnit* unit : resolveCivUnits(*interceptingCiv)) {
            if (unit != nullptr && unit->canIntercept(attackedTile)) {
                potentialInterceptors.push_back(unit);
            }
        }
    }

    // First priority: only Air Units
    const bool hasAirInterceptor = std::any_of(
        potentialInterceptors.begin(),
        potentialInterceptors.end(),
        [](const MapUnit* unit) { return unit->getBaseUnit().isAirUnit(); });
    if (hasAirInterceptor) {
        std::vector<MapUnit*> airOnly;
        airOnly.reserve(potentialInterceptors.size());
        for (MapUnit* unit : potentialInterceptors) {
            if (unit->getBaseUnit().isAirUnit()) {
                airOnly.push_back(unit);
            }
        }
        potentialInterceptors = std::move(airOnly);
    }

    // Randomize Civ order, then pick highest chance interceptor
    gdx::Random::Default().shuffle(potentialInterceptors);
    std::stable_sort(
        potentialInterceptors.begin(),
        potentialInterceptors.end(),
        [](const MapUnit* a, const MapUnit* b) {
            return a->interceptChance() > b->interceptChance();
        });

    for (MapUnit* interceptor : potentialInterceptors) {
        // No chance for Interceptor to miss (unlike regular Interception). Always want to deal damage.
        const auto locations = LocationAction::toActions(
            std::vector<map::HexCoord>{interceptor->getTile().position,
                                       attackerUnit.getTile().position});
        interceptor->attacksThisTurn++; // even if you miss, you took the shot

        if (!interceptor->getBaseUnit().isAirUnit()) {
            const std::string& interceptorName = interceptor->name;
            // Deal no damage and no XP
            const std::string attackerText =
                "Our [" + attackerName + "] ([-0] HP) was attacked by an intercepting [" +
                interceptorName + "] ([-0] HP)";
            const std::string interceptorText =
                "Our [" + interceptorName + "] ([-0] HP) intercepted and attacked an enemy [" +
                attackerName + "] ([-0] HP)";
            resolveAddCivNotification(
                attacker.getCivInfo(),
                attackerText,
                locations,
                NotificationCategory::War,
                {attackerName, NotificationIcon::War, interceptorName});
            resolveAddCivNotification(
                interceptor->getCiv(),
                interceptorText,
                locations,
                NotificationCategory::War,
                {interceptorName, NotificationIcon::War, attackerName});
            attackerUnit.action.reset();
            return;
        }

        // Damage if Air v Air should work similar to Melee
        MapUnitCombatant attackerMut(attackerUnit);
        MapUnitCombatant interceptorCombatant(*interceptor);
        const Battle::DamageDealt damageDealt =
            Battle::takeDamage(attackerMut, interceptorCombatant);

        // 5 XP to both
        Battle::addXp(interceptorCombatant, 5, attackerMut);
        Battle::addXp(attackerMut, 5, interceptorCombatant);

        const auto locationsInterceptorUnknown = LocationAction::toActions(
            std::vector<map::HexCoord>{attackedTile.position, attackerUnit.getTile().position});

        addAirSweepInterceptionNotifications(
            attackerMut,
            *interceptor,
            damageDealt,
            locationsInterceptorUnknown,
            locations);
        attackerUnit.action.reset();
        return;
    }

    // No Interceptions available
    const std::string attackerText = "Nothing tried to intercept our [" + attackerName + "]";
    resolveAddCivNotification(
        attacker.getCivInfo(),
        attackerText,
        {},
        NotificationCategory::War,
        {attackerName});
    attackerUnit.action.reset();
}

void AirInterception::addAirSweepInterceptionNotifications(
    const MapUnitCombatant& attacker,
    MapUnit& interceptor,
    const Battle::DamageDealt& damageDealt,
    const std::vector<std::shared_ptr<NotificationAction>>& locationsInterceptorUnknown,
    const std::vector<std::shared_ptr<NotificationAction>>& locations) {
    const std::string attackerName = attacker.getName();
    const std::string& interceptorName = interceptor.name;
    const std::string defenderDealtStr = std::to_string(damageDealt.defenderDealt);
    const std::string attackerDealtStr = std::to_string(damageDealt.attackerDealt);
    const MapUnitCombatant interceptorCombatant(interceptor);

    std::string attackerText;
    if (attacker.isDefeated()) {
        if (resolveCivViewableTilesContains(attacker.getCivInfo(), interceptor.getTile())) {
            attackerText = "Our [" + attackerName + "] ([-" + defenderDealtStr +
                           "] HP) was destroyed by an intercepting [" + interceptorName +
                           "] ([-" + attackerDealtStr + "] HP)";
        } else {
            attackerText = "Our [" + attackerName + "] ([-" + defenderDealtStr +
                           "] HP) was destroyed by an unknown interceptor";
        }
    } else if (interceptorCombatant.isDefeated()) {
        attackerText = "Our [" + attackerName + "] ([-" + defenderDealtStr +
                       "] HP) destroyed an intercepting [" + interceptorName +
                       "] ([-" + attackerDealtStr + "] HP)";
    } else {
        attackerText = "Our [" + attackerName + "] ([-" + defenderDealtStr +
                       "] HP) was attacked by an intercepting [" + interceptorName +
                       "] ([-" + attackerDealtStr + "] HP)";
    }

    resolveAddCivNotification(
        attacker.getCivInfo(),
        attackerText,
        locationsInterceptorUnknown,
        NotificationCategory::War,
        {attackerName, NotificationIcon::War, NotificationIcon::Question});

    std::string interceptorText;
    if (attacker.isDefeated()) {
        interceptorText = "Our [" + interceptorName + "] ([-" + attackerDealtStr +
                          "] HP) intercepted and destroyed an enemy [" + attackerName +
                          "] ([-" + defenderDealtStr + "] HP)";
    } else if (interceptorCombatant.isDefeated()) {
        if (resolveCivViewableTilesContains(interceptor.getCiv(), attacker.getTile())) {
            interceptorText = "Our [" + interceptorName + "] ([-" + attackerDealtStr +
                              "] HP) intercepted and was destroyed by an enemy [" + attackerName +
                              "] ([-" + defenderDealtStr + "] HP)";
        } else {
            interceptorText = "Our [" + interceptorName + "] ([-" + attackerDealtStr +
                              "] HP) intercepted and was destroyed by an unknown enemy";
        }
    } else {
        interceptorText = "Our [" + interceptorName + "] ([-" + attackerDealtStr +
                          "] HP) intercepted and attacked an enemy [" + attackerName +
                          "] ([-" + defenderDealtStr + "] HP)";
    }

    resolveAddCivNotification(
        interceptor.getCiv(),
        interceptorText,
        locations,
        NotificationCategory::War,
        {interceptorName, NotificationIcon::War, attackerName});
}

Battle::DamageDealt AirInterception::tryInterceptAirAttack(
    const MapUnitCombatant& attacker,
    Tile& attackedTile,
    Civilization& interceptingCiv,
    const ICombatant* defender) {
    const GameContext attackContext(
        const_cast<MapUnitCombatant*>(&attacker),
        const_cast<ICombatant*>(defender),
        &attackedTile,
        CombatAction::Intercept);
    if (attacker.getUnit().hasUnique(UniqueType::CannotBeIntercepted, attackContext)) {
        return Battle::DamageDealt::None;
    }

    gdx::Random rng = attackContext.stateBasedRandom("AirInterception.tryInterceptAirAttack");

    // Pick highest chance interceptor
    std::vector<MapUnit*> candidates;
    for (MapUnit* unit : resolveCivUnits(interceptingCiv)) {
        if (unit != nullptr && unit->canIntercept(attackedTile)) {
            candidates.push_back(unit);
        }
    }
    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [](const MapUnit* a, const MapUnit* b) {
            return a->interceptChance() > b->interceptChance();
        });

    const auto* defenderUnitCombatant = dynamic_cast<const MapUnitCombatant*>(defender);
    const MapUnit* defenderUnitPtr =
        defenderUnitCombatant != nullptr ? defenderUnitCombatant->unit : nullptr;

    MapUnit* interceptor = nullptr;
    for (MapUnit* unit : candidates) {
        // Defender cannot intercept either
        if (unit == defenderUnitPtr) {
            continue;
        }
        // Cannot intercept if we have a unique preventing it
        MapUnitCombatant unitCombatant(*unit);
        const GameContext conditionalState(GameContext::Params{
            .civInfo = &interceptingCiv,
            .ourCombatant = &unitCombatant,
            .theirCombatant = const_cast<MapUnitCombatant*>(&attacker),
            .attackedTile = &attackedTile,
            .combatAction = CombatAction::Intercept
        });
        const auto cannotInterceptUniques =
            unit->getMatchingUniques(UniqueType::CannotInterceptUnits, conditionalState);
        const bool blockedByUnique = std::any_of(
            cannotInterceptUniques.begin(),
            cannotInterceptUniques.end(),
            [&attacker](const Unique* unique) {
                return unique != nullptr &&
                       !unique->params.empty() &&
                       attacker.matchesFilter(unique->params[0]);
            });
        if (!blockedByUnique) {
            interceptor = unit;
            break;
        }
    }

    if (interceptor == nullptr) {
        return Battle::DamageDealt::None;
    }

    interceptor->attacksThisTurn++; // even if you miss, you took the shot
    // Does Intercept happen? If not, exit.
    if (rng.nextFloat() > static_cast<float>(interceptor->interceptChance()) / 100.0f) {
        return Battle::DamageDealt::None;
    }

    int damage = BattleDamage::calculateDamageToDefender(MapUnitCombatant(*interceptor), attacker);

    float damageFactor =
        1.0f + static_cast<float>(interceptor->interceptDamagePercentBonus()) / 100.0f;
    damageFactor *= attacker.getUnit().receivedInterceptDamageFactor();

    damage = std::min(static_cast<int>(static_cast<float>(damage) * damageFactor),
                      attacker.getUnit().health);

    MapUnitCombatant attackerMut(attacker.getUnit());
    attackerMut.takeDamage(damage);
    if (damage > 0) {
        Battle::addXp(MapUnitCombatant(*interceptor), 2, attackerMut);
    }

    addInterceptionNotifications(attackerMut, *interceptor, damage);

    return Battle::DamageDealt(0, damage);
}

void AirInterception::addInterceptionNotifications(
    const MapUnitCombatant& attacker,
    MapUnit& interceptor,
    int damage) {
    const std::string attackerName = attacker.getName();
    const std::string& interceptorName = interceptor.name;
    const std::string damageStr = std::to_string(damage);

    const auto locations = LocationAction::toActions(
        std::vector<map::HexCoord>{interceptor.getTile().position,
                                   attacker.getUnit().getTile().position});

    std::string attackerText;
    if (!attacker.isDefeated()) {
        attackerText = "Our [" + attackerName + "] ([-" + damageStr +
                       "] HP) was attacked by an intercepting [" + interceptorName + "] ([-0] HP)";
    } else if (resolveCivViewableTilesContains(attacker.getCivInfo(), interceptor.getTile())) {
        attackerText = "Our [" + attackerName + "] ([-" + damageStr +
                       "] HP) was destroyed by an intercepting [" + interceptorName + "] ([-0] HP)";
    } else {
        attackerText = "Our [" + attackerName + "] ([-" + damageStr +
                       "] HP) was destroyed by an unknown interceptor";
    }

    resolveAddCivNotification(
        attacker.getCivInfo(),
        attackerText,
        {std::make_shared<LocationAction>(interceptor.getTile().position)},
        NotificationCategory::War,
        {attackerName, NotificationIcon::War, interceptorName});

    std::string interceptorText;
    if (attacker.isDefeated()) {
        interceptorText = "Our [" + interceptorName +
                          "] ([-0] HP) intercepted and destroyed an enemy [" + attackerName +
                          "] ([-" + damageStr + "] HP)";
    } else {
        interceptorText = "Our [" + interceptorName +
                          "] ([-0] HP) intercepted and attacked an enemy [" + attackerName +
                          "] ([-" + damageStr + "] HP)";
    }

    resolveAddCivNotification(
        interceptor.getCiv(),
        interceptorText,
        locations,
        NotificationCategory::War,
        {interceptorName, NotificationIcon::War, attackerName});
}

} // namespace unciv::logic::battle
