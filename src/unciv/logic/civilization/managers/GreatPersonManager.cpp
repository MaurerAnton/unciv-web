#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Counter;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& greatPersonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GreatPersonManager::RuntimeHooks& greatPersonHooksSlot() {
    static GreatPersonManager::RuntimeHooks hooks;
    return hooks;
}

GreatPersonManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    return greatPersonHooksSlot();
}

int parseJsonInt(const nlohmann::json& j, int defaultValue) {
    const nlohmann::json& val = json::detail::unwrapGdxValue(j);
    if (val.is_number_integer()) {
        return val.get<int>();
    }
    if (val.is_number()) {
        return static_cast<int>(val.get<double>());
    }
    if (val.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(val.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return defaultValue;
}

std::string parseJsonString(const nlohmann::json& j) {
    const nlohmann::json& val = json::detail::unwrapGdxValue(j);
    if (val.is_string()) {
        return val.get<std::string>();
    }
    return {};
}

GameInfo* resolveCivGameInfo(const GreatPersonManager::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveCivRuleset(const GreatPersonManager::RuntimeHooks& hooks,
                                 const Civilization& civ) {
    if (hooks.getCivRuleset) {
        return hooks.getCivRuleset(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            return tileHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            return unitHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.getGameInfoRuleset) {
            return triggerHooks.getGameInfoRuleset(gameInfo);
        }
    }
    return nullptr;
}

float resolveSpeedModifier(const GreatPersonManager::RuntimeHooks& hooks,
                           const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return Speed::DEFAULT_MODIFIER;
    }
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(*gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoSpeedModifier) {
        return tileHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoSpeedModifier) {
        return unitHooks.getGameInfoSpeedModifier(*gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gameInfo)) {
            return mods->modifier;
        }
    }
    return Speed::DEFAULT_MODIFIER;
}

bool resolveIsCivSpectator(const GreatPersonManager::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivSpectator) {
        return unitHooks.isCivSpectator(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const GreatPersonManager::RuntimeHooks& hooks,
                                          const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivCities) {
        return baseUnitHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

city::City* resolveCivCapital(const GreatPersonManager::RuntimeHooks& hooks,
                              const Civilization& civ) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivCapital) {
        if (const city::City* capital = condHooks.getCivCapital(civ)) {
            return const_cast<city::City*>(capital);
        }
    }
    // Mirrors Civilization.getCapital(firstCityIfNoCapital = true).
    const std::vector<city::City*> cities = resolveCivCities(hooks, civ);
    return cities.empty() ? nullptr : cities.front();
}

const BaseUnit* resolveCivEquivalentUnit(const GreatPersonManager::RuntimeHooks& hooks,
                                         const Civilization& civ,
                                         const std::string& unitName) {
    if (hooks.getCivEquivalentUnit) {
        return hooks.getCivEquivalentUnit(civ, unitName);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivEquivalentUnit) {
        return unitHooks.getCivEquivalentUnit(civ, unitName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivEquivalentUnitByName) {
        return triggerHooks.getCivEquivalentUnitByName(&civ, unitName);
    }
    if (const Ruleset* ruleset = resolveCivRuleset(hooks, civ)) {
        return ruleset->units.getPtr(unitName);
    }
    return nullptr;
}

MapUnit* resolveAddUnitToCiv(const GreatPersonManager::RuntimeHooks& hooks,
                             Civilization& civ,
                             const BaseUnit& baseUnit,
                             city::City* cityObj) {
    if (hooks.addUnitToCiv) {
        return hooks.addUnitToCiv(civ, baseUnit, cityObj);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addUnitToCiv) {
        return triggerHooks.addUnitToCiv(&civ, &baseUnit, cityObj);
    }
    if (cityObj != nullptr) {
        if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.addUnitToCity) {
            return baseUnitHooks.addUnitToCity(baseUnit, civ, *cityObj);
        }
    }
    return nullptr;
}

void resolveAddCivNotification(const GreatPersonManager::RuntimeHooks& hooks,
                               Civilization& civ,
                               const std::string& text,
                               const std::vector<std::shared_ptr<NotificationAction>>& actions,
                               NotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.addCivNotification) {
        popupHooks.addCivNotification(civ, text, actions, category, icons);
    }
}

} // namespace

Civilization& GreatPersonManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("GreatPersonManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& GreatPersonManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("GreatPersonManager.civInfo has not been initialized");
    }
    return *civInfo;
}

GreatPersonManager GreatPersonManager::clone() const {
    GreatPersonManager toReturn;
    toReturn.freeGreatPeople = freeGreatPeople;
    toReturn.greatPersonPointsCounter = greatPersonPointsCounter.clone();
    toReturn.pointsForNextGreatPersonCounter = pointsForNextGreatPersonCounter.clone();
    toReturn.pointsForNextGreatGeneralCounter = pointsForNextGreatGeneralCounter.clone();
    toReturn.greatGeneralPointsCounter = greatGeneralPointsCounter.clone();
    toReturn.pointsForNextGreatGeneral = pointsForNextGreatGeneral;
    toReturn.greatGeneralPoints = greatGeneralPoints;
    toReturn.mayaLimitedFreeGP = mayaLimitedFreeGP;
    toReturn.longCountGPPool = longCountGPPool;
    return toReturn;
}

std::string GreatPersonManager::getPoolKey(const std::string& greatPerson) const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const BaseUnit* equivalent = resolveCivEquivalentUnit(hooks, civ, greatPerson);
    if (equivalent == nullptr) {
        return {};
    }
    const std::vector<const Unique*> poolUniques =
        equivalent->getMatchingUniques(UniqueType::GPPointPool);
    if (!poolUniques.empty() && poolUniques.front() != nullptr &&
        !poolUniques.front()->params.empty()) {
        return poolUniques.front()->params[0];
    }
    // An empty string is used to indicate the Unique wasn't found.
    return {};
}

int GreatPersonManager::getPointsRequiredForGreatPerson(const std::string& greatPerson) const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    const std::string key = getPoolKey(greatPerson);
    if (pointsForNextGreatPersonCounter[key] == 0) {
        pointsForNextGreatPersonCounter[key] = 100;
    }
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const float speedModifier = resolveSpeedModifier(hooks, gameInfo);
    return static_cast<int>(static_cast<float>(pointsForNextGreatPersonCounter[key]) *
                            speedModifier);
}

std::optional<std::string> GreatPersonManager::getNewGreatPerson() {
    for (const auto& [unit, value] : greatGeneralPointsCounter) {
        if (pointsForNextGreatGeneralCounter[unit] == 0) {
            pointsForNextGreatGeneralCounter[unit] = 200;
        }
        const int requiredPoints = pointsForNextGreatGeneralCounter[unit];
        if (value >= requiredPoints) {
            // Copy key before mutating greatGeneralPointsCounter, because subtracting to 0 erases it.
            const std::string unitName = unit;
            greatGeneralPointsCounter[unitName] -= requiredPoints;
            pointsForNextGreatGeneralCounter[unitName] += 50;
            return unitName;
        }
    }

    for (const auto& [greatPerson, value] : greatPersonPointsCounter) {
        const int requiredPoints = getPointsRequiredForGreatPerson(greatPerson);
        if (value >= requiredPoints) {
            // Copy key before mutating greatPersonPointsCounter, because adding -requiredPoints may erase it.
            const std::string greatPersonName = greatPerson;
            greatPersonPointsCounter.add(greatPersonName, -requiredPoints);
            pointsForNextGreatPersonCounter[getPoolKey(greatPersonName)] *= 2;
            return greatPersonName;
        }
    }

    return std::nullopt;
}

void GreatPersonManager::addGreatPersonPoints() {
    addGreatPersonPoints(getGreatPersonPointsForNextTurn());
}

void GreatPersonManager::addGreatPersonPoints(const Counter<std::string>& toAdd) {
    greatPersonPointsCounter.add(toAdd);
}

void GreatPersonManager::addGreatPersonPoints(const std::string& name, int amount) {
    Counter<std::string> counter;
    counter[name] = amount;
    addGreatPersonPoints(counter);
}

void GreatPersonManager::triggerMayanGreatPerson() {
    Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    if (resolveIsCivSpectator(hooks, civ)) {
        return;
    }

    const gdx::OrderedSet<const BaseUnit*> greatPeople = getGreatPeople();
    if (longCountGPPool.empty()) {
        longCountGPPool.clear();
        for (const BaseUnit* gp : greatPeople) {
            if (gp != nullptr) {
                longCountGPPool.insert(gp->name);
            }
        }
    }

    freeGreatPeople++;
    mayaLimitedFreeGP++;

    const std::string notification =
        "{A new b'ak'tun has just begun!}\n{A Great Person joins you!}";
    resolveAddCivNotification(
        hooks,
        civ,
        notification,
        {std::make_shared<MayaLongCountAction>()},
        NotificationCategory::General,
        {MAYA_CALENDAR_NOTIFICATION_ICON});
}

gdx::OrderedSet<const BaseUnit*> GreatPersonManager::getGreatPeople() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const Ruleset* ruleset = resolveCivRuleset(hooks, civ);
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    gdx::OrderedSet<const BaseUnit*> result;
    if (ruleset == nullptr) {
        return result;
    }

    for (const auto& [name, unit] : ruleset->units) {
        (void)name;
        if (!unit.isGreatPerson()) {
            continue;
        }
        const BaseUnit* equivalent = resolveCivEquivalentUnit(hooks, civ, unit.name);
        if (equivalent == nullptr) {
            equivalent = &unit;
        }
        if (gameInfo != nullptr && equivalent->isUnavailableBySettings(*gameInfo)) {
            continue;
        }
        result.insert(equivalent);
    }
    return result;
}

gdx::OrderedSet<const BaseUnit*> GreatPersonManager::getFreeGreatPersonOptions() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    if (freeGreatPeople <= 0 || resolveCivCities(hooks, civ).empty()) {
        return {};
    }

    const gdx::OrderedSet<const BaseUnit*> greatPeople = getGreatPeople();
    if (mayaLimitedFreeGP <= 0) {
        return greatPeople;
    }

    gdx::OrderedSet<const BaseUnit*> filtered;
    for (const BaseUnit* gp : greatPeople) {
        if (gp != nullptr && longCountGPPool.contains(gp->name)) {
            filtered.insert(gp);
        }
    }
    return filtered;
}

MapUnit* GreatPersonManager::chooseFreeGreatPerson(const std::string& unitName) {
    Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    // Mirrors singleOrNull { it.name == unitName }.
    const BaseUnit* choice = nullptr;
    int matchCount = 0;
    for (const BaseUnit* option : getFreeGreatPersonOptions()) {
        if (option != nullptr && option->name == unitName) {
            choice = option;
            ++matchCount;
        }
    }
    if (matchCount != 1 || choice == nullptr) {
        return nullptr;
    }

    const bool useMayaLongCount = mayaLimitedFreeGP > 0;
    city::City* capital = resolveCivCapital(hooks, civ);
    MapUnit* unit = resolveAddUnitToCiv(hooks, civ, *choice, capital);
    if (unit == nullptr) {
        return nullptr;
    }

    freeGreatPeople--;
    if (useMayaLongCount) {
        mayaLimitedFreeGP--;
        longCountGPPool.erase(choice->name);
    }
    return unit;
}

Counter<std::string> GreatPersonManager::getGreatPersonPointsForNextTurn() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    Counter<std::string> greatPersonPoints;
    for (const city::City* cityObj : resolveCivCities(hooks, civ)) {
        if (cityObj == nullptr) {
            continue;
        }
        if (hooks.getCityGreatPersonPoints) {
            greatPersonPoints.add(hooks.getCityGreatPersonPoints(*cityObj));
        } else {
            greatPersonPoints.add(city::GreatPersonPointsBreakdown(*cityObj).sum());
        }
    }
    return greatPersonPoints;
}

nlohmann::json GreatPersonManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!pointsForNextGreatPersonCounter.isEmpty()) {
        j["pointsForNextGreatPersonCounter"] = pointsForNextGreatPersonCounter.toJson();
    }
    if (pointsForNextGreatGeneral != 200) {
        j["pointsForNextGreatGeneral"] = pointsForNextGreatGeneral;
    }
    if (!pointsForNextGreatGeneralCounter.isEmpty()) {
        j["pointsForNextGreatGeneralCounter"] = pointsForNextGreatGeneralCounter.toJson();
    }
    if (!greatPersonPointsCounter.isEmpty()) {
        j["greatPersonPointsCounter"] = greatPersonPointsCounter.toJson();
    }
    if (!greatGeneralPointsCounter.isEmpty()) {
        j["greatGeneralPointsCounter"] = greatGeneralPointsCounter.toJson();
    }
    if (greatGeneralPoints != 0) {
        j["greatGeneralPoints"] = greatGeneralPoints;
    }
    if (freeGreatPeople != 0) {
        j["freeGreatPeople"] = freeGreatPeople;
    }
    if (mayaLimitedFreeGP != 0) {
        j["mayaLimitedFreeGP"] = mayaLimitedFreeGP;
    }
    if (!longCountGPPool.empty()) {
        nlohmann::json poolArr = nlohmann::json::array();
        for (const std::string& gpName : longCountGPPool) {
            poolArr.push_back(gpName);
        }
        j["longCountGPPool"] = std::move(poolArr);
    }
    return j;
}

void GreatPersonManager::loadFromJson(const nlohmann::json& j) {
    pointsForNextGreatPersonCounter.clear();
    pointsForNextGreatGeneral = 200;
    pointsForNextGreatGeneralCounter.clear();
    greatPersonPointsCounter.clear();
    greatGeneralPointsCounter.clear();
    greatGeneralPoints = 0;
    freeGreatPeople = 0;
    mayaLimitedFreeGP = 0;
    longCountGPPool.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("pointsForNextGreatPersonCounter");
        it != j.end() && !it->is_null()) {
        pointsForNextGreatPersonCounter.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("pointsForNextGreatGeneral"); it != j.end() && !it->is_null()) {
        pointsForNextGreatGeneral = parseJsonInt(*it, 200);
    }
    if (const auto it = j.find("pointsForNextGreatGeneralCounter");
        it != j.end() && !it->is_null()) {
        pointsForNextGreatGeneralCounter.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("greatPersonPointsCounter"); it != j.end() && !it->is_null()) {
        greatPersonPointsCounter.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("greatGeneralPointsCounter"); it != j.end() && !it->is_null()) {
        greatGeneralPointsCounter.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("greatGeneralPoints"); it != j.end() && !it->is_null()) {
        greatGeneralPoints = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("freeGreatPeople"); it != j.end() && !it->is_null()) {
        freeGreatPeople = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("mayaLimitedFreeGP"); it != j.end() && !it->is_null()) {
        mayaLimitedFreeGP = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("longCountGPPool"); it != j.end() && !it->is_null()) {
        const nlohmann::json& rawPool = json::detail::unwrapGdxValue(*it);
        const nlohmann::json* itemsArray = nullptr;
        if (rawPool.is_array()) {
            itemsArray = &rawPool;
        } else if (rawPool.is_object() && rawPool.contains("items") &&
                   rawPool.at("items").is_array()) {
            itemsArray = &rawPool.at("items");
        }
        if (itemsArray != nullptr) {
            for (const nlohmann::json& elem : *itemsArray) {
                std::string gpName = parseJsonString(elem);
                if (!gpName.empty()) {
                    longCountGPPool.insert(std::move(gpName));
                }
            }
        }
    }
}

GreatPersonManager GreatPersonManager::fromJson(const nlohmann::json& j) {
    GreatPersonManager result;
    result.loadFromJson(j);
    return result;
}

void GreatPersonManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    greatPersonHooksSlot() = std::move(hooks);
}

GreatPersonManager::RuntimeHooks GreatPersonManager::getRuntimeHooks() {
    return currentHooks();
}

void GreatPersonManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    greatPersonHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const GreatPersonManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, GreatPersonManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::civilization::managers
