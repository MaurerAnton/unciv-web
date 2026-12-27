#include "unciv/logic/civilization/managers/GoldenAgeManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::Speed;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;

std::mutex& goldenAgeHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GoldenAgeManager::RuntimeHooks& goldenAgeHooksSlot() {
    static GoldenAgeManager::RuntimeHooks hooks;
    return hooks;
}

GoldenAgeManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(goldenAgeHooksMutex());
    return goldenAgeHooksSlot();
}

/** Mirrors `Float.toPercent() = 1 + this / 100`. */
constexpr float toPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

/** Mirrors `Int.toPercent() = toFloat().toPercent()`. */
constexpr float toPercent(int value) noexcept {
    return toPercent(static_cast<float>(value));
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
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

GameInfo* resolveCivGameInfo(const GoldenAgeManager::RuntimeHooks& hooks,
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

GameContext resolveCivState(const GoldenAgeManager::RuntimeHooks& hooks,
                            const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

std::vector<city::City*> resolveCivCities(const GoldenAgeManager::RuntimeHooks& hooks,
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
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

float resolveSpeedModifier(const GoldenAgeManager::RuntimeHooks& hooks,
                           const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return Speed::DEFAULT_MODIFIER;
    }
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(*gameInfo);
    }
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(*gameInfo)) {
            return speed->modifier;
        }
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

float resolveGoldenAgeLengthModifier(const GoldenAgeManager::RuntimeHooks& hooks,
                                     const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return Speed::DEFAULT_MODIFIER;
    }
    if (hooks.getGameInfoSpeedGoldenAgeLengthModifier) {
        return hooks.getGameInfoSpeedGoldenAgeLengthModifier(*gameInfo);
    }
    if (hooks.getGameInfoSpeed) {
        if (const Speed* speed = hooks.getGameInfoSpeed(*gameInfo)) {
            return speed->goldenAgeLengthModifier;
        }
    }
    return Speed::DEFAULT_MODIFIER;
}

void resolveForEachCivMatchingUnique(const GoldenAgeManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
    }
}

void resolveForEachCivTriggeredUnique(const GoldenAgeManager::RuntimeHooks& hooks,
                                      const Civilization& civ,
                                      UniqueType trigger,
                                      const GameContext& state,
                                      bool ignoreCities,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, state, ignoreCities, op);
        return;
    }
    const auto acceptAll = [](const Unique&) { return true; };
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivTriggeredUnique) {
        unitHooks.forEachCivTriggeredUnique(civ, trigger, state, acceptAll, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivTriggeredUniques) {
        for (const Unique* unique :
             tileHooks.getCivTriggeredUniques(civ, trigger, state, acceptAll)) {
            if (unique != nullptr) {
                op(*unique);
            }
        }
    }
}

void resolveAddCivNotification(const GoldenAgeManager::RuntimeHooks& hooks,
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

void resolveUpdateCityStats(const GoldenAgeManager::RuntimeHooks& hooks, city::City& cityObj) {
    if (hooks.updateCityStats) {
        hooks.updateCityStats(cityObj);
        return;
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.updateCityStats) {
        popHooks.updateCityStats(cityObj, true);
        return;
    }
    if (const auto expHooks = city::managers::CityExpansionManager::getRuntimeHooks();
        expHooks.updateCityStats) {
        expHooks.updateCityStats(cityObj);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.updateCityStats) {
        tileHooks.updateCityStats(cityObj);
    }
}

} // namespace

Civilization& GoldenAgeManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("GoldenAgeManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& GoldenAgeManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("GoldenAgeManager.civInfo has not been initialized");
    }
    return *civInfo;
}

GoldenAgeManager GoldenAgeManager::clone() const {
    GoldenAgeManager toReturn;
    toReturn.numberOfGoldenAges_ = numberOfGoldenAges_;
    toReturn.storedHappiness = storedHappiness;
    toReturn.turnsLeftForCurrentGoldenAge = turnsLeftForCurrentGoldenAge;
    return toReturn;
}

int GoldenAgeManager::happinessRequiredForNextGoldenAge() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    float cost = static_cast<float>(500 + numberOfGoldenAges_ * 250);
    // https://forums.civfanatics.com/resources/complete-guide-to-happiness-vanilla.25584/
    cost *= toPercent(static_cast<int>(resolveCivCities(hooks, civ).size()));
    cost *= resolveSpeedModifier(hooks, gameInfo);
    return static_cast<int>(cost);
}

int GoldenAgeManager::calculateGoldenAgeLength(int unmodifiedNumberOfTurns) const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    float turnsToGoldenAge = static_cast<float>(unmodifiedNumberOfTurns);
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::GoldenAgeLength, civState, [&](const Unique& unique) {
            if (!unique.params.empty()) {
                turnsToGoldenAge *= toPercent(parseFloatStrict(unique.params[0]));
            }
        });
    turnsToGoldenAge *= resolveGoldenAgeLengthModifier(hooks, gameInfo);
    return static_cast<int>(turnsToGoldenAge);
}

void GoldenAgeManager::enterGoldenAge(int unmodifiedNumberOfTurns) {
    Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    turnsLeftForCurrentGoldenAge += calculateGoldenAgeLength(unmodifiedNumberOfTurns);

    resolveAddCivNotification(
        hooks,
        civ,
        "You have entered a Golden Age!",
        {std::make_shared<CivilopediaAction>("Tutorial/Golden Age")},
        NotificationCategory::General,
        {NotificationIcon::Happiness});

    if (hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, PopupAlert(AlertType::GoldenAge, ""));
    }

    const GameContext civState = resolveCivState(hooks, civ);
    resolveForEachCivTriggeredUnique(
        hooks,
        civ,
        UniqueType::TriggerUponEnteringGoldenAge,
        civState,
        /*ignoreCities=*/false,
        [&](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(unique, civ);
        });

    // Golden Age can happen mid turn with Great Artist effects
    for (city::City* cityObj : resolveCivCities(hooks, civ)) {
        if (cityObj != nullptr) {
            resolveUpdateCityStats(hooks, *cityObj);
        }
    }
}

void GoldenAgeManager::endTurn(int happiness) {
    Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();

    if (!isGoldenAge()) {
        storedHappiness = std::max(0, storedHappiness + happiness);
    }

    if (isGoldenAge()) {
        turnsLeftForCurrentGoldenAge--;
        if (turnsLeftForCurrentGoldenAge <= 0) {
            const GameContext civState = resolveCivState(hooks, civ);
            resolveForEachCivTriggeredUnique(
                hooks,
                civ,
                UniqueType::TriggerUpponEndingGoldenAge,
                civState,
                /*ignoreCities=*/false,
                [&](const Unique& unique) {
                    UniqueTriggerActivation::triggerUnique(unique, civ);
                });
        }
    } else if (storedHappiness >= happinessRequiredForNextGoldenAge()) {
        storedHappiness -= happinessRequiredForNextGoldenAge();
        enterGoldenAge();
        numberOfGoldenAges_++;
    }
}

nlohmann::json GoldenAgeManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (storedHappiness != 0) {
        j["storedHappiness"] = storedHappiness;
    }
    if (numberOfGoldenAges_ != 0) {
        j["numberOfGoldenAges"] = numberOfGoldenAges_;
    }
    if (turnsLeftForCurrentGoldenAge != 0) {
        j["turnsLeftForCurrentGoldenAge"] = turnsLeftForCurrentGoldenAge;
    }
    return j;
}

void GoldenAgeManager::loadFromJson(const nlohmann::json& j) {
    storedHappiness = 0;
    numberOfGoldenAges_ = 0;
    turnsLeftForCurrentGoldenAge = 0;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("storedHappiness"); it != j.end() && !it->is_null()) {
        storedHappiness = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("numberOfGoldenAges"); it != j.end() && !it->is_null()) {
        numberOfGoldenAges_ = parseJsonInt(*it, 0);
    }
    if (const auto it = j.find("turnsLeftForCurrentGoldenAge"); it != j.end() && !it->is_null()) {
        turnsLeftForCurrentGoldenAge = parseJsonInt(*it, 0);
    }
}

GoldenAgeManager GoldenAgeManager::fromJson(const nlohmann::json& j) {
    GoldenAgeManager result;
    result.loadFromJson(j);
    return result;
}

void GoldenAgeManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(goldenAgeHooksMutex());
    goldenAgeHooksSlot() = std::move(hooks);
}

GoldenAgeManager::RuntimeHooks GoldenAgeManager::getRuntimeHooks() {
    return currentHooks();
}

void GoldenAgeManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(goldenAgeHooksMutex());
    goldenAgeHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const GoldenAgeManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, GoldenAgeManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::civilization::managers
