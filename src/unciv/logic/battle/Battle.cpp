#include "unciv/logic/battle/Battle.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/battle/AirInterception.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/BattleUnitCapture.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/Nuke.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/stats/SubStat.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <sstream>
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
using civilization::PopupAlert;
using civilization::PromoteUnitAction;
using civilization::diplomacy::CityStateFunctions;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::GreatPersonManager;
using civilization::managers::TechManager;
using civilization::managers::UnitManager;
using civilization::managers::quests::QuestManager;
using map::HexCoord;
using map::mapunit::MapUnit;
using map::mapunit::UnitMovementMemoryType;
using map::mapunit::UnitPromotions;
using map::mapunit::actions::UnitActionModifiers;
using map::mapunit::actions::UnitActionsPillage;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::ModConstants;
using models::metadata::GameSettings;
using models::ruleset::RejectionReason;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::GameResource;
using models::stats::Stat;
using models::stats::StatUtil;
using models::stats::Stats;
using models::stats::SubStat;
using models::stats::SubStatUtil;

std::mutex& battleEngineHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Battle::RuntimeHooks& battleEngineHooksSlot() {
    static Battle::RuntimeHooks hooks;
    return hooks;
}

int parseIntStrict(std::string_view text) {
    return std::stoi(std::string(text));
}

float parseFloatStrict(std::string_view text) {
    return std::stof(std::string(text));
}

double parseDoubleStrict(std::string_view text) {
    return std::stod(std::string(text));
}

/** Mirrors Kotlin `Float.roundToInt()` (JVM `Math.round` / floor(x + 0.5)). */
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    const double d = static_cast<double>(value);
    if (d >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (d <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(d + 0.5));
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

bool resolveIsCivMajor(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivMajor) {
        return cityHooks.isCivMajor(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivMajor) {
        return diploHooks.isCivMajor(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.isCivMajor) {
        return questHooks.isCivMajor(civ);
    }
    return false;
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

bool resolveIsCivHuman(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivHuman) {
        return cityHooks.isCivHuman(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivHuman) {
        return diploHooks.isCivHuman(civ);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.isCivHuman) {
        return moveHooks.isCivHuman(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.isCivHuman) {
        return techHooks.isCivHuman(civ);
    }
    return false;
}

bool resolveIsCivCurrentPlayer(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivCurrentPlayer) {
        return hooks.isCivCurrentPlayer(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCurrentPlayer) {
        return cityHooks.isCivCurrentPlayer(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.isCivCurrentPlayer) {
        return diploHooks.isCivCurrentPlayer(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivCurrentPlayer) {
        return tileHooks.isCivCurrentPlayer(civ);
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.isCivCurrentPlayer) {
        return actionHooks.isCivCurrentPlayer(civ);
    }
    return false;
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

bool resolveIsCivOneCityChallenger(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivOneCityChallenger) {
        return hooks.isCivOneCityChallenger(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isOneCityChallenger) {
        return popupHooks.isOneCityChallenger(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.isCivOneCityChallenger) {
        return baseUnitHooks.isCivOneCityChallenger(civ);
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.isCivOneCityChallenger) {
        return actionHooks.isCivOneCityChallenger(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivOneCityChallenger) {
        return triggerHooks.isCivOneCityChallenger(&civ);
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

std::vector<City*> resolveCivCities(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCities) {
        return cityHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivCities) {
        return diploHooks.getCivCities(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivCities) {
        return questHooks.getCivCities(civ);
    }
    return {};
}

std::vector<Civilization*> resolveGameInfoAliveCityStates(const Civilization& civ) {
    const GameInfo* gi = resolveCivGameInfo(civ);
    if (gi == nullptr) {
        return {};
    }
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoAliveCityStates) {
        return hooks.getGameInfoAliveCityStates(*gi);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoAliveCityStates) {
        return cityHooks.getGameInfoAliveCityStates(*gi);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getGameInfoAliveCityStates) {
        return diploHooks.getGameInfoAliveCityStates(*gi);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoAliveCityStates) {
        return unitHooks.getGameInfoAliveCityStates(*gi);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoAliveCityStates) {
        return tileHooks.getGameInfoAliveCityStates(*gi);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks();
        questHooks.getGameInfoAliveCityStates) {
        return questHooks.getGameInfoAliveCityStates(*gi);
    }
    return {};
}

int resolveCivGold(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGold) {
        return unitHooks.getCivGold(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivGold) {
        return diploHooks.getCivGold(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivStatReserve) {
        return cityHooks.getCivStatReserve(civ, Stat::Gold);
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

void resolveAddCivStat(Civilization& civ, Stat stat, int amount) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivStat) {
        hooks.addCivStat(civ, stat, amount);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivStat) {
        cityHooks.addCivStat(civ, stat, amount);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.addCivStat) {
        diploHooks.addCivStat(civ, stat, amount);
        return;
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks(); actionHooks.addCivStat) {
        actionHooks.addCivStat(civ, stat, amount);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, stat, amount);
    }
}

void resolveAddCivGameResource(Civilization& civ, const GameResource& resource, int amount) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivGameResource) {
        hooks.addCivGameResource(civ, resource, amount);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivGameResource) {
        cityHooks.addCivGameResource(civ, resource, amount);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.civAddGameResource) {
        triggerHooks.civAddGameResource(&civ, &resource, amount);
        return;
    }
    if (const auto statOpt = resource.asStat(); statOpt.has_value()) {
        resolveAddCivStat(civ, *statOpt, amount);
    }
}

int resolveCivHappiness(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivHappiness) {
        return hooks.getCivHappiness(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivHappiness) {
        return cityHooks.getCivHappiness(civ);
    }
    return 0;
}

bool resolveCivHasUnique(const Civilization& civ, UniqueType uniqueType) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civHasUnique) {
        return cityHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.civHasUnique) {
        return diploHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.civHasUnique) {
        return moveHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.civHasUnique) {
        return popupHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.civHasUnique) {
        return techHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

void resolveForEachCivMatchingUnique(
    const Civilization& civ,
    UniqueType uniqueType,
    const GameContext& gameContext,
    const std::function<void(const Unique&)>& op) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.forEachCivMatchingUnique) {
        bHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.forEachCivMatchingUnique) {
        cityHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.forEachCivMatchingUnique) {
        diploHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
    }
}

std::vector<const Unique*> resolveCivTriggeredUniques(
    const Civilization& civ,
    UniqueType trigger,
    const GameContext& gameContext) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivTriggeredUniques) {
        return hooks.getCivTriggeredUniques(civ, trigger, gameContext);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivTriggeredUniques) {
        return cityHooks.getCivTriggeredUniques(civ, trigger, gameContext, {});
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivTriggeredUniques) {
        return diploHooks.getCivTriggeredUniques(civ, trigger, gameContext, {});
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivTriggeredUniques) {
        return tileHooks.getCivTriggeredUniques(civ, trigger, gameContext, {});
    }
    return {};
}

void resolveAddCivHistoricalAttackMemory(Civilization& civ,
                                         const std::optional<std::string>& unitName,
                                         const HexCoord& source,
                                         const HexCoord& target) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCivHistoricalAttackMemory) {
        hooks.addCivHistoricalAttackMemory(civ, unitName, source, target);
        return;
    }
    if (unitName.has_value()) {
        if (const auto unitHooks = MapUnit::getRuntimeHooks();
            unitHooks.addCivHistoricalAttackMemory) {
            unitHooks.addCivHistoricalAttackMemory(civ, *unitName, source, target);
        }
    }
}

void resolveBarbarianCampAttacked(Civilization& barbarianCiv, const HexCoord& position) {
    if (GameInfo* gi = resolveCivGameInfo(barbarianCiv)) {
        if (const auto hooks = Battle::getRuntimeHooks(); hooks.barbarianCampAttacked) {
            hooks.barbarianCampAttacked(*gi, position);
        }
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

void resolveRemoveCivNotificationByText(Civilization& civ, std::string_view exactText) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.removeCivNotificationByText) {
        hooks.removeCivNotificationByText(civ, exactText);
    }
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

void resolveDestroyCiv(Civilization& civ, const std::optional<HexCoord>& notificationLocation) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.destroyCiv) {
        hooks.destroyCiv(civ, notificationLocation);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.destroyCiv) {
        diploHooks.destroyCiv(civ, notificationLocation);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.destroyCiv) {
        unitHooks.destroyCiv(civ);
    }
}

void resolveCityStateThreateningBarbarianKilledBy(Civilization& cityState, Civilization& killer) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.cityStateThreateningBarbarianKilledBy) {
        hooks.cityStateThreateningBarbarianKilledBy(cityState, killer);
        return;
    }
    if (hooks.getCivCityStateFunctions) {
        if (CityStateFunctions* csf = hooks.getCivCityStateFunctions(cityState)) {
            csf->threateningBarbarianKilledBy(killer);
            return;
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivCityStateFunctions) {
        if (CityStateFunctions* csf = diploHooks.getCivCityStateFunctions(cityState)) {
            csf->threateningBarbarianKilledBy(killer);
        }
    }
}

void resolveCityStateDestroyed(Civilization& cityState, Civilization& attacker) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.cityStateDestroyed) {
        hooks.cityStateDestroyed(cityState, attacker);
        return;
    }
    if (hooks.getCivCityStateFunctions) {
        if (CityStateFunctions* csf = hooks.getCivCityStateFunctions(cityState)) {
            csf->cityStateDestroyed(attacker);
            return;
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivCityStateFunctions) {
        if (CityStateFunctions* csf = diploHooks.getCivCityStateFunctions(cityState)) {
            csf->cityStateDestroyed(attacker);
        }
    }
}

void resolveQuestManagerMilitaryUnitKilledBy(Civilization& cityState,
                                             Civilization& killer,
                                             const Civilization& killed) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.questManagerMilitaryUnitKilledBy) {
        hooks.questManagerMilitaryUnitKilledBy(cityState, killer, killed);
        return;
    }
    if (hooks.getCivQuestManager) {
        if (QuestManager* qm = hooks.getCivQuestManager(cityState)) {
            qm->militaryUnitKilledBy(killer, killed);
        }
    }
}

void resolveAddCivGreatGeneralPoints(Civilization& civ,
                                     const std::string& unitName,
                                     int pointsGained) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.getCivGreatPersonManager) {
        if (GreatPersonManager* gp = hooks.getCivGreatPersonManager(civ)) {
            gp->greatGeneralPointsCounter[unitName] += pointsGained;
            return;
        }
    }
    if (hooks.addCivGreatGeneralPoints) {
        hooks.addCivGreatGeneralPoints(civ, unitName, pointsGained);
    }
}

const GameSettings* resolveGameSettings() {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameSettings) {
        return hooks.getGameSettings();
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameSettings) {
        return cityHooks.getGameSettings();
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameSettings) {
        return unitHooks.getGameSettings();
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.getGameSettings) {
        return moveHooks.getGameSettings();
    }
    return nullptr;
}

void resolveAddCompletedTutorialTask(const std::string& task) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.addCompletedTutorialTask) {
        hooks.addCompletedTutorialTask(task);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.addCompletedTutorialTask) {
        tileHooks.addCompletedTutorialTask(task);
        return;
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.addCompletedTutorialTask) {
        diploHooks.addCompletedTutorialTask(task);
        return;
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.addCompletedTutorialTask) {
        actionHooks.addCompletedTutorialTask(task);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addCompletedTutorialTask) {
        triggerHooks.addCompletedTutorialTask(task);
    }
}

std::optional<bool> resolveIsAutoPlayingAndFullAutoPlayAI() {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isAutoPlayingAndFullAutoPlayAI) {
        return hooks.isAutoPlayingAndFullAutoPlayAI();
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isFullAutoPlayAI) {
        return cityHooks.isFullAutoPlayAI();
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isFullAutoPlayAI) {
        return triggerHooks.isFullAutoPlayAI();
    }
    return std::nullopt;
}

int resolveValueCityStateAlliance(const Civilization& civInfo, const Civilization& foundingCiv) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.valueCityStateAlliance) {
        return hooks.valueCityStateAlliance(civInfo, foundingCiv);
    }
    return 0;
}

std::vector<Tile*> getPathToTileForUnit(MapUnit& unit, Tile& destination) {
    if (UnitMovement* impl = unit.movement.getImpl()) {
        return impl->getDistanceToTiles().getPathToTile(destination);
    }
    UnitMovement localMovement(unit);
    return localMovement.getDistanceToTiles().getPathToTile(destination);
}

bool canUnitReachInCurrentTurn(const MapUnit& unit, const Tile& destination) {
    if (UnitMovement* impl = unit.movement.getImpl()) {
        return impl->canReachInCurrentTurn(destination);
    }
    UnitMovement localMovement(const_cast<MapUnit&>(unit));
    return localMovement.canReachInCurrentTurn(destination);
}

} // namespace

// ============================================================================
// Battle::DamageDealt & Battle::FakeUnitForExtraRangedAttack
// ============================================================================

const Battle::DamageDealt Battle::DamageDealt::None(0, 0);

std::string Battle::DamageDealt::toString() const {
    std::ostringstream oss;
    oss << "DamageDealt(attackerDealt=" << attackerDealt
        << ", defenderDealt=" << defenderDealt << ")";
    return oss.str();
}

std::ostream& operator<<(std::ostream& os, const Battle::DamageDealt& damageDealt) {
    return os << damageDealt.toString();
}

int Battle::FakeUnitForExtraRangedAttack::getAttackingStrength(const ICombatant* defender) const {
    const GameContext state(
        const_cast<FakeUnitForExtraRangedAttack*>(this),
        const_cast<ICombatant*>(defender),
        &getTile(),
        CombatAction::Attack);
    int extraStrength = 0;
    mapUnitCombatant.getUnit().forEachMatchingUnique(
        UniqueType::StrengthAmount,
        state,
        true,
        [&extraStrength](const Unique& unique) {
            if (!unique.params.empty()) {
                extraStrength += parseIntStrict(unique.params[0]);
            }
        });
    return baseRangedStrength + extraStrength; // Is always ranged
}

// ============================================================================
// Battle runtime hooks management
// ============================================================================

void Battle::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(battleEngineHooksMutex());
    battleEngineHooksSlot() = std::move(hooks);
}

Battle::RuntimeHooks Battle::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleEngineHooksMutex());
    return battleEngineHooksSlot();
}

void Battle::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleEngineHooksMutex());
    battleEngineHooksSlot() = RuntimeHooks{};
}

void Battle::registerRuntimeHooks() {
    ICombatant::registerRuntimeHooks();
    BattleUnitCapture::registerRuntimeHooks();

    {
        auto cityHooks = City::getRuntimeHooks();
        if (!cityHooks.battleDestroyIfDefeated) {
            cityHooks.battleDestroyIfDefeated = [](Civilization& conqueredCiv,
                                                   Civilization& conqueringCiv,
                                                   const HexCoord& location) {
                Battle::destroyIfDefeated(conqueredCiv, conqueringCiv, location);
            };
            City::setRuntimeHooks(std::move(cityHooks));
        }
    }

    {
        auto diploHooks = DiplomacyManager::getRuntimeHooks();
        if (!diploHooks.getCityDefendingStrength) {
            diploHooks.getCityDefendingStrength = [](const City& cityRef) {
                return CityCombatant(const_cast<City&>(cityRef)).getDefendingStrength();
            };
            DiplomacyManager::setRuntimeHooks(std::move(diploHooks));
        }
    }
}

// ============================================================================
// Battle public entry points
// ============================================================================

void Battle::moveAndAttack(const MapUnitCombatant& attacker,
                           const AttackableTile& attackableTile) {
    if (!movePreparingAttack(attacker, attackableTile, true)) {
        return;
    }
    MapUnitCombatant mutableAttacker(attacker.getUnit());
    (void)attackOrNuke(mutableAttacker, attackableTile);
}

bool Battle::movePreparingAttack(const MapUnitCombatant& attacker,
                                 const AttackableTile& attackableTile,
                                 bool tryHealPillage) {
    MapUnit& attackerUnit = attacker.getUnit();
    Tile& tileToAttackFrom = attackableTile.getTileToAttackFrom();
    const std::vector<Tile*> tilesMovedThrough =
        getPathToTileForUnit(attackerUnit, tileToAttackFrom);
    attackerUnit.movement.moveToTile(tileToAttackFrom);

    // When calculating movement distance, we assume that a hidden tile is 1 movement point,
    // which can lead to rare edge cases where you think you can attack a tile by passing through
    // a hidden tile, but the hidden tile is actually impassable, so you stop halfway.
    if (&attacker.getTile() != &tileToAttackFrom) {
        return false;
    }

    // Rarely, a melee unit will target a civilian then move through the civilian to get to
    // attackableTile.tileToAttackFrom, meaning that they take the civilian. This can lead to:
    // A. the melee unit trying to capture their own unit (#7282)
    // B. the civilian unit disappearing entirely (e.g. Great Person) (#8563)
    const std::shared_ptr<ICombatant> combatant =
        getMapCombatantOfTile(attackableTile.getTileToAttack());
    if (!combatant || &combatant->getCivInfo() == &attacker.getCivInfo()) {
        return false;
    }

    // Alternatively, maybe we DID reach that tile, but it turned out to be a hill or something,
    // so we expended all of our movement points.
    if (attacker.hasUnique(UniqueType::MustSetUp) &&
        !attackerUnit.isSetUpForSiege() &&
        attackerUnit.hasMovement()) {
        attackerUnit.action = models::unitActionTypeValue(models::UnitActionType::SetUp);
        attackerUnit.useMovementPoints(1.0f);
    }

    if (tryHealPillage) {
        // Retroactively see if we can pillage any improvement on the path to heal
        // while still being able to attack.
        for (Tile* tileToPillage : tilesMovedThrough) {
            if (attackerUnit.currentMovement <= 1.0f || attackerUnit.health > 90) {
                break; // We are done pillaging
            }
            if (tileToPillage != nullptr &&
                UnitActionsPillage::canPillage(attackerUnit, *tileToPillage) &&
                tileToPillage->canPillageTileImprovement()) {
                if (auto pillageAction =
                        UnitActionsPillage::getPillageAction(attackerUnit, *tileToPillage);
                    pillageAction.has_value() && pillageAction->action) {
                    pillageAction->action();
                }
            }
        }
    }

    return attackerUnit.hasMovement();
}

Battle::DamageDealt Battle::attackOrNuke(ICombatant& attacker,
                                         const AttackableTile& attackableTile) {
    if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
        unitAttacker != nullptr && unitAttacker->getUnit().isNuclearWeapon()) {
        Nuke::NUKE(*unitAttacker, attackableTile.getTileToAttack());
        return DamageDealt::None;
    }
    const std::shared_ptr<ICombatant> defender =
        getMapCombatantOfTile(attackableTile.getTileToAttack());
    if (!defender) {
        throw std::logic_error("Battle::attackOrNuke: no map combatant on target tile");
    }
    return attack(attacker, *defender);
}

Battle::DamageDealt Battle::attack(ICombatant& attacker, ICombatant& defender) {
    utils::debug(utils::Tag("Battle"),
                 "%s %s attacked %s %s",
                 resolveCivId(attacker.getCivInfo()),
                 attacker.getName(),
                 resolveCivId(defender.getCivInfo()),
                 defender.getName());

    Tile& attackedTile = defender.getTile();
    if (auto* unitAttacker = dynamic_cast<MapUnitCombatant*>(&attacker)) {
        unitAttacker->getUnit().attacksSinceTurnStart.push_back(attackedTile.position);
    } else {
        resolveAddCivHistoricalAttackMemory(
            attacker.getCivInfo(),
            std::nullopt,
            attacker.getTile().position,
            attackedTile.position);
    }

    DamageDealt interceptDamage = DamageDealt::None;
    if (auto* unitAttacker = dynamic_cast<MapUnitCombatant*>(&attacker);
        unitAttacker != nullptr && unitAttacker->getUnit().getBaseUnit().isAirUnit()) {
        interceptDamage = AirInterception::tryInterceptAirAttack(
            *unitAttacker, attackedTile, defender.getCivInfo(), &defender);
        if (attacker.isDefeated()) {
            return interceptDamage;
        }
    }

    const DamageDealt extraRangedAttackDamage =
        tryExtraRangedAttack(attacker, defender, attackedTile);

    // The extra ranged attack happens before combat starts, so it lands even if the defender
    // withdraws before the melee attack. A defender killed by it cannot withdraw.
    if (!defender.isDefeated() && hasWithdrawnFromMelee(attacker, defender, attackedTile)) {
        if (extraRangedAttackDamage != DamageDealt::None) {
            postBattleNotifications(
                attacker, defender, attackedTile, &attacker.getTile(), extraRangedAttackDamage);
        }
        return extraRangedAttackDamage;
    }

    const bool isAlreadyDefeatedCity =
        (dynamic_cast<const CityCombatant*>(&defender) != nullptr) && defender.isDefeated();

    triggerCombatUniques(attacker, defender, attackedTile);

    const DamageDealt damageDealt = takeDamage(attacker, defender) + extraRangedAttackDamage;

    // Check if unit is captured by the attacker (prize ships unique)
    // As clarified in issue #4374, this only works for aggressor.
    const bool captureMilitaryUnitSuccess =
        BattleUnitCapture::tryCaptureMilitaryUnit(attacker, defender, attackedTile);

    if (!captureMilitaryUnitSuccess) {
        // Capture creates a new unit, but defender still is the original,
        // so this function would otherwise still show a kill message.
        postBattleNotifications(
            attacker, defender, attackedTile, &attacker.getTile(), damageDealt);
    }

    if (resolveIsCivBarbarian(defender.getCivInfo()) && attackedTile.isBarbarianEncampment()) {
        resolveBarbarianCampAttacked(defender.getCivInfo(), attackedTile.position);
    }

    // This needs to come BEFORE the move-to-tile, because if we haven't conquered it we can't move there.
    handleCityDefeated(defender, attacker);

    // Add culture when defeating a barbarian with Honor, gold from enemy killed when Honor is complete,
    // or any enemy military unit with Sacrificial Captives unique (can be either attacker or defender).
    triggerPostKillingUniques(defender, attacker, attackedTile);

    if (auto* unitAttacker = dynamic_cast<MapUnitCombatant*>(&attacker)) {
        if (auto* unitDefender = dynamic_cast<MapUnitCombatant*>(&defender)) {
            triggerDamageUniquesForUnit(
                *unitAttacker, *unitDefender, attackedTile, CombatAction::Attack);
            if (!attacker.isRanged()) {
                triggerDamageUniquesForUnit(
                    *unitDefender, *unitAttacker, attackedTile, CombatAction::Defend);
            }
        }
    }

    // Exploring units surviving an attack should "wake up"
    if (!defender.isDefeated()) {
        if (auto* unitDefender = dynamic_cast<MapUnitCombatant*>(&defender);
            unitDefender != nullptr && unitDefender->getUnit().isExploring()) {
            unitDefender->getUnit().action.reset();
        }
    }

    if (auto* unitAttacker = dynamic_cast<MapUnitCombatant*>(&attacker)) {
        if (unitAttacker->getUnit().hasUnique(UniqueType::SelfDestructs)) {
            unitAttacker->getUnit().destroy();
        } else if (unitAttacker->getUnit().isMoving()) {
            unitAttacker->getUnit().action.reset();
        }
        doDestroyImprovementsAbility(*unitAttacker, attackedTile, defender);
    }

    // Should be called after tryCaptureMilitaryUnit(), as that might spawn a unit on the tile we go to
    if (!captureMilitaryUnitSuccess) {
        postBattleMoveToAttackedTile(attacker, defender, attackedTile);
    }

    reduceAttackerMovementPointsAndAttacks(attacker, defender, attackedTile);

    if (!isAlreadyDefeatedCity) {
        postBattleAddXp(attacker, defender);
    }

    if (dynamic_cast<const CityCombatant*>(&attacker) != nullptr) {
        const std::string bombardNotificationText =
            "Your city [" + attacker.getName() + "] can bombard the enemy!";
        resolveRemoveCivNotificationByText(attacker.getCivInfo(), bombardNotificationText);
    }

    return damageDealt + interceptDamage;
}

void Battle::triggerPostKillingUniques(const ICombatant& defender,
                                       const ICombatant& attacker,
                                       Tile& attackedTile) {
    if (const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender);
        defender.isDefeated() && unitDefender != nullptr && !unitDefender->getUnit().isCivilian()) {
        tryEarnFromKilling(attacker, *unitDefender);
        tryHealAfterKilling(attacker);

        if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker)) {
            triggerVictoryUniques(*unitAttacker, *unitDefender, attackedTile);
        }
        triggerDefeatUniques(*unitDefender, attacker, attackedTile);
    } else if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
               attacker.isDefeated() && unitAttacker != nullptr &&
               !unitAttacker->getUnit().isCivilian()) {
        tryEarnFromKilling(defender, *unitAttacker);
        tryHealAfterKilling(defender);

        if (const auto* unitDefender2 = dynamic_cast<const MapUnitCombatant*>(&defender)) {
            triggerVictoryUniques(*unitDefender2, *unitAttacker, attackedTile);
        }
        triggerDefeatUniques(*unitAttacker, defender, attackedTile);
    }
}

void Battle::handleCityDefeated(ICombatant& defender, const ICombatant& attacker) {
    auto* defenderCity = dynamic_cast<CityCombatant*>(&defender);
    const auto* attackerUnit = dynamic_cast<const MapUnitCombatant*>(&attacker);

    if (!defender.isDefeated() ||
        defenderCity == nullptr ||
        attackerUnit == nullptr ||
        (!attackerUnit->isMelee() &&
         !attackerUnit->getUnit().hasUnique(UniqueType::CanDestroyCities, true)) ||
        attackerUnit->getUnit().hasUnique(UniqueType::CannotCaptureCities, true)) {
        return;
    }

    City& city = defenderCity->getCity();

    // Must come before normal conquest logic so units that cannot capture cities can still destroy them.
    // Melee units can capture capitals; any unit with CanDestroyCities can destroy non-capital cities.
    if (defender.isDefeated() && city.canBeDestroyed()) {
        const auto destroyUniques =
            attackerUnit->getUnit().getMatchingUniques(UniqueType::CanDestroyCities);
        const bool canDestroyTargetCity = std::any_of(
            destroyUniques.begin(),
            destroyUniques.end(),
            [&city, attackerUnit](const Unique* unique) {
                return unique != nullptr &&
                       !unique->params.empty() &&
                       city.matchesFilter(gdx::str::trim(unique->params[0]),
                                          &attackerUnit->getCivInfo());
            });
        if (canDestroyTargetCity) {
            const std::string cityName = city.name;
            Civilization& defendingCiv = defenderCity->getCivInfo();
            const HexCoord cityPosition = defenderCity->getTile().position;

            // Notification to attacker
            resolveAddCivNotification(
                attackerUnit->getCivInfo(),
                "We have destroyed the city of [" + cityName + "]!",
                {std::make_shared<LocationAction>(cityPosition)},
                NotificationCategory::War,
                {NotificationIcon::War});

            city.destroyCity();

            if (resolveCivCities(defendingCiv).empty()) {
                destroyIfDefeated(defendingCiv, attackerUnit->getCivInfo(), cityPosition);
            }

            return; // stop further logic because city was destroyed
        }
    }

    // Barbarians can't capture cities, instead raiding them for gold
    if (resolveIsCivBarbarian(attackerUnit->getUnit().getCiv())) {
        defender.takeDamage(-1); // Back to 2 HP
        if (city.civ != nullptr) {
            const int ransom = std::min(200, resolveCivGold(*city.civ));
            resolveAddCivGold(*city.civ, -ransom);
            resolveAddCivNotification(
                *city.civ,
                "Barbarians raided [" + city.name + "] and stole [" + std::to_string(ransom) +
                    "] Gold from your treasury!",
                {std::make_shared<LocationAction>(city.location)},
                NotificationCategory::War,
                {NotificationIcon::War});
        }
        attackerUnit->getUnit().destroy(); // Remove the barbarian
    } else {
        conquerCity(city, *attackerUnit);
    }
}

void Battle::triggerCombatUniques(const ICombatant& attacker,
                                  const ICombatant& defender,
                                  Tile& attackedTile) {
    const GameContext attackerContext(GameContext::Params{
        .civInfo = &attacker.getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<ICombatant*>(&attacker),
        .theirCombatant = const_cast<ICombatant*>(&defender),
        .combatAction = CombatAction::Attack
    });
    if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker)) {
        const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender);
        for (const Unique* unique :
             unitAttacker->getUnit().getTriggeredUniques(UniqueType::TriggerUponCombat,
                                                         attackerContext)) {
            if (unique == nullptr) {
                continue;
            }
            MapUnit& targetUnit =
                (!unique->params.empty() && unique->params[0] == Constants::targetUnit &&
                 unitDefender != nullptr)
                    ? unitDefender->getUnit()
                    : unitAttacker->getUnit();
            UniqueTriggerActivation::triggerUnique(*unique, targetUnit);
        }
    }

    const GameContext defenderContext(GameContext::Params{
        .civInfo = &defender.getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<ICombatant*>(&defender),
        .theirCombatant = const_cast<ICombatant*>(&attacker),
        .combatAction = CombatAction::Defend
    });
    if (const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender)) {
        const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
        for (const Unique* unique :
             unitDefender->getUnit().getTriggeredUniques(UniqueType::TriggerUponCombat,
                                                         defenderContext)) {
            if (unique == nullptr) {
                continue;
            }
            MapUnit& targetUnit =
                (!unique->params.empty() && unique->params[0] == Constants::targetUnit &&
                 unitAttacker != nullptr)
                    ? unitAttacker->getUnit()
                    : unitDefender->getUnit();
            UniqueTriggerActivation::triggerUnique(*unique, targetUnit);
        }
    }
}

void Battle::triggerVictoryUniques(const MapUnitCombatant& ourUnit,
                                   const MapUnitCombatant& enemy,
                                   Tile& attackedTile) {
    const GameContext gameContext(GameContext::Params{
        .civInfo = &ourUnit.getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<MapUnitCombatant*>(&ourUnit),
        .theirCombatant = const_cast<MapUnitCombatant*>(&enemy)
    });
    const auto triggered = ourUnit.getUnit().getTriggeredUniques(
        UniqueType::TriggerUponDefeatingUnit,
        gameContext,
        [&enemy](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() &&
                   enemy.getUnit().matchesFilter(triggerUnique.params[0]);
        });
    const std::string notificationCause =
        "due to " + ourUnit.getNotificationDisplay("our ") +
        " defeating a [" + enemy.getName() + "]";
    for (const Unique* unique : triggered) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(
                *unique, ourUnit.getUnit(), std::nullopt, notificationCause);
        }
    }
}

void Battle::triggerDamageUniquesForUnit(const MapUnitCombatant& triggeringUnit,
                                         const MapUnitCombatant& enemy,
                                         Tile& attackedTile,
                                         CombatAction combatAction) {
    const GameContext gameContext(GameContext::Params{
        .civInfo = &triggeringUnit.getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<MapUnitCombatant*>(&triggeringUnit),
        .theirCombatant = const_cast<MapUnitCombatant*>(&enemy),
        .combatAction = combatAction
    });

    const auto triggered = triggeringUnit.getUnit().getTriggeredUniques(
        UniqueType::TriggerUponDamagingUnit,
        gameContext,
        [&enemy](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() &&
                   enemy.matchesFilter(triggerUnique.params[0]);
        });
    for (const Unique* unique : triggered) {
        if (unique == nullptr) {
            continue;
        }
        if (!unique->params.empty() && unique->params[0] == Constants::targetUnit) {
            const std::string cause =
                "due to " + enemy.getNotificationDisplay("our ") +
                " being damaged by a [" + triggeringUnit.getName() + "]";
            UniqueTriggerActivation::triggerUnique(*unique, enemy.getUnit(), std::nullopt, cause);
        } else {
            const std::string cause =
                "due to " + triggeringUnit.getNotificationDisplay("our ") +
                " damaging a [" + enemy.getName() + "]";
            UniqueTriggerActivation::triggerUnique(
                *unique, triggeringUnit.getUnit(), std::nullopt, cause);
        }
    }
}

void Battle::triggerDefeatUniques(const MapUnitCombatant& ourUnit,
                                  const ICombatant& enemy,
                                  Tile& attackedTile) {
    const GameContext gameContext(GameContext::Params{
        .civInfo = &ourUnit.getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<MapUnitCombatant*>(&ourUnit),
        .theirCombatant = const_cast<ICombatant*>(&enemy)
    });
    const std::string cause =
        "due to " + ourUnit.getNotificationDisplay("our ") +
        " being defeated by a [" + enemy.getName() + "]";
    for (const Unique* unique :
         ourUnit.getUnit().getTriggeredUniques(UniqueType::TriggerUponDefeat, gameContext)) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(
                *unique, ourUnit.getUnit(), std::nullopt, cause);
        }
    }
}

void Battle::tryEarnFromKilling(const ICombatant& civUnit,
                                const MapUnitCombatant& defeatedUnit) {
    const BaseUnit& defeatedBaseUnit = defeatedUnit.getUnit().getBaseUnit();
    const int unitStr = std::max(defeatedBaseUnit.strength, defeatedBaseUnit.rangedStrength);
    const int unitCost = defeatedBaseUnit.cost;

    const std::vector<const Unique*> bonusUniques =
        getKillUnitPlunderUniques(civUnit, defeatedUnit);

    const Ruleset* ruleset = resolveRuleset(civUnit.getCivInfo(), &defeatedUnit.getUnit());

    for (const Unique* unique : bonusUniques) {
        if (unique == nullptr || unique->params.size() < 4U) {
            continue;
        }
        if (!defeatedUnit.matchesFilter(unique->params[1])) {
            continue;
        }

        const float yieldPercent = parseFloatStrict(unique->params[0]) / 100.0f;
        const std::string& defeatedUnitYieldSourceType = unique->params[2];
        const int yieldTypeSourceAmount =
            (defeatedUnitYieldSourceType == "Cost") ? unitCost : unitStr;
        const int yieldAmount =
            static_cast<int>(static_cast<float>(yieldTypeSourceAmount) * yieldPercent);

        const GameResource* resource =
            ruleset != nullptr ? ruleset->getGameResource(unique->params[3]) : nullptr;
        if (resource == nullptr) {
            continue;
        }
        resolveAddCivGameResource(civUnit.getCivInfo(), *resource, yieldAmount);
    }

    // CS friendship from killing barbarians
    if (resolveIsCivBarbarian(defeatedUnit.getCivInfo()) &&
        !defeatedUnit.isCivilian() &&
        resolveIsCivMajor(civUnit.getCivInfo())) {
        for (Civilization* cityState : resolveGameInfoAliveCityStates(defeatedUnit.getCivInfo())) {
            if (cityState != nullptr &&
                resolveCivKnowsCiv(civUnit.getCivInfo(), *cityState) &&
                defeatedUnit.getUnit().threatensCiv(*cityState)) {
                resolveCityStateThreateningBarbarianKilledBy(*cityState, civUnit.getCivInfo());
            }
        }
    }

    // CS war with major pseudo-quest
    for (Civilization* cityState : resolveGameInfoAliveCityStates(defeatedUnit.getCivInfo())) {
        if (cityState != nullptr) {
            resolveQuestManagerMilitaryUnitKilledBy(
                *cityState, civUnit.getCivInfo(), defeatedUnit.getCivInfo());
        }
    }
}

std::vector<const Unique*> Battle::getKillUnitPlunderUniques(
    const ICombatant& civUnit,
    const MapUnitCombatant& defeatedUnit) {
    std::vector<const Unique*> bonusUniques;

    const GameContext gameContext(GameContext::Params{
        .civInfo = &civUnit.getCivInfo(),
        .ourCombatant = const_cast<ICombatant*>(&civUnit),
        .theirCombatant = const_cast<MapUnitCombatant*>(&defeatedUnit)
    });

    if (const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&civUnit)) {
        const auto matched =
            unitCombatant->getMatchingUniques(UniqueType::KillUnitPlunder, gameContext, true);
        bonusUniques.insert(bonusUniques.end(), matched.begin(), matched.end());
    } else {
        resolveForEachCivMatchingUnique(
            civUnit.getCivInfo(),
            UniqueType::KillUnitPlunder,
            gameContext,
            [&bonusUniques](const Unique& unique) { bonusUniques.push_back(&unique); });
    }

    City* cityWithReligion = nullptr;
    for (Tile* tile : civUnit.getTile().getTilesInDistance(4)) {
        if (tile != nullptr && tile->isCityCenter()) {
            City* candidate = tile->getCity();
            if (candidate != nullptr &&
                !candidate->getMatchingUniques(UniqueType::KillUnitPlunderNearCity, gameContext)
                     .empty()) {
                cityWithReligion = candidate;
                break;
            }
        }
    }
    if (cityWithReligion != nullptr) {
        cityWithReligion->forEachMatchingUnique(
            UniqueType::KillUnitPlunderNearCity,
            gameContext,
            [&bonusUniques](const Unique& unique) { bonusUniques.push_back(&unique); });
    }

    return bonusUniques;
}

Battle::DamageDealt Battle::takeDamage(ICombatant& attacker, ICombatant& defender) {
    const GameContext attackerContext(
        &attacker, &defender, &defender.getTile(), CombatAction::Attack);
    const GameContext defenderContext(
        &defender, &attacker, &defender.getTile(), CombatAction::Defend);

    int potentialDamageToDefender = BattleDamage::calculateDamageToDefender(attacker, defender);
    int potentialDamageToAttacker = BattleDamage::calculateDamageToAttacker(attacker, defender);
    gdx::Random rng = attackerContext.stateBasedRandom("Battle.takeDamage");

    const int attackerHealthBefore = attacker.getHealth();
    const int defenderHealthBefore = defender.getHealth();

    if (const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender);
        unitDefender != nullptr && unitDefender->getUnit().isCivilian() && attacker.isMelee()) {
        BattleUnitCapture::captureCivilianUnit(attacker, *unitDefender);
    } else if (attacker.isRanged() && !attacker.isAirUnit()) {
        // Air Units are Ranged, but take damage as well
        defender.takeDamage(potentialDamageToDefender); // straight up
    } else {
        // Melee attack is complicated, because either side may defeat the other midway.
        // For each round, randomize who gets the hit in.
        while (potentialDamageToDefender + potentialDamageToAttacker > 0) {
            if (rng.nextInt(potentialDamageToDefender + potentialDamageToAttacker) <
                potentialDamageToDefender) {
                potentialDamageToDefender--;
                defender.takeDamage(1);
                if (defender.isDefeated()) {
                    break;
                }
            } else {
                potentialDamageToAttacker--;
                attacker.takeDamage(1);
                if (attacker.isDefeated()) {
                    break;
                }
            }
        }
    }

    const int defenderDamageDealt = attackerHealthBefore - attacker.getHealth();
    const int attackerDamageDealt = defenderHealthBefore - defender.getHealth();

    triggerLosingHPUniques(
        attacker, attackerContext, attackerDamageDealt,
        defender, defenderContext, defenderDamageDealt);

    plunderFromDamage(attacker, defender, attackerDamageDealt);
    return DamageDealt(attackerDamageDealt, defenderDamageDealt);
}

void Battle::triggerLosingHPUniques(
    const ICombatant& attacker,
    const GameContext& attackerContext,
    int attackerDamageDealt,
    const ICombatant& defender,
    const GameContext& defenderContext,
    int defenderDamageDealt) {
    const auto triggerUniqueForCombatant =
        [attackerDamageDealt, defenderDamageDealt](
            const ICombatant& combatant, const Unique& unique, CombatAction action) {
            const std::string triggerText =
                (action == CombatAction::Attack)
                    ? ("due to losing [" + std::to_string(defenderDamageDealt) + "] HP")
                    : ("due to losing [" + std::to_string(attackerDamageDealt) + "] HP");
            if (const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&combatant)) {
                UniqueTriggerActivation::triggerUnique(
                    unique, unitCombatant->getUnit(), std::nullopt, triggerText);
            } else if (const auto* cityCombatant = dynamic_cast<const CityCombatant*>(&combatant)) {
                UniqueTriggerActivation::triggerUnique(
                    unique, cityCombatant->getCity(), std::nullopt, triggerText);
            }
        };

    const auto attackerTriggered = attacker.getTriggeredUniques(
        UniqueType::TriggerUponLosingHealth,
        attackerContext,
        [defenderDamageDealt](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() &&
                   parseIntStrict(triggerUnique.params[0]) <= defenderDamageDealt;
        });
    for (const Unique* unique : attackerTriggered) {
        if (unique == nullptr) {
            continue;
        }
        const ICombatant& targetCombatant =
            (!unique->params.empty() && unique->params[0] == Constants::targetUnit)
                ? defender
                : attacker;
        triggerUniqueForCombatant(targetCombatant, *unique, CombatAction::Attack);
    }

    const auto defenderTriggered = defender.getTriggeredUniques(
        UniqueType::TriggerUponLosingHealth,
        defenderContext,
        [attackerDamageDealt](const Unique& triggerUnique) {
            return !triggerUnique.params.empty() &&
                   parseIntStrict(triggerUnique.params[0]) <= attackerDamageDealt;
        });
    for (const Unique* unique : defenderTriggered) {
        if (unique == nullptr) {
            continue;
        }
        const ICombatant& targetCombatant =
            (!unique->params.empty() && unique->params[0] == Constants::targetUnit)
                ? attacker
                : defender;
        triggerUniqueForCombatant(targetCombatant, *unique, CombatAction::Defend);
    }
}

void Battle::plunderFromDamage(const ICombatant& plunderingUnit,
                               const ICombatant& plunderedUnit,
                               int damageDealt) {
    // Implementation based on the description of the original civilopedia, see issue #4374
    const auto* unitPlunderer = dynamic_cast<const MapUnitCombatant*>(&plunderingUnit);
    if (unitPlunderer == nullptr) {
        return;
    }

    Civilization& civ = unitPlunderer->getCivInfo();
    Stats plunderedGoods;
    const Ruleset* ruleset = resolveRuleset(plunderedUnit.getCivInfo(), &unitPlunderer->getUnit());
    const std::string plunderedIcon =
        (dynamic_cast<const CityCombatant*>(&plunderedUnit) != nullptr)
            ? std::string(NotificationIcon::City)
            : plunderedUnit.getName();

    for (const Unique* unique :
         unitPlunderer->getUnit().getMatchingUniques(UniqueType::DamageUnitsPlunder, true)) {
        if (unique == nullptr || unique->params.size() < 3U) {
            continue;
        }
        if (!plunderedUnit.matchesFilter(unique->params[1])) {
            continue;
        }

        const float percentage = parseFloatStrict(unique->params[0]);
        const float amount = percentage / 100.0f * static_cast<float>(damageDealt);
        const std::string& resourceName = unique->params[2];
        const GameResource* resource =
            ruleset != nullptr ? ruleset->getGameResource(resourceName) : nullptr;
        if (resource == nullptr) {
            continue;
        }

        if (const auto statOpt = resource->asStat(); statOpt.has_value()) {
            plunderedGoods.add(*statOpt, amount);
            continue; // Notification and adding to the civ happens all at once for stats further down
        }

        const int plunderedAmount = kotlinRoundToInt(amount);
        resolveAddCivGameResource(civ, *resource, plunderedAmount);
        const auto subStatOpt = resource->asSubStat();
        const std::string icon = subStatOpt.has_value()
                                     ? SubStatUtil::icon(*subStatOpt)
                                     : ("ResourceIcons/" + resourceName);
        resolveAddCivNotification(
            civ,
            unitPlunderer->getNotificationDisplay("Your ") + " plundered [" +
                std::to_string(plunderedAmount) + "] [" + resourceName + "] from [" +
                plunderedUnit.getName() + "]",
            {std::make_shared<LocationAction>(plunderedUnit.getTile().position)},
            NotificationCategory::War,
            {unitPlunderer->getName(), NotificationIcon::War, icon, plunderedIcon});
    }

    for (const auto& [key, value] : plunderedGoods) {
        const int plunderedAmount = static_cast<int>(value);
        if (plunderedAmount == 0) {
            continue;
        }
        resolveAddCivStat(civ, key, plunderedAmount);
        const std::string& keyName = StatUtil::name(key);
        resolveAddCivNotification(
            civ,
            unitPlunderer->getNotificationDisplay("Your ") + " plundered [" +
                std::to_string(plunderedAmount) + "] [" + keyName + "] from [" +
                plunderedUnit.getName() + "]",
            {std::make_shared<LocationAction>(plunderedUnit.getTile().position)},
            NotificationCategory::War,
            {unitPlunderer->getName(), NotificationIcon::War, "StatIcons/" + keyName,
             plunderedIcon});
    }
}

void Battle::postBattleNotifications(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& attackedTile,
    const Tile* attackerTile,
    const std::optional<DamageDealt>& damageDealt) {
    if (&attacker.getCivInfo() == &defender.getCivInfo()) {
        return;
    }

    // If what happened was that a civilian unit was captured, that's dealt with in captureCivilianUnit
    const char* battleActionIcon = NotificationIcon::Death;
    const char* battleActionString = "has destroyed";

    if (dynamic_cast<const CityCombatant*>(&attacker) == nullptr && attacker.isDefeated()) {
        battleActionIcon = NotificationIcon::War;
        battleActionString = "was destroyed while attacking";
    } else if (!defender.isDefeated()) {
        battleActionIcon = NotificationIcon::War;
        battleActionString = "has attacked";
    } else if (defender.isCity() && attacker.isMelee() &&
               resolveIsCivBarbarian(attacker.getCivInfo())) {
        battleActionIcon = NotificationIcon::War;
        battleActionString = "has raided";
    } else if (defender.isCity() && attacker.isMelee()) {
        battleActionIcon = NotificationIcon::War;
        battleActionString = "has captured";
    }

    const std::string attackerString =
        attacker.isCity()
            ? ("Enemy city [" + attacker.getName() + "]")
            : ("An enemy [" + attacker.getName() + "]");

    std::string defenderString;
    if (defender.isCity()) {
        if (defender.isDefeated() && attacker.isRanged()) {
            defenderString = "the defence of [" + defender.getName() + "]";
        } else {
            defenderString = "[" + defender.getName() + "]";
        }
    } else {
        defenderString = defender.getNotificationDisplay("our ");
    }

    const std::string attackerHurtString =
        (damageDealt.has_value() && damageDealt->defenderDealt != 0)
            ? (" ([-" + std::to_string(damageDealt->defenderDealt) + "] HP)")
            : std::string{};
    const std::string defenderHurtString =
        damageDealt.has_value()
            ? (" ([-" + std::to_string(damageDealt->attackerDealt) + "] HP)")
            : std::string{};

    const std::string notificationString =
        attackerString + attackerHurtString + " " + battleActionString + " " +
        defenderString + defenderHurtString;

    const std::string attackerIcon =
        (dynamic_cast<const CityCombatant*>(&attacker) != nullptr)
            ? std::string(NotificationIcon::City)
            : attacker.getName();
    const std::string defenderIcon =
        (dynamic_cast<const CityCombatant*>(&defender) != nullptr)
            ? std::string(NotificationIcon::City)
            : defender.getName();

    const std::optional<HexCoord> attackerPos =
        attackerTile != nullptr ? std::optional<HexCoord>(attackerTile->position) : std::nullopt;
    const auto locations =
        LocationAction::toActionsNullable({attackedTile.position, attackerPos});

    resolveAddCivNotification(
        defender.getCivInfo(),
        notificationString,
        locations,
        NotificationCategory::War,
        {attackerIcon, battleActionIcon, defenderIcon});
}

void Battle::tryHealAfterKilling(const ICombatant& attacker) {
    const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
    if (unitAttacker == nullptr) {
        return;
    }

    unitAttacker->getUnit().forEachMatchingUnique(
        UniqueType::HealsAfterKilling,
        true,
        [unitAttacker](const Unique& unique) {
            if (!unique.params.empty()) {
                const int amountToHeal = parseIntStrict(unique.params[0]);
                unitAttacker->getUnit().healBy(amountToHeal);
            }
        });
}

void Battle::postBattleMoveToAttackedTile(const ICombatant& attacker,
                                          const ICombatant& defender,
                                          Tile& attackedTile) {
    if (!attacker.isMelee()) {
        return;
    }
    if (!defender.isDefeated() && &defender.getCivInfo() != &attacker.getCivInfo()) {
        return;
    }
    const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
    if (unitAttacker == nullptr) {
        return;
    }
    MapUnit& attackerUnit = unitAttacker->getUnit();
    if (attackerUnit.cache.cannotMove) {
        return;
    }
    // Example: If the unit we attacked made us lose movement points
    if (!canUnitReachInCurrentTurn(attackerUnit, attackedTile)) {
        return;
    }
    // This is so that if we attack e.g. a barbarian in enemy territory that we can't enter,
    // we won't enter it.
    if (!attackerUnit.movement.canMoveTo(attackedTile)) {
        return;
    }

    // Units that can move after attacking are not affected by zone of control if the movement
    // is caused by killing a unit. Effectively, attack movements are exempt from zone of control,
    // since units that cannot move after attacking already lose all remaining movement points anyway.
    attackerUnit.movement.moveToTile(attackedTile, false);
    attackerUnit.mostRecentMoveType = UnitMovementMemoryType::UnitAttacked;
}

void Battle::postBattleAddXp(const ICombatant& attacker, const ICombatant& defender) {
    const auto addPairXp = [&attacker, &defender](int attackerXp, int defenderXp) {
        addXp(attacker, attackerXp, defender);
        addXp(defender, defenderXp, attacker);
    };

    if (attacker.isAirUnit()) {
        addPairXp(4, 2);
    } else if (attacker.isRanged()) { // ranged attack
        if (defender.isCity()) {
            addPairXp(3, 2);
        } else {
            addPairXp(2, 2);
        }
    } else if (!defender.isCivilian()) { // Captured units don't grant XP
        addPairXp(5, 4);
    }
}

void Battle::addXp(const ICombatant& thisCombatant, int amount, const ICombatant& otherCombatant) {
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&thisCombatant);
    if (unitCombatant == nullptr) {
        return;
    }

    Civilization& civ = unitCombatant->getCivInfo();
    const bool otherIsBarbarian = resolveIsCivBarbarian(otherCombatant.getCivInfo());
    MapUnit& unitRef = unitCombatant->getUnit();
    UnitPromotions& promotions = unitRef.promotions;
    const Ruleset* ruleset = resolveRuleset(civ, &unitRef);
    const ModConstants& modConstants =
        ruleset != nullptr ? ruleset->modOptions.constants : ModConstants::defaults;

    if (otherIsBarbarian && promotions.totalXpProduced() >= modConstants.maxXPfromBarbarians) {
        return;
    }
    const bool unitCouldAlreadyPromote = promotions.canBePromoted();

    const GameContext gameContext(GameContext::Params{
        .civInfo = &civ,
        .ourCombatant = const_cast<MapUnitCombatant*>(unitCombatant),
        .theirCombatant = const_cast<ICombatant*>(&otherCombatant)
    });

    int baseXP = amount;
    for (const Unique* unique :
         unitCombatant->getMatchingUniques(UniqueType::FlatXPGain, gameContext, true)) {
        if (unique != nullptr && !unique->params.empty()) {
            baseXP += parseIntStrict(unique->params[0]);
        }
    }

    double xpBonus = 0.0;
    for (const Unique* unique :
         unitCombatant->getMatchingUniques(UniqueType::PercentageXPGain, gameContext, true)) {
        if (unique != nullptr && !unique->params.empty()) {
            xpBonus += parseDoubleStrict(unique->params[0]);
        }
    }
    const double xpModifier = 1.0 + xpBonus / 100.0;

    const int xpGained = static_cast<int>(static_cast<double>(baseXP) * xpModifier);
    promotions.XP += xpGained;

    if (!otherIsBarbarian && resolveIsCivMajor(civ) && ruleset != nullptr) {
        // Can't get great generals from Barbarians
        std::vector<const BaseUnit*> greatGeneralUnits;
        const auto& rulesetGreatGenerals = ruleset->greatGeneralUnits();
        for (const BaseUnit* ggUnit : rulesetGreatGenerals) {
            if (ggUnit == nullptr) {
                continue;
            }
            if (!ggUnit->hasUnique(UniqueType::GreatPersonFromCombat, gameContext)) {
                continue;
            }
            // Check if the unit is allowed for the Civ, ignoring build constraints
            const std::vector<RejectionReason> rejections = ggUnit->getRejectionReasons(civ);
            const bool rejected = std::any_of(
                rejections.begin(),
                rejections.end(),
                [](const RejectionReason& reason) {
                    return !reason.isConstructionRejection() &&
                           // Allow Generals even if not allowed via tech
                           !reason.techPolicyEraWonderRequirements();
                });
            if (!rejected) {
                greatGeneralUnits.push_back(ggUnit);
            }
        }
        // For compatibility with older rulesets
        if (rulesetGreatGenerals.empty()) {
            if (const BaseUnit* legacyGG = ruleset->units.getPtr("Great General")) {
                greatGeneralUnits.push_back(legacyGG);
            }
        }

        const auto fasterUniques = unitCombatant->getMatchingUniques(
            UniqueType::GreatPersonEarnedFaster, gameContext, true);
        for (const BaseUnit* ggUnit : greatGeneralUnits) {
            double greatGeneralPointsBonus = 0.0;
            for (const Unique* unique : fasterUniques) {
                if (unique != nullptr && unique->params.size() >= 2U &&
                    ggUnit->matchesFilter(unique->params[0], gameContext)) {
                    greatGeneralPointsBonus += parseDoubleStrict(unique->params[1]);
                }
            }
            const double greatGeneralPointsModifier = 1.0 + greatGeneralPointsBonus / 100.0;
            const int greatGeneralPointsGained =
                static_cast<int>(static_cast<double>(xpGained) * greatGeneralPointsModifier);
            resolveAddCivGreatGeneralPoints(civ, ggUnit->name, greatGeneralPointsGained);
        }
    }

    // Post-battle auto-promote is never valid here: attackers have attacked,
    // defenders are not on their turn. TurnManager handles auto-promote instead.
    const GameSettings* settings = resolveGameSettings();
    const bool autoPromoteAll =
        settings != nullptr &&
        settings->automaticPromotions == GameSettings::AutomaticPromotions::ForAllUnits;
    if (!unitCombatant->isDefeated() &&
        !unitCouldAlreadyPromote &&
        promotions.canBePromoted() &&
        !autoPromoteAll) {
        resolveAddCivNotification(
            civ,
            "[" + unitRef.displayName() + "] can be promoted!",
            {std::make_shared<MapUnitAction>(unitRef),
             std::make_shared<PromoteUnitAction>(unitRef)},
            NotificationCategory::Units,
            {unitRef.name});
    }
}

void Battle::reduceAttackerMovementPointsAndAttacks(const ICombatant& attacker,
                                                    const ICombatant& defender,
                                                    Tile& attackedTile) {
    const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
    if (unitAttacker == nullptr) {
        if (const auto* cityAttacker = dynamic_cast<const CityCombatant*>(&attacker)) {
            cityAttacker->getCity().attackedThisTurn = true;
        }
        return;
    }

    MapUnit& unit = unitAttacker->getUnit();
    // If captured this civilian, doesn't count as attack and we've used a movement already
    if (defender.isCivilian() && &attacker.getTile() == &defender.getTile()) {
        return;
    }

    const GameContext gameContext(
        const_cast<MapUnitCombatant*>(unitAttacker),
        const_cast<ICombatant*>(&defender),
        &attackedTile,
        CombatAction::Attack);
    unit.attacksThisTurn += 1;
    if (unit.hasUnique(UniqueType::CanMoveAfterAttacking, gameContext) ||
        unit.maxAttacksPerTurn() > unit.attacksThisTurn) {
        // If it was a melee attack, and we won, then the unit ALREADY got movement points deducted
        // for the movement to the enemy's tile; and if it's an air unit, it only has 1 movement anyway.
        if (!unit.getBaseUnit().isAirUnit() && !(attacker.isMelee() && defender.isDefeated())) {
            unit.useMovementPoints(1.0f);
        }
    } else {
        unit.currentMovement = 0.0f;
    }

    if (unit.isFortified() || unit.isSleeping() || unit.isGuarding()) {
        // Not, for instance, if it's Set Up - then it should definitely keep the action!
        unit.action.reset();
    }
}

void Battle::conquerCity(City& city, const MapUnitCombatant& attacker) {
    Civilization& attackerCiv = attacker.getCivInfo();

    resolveAddCivNotification(
        attackerCiv,
        "We have conquered the city of [" + city.name + "]!",
        {std::make_shared<LocationAction>(city.location)},
        NotificationCategory::War,
        {NotificationIcon::War});

    city.hasJustBeenConquered = true;
    {
        Tile& centerTile = city.getCenterTile();
        if (centerTile.militaryUnit != nullptr) {
            centerTile.militaryUnit->destroy();
        }
        if (centerTile.civilianUnit != nullptr) {
            BattleUnitCapture::captureCivilianUnit(
                attacker, MapUnitCombatant(*centerTile.civilianUnit), false);
        }
        const auto airUnitsSnapshot = centerTile.airUnits;
        for (const auto& airUnit : airUnitsSnapshot) {
            if (airUnit != nullptr) {
                airUnit->destroy();
            }
        }
    }

    const GameContext gameContext(GameContext::Params{
        .civInfo = &attackerCiv,
        .city = &city,
        .unit = &attacker.getUnit(),
        .ourCombatant = const_cast<MapUnitCombatant*>(&attacker),
        .attackedTile = &city.getCenterTile()
    });
    const Ruleset* ruleset = resolveRuleset(attackerCiv, &attacker.getUnit());
    for (const Unique* unique :
         attacker.getMatchingUniques(UniqueType::CaptureCityPlunder, gameContext, true)) {
        if (unique == nullptr || unique->params.size() < 3U) {
            continue;
        }
        const GameResource* resource =
            ruleset != nullptr ? ruleset->getGameResource(unique->params[2]) : nullptr;
        if (resource == nullptr) {
            continue;
        }
        const Stat statKey = StatUtil::valueOf(unique->params[1]);
        const int amount = parseIntStrict(unique->params[0]) *
                           static_cast<int>(city.cityStats.currentCityStats[statKey]);
        resolveAddCivGameResource(attackerCiv, *resource, amount);
    }

    if (resolveIsCivBarbarian(attackerCiv) || resolveIsCivOneCityChallenger(attackerCiv)) {
        city.destroyCity(true);
        return;
    }

    const std::optional<bool> fullAutoPlayOpt = resolveIsAutoPlayingAndFullAutoPlayAI();
    if (city.getFoundingCivObject() == &attackerCiv) {
        // Retaking a city we founded, as in Civ V (CvPlayer::acquireCity asks only when someone else founded it)
        city.puppetCity(attackerCiv);
        // Although in Civ5 Venice is unable to re-annex their capital, no check for MayNotAnnexCities here.
        city.annexCity();
    } else if (resolveIsCivHuman(attackerCiv) &&
               fullAutoPlayOpt.has_value() && !(*fullAutoPlayOpt)) {
        // We're not taking back a city we founded
        resolveAddCivPopupAlert(attackerCiv, PopupAlert(AlertType::CityConquered, city.id));
    } else {
        automateCityConquer(attackerCiv, city);
    }

    if (resolveIsCivCurrentPlayer(attackerCiv)) {
        resolveAddCompletedTutorialTask("Conquer a city");
    }

    std::vector<const Unique*> conquerTriggered =
        resolveCivTriggeredUniques(attackerCiv, UniqueType::TriggerUponConqueringCity, gameContext);
    const auto unitTriggered = attacker.getUnit().getTriggeredUniques(
        UniqueType::TriggerUponConqueringCity, gameContext);
    conquerTriggered.insert(conquerTriggered.end(), unitTriggered.begin(), unitTriggered.end());
    for (const Unique* unique : conquerTriggered) {
        if (unique != nullptr) {
            UniqueTriggerActivation::triggerUnique(*unique, attacker.getUnit());
        }
    }
}

void Battle::automateCityConquer(Civilization& civInfo, City& city) {
    if (!city.hasDiplomaticMarriage()) {
        Civilization* foundingCiv = city.getFoundingCivObject();
        if (foundingCiv != nullptr) {
            int valueAlliance = resolveValueCityStateAlliance(civInfo, *foundingCiv);
            const int civHappiness = resolveCivHappiness(civInfo);
            if (civHappiness < 0) {
                valueAlliance -= civHappiness; // put extra weight on liberating if unhappy
            }
            if (resolveIsCivCityState(*foundingCiv) &&
                city.civ != &civInfo &&
                foundingCiv != &civInfo &&
                !resolveIsCivAtWarWith(civInfo, *foundingCiv) &&
                valueAlliance > 0) {
                city.liberateCity(civInfo);
                return;
            }
        }
    }

    city.puppetCity(civInfo);
    if ((city.population.population < 4 || resolveIsCivCityState(civInfo)) &&
        city.getFoundingCivObject() != &civInfo &&
        city.canBeDestroyed(true)) {
        // Raze if attacker is a city state
        if (!resolveCivHasUnique(civInfo, UniqueType::MayNotAnnexCities)) {
            city.annexCity();
        }
        city.isBeingRazed = true;
    }
}

std::shared_ptr<ICombatant> Battle::getMapCombatantOfTile(const Tile& tile) {
    if (tile.isCityCenter() && tile.getCity() != nullptr) {
        return std::make_shared<CityCombatant>(*tile.getCity());
    }
    if (tile.militaryUnit != nullptr) {
        return std::make_shared<MapUnitCombatant>(*tile.militaryUnit);
    }
    if (tile.civilianUnit != nullptr) {
        return std::make_shared<MapUnitCombatant>(*tile.civilianUnit);
    }
    return nullptr;
}

void Battle::destroyIfDefeated(Civilization& attackedCiv,
                               Civilization& attacker,
                               std::optional<HexCoord> notificationLocation) {
    if (resolveIsCivDefeated(attackedCiv)) {
        if (resolveIsCivCityState(attackedCiv)) {
            resolveCityStateDestroyed(attackedCiv, attacker);
        }
        resolveDestroyCiv(attackedCiv, notificationLocation);
        resolveAddCivPopupAlert(
            attacker, PopupAlert(AlertType::Defeated, resolveCivId(attackedCiv)));
    }
}

bool Battle::hasWithdrawnFromMelee(const ICombatant& attacker,
                                   const ICombatant& defender,
                                   Tile& attackedTile) {
    const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
    const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender);
    if (unitAttacker == nullptr || !unitAttacker->isMelee() || unitDefender == nullptr) {
        return false;
    }

    const GameContext withdrawContext(GameContext::Params{
        .civInfo = &unitDefender->getCivInfo(),
        .tile = &attackedTile,
        .ourCombatant = const_cast<MapUnitCombatant*>(unitDefender),
        .theirCombatant = const_cast<MapUnitCombatant*>(unitAttacker)
    });
    return unitDefender->getUnit().hasUnique(UniqueType::WithdrawsBeforeMeleeCombat,
                                             withdrawContext) &&
           doWithdrawFromMeleeAbility(*unitAttacker, *unitDefender);
}

bool Battle::doWithdrawFromMeleeAbility(const MapUnitCombatant& attacker,
                                        const MapUnitCombatant& defender) {
    MapUnit& defenderUnit = defender.getUnit();
    if (defenderUnit.isEmbarked()) {
        return false;
    }
    if (defenderUnit.cache.cannotMove) {
        return false;
    }
    if (defenderUnit.isEscorting()) {
        // Running away and leaving the escorted unit defeats the purpose of escorting
        return false;
    }
    if (defenderUnit.isGuarding()) {
        // Guarding this post and will fight to the death!
        return false;
    }

    // Promotions have no effect per available documentation
    Tile& fromTile = defender.getTile();
    Tile& attackerTile = attacker.getTile();
    const GameContext attackContext(
        const_cast<MapUnitCombatant*>(&attacker),
        const_cast<MapUnitCombatant*>(&defender),
        &fromTile,
        CombatAction::Defend);
    gdx::Random rng = attackContext.stateBasedRandom("Battle.doWithdrawFromMeleeAbility");

    const auto canNotWithdrawTo = [&defender, &defenderUnit](const Tile& tile) -> bool {
        return !defenderUnit.movement.canMoveTo(tile) ||
               // Forbid retreat from land to sea (embarked already excluded)
               (defender.isLandUnit() && !tile.isLand) ||
               // Forbid retreat into a city which doesn't belong to the defender
               (tile.isCityCenter() && tile.getOwner() != &defender.getCivInfo());
    };

    const std::vector<Tile*>& attackerNeighbors = attackerTile.neighbors();
    const auto inAttackerNeighbors = [&attackerNeighbors](const Tile* tile) {
        return std::find(attackerNeighbors.begin(), attackerNeighbors.end(), tile) !=
               attackerNeighbors.end();
    };

    std::vector<Tile*> firstCandidateTiles;
    std::vector<Tile*> secondCandidateTiles;
    for (Tile* neighbor : fromTile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        if (canNotWithdrawTo(*neighbor)) {
            continue;
        }
        const bool isAdjacentToAttacker = inAttackerNeighbors(neighbor);
        if (neighbor != &attackerTile && !isAdjacentToAttacker) {
            firstCandidateTiles.push_back(neighbor);
        } else if (isAdjacentToAttacker) {
            secondCandidateTiles.push_back(neighbor);
        }
    }

    Tile* toTile = nullptr;
    if (!firstCandidateTiles.empty()) {
        toTile = rng.random(firstCandidateTiles);
    } else if (!secondCandidateTiles.empty()) {
        toTile = rng.random(secondCandidateTiles);
    } else {
        return false;
    }

    // Withdraw success: move defender to toTile for no cost (free teleport, not moveToTile).
    // Keep defender alive across removeFromTile() -> putInTile().
    const std::shared_ptr<MapUnit> defenderGuard = defenderUnit.weak_from_this().lock();
    defenderUnit.removeFromTile();
    defenderUnit.putInTile(*toTile);
    defenderUnit.mostRecentMoveType = UnitMovementMemoryType::UnitWithdrew;

    // Count 1 attack for attacker but leave it in place
    reduceAttackerMovementPointsAndAttacks(attacker, defender, fromTile);

    const std::string attackerName = attacker.getName();
    const std::string defenderName = defender.getName();
    const std::string notificationString =
        "[" + defenderName + "] withdrew from a [" + attackerName + "]";
    const auto locations = LocationAction::toActions(
        std::vector<map::HexCoord>{toTile->position, attacker.getTile().position});
    resolveAddCivNotification(
        defender.getCivInfo(),
        notificationString,
        locations,
        NotificationCategory::War,
        {defenderName, NotificationIcon::War, attackerName});
    resolveAddCivNotification(
        attacker.getCivInfo(),
        notificationString,
        locations,
        NotificationCategory::War,
        {defenderName, NotificationIcon::War, attackerName});
    return true;
}

void Battle::doDestroyImprovementsAbility(const MapUnitCombatant& attacker,
                                          Tile& attackedTile,
                                          const ICombatant& defender) {
    const TileImprovement* currentTileImprovement = attackedTile.tileImprovement();
    if (currentTileImprovement == nullptr) {
        return;
    }

    const GameContext conditionalState(GameContext::Params{
        .civInfo = &attacker.getCivInfo(),
        .ourCombatant = const_cast<MapUnitCombatant*>(&attacker),
        .theirCombatant = const_cast<ICombatant*>(&defender),
        .attackedTile = &attackedTile,
        .combatAction = CombatAction::Attack
    });
    if (!currentTileImprovement->hasUnique(UniqueType::Unpillagable) &&
        attacker.hasUnique(UniqueType::DestroysImprovementUponAttack, conditionalState)) {
        attackedTile.removeImprovement();
        const std::string& baseUnitName = attacker.getUnit().getBaseUnit().name;
        resolveAddCivNotification(
            defender.getCivInfo(),
            "An enemy [" + baseUnitName + "] has destroyed our tile improvement [" +
                currentTileImprovement->name + "]",
            LocationAction::toActions(
                std::vector<map::HexCoord>{attackedTile.position, attacker.getTile().position}),
            NotificationCategory::War,
            {baseUnitName, NotificationIcon::War});
    }
}

Battle::DamageDealt Battle::tryExtraRangedAttack(const ICombatant& attacker,
                                                 ICombatant& defender,
                                                 Tile& attackedTile) {
    (void)attackedTile;
    const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker);
    if (unitAttacker == nullptr) {
        return DamageDealt::None;
    }
    if (dynamic_cast<const MapUnitCombatant*>(&defender) == nullptr) {
        return DamageDealt::None;
    }
    if (defender.isCivilian()) {
        return DamageDealt::None;
    }

    DamageDealt damageDealt = DamageDealt::None;
    for (FakeUnitForExtraRangedAttack& fakeAttacker :
         getExtraRangedAttackFakeUnits(*unitAttacker)) {
        damageDealt += takeDamage(fakeAttacker, defender);
    }
    return damageDealt;
}

std::vector<Battle::FakeUnitForExtraRangedAttack> Battle::getExtraRangedAttackFakeUnits(
    const MapUnitCombatant& attacker) {
    std::vector<FakeUnitForExtraRangedAttack> result;
    const auto extraUniques =
        attacker.getUnit().getMatchingUniques(UniqueType::ExtraRangedAttack);
    result.reserve(extraUniques.size());
    const int baseStrength = attacker.getUnit().getBaseUnit().strength;
    for (const Unique* unique : extraUniques) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const int baseRangedStrengthForExtraAttack = static_cast<int>(
            static_cast<float>(baseStrength) * parseFloatStrict(unique->params[0]) / 100.0f);
        result.emplace_back(attacker, baseRangedStrengthForExtraAttack);
    }
    return result;
}

} // namespace unciv::logic::battle
