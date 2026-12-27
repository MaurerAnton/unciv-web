#include "unciv/logic/map/mapunit/actions/UnitActionsReligion.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

namespace {

using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::TriggerNotificationIcon;
using models::ruleset::unique::TriggerReligionState;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unique::UniqueTypeUtil;
using models::stats::Stat;
using models::stats::StatUtil;

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

TriggerNotificationAction makeLocationAction(const HexCoord& coord) noexcept {
    return TriggerNotificationAction::makeLocation(TriggerHexCoord(coord.x, coord.y));
}

bool hasUnitActionModifier(const Unique& unique) {
    return std::any_of(
        unique.modifiers.begin(),
        unique.modifiers.end(),
        [](const Unique& mod) {
            return mod.type.has_value() &&
                   UniqueTypeUtil::targetTypes(*mod.type).contains(
                       UniqueTarget::UnitActionModifier);
        });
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

bool resolveIsReligionEnabled(const UnitActionRuntimeHooks& hooks, const GameInfo& gameInfo) {
    if (hooks.isGameInfoReligionEnabled) {
        return hooks.isGameInfoReligionEnabled(gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.isGameInfoReligionEnabled) {
        return condHooks.isGameInfoReligionEnabled(gameInfo);
    }
    return false;
}

const models::Religion* resolveCivReligion(const UnitActionRuntimeHooks& hooks,
                                           const civilization::Civilization& civ) {
    if (hooks.getCivReligion) {
        return hooks.getCivReligion(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivReligion) {
        return condHooks.getCivReligion(civ);
    }
    return nullptr;
}

TriggerReligionState resolveCivReligionState(const UnitActionRuntimeHooks& hooks,
                                             const civilization::Civilization& civ) {
    if (hooks.getCivReligionState) {
        return hooks.getCivReligionState(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivReligionState) {
        return triggerHooks.getCivReligionState(&civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivReligionStage) {
        return static_cast<TriggerReligionState>(
            static_cast<int>(condHooks.getCivReligionStage(civ)));
    }
    return TriggerReligionState::None;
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

std::string resolveCityName(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityName) {
        return triggerHooks.getCityName(&city);
    }
    return {};
}

HexCoord resolveCityLocation(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityLocation) {
        return tileHooks.getCityLocation(city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityLocation) {
        const TriggerHexCoord loc = triggerHooks.getCityLocation(&city);
        return HexCoord::of(loc.x, loc.y);
    }
    if (hooks.getCityCenterTile) {
        if (const tile::Tile* center = hooks.getCityCenterTile(city)) {
            return center->position;
        }
    }
    return HexCoord::Zero;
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
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivId) {
        return mapUnitHooks.getCivId(civ);
    }
    return {};
}

const models::Religion* resolveCityMajorityReligion(const UnitActionRuntimeHooks& hooks,
                                                    const city::City& city) {
    if (hooks.getCityMajorityReligion) {
        return hooks.getCityMajorityReligion(city);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCityMajorityReligion) {
        return condHooks.getCityMajorityReligion(city);
    }
    return nullptr;
}

void resolveAddCivStat(const UnitActionRuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       Stat stat,
                       int amount) {
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, stat, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, stat, amount);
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
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        std::vector<HexCoord> locations;
        locations.reserve(actions.size());
        for (const auto& act : actions) {
            locations.emplace_back(act.location.x, act.location.y);
        }
        tileHooks.addCivNotification(civ, text, locations, category, icons);
    }
}

} // namespace

std::optional<UnitActionData> UnitActionsReligion::getFoundReligionAction(MapUnit& unit,
                                                                          tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    if (unit.civ == nullptr ||
        !(hooks.mayFoundReligionAtAll && hooks.mayFoundReligionAtAll(*unit.civ))) {
        return std::nullopt;
    }

    const auto usable =
        UnitActionModifiers::getUsableUnitActionUniques(unit, UniqueType::MayFoundReligion);
    if (usable.empty() || usable.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *usable.front();
    const bool hasActionModifiers = hasUnitActionModifier(unique);

    const std::string title =
        hasActionModifiers
            ? UnitActionModifiers::actionTextWithSideEffects(
                  unitActionTypeValue(UnitActionType::FoundReligion), unique, unit)
            : unitActionTypeValue(UnitActionType::FoundReligion);

    const bool canFoundHere =
        hooks.mayFoundReligionHere && hooks.mayFoundReligionHere(*unit.civ, tile);
    UnitActionData::ActionCallback callback;
    if (canFoundHere && UnitActionModifiers::canActivateSideEffects(unit, unique)) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr, unique, hasActionModifiers]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ != nullptr && execHooks.foundReligion) {
                execHooks.foundReligion(*unitPtr->civ, *unitPtr);
            }
            if (hasActionModifiers) {
                UnitActionModifiers::activateSideEffects(*unitPtr, unique);
            } else {
                unitPtr->consume();
            }
        };
    }

    return UnitActionData(UnitActionType::FoundReligion,
                          title,
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsReligion::getEnhanceReligionAction(MapUnit& unit,
                                                                            tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    if (unit.civ == nullptr ||
        !(hooks.mayEnhanceReligionAtAll && hooks.mayEnhanceReligionAtAll(*unit.civ))) {
        return std::nullopt;
    }

    const auto usable =
        UnitActionModifiers::getUsableUnitActionUniques(unit, UniqueType::MayEnhanceReligion);
    if (usable.empty() || usable.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *usable.front();
    const bool hasActionModifiers = hasUnitActionModifier(unique);

    std::string religionDisplayName;
    if (const models::Religion* civReligion = resolveCivReligion(hooks, *unit.civ)) {
        if (hooks.getReligionDisplayName) {
            religionDisplayName = hooks.getReligionDisplayName(*civReligion);
        }
    }
    const std::string baseTitle = "Enhance [" + religionDisplayName + "]";
    const std::string title =
        hasActionModifiers
            ? UnitActionModifiers::actionTextWithSideEffects(baseTitle, unique, unit)
            : baseTitle;

    const bool canEnhanceHere =
        hooks.mayEnhanceReligionHere && hooks.mayEnhanceReligionHere(*unit.civ, tile);
    UnitActionData::ActionCallback callback;
    if (canEnhanceHere && UnitActionModifiers::canActivateSideEffects(unit, unique)) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr, unique, hasActionModifiers]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ != nullptr && execHooks.useProphetForEnhancingReligion) {
                execHooks.useProphetForEnhancingReligion(*unitPtr->civ, *unitPtr);
            }
            if (hasActionModifiers) {
                UnitActionModifiers::activateSideEffects(*unitPtr, unique);
            } else {
                unitPtr->consume();
            }
        };
    }

    return UnitActionData(UnitActionType::EnhanceReligion,
                          title,
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

int UnitActionsReligion::getPressureAddedFromSpread(const MapUnit& unit) {
    float pressureAdded = static_cast<float>(unit.getBaseUnit().religiousStrength);

    unit.forEachMatchingUnique(
        UniqueType::SpreadReligionStrength,
        /*checkCivInfoUniques=*/true,
        [&](const Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                    pressureAdded *= toPercentMultiplier(*pct);
                }
            }
        });

    return static_cast<int>(pressureAdded);
}

std::optional<UnitActionData> UnitActionsReligion::getSpreadReligionAction(MapUnit& unit,
                                                                           tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    if (unit.civ == nullptr ||
        !(hooks.maySpreadReligionAtAll && hooks.maySpreadReligionAtAll(*unit.civ, unit))) {
        return std::nullopt;
    }

    city::City* city = tile.getCity();
    if (city == nullptr) {
        return std::nullopt;
    }

    const auto usable =
        UnitActionModifiers::getUsableUnitActionUniques(unit, UniqueType::CanSpreadReligion);
    if (usable.empty() || usable.front() == nullptr) {
        return std::nullopt;
    }
    const Unique newStyleUnique = *usable.front();

    const std::string religionDisplayName = unit.getReligionDisplayName().value_or("");
    const std::string title = UnitActionModifiers::actionTextWithSideEffects(
        "Spread [" + religionDisplayName + "]", newStyleUnique, unit);

    const bool canSpreadNow =
        hooks.maySpreadReligionNow && hooks.maySpreadReligionNow(*unit.civ, unit);
    UnitActionData::ActionCallback callback;
    if (canSpreadNow && UnitActionModifiers::canActivateSideEffects(unit, newStyleUnique)) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr, city, newStyleUnique]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ == nullptr || !unitPtr->religion.has_value()) {
                return;
            }
            const std::string unitReligion = *unitPtr->religion;

            const int followersOfOtherReligions =
                execHooks.getCityFollowersOfOtherReligionsThan
                    ? execHooks.getCityFollowersOfOtherReligionsThan(*city, unitReligion)
                    : 0;
            unitPtr->forEachMatchingUnique(
                UniqueType::StatsWhenSpreading,
                /*checkCivInfoUniques=*/true,
                [&](const Unique& unique) {
                    if (unique.params.size() >= 2) {
                        const Stat stat = StatUtil::valueOf(unique.params[1]);
                        const int perFollower = gdx::str::toIntOrNull(unique.params[0]).value_or(0);
                        resolveAddCivStat(
                            execHooks, *unitPtr->civ, stat, followersOfOtherReligions * perFollower);
                    }
                });

            const models::Religion* previousReligion =
                resolveCityMajorityReligion(execHooks, *city);
            if (execHooks.addCityReligionPressure) {
                execHooks.addCityReligionPressure(
                    *city, unitReligion, getPressureAddedFromSpread(*unitPtr));
            }
            if (unitPtr->hasUnique(UniqueType::RemoveOtherReligions) &&
                execHooks.removeAllCityPressuresExceptFor) {
                execHooks.removeAllCityPressuresExceptFor(*city, unitReligion);
            }

            const models::Religion* newReligion = resolveCityMajorityReligion(execHooks, *city);
            civilization::Civilization* cityCiv = resolveCityCiv(execHooks, *city);
            if (previousReligion != newReligion && newReligion != nullptr && cityCiv != nullptr &&
                cityCiv != unitPtr->civ) {
                const std::string newReligionName =
                    execHooks.getReligionDisplayName
                        ? execHooks.getReligionDisplayName(*newReligion)
                        : std::string{};
                const std::string text = "[" + resolveCivName(execHooks, *unitPtr->civ) + "]'s [" +
                                         unitPtr->name + "] has converted [" +
                                         resolveCityName(execHooks, *city) + "] to [" +
                                         newReligionName + "]!";
                resolveAddNotification(
                    execHooks,
                    *cityCiv,
                    text,
                    {makeLocationAction(resolveCityLocation(execHooks, *city))},
                    TriggerNotificationCategory::Religion,
                    {std::string(TriggerNotificationIcon::Faith)});
            }

            UnitActionModifiers::activateSideEffects(*unitPtr, newStyleUnique);

            // Set diplomacy flag only if they do not want our religion (can still get/have their own)
            if (cityCiv != nullptr && cityCiv != unitPtr->civ) {
                const int remainingFoundable = execHooks.remainingFoundableReligions
                                                   ? execHooks.remainingFoundableReligions(*cityCiv)
                                                   : 0;
                const TriggerReligionState cityCivReligionState =
                    resolveCivReligionState(execHooks, *cityCiv);
                if (remainingFoundable != 0 ||
                    static_cast<int>(cityCivReligionState) >
                        static_cast<int>(TriggerReligionState::Pantheon)) {
                    if (execHooks.diplomacySetFlag) {
                        execHooks.diplomacySetFlag(
                            *cityCiv,
                            *unitPtr->civ,
                            "SpreadReligionInOurCities",
                            30,
                            /*adjustWithGameSpeed=*/true);
                    }
                }
            }
        };
    }

    return UnitActionData(UnitActionType::SpreadReligion,
                          title,
                          false,
                          newStyleUnique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsReligion::getRemoveHeresyAction(MapUnit& unit,
                                                                         tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    if (unit.civ == nullptr) {
        return std::nullopt;
    }

    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *unit.civ);
    if (gameInfo == nullptr || !resolveIsReligionEnabled(hooks, *gameInfo)) {
        return std::nullopt;
    }

    if (!unit.religion.has_value()) {
        return std::nullopt;
    }
    const models::Religion* religion =
        hooks.getGameInfoReligion ? hooks.getGameInfoReligion(*gameInfo, *unit.religion) : nullptr;
    if (religion == nullptr) {
        return std::nullopt;
    }
    if (hooks.isReligionPantheon && hooks.isReligionPantheon(*religion)) {
        return std::nullopt;
    }

    city::City* city = tile.getCity();
    if (city == nullptr) {
        return std::nullopt;
    }
    if (resolveCityCiv(hooks, *city) != unit.civ) {
        return std::nullopt;
    }

    // Only allow the action if the city actually has any foreign religion
    // (almost always due to pressure from nearby cities)
    const gdx::OrderedMap<std::string, int> pressures =
        hooks.getCityReligionPressures ? hooks.getCityReligionPressures(*city)
                                       : gdx::OrderedMap<std::string, int>{};
    bool hasForeignReligion = false;
    for (const auto& [relName, pressureVal] : pressures) {
        if (pressureVal != 0 && relName != *unit.religion) {
            hasForeignReligion = true;
            break;
        }
    }
    if (!hasForeignReligion) {
        return std::nullopt;
    }

    const auto usable =
        UnitActionModifiers::getUsableUnitActionUniques(unit, UniqueType::CanRemoveHeresy);
    if (usable.empty() || usable.front() == nullptr) {
        return std::nullopt;
    }
    const Unique newStyleUnique = *usable.front();

    const std::string title =
        UnitActionModifiers::actionTextWithSideEffects("Remove Heresy", newStyleUnique, unit);

    UnitActionData::ActionCallback callback;
    if (UnitActionModifiers::canActivateSideEffects(unit, newStyleUnique)) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr, city, newStyleUnique]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ == nullptr || !unitPtr->religion.has_value()) {
                return;
            }
            const std::string unitReligion = *unitPtr->religion;

            if (execHooks.removeAllCityPressuresExceptFor) {
                execHooks.removeAllCityPressuresExceptFor(*city, unitReligion);
            }

            const std::optional<std::string> holyCityOf =
                execHooks.getCityReligionHolyCityOf ? execHooks.getCityReligionHolyCityOf(*city)
                                                    : std::nullopt;
            if (holyCityOf.has_value()) {
                if (const GameInfo* gi = resolveCivGameInfo(execHooks, *unitPtr->civ)) {
                    const models::Religion* holyCityReligion =
                        execHooks.getGameInfoReligion
                            ? execHooks.getGameInfoReligion(*gi, *holyCityOf)
                            : nullptr;
                    if (holyCityReligion != nullptr) {
                        const bool isBlocked = execHooks.isCityBlockedHolyCity
                                                   ? execHooks.isCityBlockedHolyCity(*city)
                                                   : false;
                        civilization::Civilization* foundingCiv =
                            execHooks.getReligionFoundingCiv
                                ? execHooks.getReligionFoundingCiv(*holyCityReligion)
                                : nullptr;
                        const std::string holyRelDisplay =
                            execHooks.getReligionDisplayName
                                ? execHooks.getReligionDisplayName(*holyCityReligion)
                                : *holyCityOf;
                        const std::string cityName = resolveCityName(execHooks, *city);

                        if (*holyCityOf != unitReligion && !isBlocked) {
                            if (foundingCiv != nullptr) {
                                resolveAddNotification(
                                    execHooks,
                                    *foundingCiv,
                                    "An [" + unitPtr->getBaseUnit().name +
                                        "] has removed your religion [" + holyRelDisplay +
                                        "] from its Holy City [" + cityName + "]!",
                                    {},
                                    TriggerNotificationCategory::Religion,
                                    {});
                            }
                            if (execHooks.setCityBlockedHolyCity) {
                                execHooks.setCityBlockedHolyCity(*city, true);
                            }
                        } else if (*holyCityOf == unitReligion && isBlocked) {
                            if (foundingCiv != nullptr) {
                                resolveAddNotification(
                                    execHooks,
                                    *foundingCiv,
                                    "An [" + unitPtr->getBaseUnit().name + "] has restored [" +
                                        cityName + "] as the Holy City of your religion [" +
                                        holyRelDisplay + "]!",
                                    {},
                                    TriggerNotificationCategory::Religion,
                                    {});
                            }
                            if (execHooks.setCityBlockedHolyCity) {
                                execHooks.setCityBlockedHolyCity(*city, false);
                            }
                        }
                    }
                }
            }

            UnitActionModifiers::activateSideEffects(*unitPtr, newStyleUnique);
        };
    }

    return UnitActionData(UnitActionType::RemoveHeresy,
                          title,
                          false,
                          newStyleUnique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

} // namespace unciv::logic::map::mapunit::actions
