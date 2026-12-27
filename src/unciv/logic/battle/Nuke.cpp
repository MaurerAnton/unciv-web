#include "unciv/logic/battle/Nuke.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/battle/AirInterception.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using civilization::CivilopediaAction;
using civilization::LocationAction;
using civilization::NotificationAction;
using civilization::NotificationCategory;
using civilization::NotificationCategoryUtil;
using civilization::NotificationIcon;
using civilization::PopupAlert;
using civilization::diplomacy::DiplomacyManager;
using civilization::diplomacy::DiplomaticModifiers;
using civilization::diplomacy::DiplomaticStatus;
using civilization::managers::TechManager;
using civilization::managers::UnitManager;
using civilization::managers::quests::QuestManager;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionModifiers;
using map::tile::RoadStatus;
using map::tile::Tile;
using models::ruleset::tile::Terrain;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

int parseIntStrict(std::string_view text) {
    return std::stoi(std::string(text));
}

float parseFloatStrict(std::string_view text) {
    return std::stof(std::string(text));
}

/** Mirrors `String.toPercent() = 1f + toFloat() / 100f`. */
float stringToPercent(std::string_view text) {
    return 1.0f + parseFloatStrict(text) / 100.0f;
}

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

std::string resolveCivId(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getCivId) {
        return bHooks.getCivId(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivId) {
        return diploHooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return {};
}

std::string resolveCivName(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivName) {
        return cityHooks.getCivName(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivName) {
        return diploHooks.getCivName(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivName) {
        return popupHooks.getCivName(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivName) {
        return questHooks.getCivName(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivName) {
        return techHooks.getCivName(civ);
    }
    return resolveCivId(civ);
}

bool resolveIsCivDefeated(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivDefeated) {
        return cityHooks.isCivDefeated(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivDefeated) {
        return diploHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.isCivDefeated) {
        return questHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivAlive(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAlive) {
        return cityHooks.isCivAlive(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivAlive) {
        return diploHooks.isCivAlive(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAlive) {
        return tileHooks.isCivAlive(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.isCivAlive) {
        return questHooks.isCivAlive(civ);
    }
    return !resolveIsCivDefeated(civ);
}

bool resolveIsCivBarbarian(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
        return unitHooks.isCivBarbarian(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivBarbarian) {
        return diploHooks.isCivBarbarian(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCivBarbarian) {
        return baseUnitHooks.isCivBarbarian(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivBarbarian) {
        return triggerHooks.isCivBarbarian(&civ);
    }
    return false;
}

bool resolveCivKnowsCiv(const Civilization& civ, const Civilization& other) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, other);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civKnowsCiv) {
        return cityHooks.civKnowsCiv(civ, other);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.civKnowsCiv) {
        return diploHooks.civKnowsCiv(civ, other);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, other);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.civKnowsCiv) {
        return questHooks.civKnowsCiv(civ, other);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.civKnowsCiv) {
        return triggerHooks.civKnowsCiv(&civ, &other);
    }
    return false;
}

DiplomacyManager* resolveCivDiplomacyManager(const Civilization& civ, const Civilization& other) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivDiplomacyManager) {
        return hooks.getCivDiplomacyManager(civ, other);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivDiplomacyManager) {
        return diploHooks.getCivDiplomacyManager(civ, other);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks();
        questHooks.getCivDiplomacyManager) {
        return questHooks.getCivDiplomacyManager(civ, other);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getDiplomacyManager) {
        return popupHooks.getDiplomacyManager(const_cast<Civilization&>(civ),
                                              const_cast<Civilization&>(other));
    }
    return nullptr;
}

gdx::OrderedMap<std::string, int> resolveCivResourcesByName(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivResourcesByName) {
        return hooks.getCivResourcesByName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivResourcesByName) {
        return cityHooks.getCivResourcesByName(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivResourcesByName) {
        return baseUnitHooks.getCivResourcesByName(civ);
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.getCivResourcesByName) {
        return actionHooks.getCivResourcesByName(civ);
    }
    return {};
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
                triggerActions.push_back(TriggerNotificationAction::location(
                    TriggerHexCoord{locAction->location().x, locAction->location().y}));
            } else if (const auto* pediaAction =
                           dynamic_cast<const CivilopediaAction*>(action.get())) {
                triggerActions.push_back(
                    TriggerNotificationAction::civilopedia(pediaAction->link()));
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

bool Nuke::mayUseNuke(const MapUnitCombatant& nuke, const Tile& targetTile) {
    const Civilization& attackerCiv = nuke.getCivInfo();
    const Tile& launchTile = nuke.getTile();

    if (&launchTile == &targetTile) {
        return false;
    }
    if (!targetTile.isExplored(attackerCiv)) {
        return false;
    }
    // Can only nuke in unit's range, visibility (line of sight) doesn't matter
    if (launchTile.aerialDistanceTo(targetTile) > nuke.getUnit().getRange()) {
        return false;
    }

    bool canNuke = true;

    const auto checkDefenderCiv = [&attackerCiv, &canNuke](Civilization* defenderCiv) {
        if (defenderCiv == nullptr) {
            return;
        }
        // Allow nuking yourself! (Civ5 source: CvUnit::isNukeVictim)
        if (defenderCiv == &attackerCiv || resolveIsCivDefeated(*defenderCiv)) {
            return;
        }
        if (resolveIsCivBarbarian(*defenderCiv)) {
            return;
        }
        // Barbarians have no diplomacy with anyone but are at war with everyone
        if (resolveIsCivBarbarian(attackerCiv)) {
            return;
        }
        // Gleaned from Civ5 source - this disallows nuking unknown civs even in invisible tiles
        // https://github.com/Gedemon/Civ5-DLL/blob/master/CvGameCoreDLL_Expansion1/CvUnit.cpp#L5056
        // https://github.com/Gedemon/Civ5-DLL/blob/master/CvGameCoreDLL_Expansion1/CvTeam.cpp#L986
        if (DiplomacyManager* dm = resolveCivDiplomacyManager(attackerCiv, *defenderCiv);
            dm != nullptr && dm->canAttack()) {
            return;
        }
        canNuke = false;
    };

    const int blastRadius = nuke.getUnit().getNukeBlastRadius();
    targetTile.forEachTileInDistance(blastRadius, [&checkDefenderCiv](Tile& tile) {
        checkDefenderCiv(tile.getOwner());
        const std::shared_ptr<ICombatant> combatant = Battle::getMapCombatantOfTile(tile);
        checkDefenderCiv(combatant != nullptr ? &combatant->getCivInfo() : nullptr);
    });
    return canNuke;
}

void Nuke::NUKE(const MapUnitCombatant& attacker, Tile& targetTile) {
    Civilization& attackingCiv = attacker.getCivInfo();
    const auto nuclearUniques = attacker.getUnit().getMatchingUniques(UniqueType::NuclearWeapon);
    if (nuclearUniques.empty() || nuclearUniques.front() == nullptr ||
        nuclearUniques.front()->params.empty()) {
        return;
    }
    const int nukeStrength = parseIntStrict(nuclearUniques.front()->params[0]);

    const auto blastRadiusUniques = attacker.getUnit().getMatchingUniques(UniqueType::BlastRadius);
    const int blastRadius = (!blastRadiusUniques.empty() && blastRadiusUniques.front() != nullptr &&
                             !blastRadiusUniques.front()->params.empty())
                                ? parseIntStrict(blastRadiusUniques.front()->params[0])
                                : 2;

    const std::vector<Tile*> hitTiles = targetTile.getTilesInDistance(blastRadius);

    const auto [hitCivsTerritory, notifyDeclaredWarCivs] =
        declareWarOnHitCivs(attackingCiv, hitTiles, attacker, targetTile);

    addNukeNotifications(targetTile, attacker, notifyDeclaredWarCivs, attackingCiv,
                         hitCivsTerritory);

    if (attacker.isDefeated()) {
        return;
    }

    attacker.getUnit().attacksSinceTurnStart.push_back(targetTile.position);

    // Collect owners of hit units and cities before the blast destroys them
    gdx::OrderedSet<Civilization*> nukedCivs;
    for (Tile* tile : hitTiles) {
        if (tile == nullptr) {
            continue;
        }
        for (MapUnit* unit : tile->getUnits()) {
            if (unit != nullptr && unit->hasCiv() && &unit->getCiv() != &attackingCiv) {
                nukedCivs.insert(&unit->getCiv());
            }
        }
        if (tile->isCityCenter()) {
            City* city = tile->getCity();
            if (city != nullptr && city->civ != nullptr && city->civ != &attackingCiv) {
                nukedCivs.insert(city->civ);
            }
        }
    }

    for (Tile* tile : hitTiles) {
        if (tile == nullptr) {
            continue;
        }
        // Handle complicated effects
        doNukeExplosionForTile(attacker, *tile, nukeStrength, &targetTile == tile);
    }

    // Instead of postBattleAction() just destroy the unit, all other functions are not relevant
    if (attacker.getUnit().hasUnique(UniqueType::SelfDestructs)) {
        attacker.getUnit().destroy();
    }

    for (Civilization* civ : nukedCivs) {
        if (civ == nullptr) {
            continue;
        }
        if (DiplomacyManager* dm = resolveCivDiplomacyManager(*civ, attackingCiv)) {
            dm->setModifier(DiplomaticModifiers::UsedNuclearWeapons, -50.0f);
        }
    }

    if (!attacker.isDefeated()) {
        attacker.getUnit().attacksThisTurn += 1;
    }
}

void Nuke::addNukeNotifications(
    const Tile& targetTile,
    const MapUnitCombatant& attacker,
    const std::vector<Civilization*>& notifyDeclaredWarCivs,
    Civilization& attackingCiv,
    const std::vector<Civilization*>& hitCivsTerritory) {
    const std::string attackerName = attacker.getName();
    const std::vector<std::shared_ptr<NotificationAction>> nukeNotificationAction = {
        std::make_shared<LocationAction>(targetTile.position),
        std::make_shared<CivilopediaAction>("Units/" + attackerName)
    };

    // If the nuke has been intercepted and destroyed then it fails to detonate
    if (attacker.isDefeated()) {
        // Notify attacker that they are now at war for the attempt
        for (Civilization* defendingCiv : notifyDeclaredWarCivs) {
            if (defendingCiv == nullptr) {
                continue;
            }
            const std::string defendingCivId = resolveCivId(*defendingCiv);
            const std::string defendingCivName = resolveCivName(*defendingCiv);
            resolveAddCivNotification(
                attackingCiv,
                "After an attempted attack by our [" + attackerName + "], [" +
                    (!defendingCivId.empty() ? defendingCivId : defendingCivName) +
                    "] has declared war on us!",
                nukeNotificationAction,
                NotificationCategory::Diplomacy,
                {defendingCivName, NotificationIcon::War, attackerName});
        }
        return;
    }

    // Notify attacker that they are now at war
    for (Civilization* defendingCiv : notifyDeclaredWarCivs) {
        if (defendingCiv == nullptr) {
            continue;
        }
        const std::string defendingCivId = resolveCivId(*defendingCiv);
        const std::string defendingCivName = resolveCivName(*defendingCiv);
        resolveAddCivNotification(
            attackingCiv,
            "After being hit by our [" + attackerName + "], [" +
                (!defendingCivId.empty() ? defendingCivId : defendingCivName) +
                "] has declared war on us!",
            nukeNotificationAction,
            NotificationCategory::Diplomacy,
            {defendingCivName, NotificationIcon::War, attackerName});
    }

    // Message all other civs
    const std::string attackingCivName = resolveCivName(attackingCiv);
    for (Civilization* otherCiv : resolveGameInfoCivilizations(attackingCiv)) {
        if (otherCiv == nullptr || !resolveIsCivAlive(*otherCiv) || otherCiv == &attackingCiv) {
            continue;
        }
        const bool inTerritory = std::find(hitCivsTerritory.begin(),
                                           hitCivsTerritory.end(),
                                           otherCiv) != hitCivsTerritory.end();
        if (inTerritory) {
            resolveAddCivNotification(
                *otherCiv,
                "A(n) [" + attackerName + "] from [" + attackingCivName +
                    "] has exploded in our territory!",
                nukeNotificationAction,
                NotificationCategory::War,
                {attackingCivName, NotificationIcon::War, attackerName});
        } else if (resolveCivKnowsCiv(*otherCiv, attackingCiv)) {
            resolveAddCivNotification(
                *otherCiv,
                "A(n) [" + attackerName + "] has been detonated by [" + attackingCivName + "]!",
                nukeNotificationAction,
                NotificationCategory::War,
                {attackingCivName, NotificationIcon::War, attackerName});
        } else {
            resolveAddCivNotification(
                *otherCiv,
                "A(n) [" + attackerName + "] has been detonated by [an unknown civilization]!",
                nukeNotificationAction,
                NotificationCategory::War,
                {NotificationIcon::War, attackerName});
        }
    }
}

std::pair<std::vector<Civilization*>, std::vector<Civilization*>> Nuke::declareWarOnHitCivs(
    Civilization& attackingCiv,
    const std::vector<Tile*>& hitTiles,
    const MapUnitCombatant& attacker,
    Tile& targetTile) {
    // Declare war on the owners of all hit tiles
    std::vector<Civilization*> notifyDeclaredWarCivs;

    const auto tryDeclareWar = [&attackingCiv, &notifyDeclaredWarCivs](Civilization& civSuffered) {
        if (&civSuffered != &attackingCiv && resolveCivKnowsCiv(civSuffered, attackingCiv)) {
            DiplomacyManager* sufferedDiplomacy =
                resolveCivDiplomacyManager(civSuffered, attackingCiv);
            if (sufferedDiplomacy != nullptr &&
                sufferedDiplomacy->diplomaticStatus != DiplomaticStatus::War) {
                if (DiplomacyManager* attackerDiplomacy =
                        resolveCivDiplomacyManager(attackingCiv, civSuffered)) {
                    attackerDiplomacy->declareWar();
                }
                if (std::find(notifyDeclaredWarCivs.begin(),
                              notifyDeclaredWarCivs.end(),
                              &civSuffered) == notifyDeclaredWarCivs.end()) {
                    notifyDeclaredWarCivs.push_back(&civSuffered);
                }
            }
        }
    };

    gdx::OrderedSet<Civilization*> distinctOwners;
    for (Tile* tile : hitTiles) {
        if (tile == nullptr) {
            continue;
        }
        if (Civilization* owner = tile->getOwner()) {
            distinctOwners.insert(owner);
        }
    }

    std::vector<Civilization*> hitCivsTerritory;
    hitCivsTerritory.reserve(distinctOwners.size());
    for (Civilization* hitCiv : distinctOwners) {
        hitCivsTerritory.push_back(hitCiv);
        tryDeclareWar(*hitCiv);
    }

    // Declare war on all potentially hit units. They'll try to intercept the nuke before it drops.
    gdx::OrderedSet<Civilization*> distinctUnitCivs;
    for (Tile* tile : hitTiles) {
        if (tile == nullptr) {
            continue;
        }
        for (MapUnit* unit : tile->getUnits()) {
            if (unit != nullptr && unit->hasCiv() && &unit->getCiv() != &attackingCiv) {
                distinctUnitCivs.insert(&unit->getCiv());
            }
        }
    }

    for (Civilization* civWhoseUnitWasAttacked : distinctUnitCivs) {
        tryDeclareWar(*civWhoseUnitWasAttacked);
        if (attacker.getUnit().getBaseUnit().isAirUnit() && !attacker.isDefeated()) {
            AirInterception::tryInterceptAirAttack(
                attacker,
                targetTile,
                *civWhoseUnitWasAttacked,
                nullptr);
        }
    }

    return {std::move(hitCivsTerritory), std::move(notifyDeclaredWarCivs)};
}

void Nuke::doNukeExplosionForTile(
    const MapUnitCombatant& attacker,
    Tile& tile,
    int nukeStrength,
    bool isGroundZero) {
    // https://forums.civfanatics.com/resources/unit-guide-modern-future-units-g-k.25628/
    // https://www.carlsguides.com/strategy/civilization5/units/aircraft-nukes.ph
    // Testing done by Ravignir
    // Original Civ5 source code: GenerateNuclearExplosionDamage(), ApplyNuclearExplosionDamage()
    GameContext tileContext = attacker.getUnit().cache.state.copy();
    tileContext.tile = &tile;

    float damageModifierFromMissingResource = 1.0f;
    const auto civResources = resolveCivResourcesByName(attacker.getCivInfo());
    const bool isAttackerBarbarian = resolveIsCivBarbarian(attacker.getCivInfo());
    for (const auto& [resource, reqAmount] : attacker.getUnit().getResourceRequirementsPerTurn()) {
        (void)reqAmount;
        const int* available = civResources.getPtr(resource);
        if (available != nullptr && *available < 0 && !isAttackerBarbarian) {
            damageModifierFromMissingResource *= 0.5f;
        }
    }

    float buildingModifier = 1.0f; // In Civ5 a bunker mitigates damage to garrison, even if the city is destroyed

    // Damage city and reduce its population
    City* city = tile.getCity();
    if (city != nullptr && tile.position == city->location) {
        CityCombatant cityCombatant(*city);
        const GameContext attackContext(GameContext::Params{
            .civInfo = &attacker.getCivInfo(),
            .tile = &tile,
            .ourCombatant = const_cast<MapUnitCombatant*>(&attacker),
            .theirCombatant = &cityCombatant
        });
        buildingModifier = getAggregateModifier(*city, UniqueType::GarrisonDamageFromNukes);
        doNukeExplosionDamageToCity(*city, nukeStrength, damageModifierFromMissingResource,
                                    attackContext);
        Battle::postBattleNotifications(attacker, cityCombatant, city->getCenterTile());
        if (city->civ != nullptr) {
            Battle::destroyIfDefeated(*city->civ, attacker.getCivInfo(), city->location);
        }
    }

    // Damage and/or destroy units on the tile (snapshot vector to avoid concurrent modification)
    const std::vector<MapUnit*> unitsSnapshot = tile.getUnits();
    for (MapUnit* unit : unitsSnapshot) {
        if (unit == nullptr) {
            continue;
        }
        MapUnitCombatant defender(*unit);
        const GameContext attackContext(GameContext::Params{
            .civInfo = &attacker.getCivInfo(),
            .tile = &tile,
            .ourCombatant = const_cast<MapUnitCombatant*>(&attacker),
            .theirCombatant = &defender
        });
        gdx::Random rng = attackContext.stateBasedRandom("Nuke.doNukeExplosionForTile");

        int baseDamage = 0;
        if (isGroundZero || nukeStrength >= 2) {
            baseDamage = 100;
        } else if (nukeStrength == 1) {
            // Civ5 constants: NUKE_UNIT_DAMAGE_BASE / NUKE_UNIT_DAMAGE_RAND_1 / NUKE_UNIT_DAMAGE_RAND_2
            baseDamage = 30 + rng.nextInt(40) + rng.nextInt(40);
        } else {
            // Level 0 does not exist in Civ5 (it treats units same as level 2)
            baseDamage = 20 + rng.nextInt(30);
        }

        // Mirrors `+ 1f.ulp` in Kotlin (std::numeric_limits<float>::epsilon() == 2^-23)
        const int damage = static_cast<int>(
            static_cast<float>(baseDamage) * buildingModifier *
                damageModifierFromMissingResource +
            std::numeric_limits<float>::epsilon());

        if (unit->isCivilian()) {
            if (unit->health - damage <= 40) { // Civ5: NUKE_NON_COMBAT_DEATH_THRESHOLD = 60
                unit->destroy();
            }
        } else {
            defender.takeDamage(damage);
        }
        Battle::postBattleNotifications(attacker, defender, defender.getTile());
        Battle::destroyIfDefeated(defender.getCivInfo(), attacker.getCivInfo());
    }

    // Pillage improvements, pillage roads, add fallout
    if (tile.isCityCenter()) {
        return; // Never touch city centers - if they survived
    }

    // Preserve exact upstream caller string "Nuke.doExplosionForTile" for deterministic RNG parity.
    gdx::Random tileRng = tileContext.stateBasedRandom("Nuke.doExplosionForTile");
    if (tile.terrainHasUnique(UniqueType::DestroyableByNukesChance)) {
        // Snapshot terrainFeatureObjects because removeTerrainFeature mutates it in place.
        const std::vector<const Terrain*> featuresSnapshot = tile.terrainFeatureObjects;
        for (const Terrain* terrainFeature : featuresSnapshot) {
            if (terrainFeature == nullptr) {
                continue;
            }
            terrainFeature->forEachMatchingUnique(
                UniqueType::DestroyableByNukesChance,
                GameContext::emptyState(),
                [&tile, terrainFeature, isGroundZero, &tileRng](const Unique& unique) {
                    if (unique.params.empty()) {
                        return;
                    }
                    const float chance = parseFloatStrict(unique.params[0]) / 100.0f;
                    if ((chance > 0.0f && isGroundZero) || tileRng.nextFloat() < chance) {
                        tile.removeTerrainFeature(terrainFeature->name);
                        applyPillageAndFallout(tile);
                    }
                });
        }
    } else if (isGroundZero || tileRng.nextFloat() < 0.5f) { // Civ5: NUKE_FALLOUT_PROB
        applyPillageAndFallout(tile);
    }
}

void Nuke::applyPillageAndFallout(Tile& tile) {
    const TileImprovement* improvement = tile.getUnpillagedTileImprovement();
    if (improvement != nullptr && !improvement->hasUnique(UniqueType::Irremovable)) {
        if (improvement->hasUnique(UniqueType::Unpillagable)) {
            tile.removeImprovement();
        } else {
            tile.setPillaged();
        }
    }
    if (tile.getUnpillagedRoad() != RoadStatus::None) {
        tile.setPillaged();
    }
    if (tile.isWater || tile.isImpassible() ||
        gdx::contains(tile.terrainFeatures, std::string("Fallout"))) {
        return;
    }
    tile.addTerrainFeature("Fallout");
}

void Nuke::doNukeExplosionDamageToCity(
    City& targetedCity,
    int nukeStrength,
    float damageModifierFromMissingResource,
    const GameContext& context) {
    // Original Capitals must be protected; canBeDestroyed is responsible for that check.
    // The justCaptured = true parameter is what allows other Capitals to suffer normally.
    if ((nukeStrength > 2 || (nukeStrength > 1 && targetedCity.population.population < 5)) &&
        targetedCity.canBeDestroyed(true)) {
        targetedCity.destroyCity();
        return;
    }

    CityCombatant cityCombatant(targetedCity);
    gdx::Random rng = context.stateBasedRandom("Nuke.doNukeExplosionDamageToCity");
    cityCombatant.takeDamage(static_cast<int>(
        static_cast<float>(cityCombatant.getHealth()) * 0.5f * damageModifierFromMissingResource));

    // Difference to original: Civ5 rounds population loss down twice - before and after bomb shelters
    float popLossFraction = 1.0f; // hypothetical nukeStrength 3 -> always to 1 pop
    if (nukeStrength == 0) {
        popLossFraction = 0.0f;
    } else if (nukeStrength == 1) {
        popLossFraction = static_cast<float>(30 + rng.nextInt(20) + rng.nextInt(20)) / 100.0f;
    } else if (nukeStrength == 2) {
        popLossFraction = static_cast<float>(60 + rng.nextInt(10) + rng.nextInt(10)) / 100.0f;
    }

    const int populationLoss = static_cast<int>(
        static_cast<float>(targetedCity.population.population) *
        getAggregateModifier(targetedCity, UniqueType::PopulationLossFromNukes) *
        popLossFraction);
    targetedCity.population.addPopulation(-populationLoss);
}

float Nuke::getAggregateModifier(const City& city, UniqueType uniqueType) {
    float modifier = 1.0f;
    city.forEachMatchingUnique(
        uniqueType,
        GameContext::emptyState(),
        [&city, &modifier](const Unique& unique) {
            if (unique.params.size() >= 2U && city.matchesInFilter(unique.params[1])) {
                modifier *= stringToPercent(unique.params[0]);
            }
        });
    return modifier;
}

} // namespace unciv::logic::battle
