#include "unciv/logic/battle/BattleUnitCapture.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::AlertType;
using civilization::Civilization;
using civilization::LocationAction;
using civilization::MapUnitAction;
using civilization::NotificationAction;
using civilization::NotificationCategory;
using civilization::NotificationCategoryUtil;
using civilization::NotificationIcon;
using civilization::PlayerType;
using civilization::PlayerTypeUtil;
using civilization::PopupAlert;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::TechManager;
using civilization::managers::UnitManager;
using civilization::managers::quests::QuestManager;
using map::HexCoord;
using map::TileMap;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionModifiers;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ruleset::Ruleset;
using models::ruleset::unique::Conditionals;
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

std::uint32_t javaFloatToIntBits(float value) noexcept {
    if (std::isnan(value)) {
        return 0x7fc00000U;
    }
    return std::bit_cast<std::uint32_t>(value);
}

std::int32_t libgdxVector2HashCode(const gdx::Vector2& v) noexcept {
    std::uint32_t result = 1U;
    result = 31U * result + javaFloatToIntBits(v.x);
    result = 31U * result + javaFloatToIntBits(v.y);
    return static_cast<std::int32_t>(result);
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

const Ruleset* resolveRuleset(const Civilization& civ, const MapUnit* fallbackUnit = nullptr) {
    if (const GameInfo* gi = resolveCivGameInfo(civ)) {
        if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoRuleset) {
            if (const Ruleset* rs = hooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = bHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = cityHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = unitHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = tileHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
        if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
            if (const Ruleset* rs = condHooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        if (const Ruleset* rs = baseUnitHooks.getCivRuleset(civ)) {
            return rs;
        }
    }
    return fallbackUnit != nullptr ? fallbackUnit->getRulesetOrNull() : nullptr;
}

int resolveCivGameInfoTurns(const Civilization& civ) {
    const GameInfo* gi = resolveCivGameInfo(civ);
    if (gi == nullptr) {
        return 0;
    }
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(*gi);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getGameInfoTurns) {
        return bHooks.getGameInfoTurns(*gi);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(*gi);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getGameInfoTurns) {
        return diploHooks.getGameInfoTurns(*gi);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoTurns) {
        return techHooks.getGameInfoTurns(*gi);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(*gi);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        return ctxHooks.getGameInfoTurns(gi).value_or(0);
    }
    return 0;
}

void resolveAddCivGold(Civilization& civ, int amount) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.addCivGold) {
        unitHooks.addCivGold(civ, amount);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivGold) {
        cityHooks.addCivGold(civ, amount);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.addCivGold) {
        diploHooks.addCivGold(civ, amount);
        return;
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks(); actionHooks.addCivGold) {
        actionHooks.addCivGold(civ, amount);
    }
}

bool resolveIsCivCityState(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCityState) {
        return cityHooks.isCivCityState(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivCityState) {
        return diploHooks.isCivCityState(civ);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.isCivCityState) {
        return moveHooks.isCivCityState(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCityState) {
        return popupHooks.isCityState(civ);
    }
    return false;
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
    return true;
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

PlayerType resolveCivPlayerType(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivPlayerType) {
        return diploHooks.getCivPlayerType(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivPlayerType) {
        return techHooks.getCivPlayerType(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivPlayerType) {
        return questHooks.getCivPlayerType(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(tileHooks.getCivPlayerType(civ));
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(actionHooks.getCivPlayerType(civ));
    }
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivHuman) {
        return hooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivHuman) {
        return cityHooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    return PlayerType::AI;
}

void resolveAddCivPopupAlert(Civilization& civ, const PopupAlert& alert) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivPopupAlert) {
        cityHooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.addCivPopupAlert) {
        diploHooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.addCivPopupAlert) {
        techHooks.addCivPopupAlert(civ, alert);
    }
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
            } else if (const auto* mapUnitAction =
                           dynamic_cast<const MapUnitAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeMapUnit(
                    TriggerHexCoord{mapUnitAction->location().x, mapUnitAction->location().y},
                    mapUnitAction->id()));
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

MapUnit* resolvePlaceUnitNearTileByName(Civilization& civ,
                                        const HexCoord& position,
                                        const std::string& unitName,
                                        Tile* fallbackTile) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.placeUnitNearTileByName) {
        return hooks.placeUnitNearTileByName(civ, position, unitName);
    }
    if (hooks.getCivUnitManager) {
        if (UnitManager* unitManager = hooks.getCivUnitManager(civ)) {
            return unitManager->placeUnitNearTile(position, unitName);
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivUnitManager) {
        if (UnitManager* unitManager = diploHooks.getCivUnitManager(civ)) {
            return unitManager->placeUnitNearTile(position, unitName);
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.placeUnitNearTileByNameForCiv) {
        return triggerHooks.placeUnitNearTileByNameForCiv(
            &civ, TriggerHexCoord{position.x, position.y}, unitName);
    }
    if (fallbackTile != nullptr && fallbackTile->tileMap != nullptr) {
        return fallbackTile->tileMap->placeUnitNearTile(position, unitName, civ);
    }
    return nullptr;
}

MapUnit* resolvePlaceUnitNearTileByBaseUnit(Civilization& civ,
                                            const HexCoord& position,
                                            const BaseUnit& baseUnit,
                                            std::optional<int> unitId,
                                            Tile* fallbackTile) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.placeUnitNearTileByBaseUnit) {
        return hooks.placeUnitNearTileByBaseUnit(civ, position, baseUnit, unitId);
    }
    if (hooks.getCivUnitManager) {
        if (UnitManager* unitManager = hooks.getCivUnitManager(civ)) {
            return unitManager->placeUnitNearTile(position, baseUnit, unitId);
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivUnitManager) {
        if (UnitManager* unitManager = diploHooks.getCivUnitManager(civ)) {
            return unitManager->placeUnitNearTile(position, baseUnit, unitId);
        }
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.placeUnitNearTile) {
        return unitHooks.placeUnitNearTile(civ, position, baseUnit, unitId, nullptr);
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.placeUnitNearTile) {
        return actionHooks.placeUnitNearTile(civ, position, baseUnit, unitId, nullptr);
    }
    if (fallbackTile != nullptr && fallbackTile->tileMap != nullptr) {
        return fallbackTile->tileMap->placeUnitNearTile(position, baseUnit, civ, unitId);
    }
    return nullptr;
}

} // namespace

bool BattleUnitCapture::tryCaptureMilitaryUnit(const ICombatant& attacker,
                                               const ICombatant& defender,
                                               Tile& attackedTile) {
    // https://forums.civfanatics.com/threads/prize-ships-for-land-units.650196/
    // https://civilization.fandom.com/wiki/Module:Data/Civ5/GK/Defines
    // There are 3 ways of capturing a unit, we separate them for cleaner code but we also need
    // to ensure a unit isn't captured twice.

    const auto* defenderUnit = dynamic_cast<const MapUnitCombatant*>(&defender);
    const auto* attackerUnit = dynamic_cast<const MapUnitCombatant*>(&attacker);
    if (defenderUnit == nullptr || attackerUnit == nullptr) {
        return false;
    }

    const GameContext uncapturableContext(GameContext::Params{
        .unit = &defenderUnit->getUnit(),
        .ourCombatant = const_cast<MapUnitCombatant*>(defenderUnit),
        .theirCombatant = const_cast<MapUnitCombatant*>(attackerUnit),
        .attackedTile = &attackedTile
    });
    if (defenderUnit->hasUnique(UniqueType::Uncapturable, uncapturableContext)) {
        return false;
    }

    if (!defenderUnit->isDefeated() || defenderUnit->getUnit().isCivilian()) {
        return false;
    }

    // Due to the way OR operators short-circuit, calling just A() || B() means B isn't called if A is true.
    // Therefore we run all functions before checking if one is true.
    const bool prizeCaptured = unitCapturedPrizeShipsUnique(*attackerUnit, *defenderUnit);
    const bool gainCaptured = unitGainFromDefeatingUnit(*attackerUnit, *defenderUnit);
    const bool wasUnitCaptured = prizeCaptured || gainCaptured;

    if (!wasUnitCaptured) {
        return false;
    }

    // This is called after takeDamage and so the defeated defender is already destroyed and
    // thus removed from the tile - but MapUnit::destroy() will not clear the unit's currentTile.
    // Therefore placeUnitNearTile will place the new unit exactly where the defender was.
    return spawnCapturedUnit(*defenderUnit, *attackerUnit);
}

bool BattleUnitCapture::unitCapturedPrizeShipsUnique(const MapUnitCombatant& attacker,
                                                     const MapUnitCombatant& defender) {
    const auto captureUniques = attacker.getUnit().getMatchingUniques(UniqueType::KillUnitCapture);
    const bool anyMatch = std::any_of(
        captureUniques.begin(),
        captureUniques.end(),
        [&defender](const Unique* unique) {
            return unique != nullptr &&
                   !unique->params.empty() &&
                   defender.matchesFilter(unique->params[0]);
        });
    if (!anyMatch) {
        return false;
    }

    const float captureChance = std::min(
        0.8f,
        0.1f + static_cast<float>(attacker.getAttackingStrength(&defender)) /
                   static_cast<float>(defender.getDefendingStrength(&attacker)) * 0.4f);

    // Between 0 and 1. Defaults to turn and location-based random to avoid save scumming.
    const int turns = resolveCivGameInfoTurns(attacker.getCivInfo());
    const std::int32_t posHash = libgdxVector2HashCode(defender.getTile().position.toVector2());
    const std::int32_t seed32 =
        static_cast<std::int32_t>(static_cast<std::uint32_t>(turns) *
                                  static_cast<std::uint32_t>(posHash));
    gdx::Random random(static_cast<std::int64_t>(seed32));
    return random.nextFloat() <= captureChance;
}

bool BattleUnitCapture::unitGainFromDefeatingUnit(const MapUnitCombatant& attacker,
                                                  const MapUnitCombatant& defender) {
    if (!attacker.isMelee()) {
        return false;
    }
    bool unitCaptured = false;
    const GameContext state(GameContext::Params{
        .civInfo = &attacker.getCivInfo(),
        .ourCombatant = const_cast<MapUnitCombatant*>(&attacker),
        .theirCombatant = const_cast<MapUnitCombatant*>(&defender)
    });
    for (const Unique* unique :
         attacker.getMatchingUniques(UniqueType::GainFromDefeatingUnit, state, true)) {
        if (unique == nullptr || unique->params.size() < 2U) {
            continue;
        }
        if (defender.getUnit().matchesFilter(unique->params[0])) {
            resolveAddCivGold(attacker.getCivInfo(), parseIntStrict(unique->params[1]));
            unitCaptured = true;
        }
    }
    return unitCaptured;
}

bool BattleUnitCapture::spawnCapturedUnit(const MapUnitCombatant& defender,
                                          const MapUnitCombatant& attacker) {
    Tile& defenderTile = defender.getTile();
    MapUnit* addedUnit = resolvePlaceUnitNearTileByName(
        attacker.getCivInfo(), defenderTile.position, defender.getName(), &defenderTile);
    if (addedUnit == nullptr) {
        return false;
    }

    addedUnit->currentMovement = 0.0f;
    addedUnit->health = 50;

    resolveAddCivNotification(
        attacker.getCivInfo(),
        "An enemy [" + defender.getName() + "] has joined us!",
        {std::make_shared<MapUnitAction>(*addedUnit)},
        NotificationCategory::War,
        {defender.getName()});

    resolveAddCivNotification(
        defender.getCivInfo(),
        "An enemy [" + attacker.getName() + "] has captured our [" + defender.getName() + "]",
        {std::make_shared<LocationAction>(defender.getTile().position)},
        NotificationCategory::War,
        {attacker.getName(), NotificationIcon::War, defender.getName()});

    const std::shared_ptr<MapUnit> civilianUnit = defenderTile.civilianUnit;
    // placeUnitNearTile might not have spawned the unit in exactly this tile, in which case
    // no capture would have happened on this tile. So we need to do that here.
    if (&addedUnit->getTile() != &defenderTile && civilianUnit != nullptr) {
        captureCivilianUnit(attacker, MapUnitCombatant(*civilianUnit));
    }
    return true;
}

void BattleUnitCapture::captureCivilianUnit(const ICombatant& attacker,
                                            const MapUnitCombatant& defender,
                                            bool checkDefeat) {
    Civilization& attackerCiv = attacker.getCivInfo();
    if (&attackerCiv == &defender.getCivInfo()) {
        throw std::invalid_argument("Can't capture our own unit!");
    }

    // Need to save this because if the unit is captured its owner will be overwritten.
    Civilization& defenderCiv = defender.getCivInfo();

    MapUnit& capturedUnit = defender.getUnit();
    // Stop current action
    capturedUnit.action.reset();
    capturedUnit.automated = false;

    Tile& capturedUnitTile = capturedUnit.getTile();
    Civilization* originalOwner = capturedUnit.originalOwningCiv();

    bool wasDestroyedInstead = false;
    if (capturedUnit.hasUnique(UniqueType::Uncapturable)) {
        // Uncapturable units are destroyed
        capturedUnit.destroy();
        wasDestroyedInstead = true;
    } else if (resolveIsCivCityState(attackerCiv) &&
               (capturedUnit.hasUnique(UniqueType::FoundCity,
                                       GameContext::ignoreConditionalsContext()) ||
                capturedUnit.hasUnique(UniqueType::FoundPuppetCity,
                                       GameContext::ignoreConditionalsContext()))) {
        // City states can never capture settlers at all (same with puppet city settlers)
        capturedUnit.destroy();
        wasDestroyedInstead = true;
    } else if (&attackerCiv == originalOwner) {
        // Is it our old unit? Then it is recaptured without converting settlers to workers.
        capturedUnit.capturedBy(attackerCiv);
    } else if (resolveIsCivBarbarian(defenderCiv) &&
               originalOwner != nullptr &&
               !resolveIsCivBarbarian(*originalOwner) &&
               &attackerCiv != originalOwner &&
               resolveCivKnowsCiv(attackerCiv, *originalOwner) &&
               resolveIsCivAlive(*originalOwner) &&
               !resolveIsCivAtWarWith(attackerCiv, *originalOwner) &&
               resolveCivPlayerType(attackerCiv) == PlayerType::Human) {
        // Return captured civilian to its original owner? Only humans get the choice.
        capturedUnit.capturedBy(attackerCiv);
        resolveAddCivPopupAlert(
            attackerCiv,
            PopupAlert(AlertType::RecapturedCivilian,
                       capturedUnit.getTile().position.toPrettyString()));
    } else {
        if (!captureOrConvertToWorker(capturedUnit, attackerCiv).has_value()) {
            wasDestroyedInstead = true;
        }
    }

    if (!wasDestroyedInstead) {
        resolveAddCivNotification(
            defenderCiv,
            "An enemy [" + attacker.getName() + "] has captured our [" + defender.getName() + "]",
            {std::make_shared<LocationAction>(defender.getTile().position)},
            NotificationCategory::War,
            {attacker.getName(), NotificationIcon::War, defender.getName()});
    } else {
        resolveAddCivNotification(
            defenderCiv,
            "An enemy [" + attacker.getName() + "] has destroyed our [" + defender.getName() + "]",
            {std::make_shared<LocationAction>(defender.getTile().position)},
            NotificationCategory::War,
            {attacker.getName(), NotificationIcon::War, defender.getName()});
        Battle::triggerDefeatUniques(defender, attacker, capturedUnitTile);
    }

    if (checkDefeat) {
        Battle::destroyIfDefeated(defenderCiv, attackerCiv);
    }
    capturedUnit.updateVisibleTiles();
}

std::optional<HexCoord> BattleUnitCapture::captureOrConvertToWorker(
    MapUnit& capturedUnit,
    Civilization& capturingCiv) {
    // Captured settlers are converted to workers unless captured by barbarians
    // (so they can be returned later).
    if (!capturedUnit.hasUnique(UniqueType::FoundCity, GameContext::ignoreConditionalsContext()) ||
        resolveIsCivBarbarian(capturingCiv)) {
        capturedUnit.capturedBy(capturingCiv);
        return capturedUnit.getTile().position; // if capturedBy has moved the unit, this is updated
    }

    capturedUnit.destroy();
    // This is so that future checks which check if a unit has been captured give the right answer.
    // For example, in postBattleMoveToAttackedTile.
    capturedUnit.civ = &capturingCiv;
    capturedUnit.cache.state = GameContext(capturedUnit);

    const Ruleset* ruleset = resolveRuleset(capturingCiv, &capturedUnit);
    if (ruleset == nullptr) {
        return std::nullopt;
    }

    const BaseUnit* workerTypeUnit = nullptr;
    for (const auto& [unitName, baseUnit] : ruleset->units) {
        (void)unitName;
        if (!baseUnit.isCivilian()) {
            continue;
        }
        const auto buildUniques = baseUnit.getMatchingUniques(
            UniqueType::BuildImprovements, GameContext::ignoreConditionalsContext());
        const bool buildsOnLand = std::any_of(
            buildUniques.begin(),
            buildUniques.end(),
            [](const Unique* unique) {
                return unique != nullptr &&
                       !unique->params.empty() &&
                       unique->params[0] == "Land";
            });
        if (buildsOnLand) {
            workerTypeUnit = &baseUnit;
            break;
        }
    }

    if (workerTypeUnit == nullptr) {
        return std::nullopt;
    }

    Tile& unitTile = capturedUnit.getTile();
    MapUnit* convertedUnit = resolvePlaceUnitNearTileByBaseUnit(
        capturingCiv, unitTile.position, *workerTypeUnit, capturedUnit.id, &unitTile);
    if (convertedUnit == nullptr) {
        return std::nullopt;
    }
    convertedUnit->currentMovement = 0.0f;
    return convertedUnit->getTile().position;
}

void BattleUnitCapture::registerRuntimeHooks() {
    {
        auto hooks = MapUnit::getRuntimeHooks();
        if (!hooks.captureCivilianUnit) {
            hooks.captureCivilianUnit = [](MapUnit& attacker, MapUnit& civilian) {
                BattleUnitCapture::captureCivilianUnit(MapUnitCombatant(attacker),
                                                       MapUnitCombatant(civilian));
            };
            MapUnit::setRuntimeHooks(std::move(hooks));
        }
    }
    {
        auto hooks = PopupAlert::getRuntimeHooks();
        if (!hooks.captureOrConvertToWorker) {
            hooks.captureOrConvertToWorker = [](MapUnit& capturedUnit, Civilization& civ) {
                (void)BattleUnitCapture::captureOrConvertToWorker(capturedUnit, civ);
            };
            PopupAlert::setRuntimeHooks(std::move(hooks));
        }
    }
}

} // namespace unciv::logic::battle
