#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestImplementation.hpp"
#include "unciv/logic/civilization/managers/quests/QuestTargetHelpers.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::logic::civilization::managers::quests {

namespace {

using city::City;
using diplomacy::CityStatePersonality;
using diplomacy::CityStatePersonalityUtil;
using diplomacy::DiplomacyManager;
using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Religion;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::Quest;
using models::ruleset::QuestName;
using models::ruleset::QuestNameUtil;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::nation::CityStateType;
using models::ruleset::nation::Nation;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unit::BaseUnit;

constexpr std::string_view kFlagBullied = "Bullied";
constexpr const char* kCivFlagTurnsTillCallForBarbHelp = "TurnsTillCallForBarbHelp";

std::mutex& questManagerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

QuestManager::RuntimeHooks& questManagerHooksSlot() {
    static QuestManager::RuntimeHooks hooks;
    return hooks;
}

QuestManager::RuntimeHooks currentQuestHooks() {
    std::lock_guard<std::mutex> lock(questManagerHooksMutex());
    return questManagerHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer in QuestManager: " + std::string(text));
    }
    return *parsed;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float in QuestManager: " + std::string(text));
    }
    return *parsed;
}

/** Mirrors `Float.toPercent() = 1 + this / 100`. */
constexpr float toPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_unsigned()) {
        return static_cast<int>(unwrapped.get<std::uint64_t>());
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>());
            parsed.has_value()) {
            return *parsed;
        }
    }
    return fallback;
}

const nlohmann::json* extractJsonArray(const nlohmann::json& value) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(value);
    if (unwrapped.is_array()) {
        return &unwrapped;
    }
    if (unwrapped.is_object()) {
        if (const auto itemsIt = unwrapped.find("items");
            itemsIt != unwrapped.end() && itemsIt->is_array()) {
            return &(*itemsIt);
        }
    }
    return nullptr;
}

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivGameInfo) {
        return umHooks.getCivGameInfo(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivGameInfo) {
        return tmHooks.getCivGameInfo(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivGameInfo) {
        return rmHooks.getCivGameInfo(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivGameInfo) {
        return gpmHooks.getCivGameInfo(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivGameInfo) {
        return emHooks.getCivGameInfo(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivGameInfo) {
        return vmHooks.getCivGameInfo(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivGameInfo) {
        return spyHooks.getCivGameInfo(civ);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks();
        trigHooks.getCivGameInfo) {
        return trigHooks.getCivGameInfo(&civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

std::string resolveCivId(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.getCivId) {
        return notifHooks.getCivId(civ);
    }
    if (const auto religionHooks = Religion::getRuntimeHooks(); religionHooks.getCivId) {
        return religionHooks.getCivId(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivId) {
        return vmHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (const auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return "";
}

std::string resolveCivName(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivName) {
        return cityHooks.getCivName(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivName) {
        return tmHooks.getCivName(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivName) {
        return rmHooks.getCivName(civ);
    }
    return resolveCivId(hooks, civ);
}

GameContext resolveCivState(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivState) {
        return cityHooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivState) {
        return umHooks.getCivState(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivState) {
        return tmHooks.getCivState(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivState) {
        return rmHooks.getCivState(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivState) {
        return emHooks.getCivState(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivState) {
        return vmHooks.getCivState(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivState) {
        return spyHooks.getCivState(civ);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks(); trigHooks.getCivState) {
        return trigHooks.getCivState(&civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getCivState) {
        return bHooks.getCivState(civ);
    }
    if (const auto buHooks = BaseUnit::getRuntimeHooks(); buHooks.getCivState) {
        return buHooks.getCivState(civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

const Nation* resolveCivNation(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivNation) {
        return hooks.getCivNation(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivNation) {
        return cityHooks.getCivNation(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivNation) {
        return unitHooks.getCivNation(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivNation) {
        return emHooks.getCivNation(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivNation) {
        return vmHooks.getCivNation(civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const QuestManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
        return cityHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getGameInfoRuleset) {
        return umHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoRuleset) {
        return tmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoRuleset) {
        return rmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getGameInfoRuleset) {
        return vmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks();
        trigHooks.getGameInfoRuleset) {
        return trigHooks.getGameInfoRuleset(&gameInfo);
    }
    return nullptr;
}

int resolveGameInfoTurns(const QuestManager::RuntimeHooks& hooks, const GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoTurns) {
        return tmHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoTurns) {
        return rmHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        if (const auto turns = ctxHooks.getGameInfoTurns(&gameInfo); turns.has_value()) {
            return *turns;
        }
    }
    return 0;
}

float resolveGameInfoSpeedModifier(const QuestManager::RuntimeHooks& hooks,
                                   const GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(gameInfo);
    }
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(gameInfo); speed != nullptr) {
            return speed->modifier;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoSpeed) {
        if (const Speed* speed = cityHooks.getGameInfoSpeed(gameInfo); speed != nullptr) {
            return speed->modifier;
        }
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoSpeed) {
        if (const Speed* speed = tmHooks.getGameInfoSpeed(gameInfo); speed != nullptr) {
            return speed->modifier;
        }
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoSpeed) {
        if (const Speed* speed = rmHooks.getGameInfoSpeed(gameInfo); speed != nullptr) {
            return speed->modifier;
        }
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoSpeedModifier) {
        return tileHooks.getGameInfoSpeedModifier(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoSpeedModifier) {
        return unitHooks.getGameInfoSpeedModifier(gameInfo);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks();
        gpmHooks.getGameInfoSpeedModifier) {
        return gpmHooks.getGameInfoSpeedModifier(gameInfo);
    }
    if (const auto crmHooks = city::managers::CityReligionManager::getRuntimeHooks();
        crmHooks.getGameInfoSpeedModifier) {
        return crmHooks.getGameInfoSpeedModifier(gameInfo);
    }
    return Speed::DEFAULT_MODIFIER;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const QuestManager::RuntimeHooks& hooks,
                                                        const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilizations) {
        return cityHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoCivilizations) {
        return tmHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoCivilizations) {
        return rmHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getGameInfoCivilizations) {
        return vmHooks.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

Civilization* resolveGameInfoCivilization(const QuestManager::RuntimeHooks& hooks,
                                          GameInfo& gameInfo,
                                          const std::string& civId) {
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(gameInfo, civId);
    }
    if (hooks.getGameInfoCivilizationOrNull) {
        return hooks.getGameInfoCivilizationOrNull(gameInfo, civId);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilization) {
        return cityHooks.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getGameInfoCivilization) {
        return vmHooks.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.getGameInfoCivilization) {
        return relHooks.getGameInfoCivilization(gameInfo, civId);
    }
    for (Civilization* civ : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && resolveCivId(hooks, *civ) == civId) {
            return civ;
        }
    }
    return nullptr;
}

bool resolveIsCivDefeated(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (hooks.isCivAlive) {
        return !hooks.isCivAlive(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivDefeated) {
        return cityHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivDefeated) {
        return tmHooks.isCivDefeated(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.isCivDefeated) {
        return vmHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivAlive(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    return !resolveIsCivDefeated(hooks, civ);
}

bool resolveIsCivMajor(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivMajor) {
        return cityHooks.isCivMajor(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivMajor) {
        return tmHooks.isCivMajor(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.isCivMajor) {
        return rmHooks.isCivMajor(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.isCivMajor) {
        return vmHooks.isCivMajor(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isMajorCiv) {
        return popupHooks.isMajorCiv(civ);
    }
    return false;
}

std::vector<Civilization*> resolveGameInfoAliveMajorCivs(const QuestManager::RuntimeHooks& hooks,
                                                         const GameInfo& gameInfo) {
    if (hooks.getGameInfoAliveMajorCivs) {
        return hooks.getGameInfoAliveMajorCivs(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoAliveMajorCivs) {
        return cityHooks.getGameInfoAliveMajorCivs(gameInfo);
    }
    std::vector<Civilization*> result;
    for (Civilization* civ : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && resolveIsCivAlive(hooks, *civ) && resolveIsCivMajor(hooks, *civ)) {
            result.push_back(civ);
        }
    }
    return result;
}

std::vector<Civilization*> resolveCivKnownCivs(const QuestManager::RuntimeHooks& hooks,
                                               const Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivKnownCivs) {
        return cityHooks.getCivKnownCivs(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivKnownCivs) {
        return tmHooks.getCivKnownCivs(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivKnownCivs) {
        return rmHooks.getCivKnownCivs(civ);
    }
    return {};
}

bool resolveCivKnows(const QuestManager::RuntimeHooks& hooks,
                     const Civilization& civ,
                     const Civilization& otherCiv) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civKnowsCiv) {
        return cityHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.civKnowsCiv) {
        return rmHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.civKnowsCiv) {
        return relHooks.civKnowsCiv(civ, otherCiv);
    }
    const std::vector<Civilization*> known = resolveCivKnownCivs(hooks, civ);
    return std::find(known.begin(), known.end(), &otherCiv) != known.end();
}

bool resolveIsCivAtWarWith(const QuestManager::RuntimeHooks& hooks,
                           const Civilization& civ,
                           const Civilization& otherCiv) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAtWarWith) {
        return cityHooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCivAtWarWith) {
        return popupHooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.isCivAtWarWith) {
        return notifHooks.isCivAtWarWith(civ, otherCiv);
    }
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.isCivAtWarWith) {
        return relHooks.isCivAtWarWith(civ, otherCiv);
    }
    return false;
}

std::vector<City*> resolveCivCities(const QuestManager::RuntimeHooks& hooks,
                                    const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCities) {
        return cityHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivCities) {
        return umHooks.getCivCities(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivCities) {
        return tmHooks.getCivCities(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivCities) {
        return rmHooks.getCivCities(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivCities) {
        return gpmHooks.getCivCities(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivCities) {
        return emHooks.getCivCities(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivCities) {
        return vmHooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    return {};
}

City* resolveCivCapital(const QuestManager::RuntimeHooks& hooks,
                        const Civilization& civ,
                        bool firstCityIfNoCapital = true) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ, firstCityIfNoCapital);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCapital) {
        return cityHooks.getCivCapital(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivCapital) {
        return gpmHooks.getCivCapital(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivCapital) {
        return rmHooks.getCivCapital(civ);
    }
    const std::vector<City*> cities = resolveCivCities(hooks, civ);
    for (City* city : cities) {
        if (city != nullptr && city->isCapital()) {
            return city;
        }
    }
    if (firstCityIfNoCapital && !cities.empty()) {
        return cities.front();
    }
    return nullptr;
}

std::vector<MapUnit*> resolveCivUnits(const QuestManager::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivUnits) {
        return hooks.getCivUnits(civ);
    }
    if (hooks.getCivUnitManager) {
        if (const UnitManager* um = hooks.getCivUnitManager(civ); um != nullptr) {
            return um->getCivUnits();
        }
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        return tileHooks.getCivUnits(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivUnits) {
        return rmHooks.getCivUnits(civ);
    }
    return {};
}

int resolveCivNumberOfTechsResearched(const QuestManager::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivNumberOfTechsResearched) {
        return hooks.getCivNumberOfTechsResearched(civ);
    }
    if (hooks.getCivTechManager) {
        if (const TechManager* tm = hooks.getCivTechManager(civ); tm != nullptr) {
            return tm->getNumberOfTechsResearched();
        }
    }
    return 0;
}

QuestProximity resolveCivProximityTo(const QuestManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     const Civilization& otherCiv) {
    if (hooks.getCivProximity) {
        if (const auto prox = hooks.getCivProximity(civ, resolveCivId(hooks, otherCiv));
            prox.has_value()) {
            return *prox;
        }
    }
    return QuestProximity::None;
}

DiplomacyManager* resolveCivDiplomacyManager(const QuestManager::RuntimeHooks& hooks,
                                             const Civilization& civ,
                                             const Civilization& otherCiv) {
    if (hooks.getCivDiplomacyManager) {
        return hooks.getCivDiplomacyManager(civ, otherCiv);
    }
    if (hooks.getCivDiplomacyManagerById) {
        return hooks.getCivDiplomacyManagerById(civ, resolveCivId(hooks, otherCiv));
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getDiplomacyManager) {
        return popupHooks.getDiplomacyManager(const_cast<Civilization&>(civ),
                                              const_cast<Civilization&>(otherCiv));
    }
    return nullptr;
}

void resolveAddCivNotification(const QuestManager::RuntimeHooks& hooks,
                               Civilization& recipient,
                               const std::string& text,
                               const std::vector<std::shared_ptr<NotificationAction>>& actions,
                               NotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivNotification) {
        cityHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.addCivNotification) {
        umHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.addCivNotification) {
        tmHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.addCivNotification) {
        rmHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.addCivNotification) {
        gpmHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.addCivNotification) {
        popupHooks.addCivNotification(recipient, text, actions, category, icons);
        return;
    }
}

std::string resolveCivCityStateTypeName(const QuestManager::RuntimeHooks& hooks,
                                        const Civilization& civ) {
    if (hooks.getCivCityStateTypeName) {
        return hooks.getCivCityStateTypeName(civ);
    }
    if (hooks.getCivCityStateType) {
        if (const CityStateType* csType = hooks.getCivCityStateType(civ); csType != nullptr) {
            return csType->name;
        }
    }
    if (const Nation* nation = resolveCivNation(hooks, civ);
        nation != nullptr && nation->cityStateType.has_value()) {
        return *nation->cityStateType;
    }
    return "";
}

// Dispatch helpers that respect QuestNameUtil custom hooks if registered, and otherwise
// invoke QuestImplementation::forQuestName directly without requiring prior hook registration.
bool dispatchQuestIsValid(QuestName questName,
                          const Civilization& civ,
                          const Civilization& challenger) {
    if (const auto qHooks = QuestNameUtil::getRuntimeHooks(); qHooks.isValid) {
        return qHooks.isValid(questName, civ, challenger);
    }
    return QuestImplementation::forQuestName(questName).isValid(civ, challenger);
}

std::pair<std::string, std::string> dispatchQuestAssignedData(QuestName questName,
                                                              const Civilization& civ,
                                                              const Quest& quest,
                                                              const Civilization& assignee) {
    if (const auto qHooks = QuestNameUtil::getRuntimeHooks(); qHooks.getAssignedQuestData) {
        return qHooks.getAssignedQuestData(questName, civ, quest, assignee);
    }
    return QuestImplementation::forQuestName(questName).getAssignedQuestData(civ, quest, assignee);
}

std::vector<std::shared_ptr<NotificationAction>> dispatchQuestNotificationActions(
    QuestName questName,
    const Civilization& civ,
    const AssignedQuest& assignedQuest) {
    if (const auto qHooks = QuestNameUtil::getRuntimeHooks(); qHooks.getNotificationActions) {
        return qHooks.getNotificationActions(questName, civ, assignedQuest);
    }
    return QuestImplementation::forQuestName(questName).getNotificationActions(civ, assignedQuest);
}

bool dispatchQuestIsComplete(QuestName questName,
                             const Civilization& civ,
                             const AssignedQuest& assignedQuest) {
    if (const auto qHooks = QuestNameUtil::getRuntimeHooks(); qHooks.isComplete) {
        return qHooks.isComplete(questName, civ, assignedQuest);
    }
    return QuestImplementation::forQuestName(questName).isComplete(civ, assignedQuest);
}

bool dispatchQuestIsObsolete(QuestName questName,
                             const Civilization& civ,
                             const AssignedQuest& assignedQuest) {
    if (const auto qHooks = QuestNameUtil::getRuntimeHooks(); qHooks.isObsolete) {
        return qHooks.isObsolete(questName, civ, assignedQuest);
    }
    return QuestImplementation::forQuestName(questName).isObsolete(civ, assignedQuest);
}

const std::array<std::string, QUEST_PROXIMITY_COUNT>& questProximityNamesTable() {
    static const std::array<std::string, QUEST_PROXIMITY_COUNT> kNames = {
        "None",
        "Neighbors",
        "Close",
        "Far",
        "Distant"
    };
    return kNames;
}

} // namespace

// ============================================================================
// QuestProximity utilities
// ============================================================================

const std::string& questProximityName(QuestProximity proximity) {
    const int raw = static_cast<int>(proximity);
    if (raw < 0 || raw >= static_cast<int>(QUEST_PROXIMITY_COUNT)) {
        throw std::invalid_argument("Invalid QuestProximity enum value");
    }
    return questProximityNamesTable()[static_cast<std::size_t>(raw)];
}

int questProximityOrdinal(QuestProximity proximity) noexcept {
    return static_cast<int>(proximity);
}

std::optional<QuestProximity> questProximitySafeValueOf(std::string_view name) {
    static const std::unordered_map<std::string, QuestProximity> kMap = {
        {"None", QuestProximity::None},
        {"Neighbors", QuestProximity::Neighbors},
        {"Close", QuestProximity::Close},
        {"Far", QuestProximity::Far},
        {"Distant", QuestProximity::Distant}
    };
    const auto it = kMap.find(std::string(name));
    if (it == kMap.end()) {
        return std::nullopt;
    }
    return it->second;
}

QuestProximity questProximityValueOf(std::string_view name) {
    const auto parsed = questProximitySafeValueOf(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant QuestProximity." + std::string(name));
    }
    return *parsed;
}

// ============================================================================
// QuestManager::WinnersAndLosers
// ============================================================================

QuestManager::WinnersAndLosers::WinnersAndLosers(const QuestManager& manager,
                                                 QuestName questName) {
    const Quest* questDef = manager.getRuleset().quests.getPtr(QuestNameUtil::value(questName));
    if (questDef == nullptr) {
        throw std::out_of_range("WinnersAndLosers: quest not found in ruleset: " +
                                QuestNameUtil::value(questName));
    }
    if (!questDef->isGlobal()) {
        throw std::invalid_argument("WinnersAndLosers requires a global quest: " +
                                    questDef->name);
    }

    for (const AssignedQuest* quest : manager.getAssignedQuestsOfName(questName)) {
        if (quest == nullptr) {
            continue;
        }
        const int qScore = manager.getScoreForQuest(*quest);
        if (qScore <= 0) {
            // No civ is a winner if their score is 0
            continue;
        }
        if (qScore < maxScore_) {
            losers.push_back(*quest);
        } else if (qScore == maxScore_) {
            winners.push_back(*quest);
        } else {
            // qScore > maxScore_
            losers.insert(losers.end(), winners.begin(), winners.end());
            winners.clear();
            winners.push_back(*quest);
            maxScore_ = qScore;
        }
    }
}

// ============================================================================
// QuestManager lifecycle & transients
// ============================================================================

Civilization& QuestManager::getCiv() {
    if (civ_ == nullptr) {
        throw std::logic_error("QuestManager.civ has not been initialized");
    }
    return *civ_;
}

const Civilization& QuestManager::getCiv() const {
    if (civ_ == nullptr) {
        throw std::logic_error("QuestManager.civ has not been initialized");
    }
    return *civ_;
}

GameInfo& QuestManager::requireGameInfo() const {
    const RuntimeHooks hooks = currentQuestHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, getCiv());
    if (gameInfo == nullptr) {
        throw std::logic_error("QuestManager: Civilization.gameInfo is unavailable");
    }
    return *gameInfo;
}

const Ruleset& QuestManager::getRuleset() const {
    const RuntimeHooks hooks = currentQuestHooks();
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, requireGameInfo());
    if (ruleset == nullptr) {
        throw std::logic_error("QuestManager: GameInfo.ruleset is unavailable");
    }
    return *ruleset;
}

QuestManager QuestManager::clone() const {
    QuestManager toReturn;
    toReturn.globalQuestCountdown_ = globalQuestCountdown_;
    toReturn.individualQuestCountdown_ = individualQuestCountdown_;
    toReturn.assignedQuests_.reserve(assignedQuests_.size());
    for (const AssignedQuest& quest : assignedQuests_) {
        toReturn.assignedQuests_.push_back(quest.clone());
    }
    toReturn.unitsToKillForCiv_ = unitsToKillForCiv_;
    for (const auto& [attacker, unitsKilled] : unitsKilledFromCiv_) {
        toReturn.unitsKilledFromCiv_.put(attacker, unitsKilled);
    }
    return toReturn;
}

void QuestManager::setTransients(Civilization& civRef) {
    civ_ = &civRef;
    GameInfo& gameInfo = requireGameInfo();
    for (AssignedQuest& quest : assignedQuests_) {
        quest.setTransients(gameInfo);
    }
}

void QuestManager::setTransients(Civilization* civPtr) {
    if (civPtr == nullptr) {
        civ_ = nullptr;
        return;
    }
    setTransients(*civPtr);
}

std::string QuestManager::toString() const {
    if (civ_ == nullptr) {
        return "(uninitialized)";
    }
    const RuntimeHooks hooks = currentQuestHooks();
    std::string out = resolveCivId(hooks, *civ_) + ":[";
    for (std::size_t i = 0; i < assignedQuests_.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += assignedQuests_[i].toString();
    }
    out += "]";
    return out;
}

// ============================================================================
// Public API
// ============================================================================

bool QuestManager::haveQuestsFor(const Civilization& challenger) const {
    return !getAssignedQuestsFor(challenger).empty();
}

std::vector<const AssignedQuest*> QuestManager::getAssignedQuestsFor(
    std::string_view civName) const {
    std::vector<const AssignedQuest*> result;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (quest.assignee == civName) {
            result.push_back(&quest);
        }
    }
    return result;
}

std::vector<const AssignedQuest*> QuestManager::getAssignedQuestsFor(
    const Civilization& targetCiv) const {
    std::vector<const AssignedQuest*> result;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (quest.getAssigneeCivPtr() == &targetCiv) {
            result.push_back(&quest);
        }
    }
    return result;
}

bool QuestManager::wantsDead(std::string_view target) const {
    for (const AssignedQuest* quest : getAssignedQuestsOfName(QuestName::ConquerCityState)) {
        if (quest != nullptr && quest->data1 == target) {
            return true;
        }
    }
    return false;
}

float QuestManager::getInvestmentMultiplier(const Civilization& donor) const {
    for (const AssignedQuest* quest : getAssignedQuestsOfName(QuestName::Invest)) {
        if (quest != nullptr && quest->getAssigneeCivPtr() == &donor) {
            return toPercent(parseFloatStrict(quest->data1));
        }
    }
    return 1.0f;
}

void QuestManager::endTurn() {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();

    if (resolveIsCivDefeated(hooks, civ)) {
        assignedQuests_.clear();
        individualQuestCountdown_.clear();
        globalQuestCountdown_ = UNSET;
        return;
    }

    if (resolveCivCities(hooks, civ).empty()) {
        return; // Don't assign quests until we have a city
    }

    seedGlobalQuestCountdown();
    seedIndividualQuestsCountdowns();

    decrementQuestCountdowns();

    handleGlobalQuests();
    handleIndividualQuests();

    tryStartNewGlobalQuest();
    tryStartNewIndividualQuests();

    tryBarbarianInvasion();
    tryEndWarWithMajorQuests();
}

void QuestManager::handleIndividualQuests() {
    std::erase_if(assignedQuests_, [this](const AssignedQuest& quest) {
        return quest.isIndividual() && handleIndividualQuest(quest);
    });
}

void QuestManager::removeQuestsFor(const Civilization& targetCiv) {
    const RuntimeHooks hooks = currentQuestHooks();
    std::erase_if(assignedQuests_, [&](const AssignedQuest& quest) {
        return quest.getAssigneeCivPtr() == &targetCiv;
    });
    individualQuestCountdown_.erase(resolveCivId(hooks, targetCiv));
}

void QuestManager::handleObsoleteGlobalQuests() {
    for (auto it = assignedQuests_.begin(); it != assignedQuests_.end();) {
        if (!isObsolete(*it)) {
            ++it;
            continue;
        }
        notifyExpired(*it);
        it = assignedQuests_.erase(it);
    }
}

void QuestManager::assignNewQuest(const Quest& quest,
                                  const std::vector<Civilization*>& assignees) {
    const RuntimeHooks hooks = currentQuestHooks();
    Civilization& civ = getCiv();
    GameInfo& gameInfo = requireGameInfo();
    const int turn = resolveGameInfoTurns(hooks, gameInfo);
    const std::string civName = resolveCivName(hooks, civ);
    const QuestName questNameInst = quest.questNameInstance();

    for (Civilization* assignee : assignees) {
        if (assignee == nullptr) {
            continue;
        }
        auto [data1, data2] = dispatchQuestAssignedData(questNameInst, civ, quest, *assignee);
        AssignedQuest newQuest(gameInfo, quest, civ, *assignee, turn, std::move(data1),
                               std::move(data2));
        std::vector<std::shared_ptr<NotificationAction>> notificationActions =
            dispatchQuestNotificationActions(questNameInst, civ, newQuest);

        assignedQuests_.push_back(std::move(newQuest));
        if (quest.isIndividual()) {
            individualQuestCountdown_.put(resolveCivId(hooks, *assignee), UNSET);
        }

        addQuestNotification(*assignee,
                             "[" + civName + "] assigned you a new quest: [" + quest.name + "].",
                             notificationActions);
    }
}

bool QuestManager::canAssignAQuestTo(const Civilization& challenger) const {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    return !resolveIsCivDefeated(hooks, challenger) &&
           resolveIsCivMajor(hooks, challenger) &&
           resolveCivKnows(hooks, civ, challenger) &&
           !resolveIsCivAtWarWith(hooks, civ, challenger);
}

std::string QuestManager::getScoreStringForGlobalQuest(
    const AssignedQuest& inquiringAssignedQuest) const {
    const Civilization& civ = getCiv();
    if (&inquiringAssignedQuest.getAssignerCiv() != &civ) {
        throw std::invalid_argument(
            "QuestManager::getScoreStringForGlobalQuest: assignerCiv mismatch");
    }
    if (!inquiringAssignedQuest.isGlobal()) {
        throw std::invalid_argument(
            "QuestManager::getScoreStringForGlobalQuest: quest is not global");
    }

    std::string scoreDescriptor;
    switch (inquiringAssignedQuest.questNameInstance()) {
        case QuestName::ContestCulture:
            scoreDescriptor = "Culture";
            break;
        case QuestName::ContestFaith:
            scoreDescriptor = "Faith";
            break;
        case QuestName::ContestTech:
            scoreDescriptor = "Technologies";
            break;
        default:
            // Handles global quests which aren't a competition, like Invest
            return "";
    }

    // Get list of leaders with leading score (losers aren't used here)
    const WinnersAndLosers evaluation(*this, inquiringAssignedQuest.questNameInstance());
    if (evaluation.winners.empty()) {
        // Only show leaders if there are some
        return "";
    }

    const RuntimeHooks hooks = currentQuestHooks();
    std::string listOfLeadersAsTranslatedString;
    for (std::size_t i = 0; i < evaluation.winners.size(); ++i) {
        if (i > 0) {
            listOfLeadersAsTranslatedString += ", ";
        }
        listOfLeadersAsTranslatedString +=
            models::translations::tr(resolveCivName(hooks, evaluation.winners[i].getAssigneeCiv()));
    }

    auto getScoreString = [&](const std::string& name, int score) {
        return models::translations::tr("[" + name + "] with [" + std::to_string(score) + "] [" +
                                        scoreDescriptor + "]");
    };

    const std::string leadersString =
        getScoreString(listOfLeadersAsTranslatedString, evaluation.maxScore());

    const bool isInquiringWinner = std::any_of(
        evaluation.winners.begin(),
        evaluation.winners.end(),
        [&](const AssignedQuest& w) { return w == inquiringAssignedQuest; });
    if (isInquiringWinner) {
        return "Current leader(s): [" + leadersString + "]";
    }

    const std::string yourScoreString =
        getScoreString(inquiringAssignedQuest.assignee, getScoreForQuest(inquiringAssignedQuest));
    return "Current leader(s): [" + leadersString + "], you: [" + yourScoreString + "]";
}

void QuestManager::barbarianCampCleared(Civilization& civInfo, const HexCoord& location) {
    auto matchesCamp = [&](const AssignedQuest& quest) {
        return quest.questNameInstance() == QuestName::ClearBarbarianCamp &&
               parseIntStrict(quest.data1) == location.x &&
               parseIntStrict(quest.data2) == location.y;
    };

    std::vector<AssignedQuest> matchingQuests;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (matchesCamp(quest)) {
            matchingQuests.push_back(quest);
        }
    }

    for (const AssignedQuest& quest : matchingQuests) {
        if (quest.getAssigneeCivPtr() == &civInfo) {
            giveReward(quest);
            break;
        }
    }

    std::erase_if(assignedQuests_, matchesCamp);
}

void QuestManager::cityStateConquered(const Civilization& cityState,
                                      const Civilization& attacker) {
    const RuntimeHooks hooks = currentQuestHooks();
    const std::string cityStateId = resolveCivId(hooks, cityState);

    auto matchesConquest = [&](const AssignedQuest& quest) {
        return quest.questNameInstance() == QuestName::ConquerCityState &&
               quest.data1 == cityStateId &&
               quest.getAssigneeCivPtr() == &attacker;
    };

    std::vector<AssignedQuest> matchingQuests;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (matchesConquest(quest)) {
            matchingQuests.push_back(quest);
        }
    }

    for (const AssignedQuest& quest : matchingQuests) {
        giveReward(quest);
    }

    std::erase_if(assignedQuests_, matchesConquest);
}

void QuestManager::cityStateBullied(const Civilization& cityState, Civilization& bully) {
    const RuntimeHooks hooks = currentQuestHooks();
    const std::string cityStateId = resolveCivId(hooks, cityState);

    auto matchesBully = [&](const AssignedQuest& quest) {
        return quest.questNameInstance() == QuestName::BullyCityState &&
               quest.data1 == cityStateId &&
               quest.getAssigneeCivPtr() == &bully;
    };

    std::vector<AssignedQuest> matchingQuests;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (matchesBully(quest)) {
            matchingQuests.push_back(quest);
        }
    }

    for (const AssignedQuest& quest : matchingQuests) {
        giveReward(quest);
    }

    std::erase_if(assignedQuests_, matchesBully);

    // Revoke quests only if we are the bullied city-state
    if (&getCiv() != &cityState) {
        return;
    }

    auto shouldRevoke = [&](const AssignedQuest& quest) {
        return quest.getAssigneeCivPtr() == &bully &&
               (quest.isIndividual() || quest.questNameInstance() == QuestName::Invest);
    };

    const std::size_t erasedCount = std::erase_if(assignedQuests_, shouldRevoke);
    if (erasedCount == 0) {
        return;
    }

    const std::string civName = resolveCivName(hooks, getCiv());
    addDiplomacyNotification(
        bully,
        "[" + civName +
            "] cancelled the quests they had given you because you demanded tribute from them.");
}

void QuestManager::wasAttackedBy(const Civilization& attacker) {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();

    // Set target number of units to kill
    int totalMilitaryUnits = 0;
    for (const MapUnit* unit : resolveCivUnits(hooks, attacker)) {
        if (unit != nullptr && !unit->isCivilian()) {
            ++totalMilitaryUnits;
        }
    }
    const int unitsToKillCount = std::max(totalMilitaryUnits / 4, 3);
    const std::string attackerId = resolveCivId(hooks, attacker);
    unitsToKillForCiv_.put(attackerId, unitsToKillCount);

    // Ask for assistance
    const City* capital = resolveCivCapital(hooks, civ, true);
    const std::optional<HexCoord> location =
        capital != nullptr ? std::optional<HexCoord>(capital->location.toHexCoord()) : std::nullopt;

    for (Civilization* thirdCiv : resolveCivKnownCivs(hooks, civ)) {
        if (thirdCiv == nullptr) {
            continue;
        }
        if (!resolveIsCivMajor(hooks, *thirdCiv) ||
            resolveIsCivDefeated(hooks, *thirdCiv) ||
            resolveIsCivAtWarWith(hooks, *thirdCiv, civ)) {
            continue;
        }
        notifyAskForAssistance(*thirdCiv, attackerId, unitsToKillCount, location);
    }
}

void QuestManager::militaryUnitKilledBy(Civilization& killer, const Civilization& killed) {
    if (!isWarWithMajorActive(killed)) {
        return;
    }

    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();

    // No credit if we're at war or haven't met
    if (!resolveCivKnows(hooks, civ, killer) || resolveIsCivAtWarWith(hooks, civ, killer)) {
        return;
    }

    const std::string killedId = resolveCivId(hooks, killed);
    const std::string killerId = resolveCivId(hooks, killer);

    // Make the map if we haven't already
    gdx::OrderedMap<std::string, int>& unitsKilledFromCivEntry = unitsKilledFromCiv_[killedId];

    // Update kill count
    const int updatedKillCount = 1 + unitsKilledFromCivEntry.getOrDefault(killerId, 0);
    unitsKilledFromCivEntry.put(killerId, updatedKillCount);

    // Quest complete?
    if (updatedKillCount >= unitsToKillForCiv_.at(killedId)) {
        const std::string civName = resolveCivName(hooks, civ);
        const std::string killedName = resolveCivName(hooks, killed);
        addDiplomacyNotification(
            killer,
            "[" + civName + "] is deeply grateful for your assistance in the war against [" +
                killedName + "]!");
        DiplomacyManager* dm = resolveCivDiplomacyManager(hooks, civ, killer);
        if (dm == nullptr) {
            throw std::runtime_error(
                "QuestManager::militaryUnitKilledBy: missing DiplomacyManager for killer");
        }
        if (hooks.addDiplomacyInfluence) {
            hooks.addDiplomacyInfluence(*dm, 100.0f);
        }
        endWarWithMajorQuest(killed);
    }
}

void QuestManager::justMet(Civilization& otherCiv) {
    if (unitsToKillForCiv_.empty()) {
        return;
    }
    const RuntimeHooks hooks = currentQuestHooks();
    const City* capital = resolveCivCapital(hooks, getCiv(), true);
    const std::optional<HexCoord> location =
        capital != nullptr ? std::optional<HexCoord>(capital->location.toHexCoord()) : std::nullopt;
    for (const auto& [attackerName, unitsToKillCount] : unitsToKillForCiv_) {
        notifyAskForAssistance(otherCiv, attackerName, unitsToKillCount, location);
    }
}

bool QuestManager::isWarWithMajorActive(const Civilization& target) const {
    const RuntimeHooks hooks = currentQuestHooks();
    return unitsToKillForCiv_.contains(resolveCivId(hooks, target));
}

int QuestManager::unitsToKill(const Civilization& target) const {
    const RuntimeHooks hooks = currentQuestHooks();
    return unitsToKillForCiv_.getOrDefault(resolveCivId(hooks, target), 0);
}

int QuestManager::unitsKilledSoFar(const Civilization& target,
                                   const Civilization& viewingCiv) const {
    const RuntimeHooks hooks = currentQuestHooks();
    const auto* killMap = unitsKilledFromCiv_.getPtr(resolveCivId(hooks, target));
    if (killMap == nullptr) {
        return 0;
    }
    return killMap->getOrDefault(resolveCivId(hooks, viewingCiv), 0);
}

void QuestManager::receivedGoldGift(const Civilization& donorCiv) {
    auto matchesGift = [&](const AssignedQuest& quest) {
        return quest.questNameInstance() == QuestName::GiveGold &&
               quest.getAssigneeCivPtr() == &donorCiv;
    };

    std::vector<AssignedQuest> matchingQuests;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (matchesGift(quest)) {
            matchingQuests.push_back(quest);
        }
    }

    for (const AssignedQuest& quest : matchingQuests) {
        giveReward(quest);
    }

    std::erase_if(assignedQuests_, matchesGift);
}

// ============================================================================
// Internal implementation
// ============================================================================

void QuestManager::addQuestNotification(
    Civilization& recipient,
    const std::string& text,
    const std::vector<std::shared_ptr<NotificationAction>>& actions) const {
    const RuntimeHooks hooks = currentQuestHooks();
    const std::string civName = resolveCivName(hooks, getCiv());
    const std::vector<std::string> icons = {civName, NotificationIcon::Quest};
    resolveAddCivNotification(hooks, recipient, text, actions, NotificationCategory::Diplomacy,
                              icons);
}

void QuestManager::addDiplomacyNotification(Civilization& recipient,
                                            const std::string& text) const {
    const RuntimeHooks hooks = currentQuestHooks();
    const std::string civId = resolveCivId(hooks, getCiv());
    const std::vector<std::shared_ptr<NotificationAction>> actions = {
        std::make_shared<DiplomacyAction>(civId)
    };
    addQuestNotification(recipient, text, actions);
}

void QuestManager::addQuestNotificationAtCapital(Civilization& recipient,
                                                 const std::string& text) const {
    const RuntimeHooks hooks = currentQuestHooks();
    City* capital = resolveCivCapital(hooks, getCiv(), true);
    if (capital == nullptr) {
        throw std::runtime_error(
            "QuestManager::addQuestNotificationAtCapital: city-state has no capital");
    }
    addQuestNotificationAtLocation(recipient, text, capital->location);
}

void QuestManager::addQuestNotificationAtLocation(Civilization& recipient,
                                                  const std::string& text,
                                                  const std::optional<HexCoord>& location) const {
    std::vector<std::shared_ptr<NotificationAction>> actions;
    if (location.has_value()) {
        actions.push_back(std::make_shared<LocationAction>(*location));
    }
    addQuestNotification(recipient, text, actions);
}

std::vector<const AssignedQuest*> QuestManager::getAssignedQuestsOfName(
    QuestName questName) const {
    std::vector<const AssignedQuest*> result;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (quest.questNameInstance() == questName) {
            result.push_back(&quest);
        }
    }
    return result;
}

void QuestManager::decrementQuestCountdowns() {
    if (globalQuestCountdown_ > 0) {
        globalQuestCountdown_ -= 1;
    }

    for (auto& [civId, turnsLeft] : individualQuestCountdown_) {
        (void)civId;
        if (turnsLeft > 0) {
            turnsLeft -= 1;
        }
    }
}

void QuestManager::seedGlobalQuestCountdown() {
    const RuntimeHooks hooks = currentQuestHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const int turns = resolveGameInfoTurns(hooks, gameInfo);

    if (turns < GLOBAL_QUEST_FIRST_POSSIBLE_TURN) {
        return;
    }
    if (globalQuestCountdown_ != UNSET) {
        return;
    }

    gdx::Random rng =
        resolveCivState(hooks, getCiv()).stateBasedRandom("QuestManager.seedGlobalQuestCooldown");
    const int countdown = (turns == GLOBAL_QUEST_FIRST_POSSIBLE_TURN)
        ? rng.nextInt(GLOBAL_QUEST_FIRST_POSSIBLE_TURN_RAND)
        : GLOBAL_QUEST_MIN_TURNS_BETWEEN + rng.nextInt(GLOBAL_QUEST_RAND_TURNS_BETWEEN);

    const float speedModifier = resolveGameInfoSpeedModifier(hooks, gameInfo);
    globalQuestCountdown_ = static_cast<int>(static_cast<float>(countdown) * speedModifier);
}

void QuestManager::seedIndividualQuestsCountdowns() {
    const RuntimeHooks hooks = currentQuestHooks();
    const GameInfo& gameInfo = requireGameInfo();
    if (resolveGameInfoTurns(hooks, gameInfo) < INDIVIDUAL_QUEST_FIRST_POSSIBLE_TURN) {
        return;
    }

    for (Civilization* majorCiv : resolveGameInfoAliveMajorCivs(hooks, gameInfo)) {
        if (majorCiv == nullptr) {
            continue;
        }
        const std::string majorCivId = resolveCivId(hooks, *majorCiv);
        const int* existing = individualQuestCountdown_.getPtr(majorCivId);
        if (existing == nullptr || *existing == UNSET) {
            seedIndividualQuestsCountdown(*majorCiv);
        }
    }
}

void QuestManager::seedIndividualQuestsCountdown(const Civilization& challenger) {
    const RuntimeHooks hooks = currentQuestHooks();
    const GameInfo& gameInfo = requireGameInfo();
    const int turns = resolveGameInfoTurns(hooks, gameInfo);

    GameContext stateCopy = resolveCivState(hooks, getCiv()).copy();
    stateCopy.otherCiv = const_cast<Civilization*>(&challenger);
    stateCopy.invalidateCache();
    gdx::Random rng = stateCopy.stateBasedRandom("QuestManager.seedIndividualQuestCooldown");

    const int countdown = (turns == INDIVIDUAL_QUEST_FIRST_POSSIBLE_TURN)
        ? rng.nextInt(INDIVIDUAL_QUEST_FIRST_POSSIBLE_TURN_RAND)
        : INDIVIDUAL_QUEST_MIN_TURNS_BETWEEN + rng.nextInt(INDIVIDUAL_QUEST_RAND_TURNS_BETWEEN);

    const float speedModifier = resolveGameInfoSpeedModifier(hooks, gameInfo);
    individualQuestCountdown_.put(resolveCivId(hooks, challenger),
                                  static_cast<int>(static_cast<float>(countdown) * speedModifier));
}

std::vector<const Quest*> QuestManager::getQuests(
    const std::function<bool(const Quest&)>& predicate) const {
    std::vector<const Quest*> result;
    for (const auto& [name, quest] : getRuleset().quests) {
        (void)name;
        if (predicate(quest)) {
            result.push_back(&quest);
        }
    }
    return result;
}

void QuestManager::tryStartNewGlobalQuest() {
    if (globalQuestCountdown_ != 0) {
        return;
    }
    const int activeGlobalCount = static_cast<int>(std::count_if(
        assignedQuests_.begin(),
        assignedQuests_.end(),
        [](const AssignedQuest& q) { return q.isGlobal(); }));
    if (activeGlobalCount >= GLOBAL_QUEST_MAX_ACTIVE) {
        return;
    }

    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    const GameInfo& gameInfo = requireGameInfo();

    std::vector<Civilization*> majorCivs;
    for (Civilization* known : resolveCivKnownCivs(hooks, civ)) {
        if (known != nullptr &&
            resolveIsCivMajor(hooks, *known) &&
            !resolveIsCivAtWarWith(hooks, *known, civ)) {
            majorCivs.push_back(known);
        }
    }

    auto isAssignable = [&](const Quest& quest) {
        int validCount = 0;
        for (const Civilization* major : majorCivs) {
            if (isQuestValid(quest, *major)) {
                ++validCount;
            }
        }
        return validCount >= quest.minimumCivs;
    };

    const std::vector<const Quest*> assignableQuests =
        getQuests([&](const Quest& q) { return q.isGlobal() && isAssignable(q); });

    if (!assignableQuests.empty()) {
        const Quest* chosenQuest = utils::randomWeighted(
            assignableQuests,
            QuestTargetHelpers::getRandom(civ),
            [&](const Quest* q) { return getQuestWeight(q->name); });

        std::vector<Civilization*> assignees;
        for (Civilization* major : resolveGameInfoAliveMajorCivs(hooks, gameInfo)) {
            if (major != nullptr &&
                !resolveIsCivAtWarWith(hooks, *major, civ) &&
                isQuestValid(*chosenQuest, *major)) {
                assignees.push_back(major);
            }
        }

        assignNewQuest(*chosenQuest, assignees);
        globalQuestCountdown_ = UNSET;
    }
}

void QuestManager::tryStartNewIndividualQuests() {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    GameInfo& gameInfo = requireGameInfo();

    // Snapshot keys & countdowns to keep iteration completely independent of assignNewQuest updates
    std::vector<std::pair<std::string, int>> snapshot;
    snapshot.reserve(individualQuestCountdown_.size());
    for (const auto& [challengerName, countdown] : individualQuestCountdown_) {
        snapshot.emplace_back(challengerName, countdown);
    }

    for (const auto& [challengerName, countdown] : snapshot) {
        Civilization* challenger = resolveGameInfoCivilization(hooks, gameInfo, challengerName);
        if (challenger == nullptr) {
            throw std::out_of_range(
                "QuestManager::tryStartNewIndividualQuests: unknown civilization '" +
                challengerName + "'");
        }

        if (countdown != 0) {
            continue;
        }

        int activeIndividualForChallenger = 0;
        for (const AssignedQuest* q : getAssignedQuestsFor(*challenger)) {
            if (q != nullptr && q->isIndividual()) {
                ++activeIndividualForChallenger;
            }
        }
        if (activeIndividualForChallenger >= INDIVIDUAL_QUEST_MAX_ACTIVE) {
            continue;
        }

        const std::vector<const Quest*> assignableQuests = getQuests(
            [&](const Quest& q) { return q.isIndividual() && isQuestValid(q, *challenger); });

        if (!assignableQuests.empty()) {
            const Quest* chosenQuest = utils::randomWeighted(
                assignableQuests,
                QuestTargetHelpers::getRandom(civ, challenger),
                [&](const Quest* q) { return getQuestWeight(q->name); });
            assignNewQuest(*chosenQuest, {challenger});
        }
    }
}

void QuestManager::tryBarbarianInvasion() {
    const RuntimeHooks hooks = currentQuestHooks();
    Civilization& civ = getCiv();

    const std::optional<int> turnsTillHelp =
        hooks.getCivTurnsTillCallForBarbHelp ? hooks.getCivTurnsTillCallForBarbHelp(civ)
                                             : std::nullopt;
    const int numThreatening = hooks.getCityStateNumThreateningBarbarians
        ? hooks.getCityStateNumThreateningBarbarians(civ)
        : 0;

    if ((!turnsTillHelp.has_value() || *turnsTillHelp == 0) && numThreatening >= 2) {
        const std::string civName = resolveCivName(hooks, civ);
        for (Civilization* known : resolveCivKnownCivs(hooks, civ)) {
            if (known == nullptr) {
                continue;
            }
            if (!resolveIsCivMajor(hooks, *known) ||
                !resolveIsCivAlive(hooks, *known) ||
                resolveIsCivAtWarWith(hooks, *known, civ) ||
                resolveCivProximityTo(hooks, *known, civ) > QuestProximity::Far) {
                continue;
            }
            City* capital = resolveCivCapital(hooks, civ, true);
            if (capital == nullptr) {
                throw std::runtime_error(
                    "QuestManager::tryBarbarianInvasion: city-state has no capital");
            }
            const std::vector<std::shared_ptr<NotificationAction>> actions = {
                std::make_shared<LocationAction>(capital->location)
            };
            const std::vector<std::string> icons = {civName, NotificationIcon::War};
            resolveAddCivNotification(
                hooks,
                *known,
                "[" + civName +
                    "] is being invaded by Barbarians! Destroy Barbarians near their territory to earn Influence.",
                actions,
                NotificationCategory::Diplomacy,
                icons);
        }
        if (hooks.addCivFlag) {
            hooks.addCivFlag(civ, kCivFlagTurnsTillCallForBarbHelp, 30);
        }
    }
}

void QuestManager::handleGlobalQuests() {
    // Remove any participants that are no longer valid because of being dead or at war with the CS
    std::erase_if(assignedQuests_, [this](const AssignedQuest& quest) {
        return quest.isGlobal() && !canAssignAQuestTo(quest.getAssigneeCiv());
    });

    std::vector<QuestName> globalQuestsExpired;
    std::unordered_set<int> seenExpired;
    for (const AssignedQuest& quest : assignedQuests_) {
        if (quest.isGlobal() && quest.isExpired()) {
            const QuestName qn = quest.questNameInstance();
            if (seenExpired.insert(static_cast<int>(qn)).second) {
                globalQuestsExpired.push_back(qn);
            }
        }
    }

    for (QuestName globalQuestName : globalQuestsExpired) {
        handleGlobalQuest(globalQuestName);
    }
}

void QuestManager::handleGlobalQuest(QuestName questName) {
    const WinnersAndLosers winnersAndLosers(*this, questName);
    for (const AssignedQuest& winner : winnersAndLosers.winners) {
        giveReward(winner);
    }
    for (const AssignedQuest& loser : winnersAndLosers.losers) {
        notifyExpired(loser, winnersAndLosers.winners);
    }

    // Removing winners then losers would leave those with score 0
    std::erase_if(assignedQuests_, [questName](const AssignedQuest& quest) {
        return quest.questNameInstance() == questName;
    });
}

bool QuestManager::handleIndividualQuest(const AssignedQuest& assignedQuest) {
    const Civilization& assignee = assignedQuest.getAssigneeCiv();

    // One of the civs is defeated, or they started a war: remove quest
    if (!canAssignAQuestTo(assignee)) {
        return true;
    }

    if (isComplete(assignedQuest)) {
        giveReward(assignedQuest);
        return true;
    }

    if (isObsolete(assignedQuest)) {
        notifyExpired(assignedQuest);
        return true;
    }

    if (assignedQuest.isExpired()) {
        notifyExpired(assignedQuest);
        return true;
    }

    return false;
}

bool QuestManager::isQuestValid(const Quest& quest, const Civilization& challenger) const {
    if (!canAssignAQuestTo(challenger)) {
        return false;
    }
    for (const AssignedQuest* existing : getAssignedQuestsOfName(quest.questNameInstance())) {
        if (existing != nullptr && existing->getAssigneeCivPtr() == &challenger) {
            return false;
        }
    }
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    if (quest.isIndividual()) {
        const DiplomacyManager* dm = resolveCivDiplomacyManager(hooks, civ, challenger);
        if (dm == nullptr) {
            throw std::runtime_error(
                "QuestManager::isQuestValid: missing DiplomacyManager for challenger");
        }
        if (hooks.diplomacyHasFlag && hooks.diplomacyHasFlag(*dm, kFlagBullied)) {
            return false;
        }
    }
    return dispatchQuestIsValid(quest.questNameInstance(), civ, challenger);
}

bool QuestManager::isComplete(const AssignedQuest& assignedQuest) const {
    return dispatchQuestIsComplete(assignedQuest.questNameInstance(), getCiv(), assignedQuest);
}

bool QuestManager::isObsolete(const AssignedQuest& assignedQuest) const {
    return dispatchQuestIsObsolete(assignedQuest.questNameInstance(), getCiv(), assignedQuest);
}

void QuestManager::giveReward(const AssignedQuest& assignedQuest) {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    const float rewardInfluence = assignedQuest.getInfluence();
    Civilization& assignee = assignedQuest.getAssigneeCiv();

    DiplomacyManager* dm = resolveCivDiplomacyManager(hooks, civ, assignee);
    if (dm == nullptr) {
        throw std::runtime_error("QuestManager::giveReward: missing DiplomacyManager for assignee");
    }
    if (hooks.addDiplomacyInfluence) {
        hooks.addDiplomacyInfluence(*dm, rewardInfluence);
    }

    if (rewardInfluence > 0.0f) {
        const std::string civName = resolveCivName(hooks, civ);
        addQuestNotificationAtCapital(
            assignee,
            "[" + civName + "] rewarded you with [" +
                std::to_string(static_cast<int>(rewardInfluence)) +
                "] influence for completing the [" + assignedQuest.questName + "] quest.");
    }

    // We may have received bonuses from city-state friend-ness or ally-ness
    for (City* city : resolveCivCities(hooks, civ)) {
        if (city != nullptr) {
            city->cityStats.update();
        }
    }
}

void QuestManager::notifyExpired(const AssignedQuest& assignedQuest,
                                 const std::vector<AssignedQuest>& winners) {
    const RuntimeHooks hooks = currentQuestHooks();
    const std::string civName = resolveCivName(hooks, getCiv());
    Civilization& assignee = assignedQuest.getAssigneeCiv();

    if (winners.empty()) {
        addQuestNotificationAtCapital(
            assignee,
            "[" + civName + "] no longer needs your help with the [" + assignedQuest.questName +
                "] quest.");
    } else {
        std::string winnersJoined;
        for (std::size_t i = 0; i < winners.size(); ++i) {
            if (i > 0) {
                winnersJoined += ", ";
            }
            winnersJoined += "{" + resolveCivName(hooks, winners[i].getAssigneeCiv()) + "}";
        }
        addQuestNotificationAtCapital(
            assignee,
            "The [" + assignedQuest.questName + "] quest for [" + civName +
                "] has ended. It was won by [" + winnersJoined + "].");
    }
}

int QuestManager::getScoreForQuest(const AssignedQuest& assignedQuest) const {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& assignee = assignedQuest.getAssigneeCiv();

    switch (assignedQuest.questNameInstance()) {
        // Quest total = civ total - the value at the time the quest started (stored in data1)
        case QuestName::ContestCulture: {
            const int current = hooks.getCivTotalCultureForContests
                ? hooks.getCivTotalCultureForContests(assignee)
                : 0;
            return current - parseIntStrict(assignedQuest.data1);
        }
        case QuestName::ContestFaith: {
            const int current = hooks.getCivTotalFaithForContests
                ? hooks.getCivTotalFaithForContests(assignee)
                : 0;
            return current - parseIntStrict(assignedQuest.data1);
        }
        case QuestName::ContestTech:
            return resolveCivNumberOfTechsResearched(hooks, assignee) -
                   parseIntStrict(assignedQuest.data1);
        default:
            return 0;
    }
}

void QuestManager::notifyAskForAssistance(Civilization& assignee,
                                          const std::string& attackerName,
                                          int unitsToKillCount,
                                          const std::optional<HexCoord>& location) const {
    const RuntimeHooks hooks = currentQuestHooks();
    if (attackerName == resolveCivId(hooks, assignee)) {
        return; // No "Hey Bob help us against Bob"
    }
    const std::string civName = resolveCivName(hooks, getCiv());
    // Space before "Kill" is relevant in translation template
    const std::string message = "[" + civName + "] is being attacked by [" + attackerName +
                                "]! Kill [" + std::to_string(unitsToKillCount) +
                                "] of the attacker's military units and they will be immensely grateful.";
    addQuestNotificationAtLocation(assignee, message, location);
}

void QuestManager::tryEndWarWithMajorQuests() {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    GameInfo& gameInfo = requireGameInfo();

    std::vector<Civilization*> attackers;
    for (const std::string& attackerId : unitsToKillForCiv_.keys()) {
        Civilization* attacker = resolveGameInfoCivilization(hooks, gameInfo, attackerId);
        if (attacker == nullptr) {
            throw std::out_of_range(
                "QuestManager::tryEndWarWithMajorQuests: unknown civilization '" + attackerId +
                "'");
        }
        attackers.push_back(attacker);
    }

    for (const Civilization* attacker : attackers) {
        if (resolveIsCivDefeated(hooks, civ) ||
            resolveIsCivDefeated(hooks, *attacker) ||
            !resolveIsCivAtWarWith(hooks, civ, *attacker)) {
            endWarWithMajorQuest(*attacker);
        }
    }
}

void QuestManager::endWarWithMajorQuest(const Civilization& attacker) {
    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();
    const std::string civName = resolveCivName(hooks, civ);
    const std::string attackerName = resolveCivName(hooks, attacker);
    const int targetKills = unitsToKill(attacker);

    for (Civilization* thirdCiv : resolveCivKnownCivs(hooks, civ)) {
        if (thirdCiv == nullptr) {
            continue;
        }
        if (resolveIsCivDefeated(hooks, *thirdCiv) ||
            thirdCiv == &attacker ||
            resolveIsCivAtWarWith(hooks, *thirdCiv, civ)) {
            continue;
        }
        if (unitsKilledSoFar(attacker, *thirdCiv) >= targetKills) {
            // Don't show the notification to the one who won the quest
            continue;
        }
        addDiplomacyNotification(
            *thirdCiv,
            "[" + civName + "] no longer needs your assistance against [" + attackerName + "].");
    }

    const std::string attackerId = resolveCivId(hooks, attacker);
    unitsToKillForCiv_.erase(attackerId);
    unitsKilledFromCiv_.erase(attackerId);
}

float QuestManager::getQuestWeight(const std::string& questName) const {
    float weight = 1.0f;
    const Quest* quest = getRuleset().quests.getPtr(questName);
    if (quest == nullptr) {
        return 0.0f;
    }

    const RuntimeHooks hooks = currentQuestHooks();
    const Civilization& civ = getCiv();

    const CityStatePersonality personality = hooks.getCivCityStatePersonality
        ? hooks.getCivCityStatePersonality(civ)
        : CityStatePersonality::Neutral;
    if (const float* personalityWeight =
            quest->weightForCityStateType.getPtr(CityStatePersonalityUtil::name(personality));
        personalityWeight != nullptr) {
        weight *= *personalityWeight;
    }

    const std::string traitName = resolveCivCityStateTypeName(hooks, civ);
    if (!traitName.empty()) {
        if (const float* traitWeight = quest->weightForCityStateType.getPtr(traitName);
            traitWeight != nullptr) {
            weight *= *traitWeight;
        }
    }

    return weight;
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool QuestManager::equals(const QuestManager& other) const {
    return assignedQuests_ == other.assignedQuests_ &&
           globalQuestCountdown_ == other.globalQuestCountdown_ &&
           individualQuestCountdown_ == other.individualQuestCountdown_ &&
           unitsToKillForCiv_ == other.unitsToKillForCiv_ &&
           unitsKilledFromCiv_ == other.unitsKilledFromCiv_;
}

nlohmann::json QuestManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (!assignedQuests_.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const AssignedQuest& quest : assignedQuests_) {
            arr.push_back(quest.toJson());
        }
        j["assignedQuests"] = std::move(arr);
    }

    if (globalQuestCountdown_ != UNSET) {
        j["globalQuestCountdown"] = globalQuestCountdown_;
    }

    if (!individualQuestCountdown_.empty()) {
        nlohmann::json mapObj = nlohmann::json::object();
        for (const auto& [civId, turns] : individualQuestCountdown_) {
            mapObj[civId] = turns;
        }
        j["individualQuestCountdown"] = std::move(mapObj);
    }

    if (!unitsToKillForCiv_.empty()) {
        nlohmann::json mapObj = nlohmann::json::object();
        for (const auto& [civId, count] : unitsToKillForCiv_) {
            mapObj[civId] = count;
        }
        j["unitsToKillForCiv"] = std::move(mapObj);
    }

    if (!unitsKilledFromCiv_.empty()) {
        nlohmann::json outerObj = nlohmann::json::object();
        for (const auto& [attackerId, killMap] : unitsKilledFromCiv_) {
            nlohmann::json innerObj = nlohmann::json::object();
            for (const auto& [killerId, count] : killMap) {
                innerObj[killerId] = count;
            }
            outerObj[attackerId] = std::move(innerObj);
        }
        j["unitsKilledFromCiv"] = std::move(outerObj);
    }

    return j;
}

void QuestManager::loadFromJson(const nlohmann::json& j) {
    assignedQuests_.clear();
    globalQuestCountdown_ = UNSET;
    individualQuestCountdown_.clear();
    unitsToKillForCiv_.clear();
    unitsKilledFromCiv_.clear();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("assignedQuests"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* arr = extractJsonArray(*it)) {
            assignedQuests_.reserve(arr->size());
            for (const auto& elem : *arr) {
                if (!elem.is_null()) {
                    assignedQuests_.push_back(AssignedQuest::fromJson(elem));
                }
            }
        }
    }

    if (const auto it = obj.find("globalQuestCountdown"); it != obj.end() && !it->is_null()) {
        globalQuestCountdown_ = parseJsonInt(*it, UNSET);
    }

    if (const auto it = obj.find("individualQuestCountdown"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& mapObj = unciv::json::detail::unwrapGdxValue(*it);
        if (mapObj.is_object()) {
            for (auto mit = mapObj.begin(); mit != mapObj.end(); ++mit) {
                if (mit.key() == "class") {
                    continue;
                }
                individualQuestCountdown_.put(mit.key(), parseJsonInt(mit.value(), UNSET));
            }
        }
    }

    if (const auto it = obj.find("unitsToKillForCiv"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& mapObj = unciv::json::detail::unwrapGdxValue(*it);
        if (mapObj.is_object()) {
            for (auto mit = mapObj.begin(); mit != mapObj.end(); ++mit) {
                if (mit.key() == "class") {
                    continue;
                }
                unitsToKillForCiv_.put(mit.key(), parseJsonInt(mit.value(), 0));
            }
        }
    }

    if (const auto it = obj.find("unitsKilledFromCiv"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& outerObj = unciv::json::detail::unwrapGdxValue(*it);
        if (outerObj.is_object()) {
            for (auto oit = outerObj.begin(); oit != outerObj.end(); ++oit) {
                if (oit.key() == "class" || oit.value().is_null()) {
                    continue;
                }
                const nlohmann::json& innerObj = unciv::json::detail::unwrapGdxValue(oit.value());
                if (!innerObj.is_object()) {
                    continue;
                }
                gdx::OrderedMap<std::string, int> killMap;
                for (auto iit = innerObj.begin(); iit != innerObj.end(); ++iit) {
                    if (iit.key() == "class") {
                        continue;
                    }
                    killMap.put(iit.key(), parseJsonInt(iit.value(), 0));
                }
                unitsKilledFromCiv_.put(oit.key(), std::move(killMap));
            }
        }
    }
}

QuestManager QuestManager::fromJson(const nlohmann::json& j) {
    QuestManager manager;
    manager.loadFromJson(j);
    return manager;
}

std::ostream& operator<<(std::ostream& os, const QuestManager& manager) {
    return os << manager.toString();
}

void to_json(nlohmann::json& j, const QuestManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, QuestManager& manager) {
    manager.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void QuestManager::registerRuntimeHooks() {
    QuestImplementation::registerRuntimeHooks();
}

void QuestManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(questManagerHooksMutex());
    questManagerHooksSlot() = std::move(hooks);
}

QuestManager::RuntimeHooks QuestManager::getRuntimeHooks() {
    return currentQuestHooks();
}

void QuestManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(questManagerHooksMutex());
    questManagerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers::quests
