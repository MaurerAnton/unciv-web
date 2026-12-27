#include "unciv/logic/map/mapunit/actions/UnitActionsGreatPerson.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

namespace {

using models::ruleset::Building;
using models::ruleset::tech::Technology;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::translations::tr;

// U+2699 gear glyph mirroring Fonts.production / literal gear in UnitActionsGreatPerson.kt
constexpr const char* kFontsProductionGlyph = "\xE2\x9A\x99";

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

GameInfo* resolveCivGameInfo(const UnitActionRuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

float resolveProductionCostModifier(const UnitActionRuntimeHooks& hooks,
                                    const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedProductionCostModifier) {
            return hooks.getGameInfoSpeedProductionCostModifier(*gi);
        }
        const auto buildingHooks = Building::getRuntimeHooks();
        if (buildingHooks.getGameInfoSpeedProductionCostModifier) {
            return buildingHooks.getGameInfoSpeedProductionCostModifier(*gi);
        }
        const auto condHooks = Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->productionCostModifier;
            }
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Production);
    }
    return 1.0f;
}

float resolveGoldCostModifier(const UnitActionRuntimeHooks& hooks,
                              const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedGoldCostModifier) {
            return hooks.getGameInfoSpeedGoldCostModifier(*gi);
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getGameInfoSpeedGoldCostModifier) {
            return mapUnitHooks.getGameInfoSpeedGoldCostModifier(*gi);
        }
        const auto condHooks = Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->goldCostModifier;
            }
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedStatCostModifier) {
        return triggerHooks.getSpeedStatCostModifier(&civ, models::stats::Stat::Gold);
    }
    return 1.0f;
}

const Technology* resolveCivCurrentTechnology(const UnitActionRuntimeHooks& hooks,
                                              const civilization::Civilization& civ) {
    if (hooks.getCivCurrentTechnology) {
        return hooks.getCivCurrentTechnology(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivCurrentTechnology) {
        return condHooks.getCivCurrentTechnology(civ);
    }
    return nullptr;
}

std::optional<std::string> resolveCivCurrentTechnologyName(
    const UnitActionRuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivCurrentTechnologyName) {
        return hooks.getCivCurrentTechnologyName(civ);
    }
    if (const Technology* tech = resolveCivCurrentTechnology(hooks, civ)) {
        return tech->name;
    }
    return std::nullopt;
}

int resolveCityPopulation(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityPopulation) {
        return hooks.getCityPopulation(city);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCityPopulation) {
        return baseUnitHooks.getCityPopulation(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityPopulation) {
        return buildingHooks.getCityPopulation(city);
    }
    return 0;
}

civilization::Civilization* resolveCityCiv(const UnitActionRuntimeHooks& hooks,
                                           const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    return nullptr;
}

bool resolveIsCivCityState(const UnitActionRuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivCityState) {
        return mapUnitHooks.isCivCityState(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivCityState) {
        return baseUnitHooks.isCivCityState(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const UnitActionRuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivAtWarWith) {
        return mapUnitHooks.isCivAtWarWith(civ, other);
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

int resolveCivEraNumber(const UnitActionRuntimeHooks& hooks,
                        const civilization::Civilization& civ) {
    if (hooks.getCivEraNumber) {
        return hooks.getCivEraNumber(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivEraNumber) {
        return condHooks.getCivEraNumber(civ);
    }
    return 0;
}

std::string resolveCivId(const UnitActionRuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivId) {
        return mapUnitHooks.getCivId(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    return {};
}

std::string resolveCivName(const UnitActionRuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    return resolveCivId(hooks, civ);
}

void resolveAddCivGold(const UnitActionRuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivGold) {
        mapUnitHooks.addCivGold(civ, amount);
        return;
    }
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, models::stats::Stat::Gold, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, models::stats::Stat::Gold, amount);
    }
}

void resolveAddCivCulture(const UnitActionRuntimeHooks& hooks,
                          civilization::Civilization& civ,
                          int amount) {
    if (hooks.addCivCulture) {
        hooks.addCivCulture(civ, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivCulture) {
        triggerHooks.addCivCulture(&civ, amount);
        return;
    }
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, models::stats::Stat::Culture, amount);
        return;
    }
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, models::stats::Stat::Culture, amount);
    }
}

void resolveAddCivScience(const UnitActionRuntimeHooks& hooks,
                          civilization::Civilization& civ,
                          int amount) {
    if (hooks.addCivScience) {
        hooks.addCivScience(civ, amount);
        return;
    }
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, models::stats::Stat::Science, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, models::stats::Stat::Science, amount);
    }
}

void resolveAddNotification(const UnitActionRuntimeHooks& hooks,
                            civilization::Civilization& civ,
                            const std::string& text,
                            const std::vector<TriggerNotificationAction>& actions,
                            TriggerNotificationCategory category,
                            const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivNotification) {
        mapUnitHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, actions, category, icons);
    }
}

} // namespace

std::optional<UnitActionData> UnitActionsGreatPerson::getHurryResearchAction(MapUnit& unit,
                                                                             tile::Tile& tile) {
    (void)tile;
    const auto matching = unit.getMatchingUniques(UniqueType::CanHurryResearch);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    const auto hooks = getUnitActionRuntimeHooks();
    bool canHurry = false;
    if (unit.hasMovement() && unit.civ != nullptr) {
        const auto currentTechName = resolveCivCurrentTechnologyName(hooks, *unit.civ);
        if (currentTechName.has_value()) {
            const Technology* currentTech = resolveCivCurrentTechnology(hooks, *unit.civ);
            if (currentTech != nullptr && !currentTech->hasUnique(UniqueType::CannotBeHurried)) {
                canHurry = true;
            }
        }
    }

    UnitActionData::ActionCallback callback;
    if (canHurry) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ != nullptr) {
                const int science = execHooks.getCivScienceFromGreatScientist
                                        ? execHooks.getCivScienceFromGreatScientist(*unitPtr->civ)
                                        : 0;
                resolveAddCivScience(execHooks, *unitPtr->civ, science);
            }
            unitPtr->consume();
        };
    }

    return UnitActionData(UnitActionType::HurryResearch,
                          unitActionTypeValue(UnitActionType::HurryResearch),
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsGreatPerson::getHurryPolicyAction(MapUnit& unit,
                                                                           tile::Tile& tile) {
    (void)tile;
    const auto matching = unit.getMatchingUniques(UniqueType::CanHurryPolicy);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ != nullptr) {
                const int culture = execHooks.getCivCultureFromGreatWriter
                                        ? execHooks.getCivCultureFromGreatWriter(*unitPtr->civ)
                                        : 0;
                resolveAddCivCulture(execHooks, *unitPtr->civ, culture);
            }
            unitPtr->consume();
        };
    }

    return UnitActionData(UnitActionType::HurryPolicy,
                          unitActionTypeValue(UnitActionType::HurryPolicy),
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsGreatPerson::getHurryWonderAction(MapUnit& unit,
                                                                           tile::Tile& tile) {
    const auto matching = unit.getMatchingUniques(UniqueType::CanSpeedupWonderConstruction);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    const auto hooks = getUnitActionRuntimeHooks();
    bool canHurryWonder = false;
    if (tile.isCityCenter()) {
        if (const city::City* city = tile.getCity()) {
            const bool buildingWonder =
                hooks.isCityBuildingWonder ? hooks.isCityBuildingWonder(*city) : false;
            const bool hurriable = hooks.canCityConstructionBeHurried
                                       ? hooks.canCityConstructionBeHurried(*city)
                                       : false;
            canHurryWonder = buildingWonder && hurriable;
        }
    }

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement() && canHurryWonder) {
        MapUnit* unitPtr = &unit;
        tile::Tile* tilePtr = &tile;
        callback = [unitPtr, tilePtr]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (city::City* city = tilePtr->getCity()) {
                const int pop = resolveCityPopulation(execHooks, *city);
                const float prodMod =
                    unitPtr->civ != nullptr ? resolveProductionCostModifier(execHooks, *unitPtr->civ)
                                            : 1.0f;
                // http://civilization.wikia.com/wiki/Great_engineer_(Civ5)
                const int points = static_cast<int>(static_cast<float>(300 + 30 * pop) * prodMod);
                if (execHooks.addCityProductionPoints) {
                    execHooks.addCityProductionPoints(*city, points);
                }
                if (execHooks.constructCityIfEnough) {
                    execHooks.constructCityIfEnough(*city);
                }
            }
            unitPtr->consume();
        };
    }

    return UnitActionData(UnitActionType::HurryWonder,
                          unitActionTypeValue(UnitActionType::HurryWonder),
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsGreatPerson::getHurryBuildingAction(MapUnit& unit,
                                                                             tile::Tile& tile) {
    const auto matching = unit.getMatchingUniques(UniqueType::CanSpeedupConstruction);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    if (!tile.isCityCenter()) {
        return UnitActionData(UnitActionType::HurryBuilding,
                              unitActionTypeValue(UnitActionType::HurryBuilding),
                              false,
                              unique,
                              std::nullopt,
                              std::nullopt,
                              nullptr);
    }

    city::City* city = tile.getCity();
    if (city == nullptr) {
        return UnitActionData(UnitActionType::HurryBuilding,
                              unitActionTypeValue(UnitActionType::HurryBuilding),
                              false,
                              unique,
                              std::nullopt,
                              std::nullopt,
                              nullptr);
    }

    const auto hooks = getUnitActionRuntimeHooks();
    // Read current construction name once: the queue can change between two reads
    const std::string currentName = hooks.getCityCurrentConstructionName
                                        ? hooks.getCityCurrentConstructionName(*city)
                                        : std::string{};
    const bool isBuilding = hooks.isCityConstructionBuilding
                                ? hooks.isCityConstructionBuilding(*city, currentName)
                                : false;
    const bool hurriable = hooks.canCityConstructionBeHurried
                               ? hooks.canCityConstructionBeHurried(*city)
                               : false;
    const bool canHurryConstruction = isBuilding && hurriable;

    // http://civilization.wikia.com/wiki/Great_engineer_(Civ5)
    const int pop = resolveCityPopulation(hooks, *city);
    const float prodMod =
        unit.civ != nullptr ? resolveProductionCostModifier(hooks, *unit.civ) : 1.0f;
    const int remainingWork = hooks.getCityConstructionRemainingWork
                                  ? hooks.getCityConstructionRemainingWork(*city, currentName)
                                  : 0;
    const int productionPointsToAdd = static_cast<int>(
        std::min(static_cast<float>(300 + 30 * pop) * prodMod,
                 static_cast<float>(remainingWork) - 1.0f));
    if (productionPointsToAdd <= 0) {
        return std::nullopt;
    }

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement() && canHurryConstruction) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr, city, productionPointsToAdd]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (execHooks.addCityProductionPoints) {
                execHooks.addCityProductionPoints(*city, productionPointsToAdd);
            }
            if (execHooks.constructCityIfEnough) {
                execHooks.constructCityIfEnough(*city);
            }
            unitPtr->consume();
        };
    }

    const std::string title = "Hurry Construction (+[" + std::to_string(productionPointsToAdd) +
                              "]" + kFontsProductionGlyph + ")";
    return UnitActionData(UnitActionType::HurryBuilding,
                          title,
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsGreatPerson::getConductTradeMissionAction(
    MapUnit& unit, tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();

    bool canConductTradeMission = false;
    if (tile.owningCity != nullptr && unit.civ != nullptr) {
        if (const civilization::Civilization* owningCiv = resolveCityCiv(hooks, *tile.owningCity)) {
            canConductTradeMission = resolveIsCivCityState(hooks, *owningCiv) &&
                                     owningCiv != unit.civ &&
                                     !resolveIsCivAtWarWith(hooks, *owningCiv, *unit.civ);
        }
    }

    // Enabled-ness does not depend on the unique, so the one giving the most influence is the best
    const auto matching =
        unit.getMatchingUniques(UniqueType::CanTradeWithCityStateForGoldAndInfluence);
    const Unique* bestUnique = nullptr;
    float bestInfluence = 0.0f;
    for (const Unique* candidate : matching) {
        if (candidate == nullptr || candidate->params.empty()) {
            continue;
        }
        const auto parsed = gdx::str::toFloatOrNull(candidate->params[0]);
        if (!parsed.has_value()) {
            continue;
        }
        if (bestUnique == nullptr || *parsed > bestInfluence) {
            bestUnique = candidate;
            bestInfluence = *parsed;
        }
    }
    if (bestUnique == nullptr) {
        return std::nullopt;
    }

    const Unique unique = *bestUnique;
    const float influenceEarned = bestInfluence;

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement() && canConductTradeMission) {
        MapUnit* unitPtr = &unit;
        tile::Tile* tilePtr = &tile;
        callback = [unitPtr, tilePtr, influenceEarned]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ == nullptr || tilePtr->owningCity == nullptr) {
                return;
            }

            // http://civilization.wikia.com/wiki/Great_Merchant_(Civ5)
            const int eraNumber = resolveCivEraNumber(execHooks, *unitPtr->civ);
            const float goldMod = resolveGoldCostModifier(execHooks, *unitPtr->civ);
            float goldEarned = static_cast<float>(350 + 50 * eraNumber) * goldMod;

            // Apply the gold trade mission modifier
            for (const Unique* goldUnique : unitPtr->getMatchingUniques(
                     UniqueType::PercentGoldFromTradeMissions, /*checkCivInfoUniques=*/true)) {
                if (goldUnique != nullptr && !goldUnique->params.empty()) {
                    if (const auto pct = gdx::str::toFloatOrNull(goldUnique->params[0])) {
                        goldEarned *= toPercentMultiplier(*pct);
                    }
                }
            }

            const int goldEarnedInt = static_cast<int>(goldEarned);
            resolveAddCivGold(execHooks, *unitPtr->civ, goldEarnedInt);

            if (civilization::Civilization* tileOwningCiv =
                    resolveCityCiv(execHooks, *tilePtr->owningCity)) {
                if (execHooks.addDiplomacyInfluence) {
                    execHooks.addDiplomacyInfluence(*tileOwningCiv, *unitPtr->civ, influenceEarned);
                } else {
                    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
                    if (triggerHooks.addCityStateInfluenceOrMeet) {
                        triggerHooks.addCityStateInfluenceOrMeet(
                            tileOwningCiv, unitPtr->civ, influenceEarned);
                    }
                }

                const std::string civToString = resolveCivId(execHooks, *tileOwningCiv);
                const std::string civIcon = resolveCivName(execHooks, *tileOwningCiv);
                const std::string text =
                    "Your trade mission to [" + civToString + "] has earned you [" +
                    tr(goldEarnedInt) + "] gold and [" + tr(influenceEarned) + "] influence!";
                resolveAddNotification(
                    execHooks,
                    *unitPtr->civ,
                    text,
                    {},
                    TriggerNotificationCategory::General,
                    {civIcon,
                     std::string(TriggerNotificationIcon::Gold),
                     std::string(TriggerNotificationIcon::Culture)});
            }

            unitPtr->consume();
        };
    }

    return UnitActionData(UnitActionType::ConductTradeMission,
                          unitActionTypeValue(UnitActionType::ConductTradeMission),
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

} // namespace unciv::logic::map::mapunit::actions
