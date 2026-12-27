#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstdint>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::civilization::managers::quests {

namespace {

using city::City;
using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Religion;
using models::ruleset::Quest;
using models::ruleset::QuestName;
using models::ruleset::QuestTypeUtil;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueTriggerActivation;

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer in AssignedQuest: " + std::string(text));
    }
    return *parsed;
}

std::string readJsonString(const nlohmann::json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return "";
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    return "";
}

int readJsonInt(const nlohmann::json& obj, const char* key, int defaultValue) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return defaultValue;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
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
    return defaultValue;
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
    if (const auto victoryHooks = VictoryManager::getRuntimeHooks(); victoryHooks.getCivId) {
        return victoryHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (const auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return "";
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
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.getGameInfoRuleset) {
        return relHooks.getGameInfoRuleset(gameInfo);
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

bool resolveIsCivAlive(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    if (hooks.isCivDefeated) {
        return !hooks.isCivDefeated(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAlive) {
        return cityHooks.isCivAlive(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAlive) {
        return tileHooks.isCivAlive(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return !unitHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivCityState(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCityState) {
        return cityHooks.isCivCityState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.isCivCityState) {
        return notifHooks.isCivCityState(civ);
    }
    return false;
}

std::vector<Civilization*> resolveGameInfoAliveCityStates(const QuestManager::RuntimeHooks& hooks,
                                                          const GameInfo& gameInfo) {
    if (hooks.getGameInfoAliveCityStates) {
        return hooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoAliveCityStates) {
        return cityHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoAliveCityStates) {
        return tileHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoAliveCityStates) {
        return unitHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getGameInfoAliveCityStates) {
        return umHooks.getGameInfoAliveCityStates(gameInfo);
    }
    std::vector<Civilization*> result;
    for (Civilization* civ : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && resolveIsCivAlive(hooks, *civ) && resolveIsCivCityState(hooks, *civ)) {
            result.push_back(civ);
        }
    }
    return result;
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
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivCities) {
        return umHooks.getCivCities(civ);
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

} // namespace

// ============================================================================
// AssignedQuest
// ============================================================================

AssignedQuest::AssignedQuest(std::string questNameVal,
                             std::string assignerVal,
                             std::string assigneeVal,
                             int assignedOnTurnVal,
                             std::string data1Val,
                             std::string data2Val)
    : questName(std::move(questNameVal)),
      assigner(std::move(assignerVal)),
      assignee(std::move(assigneeVal)),
      assignedOnTurn(assignedOnTurnVal),
      data1(std::move(data1Val)),
      data2(std::move(data2Val)) {}

AssignedQuest::AssignedQuest(GameInfo& gameInfoRef,
                             const Quest& questRef,
                             Civilization& assignerRef,
                             Civilization& assigneeRef,
                             int assignedOnTurnVal,
                             std::string data1Val,
                             std::string data2Val)
    : questName(questRef.name),
      assigner(resolveCivId(QuestManager::getRuntimeHooks(), assignerRef)),
      assignee(resolveCivId(QuestManager::getRuntimeHooks(), assigneeRef)),
      assignedOnTurn(assignedOnTurnVal),
      data1(std::move(data1Val)),
      data2(std::move(data2Val)),
      assignerCiv_(&assignerRef),
      assigneeCiv_(&assigneeRef),
      gameInfo_(&gameInfoRef),
      quest_(&questRef) {}

Civilization& AssignedQuest::getAssignerCiv() const {
    if (assignerCiv_ == nullptr) {
        throw std::logic_error("AssignedQuest.assignerCiv has not been initialized");
    }
    return *assignerCiv_;
}

Civilization& AssignedQuest::getAssigneeCiv() const {
    if (assigneeCiv_ == nullptr) {
        throw std::logic_error("AssignedQuest.assigneeCiv has not been initialized");
    }
    return *assigneeCiv_;
}

const Quest& AssignedQuest::getQuest() const {
    if (quest_ == nullptr) {
        throw std::logic_error("AssignedQuest.quest has not been initialized");
    }
    return *quest_;
}

GameInfo& AssignedQuest::requireGameInfo() const {
    if (gameInfo_ == nullptr) {
        throw std::logic_error("AssignedQuest.gameInfo has not been initialized");
    }
    return *gameInfo_;
}

QuestName AssignedQuest::questNameInstance() const {
    return getQuest().questNameInstance();
}

AssignedQuest AssignedQuest::clone() const {
    return AssignedQuest(questName, assigner, assignee, assignedOnTurn, data1, data2);
}

void AssignedQuest::setTransients(GameInfo& gameInfoRef, const Quest* questPtr) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    gameInfo_ = &gameInfoRef;

    if (questPtr != nullptr) {
        quest_ = questPtr;
    } else if (quest_ == nullptr) {
        const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfoRef);
        if (ruleset == nullptr) {
            throw std::logic_error("AssignedQuest::setTransients: GameInfo ruleset is unavailable");
        }
        const Quest* found = ruleset->quests.getPtr(questName);
        if (found == nullptr) {
            throw std::out_of_range("AssignedQuest::setTransients: unknown quest '" + questName +
                                    "'");
        }
        quest_ = found;
    }

    if (assignerCiv_ == nullptr) {
        assignerCiv_ = resolveGameInfoCivilization(hooks, gameInfoRef, assigner);
        if (assignerCiv_ == nullptr) {
            throw std::out_of_range("AssignedQuest::setTransients: unknown assigner '" + assigner +
                                    "'");
        }
    }

    if (assigneeCiv_ == nullptr) {
        assigneeCiv_ = resolveGameInfoCivilization(hooks, gameInfoRef, assignee);
        if (assigneeCiv_ == nullptr) {
            throw std::out_of_range("AssignedQuest::setTransients: unknown assignee '" + assignee +
                                    "'");
        }
    }
}

bool AssignedQuest::isIndividual() const {
    return !isGlobal();
}

bool AssignedQuest::isGlobal() const {
    return getQuest().isGlobal();
}

bool AssignedQuest::doesExpire() const {
    return getQuest().duration > 0;
}

bool AssignedQuest::isExpired() const {
    return doesExpire() && getRemainingTurns() == 0;
}

int AssignedQuest::getDuration() const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const float speedModifier = resolveGameInfoSpeedModifier(hooks, requireGameInfo());
    return static_cast<int>(speedModifier * static_cast<float>(getQuest().duration));
}

int AssignedQuest::getRemainingTurns() const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const int currentTurn = resolveGameInfoTurns(hooks, requireGameInfo());
    return std::max(0, assignedOnTurn + getDuration() - currentTurn);
}

float AssignedQuest::getInfluence() const {
    return getQuest().influence;
}

std::string AssignedQuest::getDescription() const {
    return models::translations::fillPlaceholders(getQuest().description, data1);
}

void AssignedQuest::onClickAction() const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();

    switch (questNameInstance()) {
        case QuestName::ClearBarbarianCamp: {
            const HexCoord targetPos(parseIntStrict(data1), parseIntStrict(data2));
            if (hooks.guiResetToWorldScreen) {
                hooks.guiResetToWorldScreen();
            }
            if (hooks.guiMapSetCenterPosition) {
                hooks.guiMapSetCenterPosition(targetPos, false);
            }
            break;
        }
        case QuestName::Route: {
            City* capital = resolveCivCapital(hooks, getAssignerCiv());
            if (capital == nullptr) {
                throw std::runtime_error(
                    "AssignedQuest::onClickAction: assigner civilization has no capital");
            }
            if (hooks.guiResetToWorldScreen) {
                hooks.guiResetToWorldScreen();
            }
            if (hooks.guiMapSetCenterPosition) {
                hooks.guiMapSetCenterPosition(capital->location.toHexCoord(), false);
            }
            break;
        }
        case QuestName::BullyCityState:
        case QuestName::ConquerCityState: {
            // In case they were destroyed after issuing the quest
            Civilization* targetCs = nullptr;
            for (Civilization* cs : resolveGameInfoAliveCityStates(hooks, requireGameInfo())) {
                if (cs != nullptr && resolveCivId(hooks, *cs) == data1) {
                    targetCs = cs;
                    break;
                }
            }
            if (targetCs != nullptr) {
                // Did they even settle their first city?
                City* capital = resolveCivCapital(hooks, *targetCs);
                if (capital != nullptr) {
                    if (hooks.guiResetToWorldScreen) {
                        hooks.guiResetToWorldScreen();
                    }
                    if (hooks.guiMapSetCenterPosition) {
                        hooks.guiMapSetCenterPosition(capital->location.toHexCoord(), false);
                    }
                }
            }
            break;
        }
        default:
            break;
    }
}

std::string AssignedQuest::toString() const {
    if (quest_ == nullptr) {
        return "(uninitialized)";
    }
    return questName + "(" + QuestTypeUtil::name(quest_->type) + ", assigner=" + assigner +
           ", assignee=" + assignee + ", d1=" + data1 + ", d2=" + data2 + ", " + TURN_GLYPH +
           std::to_string(assignedOnTurn) + ")";
}

bool AssignedQuest::equals(const AssignedQuest& other) const {
    return questName == other.questName &&
           assigner == other.assigner &&
           assignee == other.assignee &&
           assignedOnTurn == other.assignedOnTurn &&
           data1 == other.data1 &&
           data2 == other.data2;
}

nlohmann::json AssignedQuest::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!questName.empty()) {
        j["questName"] = questName;
    }
    if (!assigner.empty()) {
        j["assigner"] = assigner;
    }
    if (!assignee.empty()) {
        j["assignee"] = assignee;
    }
    if (assignedOnTurn != 0) {
        j["assignedOnTurn"] = assignedOnTurn;
    }
    if (!data1.empty()) {
        j["data1"] = data1;
    }
    if (!data2.empty()) {
        j["data2"] = data2;
    }
    return j;
}

void AssignedQuest::loadFromJson(const nlohmann::json& j) {
    questName.clear();
    assigner.clear();
    assignee.clear();
    assignedOnTurn = 0;
    data1.clear();
    data2.clear();
    assignerCiv_ = nullptr;
    assigneeCiv_ = nullptr;
    gameInfo_ = nullptr;
    quest_ = nullptr;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    questName = readJsonString(obj, "questName");
    assigner = readJsonString(obj, "assigner");
    assignee = readJsonString(obj, "assignee");
    assignedOnTurn = readJsonInt(obj, "assignedOnTurn", 0);
    data1 = readJsonString(obj, "data1");
    data2 = readJsonString(obj, "data2");
}

AssignedQuest AssignedQuest::fromJson(const nlohmann::json& j) {
    AssignedQuest result;
    result.loadFromJson(j);
    return result;
}

std::ostream& operator<<(std::ostream& os, const AssignedQuest& assignedQuest) {
    return os << assignedQuest.toString();
}

void to_json(nlohmann::json& j, const AssignedQuest& assignedQuest) {
    j = assignedQuest.toJson();
}

void from_json(const nlohmann::json& j, AssignedQuest& assignedQuest) {
    assignedQuest.loadFromJson(j);
}

} // namespace unciv::logic::civilization::managers::quests
