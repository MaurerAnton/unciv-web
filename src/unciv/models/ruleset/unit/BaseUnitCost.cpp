#include "unciv/models/ruleset/unit/BaseUnitCost.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unit {

namespace {

std::mutex& baseUnitCostHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BaseUnitCost::RuntimeHooks& baseUnitCostHooksSlot() {
    static BaseUnitCost::RuntimeHooks hooks;
    return hooks;
}

BaseUnitCost::RuntimeHooks currentBaseUnitCostHooks() {
    std::lock_guard<std::mutex> lock(baseUnitCostHooksMutex());
    return baseUnitCostHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer value: " + std::string(text));
    }
    return *parsed;
}

float stringToPercent(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid percentage value: " + std::string(text));
    }
    return 1.0f + (*parsed / 100.0f);
}

unique::GameContext resolveCityState(const BaseUnitCost::RuntimeHooks& hooks,
                                     const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityState) {
        return constructionHooks.getCityState(city);
    }
    return unique::GameContext(const_cast<logic::city::City*>(&city));
}

unique::GameContext resolveCivState(const BaseUnitCost::RuntimeHooks& hooks,
                                    const logic::civilization::Civilization& civInfo) {
    if (hooks.getCivState) {
        return hooks.getCivState(civInfo);
    }
    return unique::GameContext(const_cast<logic::civilization::Civilization*>(&civInfo));
}

const logic::civilization::Civilization* resolveCityCiv(const BaseUnitCost::RuntimeHooks& hooks,
                                                        const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityCiv) {
        return constructionHooks.getCityCiv(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

int resolveCivCityCount(const BaseUnitCost::RuntimeHooks& hooks,
                        const logic::civilization::Civilization& civInfo) {
    if (hooks.getCivCityCount) {
        return hooks.getCivCityCount(civInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getCivCityCount) {
        return condHooks.getCivCityCount(civInfo);
    }
    if (condHooks.getCivCities) {
        return static_cast<int>(condHooks.getCivCities(civInfo).size());
    }
    return 0;
}

float resolveCivSpeedProductionCostModifier(const BaseUnitCost::RuntimeHooks& hooks,
                                            const logic::civilization::Civilization& civInfo) {
    if (hooks.getCivSpeedProductionCostModifier) {
        return hooks.getCivSpeedProductionCostModifier(civInfo);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo && condHooks.getGameInfoSpeedModifiers) {
        if (const logic::GameInfo* gameInfo = ctxHooks.getCivGameInfo(&civInfo);
            gameInfo != nullptr) {
            if (const auto speedMods = condHooks.getGameInfoSpeedModifiers(*gameInfo);
                speedMods.has_value()) {
                return speedMods->productionCostModifier;
            }
        }
    }
    return 1.0f;
}

float resolveCitySpeedStatCostModifier(const BaseUnitCost::RuntimeHooks& hooks,
                                       const logic::city::City& city,
                                       stats::Stat stat) {
    if (hooks.getCitySpeedStatCostModifier) {
        return hooks.getCitySpeedStatCostModifier(city, stat);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCitySpeedStatCostModifier) {
        return constructionHooks.getCitySpeedStatCostModifier(city, stat);
    }
    if (const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
        civ != nullptr) {
        const auto ctxHooks = unique::GameContext::getRuntimeHooks();
        const auto condHooks = unique::Conditionals::getRuntimeHooks();
        if (ctxHooks.getCivGameInfo && condHooks.getGameInfoSpeedModifiers) {
            if (const logic::GameInfo* gameInfo = ctxHooks.getCivGameInfo(civ);
                gameInfo != nullptr) {
                if (const auto speedMods = condHooks.getGameInfoSpeedModifiers(*gameInfo);
                    speedMods.has_value()) {
                    return speedMods->statCostModifier(stat);
                }
            }
        }
    }
    return 1.0f;
}

int resolveCityEraBaseUnitBuyCost(const BaseUnitCost::RuntimeHooks& hooks,
                                  const logic::city::City& city) {
    if (hooks.getCityEraBaseUnitBuyCost) {
        return hooks.getCityEraBaseUnitBuyCost(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityEraBaseUnitBuyCost) {
        return constructionHooks.getCityEraBaseUnitBuyCost(city);
    }
    return 200;
}

bool resolveCityMatchesFilter(const BaseUnitCost::RuntimeHooks& hooks,
                              const logic::city::City& city,
                              std::string_view filter) {
    if (hooks.cityMatchesFilter) {
        return hooks.cityMatchesFilter(city, filter);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.cityMatchesFilter) {
        return condHooks.cityMatchesFilter(city, filter, nullptr);
    }
    return false;
}

std::vector<const unique::Unique*> resolveCityMatchingUniques(
    const BaseUnitCost::RuntimeHooks& hooks,
    const logic::city::City& city,
    unique::UniqueType uniqueType,
    const unique::GameContext& conditionalState) {
    if (hooks.getCityMatchingUniques) {
        return hooks.getCityMatchingUniques(city, uniqueType, conditionalState);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCityMatchingUniques) {
        return baseUnitHooks.getCityMatchingUniques(city, uniqueType, conditionalState);
    }
    return {};
}

} // namespace

const BaseUnit& BaseUnitCost::getBaseUnit() const {
    if (baseUnit == nullptr) {
        throw std::logic_error("BaseUnitCost is not bound to a BaseUnit");
    }
    return *baseUnit;
}

int BaseUnitCost::getProductionCost(const logic::civilization::Civilization& civInfo,
                                    const logic::city::City* city) const {
    const BaseUnit& unit = getBaseUnit();
    const auto hooks = currentBaseUnitCostHooks();

    float productionCost = static_cast<float>(unit.cost);

    const unique::GameContext stateForConditionals =
        city != nullptr ? resolveCityState(hooks, *city) : resolveCivState(hooks, civInfo);

    const int cityCount = resolveCivCityCount(hooks, civInfo);
    for (const unique::Unique* uniqueObj :
         unit.getMatchingUniques(unique::UniqueType::CostIncreasesPerCity, stateForConditionals)) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty()) {
            productionCost += static_cast<float>(cityCount * parseIntStrict(uniqueObj->params[0]));
        }
    }

    const int builtCount =
        hooks.getCivBuiltItemsWithIncreasingCost
            ? hooks.getCivBuiltItemsWithIncreasingCost(civInfo, unit.name)
            : 0;
    for (const unique::Unique* uniqueObj :
         unit.getMatchingUniques(unique::UniqueType::CostIncreasesWhenBuilt,
                                 stateForConditionals)) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty()) {
            productionCost += static_cast<float>(builtCount * parseIntStrict(uniqueObj->params[0]));
        }
    }

    for (const unique::Unique* uniqueObj :
         unit.getMatchingUniques(unique::UniqueType::CostPercentageChange, stateForConditionals)) {
        if (uniqueObj != nullptr && !uniqueObj->params.empty()) {
            productionCost *= stringToPercent(uniqueObj->params[0]);
        }
    }

    const bool isCityState = hooks.isCivCityState ? hooks.isCivCityState(civInfo) : false;
    const bool isHuman = hooks.isCivHuman ? hooks.isCivHuman(civInfo) : true;
    if (isCityState) {
        productionCost *= 1.5f;
    } else if (isHuman) {
        const float modifier = hooks.getCivDifficultyUnitCostModifier
                                   ? hooks.getCivDifficultyUnitCostModifier(civInfo)
                                   : 1.0f;
        productionCost *= modifier;
    } else {
        const float modifier = hooks.getGameInfoAiUnitCostModifier
                                   ? hooks.getGameInfoAiUnitCostModifier(civInfo)
                                   : 1.0f;
        productionCost *= modifier;
    }

    productionCost *= resolveCivSpeedProductionCostModifier(hooks, civInfo);
    return static_cast<int>(productionCost);
}

bool BaseUnitCost::canBePurchasedWithStat(const logic::city::City& city, stats::Stat stat) const {
    const BaseUnit& unit = getBaseUnit();
    const auto hooks = currentBaseUnitCostHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsIncreasingCost,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 4 &&
            u->params[2] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            return true;
        }
    }

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsByProductionCost,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 2 &&
            u->params[1] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState)) {
            return true;
        }
    }

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsWithStat,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 3 &&
            u->params[1] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[2])) {
            return true;
        }
    }

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsForAmountStat,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 4 &&
            u->params[2] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            return true;
        }
    }

    return false;
}

std::optional<int> BaseUnitCost::getStatBuyCost(const logic::city::City& city,
                                                stats::Stat stat) const {
    const BaseUnit& unit = getBaseUnit();
    const std::optional<float> baseCost = unit.getBaseBuyCost(city, stat);
    if (!baseCost.has_value()) {
        return std::nullopt;
    }

    const auto hooks = currentBaseUnitCostHooks();
    double cost = static_cast<double>(*baseCost);
    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);

    for (const unique::Unique* uniqueObj :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsDiscount,
                                    conditionalState)) {
        if (uniqueObj != nullptr && uniqueObj->params.size() >= 3 &&
            statName == uniqueObj->params[0] &&
            unit.matchesFilter(uniqueObj->params[1], &conditionalState)) {
            cost *= static_cast<double>(stringToPercent(uniqueObj->params[2]));
        }
    }

    for (const unique::Unique* uniqueObj :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyItemsDiscount,
                                    conditionalState)) {
        if (uniqueObj != nullptr && uniqueObj->params.size() >= 2 &&
            statName == uniqueObj->params[0]) {
            cost *= static_cast<double>(stringToPercent(uniqueObj->params[1]));
        }
    }

    return static_cast<int>(cost / 10.0) * 10;
}

std::vector<float> BaseUnitCost::getBaseBuyCosts(const logic::city::City& city,
                                                 stats::Stat stat) const {
    const BaseUnit& unit = getBaseUnit();
    const auto hooks = currentBaseUnitCostHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const float speedStatModifier = resolveCitySpeedStatCostModifier(hooks, city, stat);

    std::vector<float> results;

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsIncreasingCost,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 5 &&
            u->params[2] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            const int previouslyBought =
                (civ != nullptr && hooks.getCivBoughtItemsWithIncreasingPrice)
                    ? hooks.getCivBoughtItemsWithIncreasingPrice(*civ, unit.name)
                    : 0;
            const int price = unit.getCostForConstructionsIncreasingInPrice(
                parseIntStrict(u->params[1]),
                parseIntStrict(u->params[4]),
                previouslyBought);
            results.push_back(static_cast<float>(price) * speedStatModifier);
        }
    }

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsByProductionCost,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 3 &&
            u->params[1] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            civ != nullptr) {
            const int prodCost = getProductionCost(*civ, &city);
            results.push_back(static_cast<float>(prodCost * parseIntStrict(u->params[2])));
        }
    }

    bool hasBuyWithStat = false;
    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsWithStat,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 3 &&
            u->params[1] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[2])) {
            hasBuyWithStat = true;
            break;
        }
    }
    if (hasBuyWithStat) {
        const int eraBaseCost = resolveCityEraBaseUnitBuyCost(hooks, city);
        results.push_back(static_cast<float>(eraBaseCost) * speedStatModifier);
    }

    for (const unique::Unique* u :
         resolveCityMatchingUniques(hooks, city, unique::UniqueType::BuyUnitsForAmountStat,
                                    conditionalState)) {
        if (u != nullptr && u->params.size() >= 4 &&
            u->params[2] == statName &&
            unit.matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            results.push_back(static_cast<float>(parseIntStrict(u->params[1])) * speedStatModifier);
        }
    }

    return results;
}

void BaseUnitCost::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(baseUnitCostHooksMutex());
    baseUnitCostHooksSlot() = std::move(hooks);
}

BaseUnitCost::RuntimeHooks BaseUnitCost::getRuntimeHooks() {
    return currentBaseUnitCostHooks();
}

void BaseUnitCost::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(baseUnitCostHooksMutex());
    baseUnitCostHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::models::ruleset::unit
