#include "unciv/ui/screens/worldscreen/unit/actions/UiOnlyUnitActions.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/unit/actions/UnitActionsTable.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <algorithm>
#include <mutex>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit::actions {

namespace {

std::mutex& uiOnlyActionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UiOnlyUnitActions::RuntimeHooks& uiOnlyActionsHooksSlot() {
    static UiOnlyUnitActions::RuntimeHooks hooks;
    return hooks;
}

UiOnlyUnitActions::RuntimeHooks currentUiOnlyActionsHooks() {
    std::lock_guard<std::mutex> lock(uiOnlyActionsHooksMutex());
    return uiOnlyActionsHooksSlot();
}

void markWorldScreenShouldUpdate(WorldScreen& worldScreen) {
    const auto hooks = currentUiOnlyActionsHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(worldScreen, true);
        return;
    }
    const auto tableHooks = UnitActionsTable::getRuntimeHooks();
    if (tableHooks.setShouldUpdate) {
        tableHooks.setShouldUpdate(worldScreen, true);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, true);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, true);
    }
}

void invokeSwitchToNextUnit(WorldScreen& worldScreen) {
    const auto hooks = currentUiOnlyActionsHooks();
    if (hooks.switchToNextUnit) {
        hooks.switchToNextUnit(worldScreen);
        return;
    }
    const auto tableHooks = UnitActionsTable::getRuntimeHooks();
    if (tableHooks.switchToNextUnit) {
        tableHooks.switchToNextUnit(worldScreen);
    }
}

bool canReportProblems(
    const gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem>& problems) {
    const auto hooks = currentUiOnlyActionsHooks();
    if (hooks.canReportImprovementProblems) {
        return hooks.canReportImprovementProblems(problems);
    }
    return std::all_of(
        problems.begin(),
        problems.end(),
        [](logic::map::tile::ImprovementBuildingProblem problem) {
            return logic::map::tile::ImprovementBuildingProblemUtil::reportable(problem);
        });
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void UiOnlyUnitActions::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(uiOnlyActionsHooksMutex());
    uiOnlyActionsHooksSlot() = std::move(hooks);
}

UiOnlyUnitActions::RuntimeHooks UiOnlyUnitActions::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uiOnlyActionsHooksMutex());
    return uiOnlyActionsHooksSlot();
}

void UiOnlyUnitActions::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uiOnlyActionsHooksMutex());
    uiOnlyActionsHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// UiOnlyUnitActions
// ============================================================================

std::vector<UiUnitAction> UiOnlyUnitActions::getUnitActions(const view::MapUnitView& unit) {
    std::vector<UiUnitAction> result;
    result.reserve(6);
    if (auto act = getConstructImprovementAction(unit); act.has_value()) {
        result.push_back(std::move(*act));
    }
    if (auto act = getConnectRoadAction(unit); act.has_value()) {
        result.push_back(std::move(*act));
    }
    if (auto act = getPromoteAction(unit); act.has_value()) {
        result.push_back(std::move(*act));
    }
    if (auto act = getShowUnitDestinationAction(unit); act.has_value()) {
        result.push_back(std::move(*act));
    }
    if (auto act = getSwapAction(unit); act.has_value()) {
        result.push_back(std::move(*act));
    }
    result.push_back(getDisbandAction(unit));
    return result;
}

UiUnitAction UiOnlyUnitActions::getDisbandAction(const view::MapUnitView& unit) {
    const std::shared_ptr<view::TileView> tile = unit.getTile();
    const view::CivView civView = unit.civ();
    const view::ForeignCivView* tileOwner = tile ? tile->getOwner() : nullptr;
    const std::string question =
        (tileOwner != nullptr && tileOwner->equals(civView))
            ? ("Disband this unit for [" +
               std::to_string(unit.getBaseUnit().getDisbandGold(civView.getCiv())) + "] gold?")
            : std::string("Do you really want to disband this unit?");

    std::function<void()> action;
    if (view::hasMovement(unit)) {
        action = [unitCopy = unit]() mutable {
            unitCopy.tryDisband();
            unitCopy.civ().getCiv().updateStatsForNextTurn(); // less upkeep!
        };
    }

    return UiUnitAction(
        UiUnitActionType::DisbandUnit,
        std::nullopt,
        std::nullopt,
        false,
        std::nullopt,
        std::nullopt,
        models::UnitActionConfirmation(question, "Disband unit"),
        std::move(action));
}

std::optional<UiUnitAction> UiOnlyUnitActions::getPromoteAction(const view::MapUnitView& unit) {
    if (!unit.canBePromoted()) {
        return std::nullopt;
    }

    // Promotion does not consume movement points, but is not allowed if a unit has exhausted
    // its movement or has attacked.
    std::function<void()> action;
    if (view::hasMovement(unit) && unit.attacksThisTurn() == 0) {
        action = [unitCopy = unit]() mutable {
            if (UncivGame::isCurrentInitialized() &&
                UncivGame::current().settings.automaticPromotions ==
                    models::metadata::GameSettings::AutomaticPromotions::ForAllUnits) {
                logic::automation::civilization::NextTurnAutomation::applyPromotions(unitCopy);
            } else if (UncivGame::isCurrentInitialized()) {
                const auto hooks = currentUiOnlyActionsHooks();
                if (hooks.createPromotionPickerScreen) {
                    UncivGame::current().pushScreen(
                        [unitCopy, factory = hooks.createPromotionPickerScreen]() {
                            return factory(unitCopy);
                        });
                }
            }
        };
    }

    return UiUnitAction(
        UiUnitActionType::Promote,
        std::nullopt,
        std::nullopt,
        false,
        std::nullopt,
        std::nullopt,
        std::nullopt,
        std::move(action));
}

std::optional<UiUnitAction> UiOnlyUnitActions::getShowUnitDestinationAction(
    const view::MapUnitView& unit) {
    if (!view::isMoving(unit)) {
        return std::nullopt;
    }
    return UiUnitAction(UiUnitActionType::ShowUnitDestination, [unitCopy = unit]() {
        const std::shared_ptr<view::TileView> destination = unitCopy.getMovementDestination();
        if (!destination) {
            return;
        }
        const auto hooks = currentUiOnlyActionsHooks();
        if (hooks.setMapCenterPosition) {
            hooks.setMapCenterPosition(GUI::getMap(), destination->position(), true);
        }
    });
}

std::optional<UiUnitAction> UiOnlyUnitActions::getSwapAction(const view::MapUnitView& unit) {
    // Air units cannot swap
    if (view::isAirUnit(unit)) {
        return std::nullopt;
    }
    // Disable unit swapping if multiple units are selected. It would make little sense.
    // In principle, the unit swapping mode will function with multiselect: it will simply
    // only consider the first selected unit, and ignore the other selections. However, it does
    // have the visual bug that the tile overlays for the eligible swap locations are drawn for
    // all selected units instead of only the first one.
    if (!GUI::isWorldLoaded()) {
        return std::nullopt;
    }
    WorldScreen& worldScreen = GUI::getWorldScreen();
    const auto hooks = currentUiOnlyActionsHooks();
    if (hooks.getSelectedUnitsCount && hooks.getSelectedUnitsCount(worldScreen) > 1) {
        return std::nullopt;
    }
    // Only show the swap action if there is at least one possible swap movement
    if (unit.getUnitSwappableTiles().empty()) {
        return std::nullopt;
    }

    const bool currentlySwapping =
        hooks.isSelectedUnitSwapping ? hooks.isSelectedUnitSwapping(worldScreen) : false;

    return UiUnitAction(
        UiUnitActionType::SwapUnits,
        std::nullopt,
        std::nullopt,
        currentlySwapping,
        std::nullopt,
        std::nullopt,
        std::nullopt,
        [&worldScreen]() {
            const auto cbHooks = currentUiOnlyActionsHooks();
            const bool cur =
                cbHooks.isSelectedUnitSwapping ? cbHooks.isSelectedUnitSwapping(worldScreen) : false;
            if (cbHooks.setSelectedUnitSwapping) {
                cbHooks.setSelectedUnitSwapping(worldScreen, !cur);
            }
            markWorldScreenShouldUpdate(worldScreen);
        });
}

std::optional<UiUnitAction> UiOnlyUnitActions::getConnectRoadAction(const view::MapUnitView& unit) {
    if (!unit.hasUnique(models::ruleset::unique::UniqueType::BuildImprovements)) {
        return std::nullopt;
    }
    const logic::map::tile::RoadStatus unitCivBestRoad = unit.civ().getBestRoadAvailable();
    if (unitCivBestRoad == logic::map::tile::RoadStatus::None) {
        return std::nullopt;
    }

    const std::vector<const models::ruleset::unique::Unique*> matching =
        unit.getMatchingUniques(models::ruleset::unique::UniqueType::BuildImprovements);

    // If a unit has terrainFilter "Land" or improvementFilter "All", then we may proceed.
    // If a unit only had improvement filter "Road" or "Railroad", then we need to also check
    // if that tech is unlocked.
    const models::ruleset::unique::Unique* unique = nullptr;
    for (const models::ruleset::unique::Unique* candidate : matching) {
        if (candidate == nullptr) {
            continue;
        }
        if (candidate->hasModifier(
                models::ruleset::unique::UniqueType::UnitActionExtraLimitedTimes)) {
            continue;
        }
        if (!unit.canUseUnitActionUnique(*candidate)) {
            continue;
        }
        if (candidate->params.empty()) {
            continue;
        }
        const std::string& param0 = candidate->params[0];
        const bool matchesRoad =
            param0 == "Land" ||
            Constants::isAll(param0) ||
            (param0 == "Road" && (unitCivBestRoad == logic::map::tile::RoadStatus::Road ||
                                  unitCivBestRoad == logic::map::tile::RoadStatus::Railroad)) ||
            (param0 == "Railroad" && unitCivBestRoad == logic::map::tile::RoadStatus::Railroad);
        if (matchesRoad) {
            unique = candidate;
            break;
        }
    }
    if (unique == nullptr) {
        return std::nullopt;
    }

    const float useFrequency = logic::map::mapunit::actions::UnitActionModifiers::getUseFrequency(
        nullptr, unique, UiUnitActionTypeUtil::defaultUseFrequency(UiUnitActionType::ConnectRoad));

    WorldScreen* worldScreenPtr = GUI::isWorldLoaded() ? &GUI::getWorldScreen() : nullptr;

    // Press once for a multiturn command; it does not need to be used that frequently.
    return UiUnitAction(
        UiUnitActionType::ConnectRoad,
        useFrequency,
        std::nullopt,
        view::isAutomatingRoadConnection(unit),
        std::nullopt,
        std::nullopt,
        std::nullopt,
        [worldScreenPtr]() {
            WorldScreen* ws =
                worldScreenPtr != nullptr
                    ? worldScreenPtr
                    : (GUI::isWorldLoaded() ? &GUI::getWorldScreen() : nullptr);
            if (ws == nullptr) {
                return;
            }
            const auto cbHooks = currentUiOnlyActionsHooks();
            const bool cur = cbHooks.isSelectedUnitConnectingRoad
                                 ? cbHooks.isSelectedUnitConnectingRoad(*ws)
                                 : false;
            if (cbHooks.setSelectedUnitConnectingRoad) {
                cbHooks.setSelectedUnitConnectingRoad(*ws, !cur);
            }
            markWorldScreenShouldUpdate(*ws);
        });
}

std::optional<UiUnitAction> UiOnlyUnitActions::getConstructImprovementAction(
    const view::MapUnitView& unit) {
    if (!unit.hasUnique(models::ruleset::unique::UniqueType::BuildImprovements)) {
        return std::nullopt;
    }
    // Conditional uniques (e.g. <when above [0] [Stockpile]>) may no longer apply even though
    // the cache flag was set true - check empty to avoid out-of-bounds access (#15114).
    const std::vector<const models::ruleset::unique::Unique*> matching =
        unit.getMatchingUniques(models::ruleset::unique::UniqueType::BuildImprovements);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const models::ruleset::unique::Unique* unique = matching.front();
    const std::shared_ptr<view::TileView> tile = unit.getTile();
    if (!tile) {
        return std::nullopt;
    }

    bool couldConstruct = false;
    if (view::hasMovement(unit) && !tile->isCityCenter()) {
        for (const auto& [impName, improvement] : unit.civ().ruleset().tileImprovements) {
            (void)impName;
            const auto problems = tile->getImprovementBuildingProblems(improvement, unit);
            if (canReportProblems(problems) && unit.canBuildImprovement(improvement)) {
                couldConstruct = true;
                break;
            }
        }
    }

    const float useFrequency = logic::map::mapunit::actions::UnitActionModifiers::getUseFrequency(
        nullptr,
        unique,
        UiUnitActionTypeUtil::defaultUseFrequency(UiUnitActionType::ConstructImprovement));

    std::function<void()> action;
    if (couldConstruct) {
        action = [tile, unitCopy = unit]() {
            const auto hooks = currentUiOnlyActionsHooks();
            if (!hooks.createImprovementPickerScreen) {
                return;
            }
            GUI::pushScreen([tile, unitCopy, factory = hooks.createImprovementPickerScreen]() {
                return factory(*tile, unitCopy, []() {
                    if (GUI::getSettings().autoUnitCycle && GUI::isWorldLoaded()) {
                        invokeSwitchToNextUnit(GUI::getWorldScreen());
                    }
                });
            });
        };
    }

    return UiUnitAction(
        UiUnitActionType::ConstructImprovement,
        useFrequency,
        std::nullopt,
        tile->improvementInProgress().has_value(),
        std::nullopt,
        std::nullopt,
        std::nullopt,
        std::move(action));
}

std::pair<UiUnitAction, UiUnitAction> UiOnlyUnitActions::getPagingActions(
    const view::MapUnitView& unit, UnitActionsTable& actionsTable) {
    return {
        UiUnitAction(UiUnitActionType::ShowAdditionalActions,
                     [&actionsTable, unit]() { actionsTable.changePage(1, unit); }),
        UiUnitAction(UiUnitActionType::HideAdditionalActions,
                     [&actionsTable, unit]() { actionsTable.changePage(-1, unit); })
    };
}

} // namespace unciv::ui::screens::worldscreen::unit::actions
