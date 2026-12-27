#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsFromUniques.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsGreatPerson.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsReligion.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsUpgrade.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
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

using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::translations::tr;

bool resolveIsCivCurrentPlayer(const UnitActionRuntimeHooks& hooks,
                               const civilization::Civilization& civ) {
    if (hooks.isCivCurrentPlayer) {
        return hooks.isCivCurrentPlayer(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivCurrentPlayer) {
        return tileHooks.isCivCurrentPlayer(civ);
    }
    return false;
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

void resolveAddDiplomacyInfluence(const UnitActionRuntimeHooks& hooks,
                                  civilization::Civilization& recipient,
                                  civilization::Civilization& giver,
                                  float amount) {
    if (hooks.addDiplomacyInfluence) {
        hooks.addDiplomacyInfluence(recipient, giver, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCityStateInfluenceOrMeet) {
        triggerHooks.addCityStateInfluenceOrMeet(&recipient, &giver, amount);
    }
}

void resolveAddDiplomacyModifier(const UnitActionRuntimeHooks& hooks,
                                 civilization::Civilization& recipient,
                                 civilization::Civilization& giver,
                                 const std::string& modifierName,
                                 float amount) {
    if (hooks.addDiplomacyModifier) {
        hooks.addDiplomacyModifier(recipient, giver, modifierName, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addDiplomaticModifierOrMeet) {
        triggerHooks.addDiplomaticModifierOrMeet(&recipient, &giver, modifierName, amount);
    }
}

void resolveAutomateUnitMoves(const UnitActionRuntimeHooks& hooks, MapUnit& unit) {
    if (hooks.automateUnitMoves) {
        hooks.automateUnitMoves(unit);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.automateUnitMoves) {
        mapUnitHooks.automateUnitMoves(unit);
    }
}

void resolveAutomatedExplore(const UnitActionRuntimeHooks& hooks, MapUnit& unit) {
    if (hooks.automatedExplore) {
        hooks.automatedExplore(unit);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.automatedExplore) {
        mapUnitHooks.automatedExplore(unit);
    }
}

} // namespace

bool UnitActions::invokeUnitAction(MapUnit& unit,
                                   UnitActionType unitActionType,
                                   const std::optional<std::string>& id) {
    const std::vector<UnitActionData> actions = getUnitActions(unit, unitActionType);
    for (const UnitActionData& candidate : actions) {
        if (candidate.action && (!id.has_value() || candidate.id == id)) {
            candidate.action();
            return true;
        }
    }
    return false;
}

std::vector<UnitActionData> UnitActions::getUnitActions(MapUnit& unit) {
    return getUnitActions(unit, unit.getTile());
}

std::vector<UnitActionData> UnitActions::getUnitActions(MapUnit& unit, tile::Tile& tile) {
    std::vector<UnitActionData> result;

    // Actions standardized with a directly callable invokeUnitAction
    for (const auto& [actionType, getActionFunction] : actionTypeToSingleFunctions()) {
        (void)actionType;
        if (std::optional<UnitActionData> action = getActionFunction(unit, tile)) {
            result.push_back(std::move(*action));
        }
    }
    for (const auto& [actionType, getActionsFunction] : actionTypeToMultiFunctions()) {
        (void)actionType;
        std::vector<UnitActionData> actions = getActionsFunction(unit, tile);
        result.reserve(result.size() + actions.size());
        for (UnitActionData& action : actions) {
            result.push_back(std::move(action));
        }
    }

    // Actions not migrated to the actionTypeTo*Functions maps
    addUnmappedUnitActions(unit, tile, result);

    return result;
}

std::vector<UnitActionData> UnitActions::getUnitActions(MapUnit& unit,
                                                        UnitActionType unitActionType) {
    return getUnitActions(unit, unitActionType, unit.getTile());
}

std::vector<UnitActionData> UnitActions::getUnitActions(MapUnit& unit,
                                                        UnitActionType unitActionType,
                                                        tile::Tile& tile) {
    if (const SingleActionGetter* singleFunction =
            actionTypeToSingleFunctions().getPtr(unitActionType)) {
        std::vector<UnitActionData> result;
        if (std::optional<UnitActionData> action = (*singleFunction)(unit, tile)) {
            result.push_back(std::move(*action));
        }
        return result;
    }

    if (const MultiActionGetter* multiFunction =
            actionTypeToMultiFunctions().getPtr(unitActionType)) {
        return (*multiFunction)(unit, tile);
    }

    // No mapped getter: enumerate all unmapped actions and keep those matching the requested type
    std::vector<UnitActionData> unmapped;
    addUnmappedUnitActions(unit, tile, unmapped);

    std::vector<UnitActionData> filtered;
    for (UnitActionData& action : unmapped) {
        if (action.type == unitActionType) {
            filtered.push_back(std::move(action));
        }
    }
    return filtered;
}

const gdx::OrderedMap<UnitActionType, UnitActions::SingleActionGetter>&
UnitActions::actionTypeToSingleFunctions() {
    static const gdx::OrderedMap<UnitActionType, SingleActionGetter> kSingleGetters = {
        // Determined by unit uniques
        {UnitActionType::Paradrop,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsFromUniques::getParadropAction(u, t); }},
        {UnitActionType::AirSweep,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsFromUniques::getAirSweepAction(u, t); }},
        {UnitActionType::SetUp,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsFromUniques::getSetupAction(u, t); }},
        {UnitActionType::Guard,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsFromUniques::getGuardAction(u, t); }},
        {UnitActionType::FoundCity,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsFromUniques::getFoundCityAction(u, t);
         }},
        {UnitActionType::Repair,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsFromUniques::getRepairAction(u, t); }},
        {UnitActionType::HurryResearch,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsGreatPerson::getHurryResearchAction(u, t);
         }},
        {UnitActionType::HurryPolicy,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsGreatPerson::getHurryPolicyAction(u, t);
         }},
        {UnitActionType::HurryWonder,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsGreatPerson::getHurryWonderAction(u, t);
         }},
        {UnitActionType::HurryBuilding,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsGreatPerson::getHurryBuildingAction(u, t);
         }},
        {UnitActionType::ConductTradeMission,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsGreatPerson::getConductTradeMissionAction(u, t);
         }},
        {UnitActionType::FoundReligion,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsReligion::getFoundReligionAction(u, t);
         }},
        {UnitActionType::EnhanceReligion,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsReligion::getEnhanceReligionAction(u, t);
         }},
        {UnitActionType::SpreadReligion,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsReligion::getSpreadReligionAction(u, t);
         }},
        {UnitActionType::RemoveHeresy,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsReligion::getRemoveHeresyAction(u, t);
         }},
        {UnitActionType::AddInCapital,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsFromUniques::getAddInCapitalAction(u, t);
         }},
        {UnitActionType::GiftUnit,
         [](MapUnit& u, tile::Tile& t) { return UnitActions::getGiftAction(u, t); }},
        {UnitActionType::Pillage,
         [](MapUnit& u, tile::Tile& t) { return UnitActionsPillage::getPillageAction(u, t); }}
    };
    return kSingleGetters;
}

const gdx::OrderedMap<UnitActionType, UnitActions::MultiActionGetter>&
UnitActions::actionTypeToMultiFunctions() {
    static const gdx::OrderedMap<UnitActionType, MultiActionGetter> kMultiGetters = {
        {UnitActionType::Transform,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsFromUniques::getTransformActions(u, t);
         }},
        {UnitActionType::CreateImprovement,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsFromUniques::getImprovementCreationActions(u, t);
         }},
        {UnitActionType::TriggerUnique,
         [](MapUnit& u, tile::Tile& t) {
             return UnitActionsFromUniques::getTriggerUniqueActions(u, t);
         }}
    };
    return kMultiGetters;
}

void UnitActions::addUnmappedUnitActions(MapUnit& unit,
                                         tile::Tile& tile,
                                         std::vector<UnitActionData>& out) {
    // General actions
    addAutomateActions(unit, out);

    MapUnit* unitPtr = &unit;
    if (unit.isMoving()) {
        out.push_back(UnitActionData::withAction(
            UnitActionType::StopMovement, [unitPtr]() { unitPtr->action.reset(); }));
    }
    if (unit.isExploring()) {
        out.push_back(UnitActionData::withAction(
            UnitActionType::StopExploration, [unitPtr]() { unitPtr->action.reset(); }));
    }
    if (unit.isAutomated()) {
        out.push_back(UnitActionData::withAction(
            UnitActionType::StopAutomation, [unitPtr]() {
                unitPtr->action.reset();
                unitPtr->automated = false;
            }));
    }

    std::vector<UnitActionData> upgradeActions = UnitActionsUpgrade::getUpgradeActions(unit, tile);
    out.reserve(out.size() + upgradeActions.size());
    for (UnitActionData& upgradeAction : upgradeActions) {
        out.push_back(std::move(upgradeAction));
    }

    addSleepActions(unit, tile, out);
    addFortifyActions(unit, tile, out);
    addExplorationActions(unit, out);
    addSkipAction(unit, out);
    addEscortAction(unit, out);
}

void UnitActions::addEscortAction(MapUnit& unit, std::vector<UnitActionData>& out) {
    // Air units cannot escort
    if (unit.getBaseUnit().isAirUnit()) {
        return;
    }
    if (unit.getOtherEscortUnit() == nullptr) {
        return;
    }

    MapUnit* unitPtr = &unit;
    if (!unit.isEscorting()) {
        out.push_back(UnitActionData::withAction(
            UnitActionType::EscortFormation, [unitPtr]() { unitPtr->startEscorting(); }));
    } else {
        out.push_back(UnitActionData::withAction(
            UnitActionType::StopEscortFormation, [unitPtr]() { unitPtr->stopEscorting(); }));
    }
}

void UnitActions::addExplorationActions(MapUnit& unit, std::vector<UnitActionData>& out) {
    if (unit.getBaseUnit().isAirUnit()) {
        return;
    }
    if (unit.isExploring()) {
        return;
    }

    MapUnit* unitPtr = &unit;
    out.push_back(UnitActionData::withAction(UnitActionType::Explore, [unitPtr]() {
        unitPtr->action = unitActionTypeValue(UnitActionType::Explore);
        if (unitPtr->hasMovement()) {
            const auto execHooks = getUnitActionRuntimeHooks();
            resolveAutomatedExplore(execHooks, *unitPtr);
        }
    }));
}

void UnitActions::addFortifyActions(MapUnit& unit,
                                    tile::Tile& tile,
                                    std::vector<UnitActionData>& out) {
    if (unit.isFortified()) {
        out.emplace_back(
            unit.isActionUntilHealed() ? UnitActionType::FortifyUntilHealed
                                       : UnitActionType::Fortify,
            tr("Fortification") + " " + std::to_string(unit.getFortificationTurns() * 20) + "%",
            /*currentAction=*/true);
        return;
    }

    if (!unit.canFortify() || !unit.hasMovement()) {
        return;
    }

    MapUnit* unitPtr = &unit;
    UnitActionData::ActionCallback fortifyCallback;
    if (!unit.isFortified() || unit.isFortifyingUntilHealed()) {
        fortifyCallback = [unitPtr]() { unitPtr->fortify(); };
    }
    out.push_back(
        UnitActionData::withAction(UnitActionType::Fortify, std::move(fortifyCallback)));

    if (unit.health == 100) {
        return;
    }

    UnitActionData::ActionCallback fortifyUntilHealedCallback;
    if (!unit.isFortifyingUntilHealed() && unit.healingAmountForTile(tile) > 0) {
        fortifyUntilHealedCallback = [unitPtr]() { unitPtr->fortifyUntilHealed(); };
    }
    out.push_back(UnitActionData::withAction(
        UnitActionType::FortifyUntilHealed, std::move(fortifyUntilHealedCallback)));
}

void UnitActions::addSleepActions(MapUnit& unit,
                                  tile::Tile& tile,
                                  std::vector<UnitActionData>& out) {
    if (unit.isFortified() || unit.canFortify() || unit.isGuarding() || !unit.hasMovement()) {
        return;
    }
    if (tile.hasImprovementInProgress()) {
        if (const auto* impInProgress = tile.getTileImprovementInProgress();
            impInProgress != nullptr && unit.canBuildImprovement(*impInProgress)) {
            return;
        }
    }

    MapUnit* unitPtr = &unit;
    UnitActionData::ActionCallback sleepCallback;
    if (!unit.isSleeping() || unit.isSleepingUntilHealed()) {
        sleepCallback = [unitPtr]() {
            unitPtr->action = unitActionTypeValue(UnitActionType::Sleep);
        };
    }
    out.push_back(UnitActionData::withAction(UnitActionType::Sleep, std::move(sleepCallback)));

    if (unit.health == 100) {
        return;
    }

    UnitActionData::ActionCallback sleepUntilHealedCallback;
    if (!unit.isSleepingUntilHealed() && unit.healingAmountForTile(tile) > 0) {
        sleepUntilHealedCallback = [unitPtr]() {
            unitPtr->action = unitActionTypeValue(UnitActionType::SleepUntilHealed);
        };
    }
    out.push_back(UnitActionData::withAction(
        UnitActionType::SleepUntilHealed, std::move(sleepUntilHealedCallback)));
}

std::optional<UnitActionData> UnitActions::getGiftAction(MapUnit& unit, tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    civilization::Civilization* recipient = tile.getOwner();
    // We need to be in another civ's territory.
    if (recipient == nullptr || resolveIsCivCurrentPlayer(hooks, *recipient)) {
        return std::nullopt;
    }

    if (resolveIsCivCityState(hooks, *recipient)) {
        // No gifts to enemy City-States
        if (unit.civ != nullptr && resolveIsCivAtWarWith(hooks, *recipient, *unit.civ)) {
            return std::nullopt;
        }
        // City-States only accept military units (and units specifically allowed by uniques)
        if (!unit.isMilitary()) {
            const auto giftUniques = unit.getMatchingUniques(
                UniqueType::GainInfluenceWithUnitGiftToCityState, /*checkCivInfoUniques=*/true);
            const bool allowedByUnique = std::any_of(
                giftUniques.begin(),
                giftUniques.end(),
                [&](const Unique* unique) {
                    return unique != nullptr && unique->params.size() >= 2 &&
                           unit.matchesFilter(unique->params[1]);
                });
            if (!allowedByUnique) {
                return std::nullopt;
            }
        }
    } else if (unit.civ == nullptr || !tile.isFriendlyTerritory(*unit.civ)) {
        // If gifting to a major civ they need to be friendly
        return std::nullopt;
    }

    // Transported units cannot be gifted
    if (unit.isTransported) {
        return std::nullopt;
    }

    if (!unit.hasMovement()) {
        return UnitActionData(UnitActionType::GiftUnit);
    }

    MapUnit* unitPtr = &unit;
    UnitActionData::ActionCallback giftAction = [unitPtr, recipient]() {
        const auto keepAlive = unitPtr->weak_from_this().lock();
        const auto execHooks = getUnitActionRuntimeHooks();
        const bool recipientIsCityState = resolveIsCivCityState(execHooks, *recipient);
        if (recipientIsCityState) {
            for (const Unique* unique : unitPtr->getMatchingUniques(
                     UniqueType::GainInfluenceWithUnitGiftToCityState,
                     /*checkCivInfoUniques=*/true)) {
                if (unique != nullptr && unique->params.size() >= 2 &&
                    unitPtr->matchesFilter(unique->params[1])) {
                    if (unitPtr->civ != nullptr) {
                        const float influence =
                            gdx::str::toFloatOrNull(unique->params[0]).value_or(0.0f);
                        resolveAddDiplomacyInfluence(
                            execHooks, *recipient, *unitPtr->civ, influence - 5.0f);
                    }
                    break;
                }
            }
            if (unitPtr->civ != nullptr) {
                resolveAddDiplomacyInfluence(execHooks, *recipient, *unitPtr->civ, 5.0f);
            }
        } else if (unitPtr->civ != nullptr) {
            resolveAddDiplomacyModifier(execHooks, *recipient, *unitPtr->civ, "GaveUsUnits", 5.0f);
        }

        if (recipientIsCityState && unitPtr->isGreatPerson()) {
            unitPtr->destroy(); // City-States do not receive Great People
        } else {
            unitPtr->gift(*recipient);
        }
    };

    return UnitActionData::withAction(UnitActionType::GiftUnit, std::move(giftAction));
}

void UnitActions::addAutomateActions(MapUnit& unit, std::vector<UnitActionData>& out) {
    if (unit.isAutomated()) {
        return;
    }

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            unitPtr->automated = true;
            const auto execHooks = getUnitActionRuntimeHooks();
            resolveAutomateUnitMoves(execHooks, *unitPtr);
        };
    }

    out.push_back(UnitActionData::withAction(
        UnitActionType::Automate, std::move(callback), /*currentAction=*/unit.isAutomated()));
}

void UnitActions::addSkipAction(MapUnit& unit, std::vector<UnitActionData>& out) {
    UnitActionData::ActionCallback callback;
    if (unit.hasMovement()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() { unitPtr->due = !unitPtr->due; };
    }

    out.push_back(UnitActionData::withAction(
        UnitActionType::Skip, std::move(callback), /*currentAction=*/!unit.due));
}

} // namespace unciv::logic::map::mapunit::actions
