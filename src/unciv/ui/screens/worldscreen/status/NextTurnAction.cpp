#include "unciv/ui/screens/worldscreen/status/NextTurnAction.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/ui/screens/espionage/EspionageScreen.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <memory>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen::status {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NextTurnActionUtil::RuntimeHooks& hooksSlot() {
    static NextTurnActionUtil::RuntimeHooks hooks;
    return hooks;
}

std::optional<view::CityView> getCityWithNoProductionSet(const WorldScreen& worldScreen) {
    if (!worldScreen.selectedGameView) {
        return std::nullopt;
    }
    for (const auto& city : worldScreen.selectedGameView->civView.cityViews()) {
        if (!city.isPuppet() && view::currentConstructionName(city).empty()) {
            return city;
        }
    }
    return std::nullopt;
}

void openReligionPicker(WorldScreen& worldScreen,
                        bool pickIconAndName,
                        const models::Counter<models::ruleset::BeliefType>& beliefs) {
    const auto hooks = NextTurnActionUtil::getRuntimeHooks();
    if (!hooks.createReligiousBeliefsPickerScreen || !worldScreen.selectedGameView) {
        return;
    }
    auto& civ = worldScreen.selectedGameView->civView.getCiv();
    worldScreen.getGame().pushScreen(
        [hooks, &civ, beliefs, pickIconAndName]() -> std::shared_ptr<basescreen::BaseScreen> {
            return hooks.createReligiousBeliefsPickerScreen(civ, beliefs, pickIconAndName);
        });
}

bool canMoveAutomatedUnits(const WorldScreen& worldScreen) {
    if (!worldScreen.selectedGameView) {
        return false;
    }
    if (worldScreen.selectedGameView->civView.isSpectator()) {
        return false;
    }
    if (worldScreen.game != nullptr &&
        worldScreen.game->settings.automatedUnitsMoveOnTurnStart) {
        return false;
    }
    if (worldScreen.selectedGameView->civView.hasMovedAutomatedUnitsThisTurn()) {
        return false;
    }
    for (const auto& unit : worldScreen.selectedGameView->civView.getUnits()) {
        if (unit.currentMovement() > Constants::minimumMovementEpsilon &&
            (unit.isAutomated() || view::isExploring(unit) || view::isMoving(unit))) {
            return true;
        }
    }
    return false;
}

void moveAutomatedUnits(WorldScreen& worldScreen) {
    // Don't allow double-click of 'n' to spawn 2 processes trying to automate units.
    if (!worldScreen.isPlayersTurn) {
        return;
    }

    worldScreen.isPlayersTurn = false; // Disable state changes
    if (worldScreen.selectedGameView) {
        worldScreen.selectedGameView->civView.tryMarkMovedAutomatedUnits();
    }
    if (worldScreen.nextTurnButton) {
        components::extensions::disable(*worldScreen.nextTurnButton);
    }

    WorldScreen* ws = &worldScreen;
    auto alive = worldScreen.aliveToken();
    utils::Concurrency::run(
        "Move automated units",
        [ws, alive](utils::CoroutineScope& scope) {
            if (!alive->load()) {
                return;
            }
            if (ws->selectedGameView) {
                ws->selectedGameView->civView.tryAutomateAllUnits();
            }
            utils::launchOnGLThread(scope, [ws, alive](utils::CoroutineScope&) {
                if (!alive->load()) {
                    return;
                }
                ws->shouldUpdate = true;
                ws->isPlayersTurn = true; // Re-enable state changes
                if (ws->nextTurnButton) {
                    components::extensions::enable(*ws->nextTurnButton);
                }
            });
        });
}

void confirmedNextTurn(WorldScreen& worldScreen) {
    auto actionFn = [&worldScreen]() {
        worldScreen.getGame().settings.addCompletedTutorialTask("Pass a turn");
        worldScreen.nextTurn();
    };
    if (worldScreen.getGame().settings.confirmNextTurn) {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            worldScreen,
            "Confirm next turn",
            "Next turn",
            true,
            std::function<void()>{},
            std::move(actionFn));
        popup->open();
    } else {
        actionFn();
    }
}

/*
 * Show due units in next-unit and next-turn phase, encouraging the player to give orders to
 * idle units.
 * It also serves to inform new players that the NextUnit-Button cycles units. That's easy
 * to grasp, because the number doesn't change when repeatedly clicking the button.
 * We also show due units on the NextTurn button, so players see due units in case the
 * NextUnit phase is disabled.
 */
std::optional<std::string> getIdleUnitsText(const WorldScreen& worldScreen) {
    if (!worldScreen.selectedGameView) {
        return std::nullopt;
    }
    const int count = view::dueUnitsCount(worldScreen.selectedGameView->civView);
    if (count > 0) {
        return "[" + std::to_string(count) + "] units idle";
    }
    return std::nullopt;
}

} // namespace

const std::array<NextTurnAction, NEXT_TURN_ACTION_COUNT>& NextTurnActionUtil::entries() {
    static const std::array<NextTurnAction, NEXT_TURN_ACTION_COUNT> kEntries = {
        NextTurnAction::Default,
        NextTurnAction::RetryUpload,
        NextTurnAction::AutoPlay,
        NextTurnAction::Working,
        NextTurnAction::Waiting,
        NextTurnAction::ReviewTrade,
        NextTurnAction::PickGreatPerson,
        NextTurnAction::PickConstruction,
        NextTurnAction::PickTech,
        NextTurnAction::PickPolicy,
        NextTurnAction::MoveSpies,
        NextTurnAction::FoundPantheon,
        NextTurnAction::ExpandPantheon,
        NextTurnAction::FoundReligion,
        NextTurnAction::EnhanceReligion,
        NextTurnAction::ReformReligion,
        NextTurnAction::WorldCongressVote,
        NextTurnAction::NextUnit,
        NextTurnAction::MoveAutomatedUnits,
        NextTurnAction::NextTurn
    };
    return kEntries;
}

const std::string& NextTurnActionUtil::name(NextTurnAction action) {
    static const std::array<std::string, NEXT_TURN_ACTION_COUNT> kNames = {
        "Default",
        "RetryUpload",
        "AutoPlay",
        "Working",
        "Waiting",
        "ReviewTrade",
        "PickGreatPerson",
        "PickConstruction",
        "PickTech",
        "PickPolicy",
        "MoveSpies",
        "FoundPantheon",
        "ExpandPantheon",
        "FoundReligion",
        "EnhanceReligion",
        "ReformReligion",
        "WorldCongressVote",
        "NextUnit",
        "MoveAutomatedUnits",
        "NextTurn"
    };
    return kNames[static_cast<std::size_t>(action)];
}

const std::string& NextTurnActionUtil::baseText(NextTurnAction action) {
    static const std::array<std::string, NEXT_TURN_ACTION_COUNT> kTexts = {
        "",
        "Retry Upload",
        "AutoPlay",
        Constants::working,
        "Waiting for other players...",
        "Trade request",
        "Choose a free great person",
        "Pick construction",
        "Pick a tech",
        "Pick a policy",
        "Move Spies",
        "Found Pantheon",
        "Expand Pantheon",
        "Found Religion",
        "Enhance a Religion",
        "Reform Religion",
        "Vote for World Leader",
        "Next unit",
        "Move automated units",
        "Next turn"
    };
    return kTexts[static_cast<std::size_t>(action)];
}

gdx::Color NextTurnActionUtil::color(NextTurnAction action) {
    using models::ruleset::BeliefType;
    using models::ruleset::BeliefTypeUtil;

    switch (action) {
        case NextTurnAction::Default:
            return images::ImageGetter::charcoal();
        case NextTurnAction::RetryUpload:
            return gdx::Color::RED;
        case NextTurnAction::AutoPlay:
            return gdx::Color::WHITE;
        case NextTurnAction::Working:
            return gdx::Color::GRAY;
        case NextTurnAction::Waiting:
            return gdx::Color::GRAY;
        case NextTurnAction::ReviewTrade:
            return gdx::Color::GOLD;
        case NextTurnAction::PickGreatPerson:
            return gdx::Color::GOLD;
        case NextTurnAction::PickConstruction:
            return gdx::Color::CORAL;
        case NextTurnAction::PickTech:
            return gdx::Color::SKY;
        case NextTurnAction::PickPolicy:
            return gdx::Color::VIOLET;
        case NextTurnAction::MoveSpies:
            return gdx::Color::WHITE;
        case NextTurnAction::FoundPantheon:
            return gdx::Color::valueOf(BeliefTypeUtil::color(BeliefType::Pantheon));
        case NextTurnAction::ExpandPantheon:
            return gdx::Color::valueOf(BeliefTypeUtil::color(BeliefType::Pantheon));
        case NextTurnAction::FoundReligion:
            return gdx::Color::valueOf(BeliefTypeUtil::color(BeliefType::Founder));
        case NextTurnAction::EnhanceReligion:
            return gdx::Color::valueOf(BeliefTypeUtil::color(BeliefType::Enhancer));
        case NextTurnAction::ReformReligion:
            return gdx::Color::valueOf(BeliefTypeUtil::color(BeliefType::Enhancer));
        case NextTurnAction::WorldCongressVote:
            return gdx::Color::MAROON;
        case NextTurnAction::NextUnit:
            return gdx::Color::LIGHT_GRAY;
        case NextTurnAction::MoveAutomatedUnits:
            return gdx::Color::LIGHT_GRAY;
        case NextTurnAction::NextTurn:
            return gdx::Color::WHITE;
    }
    return gdx::Color::WHITE;
}

std::optional<std::string> NextTurnActionUtil::icon(NextTurnAction action) {
    switch (action) {
        case NextTurnAction::Default:
            return std::nullopt;
        case NextTurnAction::ReviewTrade:
            return std::string(logic::civilization::NotificationIcon::Trade);
        case NextTurnAction::PickGreatPerson:
            return std::string("OtherIcons/Personality");
        default:
            if (baseText(action) != "AutoPlay") {
                return std::string("NotificationIcons/") + name(action);
            }
            return std::string("NotificationIcons/Working");
    }
}

std::string NextTurnActionUtil::getText(NextTurnAction action, const WorldScreen& worldScreen) {
    if (action == NextTurnAction::Waiting) {
        if (worldScreen.gameInfo && worldScreen.gameInfo->gameParameters.isOnlineMultiplayer) {
            const std::string currentPlayerText =
                worldScreen.gameInfo->currentPlayerCiv != nullptr
                    ? worldScreen.gameInfo->currentPlayerCiv->toString()
                    : worldScreen.gameInfo->currentPlayer;
            return "Waiting for [" + currentPlayerText + "]...";
        }
        return baseText(action);
    }
    return baseText(action);
}

std::optional<std::string> NextTurnActionUtil::getSubText(NextTurnAction action,
                                                          const WorldScreen& worldScreen) {
    if (action == NextTurnAction::NextUnit || action == NextTurnAction::NextTurn) {
        return getIdleUnitsText(worldScreen);
    }
    return std::nullopt;
}

bool NextTurnActionUtil::isChoice(NextTurnAction action, const WorldScreen& worldScreen) {
    switch (action) {
        case NextTurnAction::Default:
            return false;
        case NextTurnAction::RetryUpload:
            return worldScreen.failedUpload();
        case NextTurnAction::AutoPlay:
            return worldScreen.isAutoPlaying();
        case NextTurnAction::Working:
            return worldScreen.isNextTurnUpdateRunning();
        case NextTurnAction::Waiting:
            return !worldScreen.isPlayersTurn;
        case NextTurnAction::ReviewTrade:
            // The button caches its action, so it must be ready even before the popup is dismissed.
            return worldScreen.hasPendingTradeRequests();
        case NextTurnAction::PickGreatPerson:
            return worldScreen.hasPendingFreeGreatPerson();
        case NextTurnAction::PickConstruction:
            return getCityWithNoProductionSet(worldScreen).has_value();
        case NextTurnAction::PickTech:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.shouldOpenTechPicker();
        case NextTurnAction::PickPolicy:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.shouldShowPolicyPicker();
        case NextTurnAction::MoveSpies:
            return worldScreen.gameInfo && worldScreen.gameInfo->isEspionageEnabled() &&
                   worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.shouldShowMoveSpies();
        case NextTurnAction::FoundPantheon:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.canFoundPantheon();
        case NextTurnAction::ExpandPantheon:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.canExpandPantheon();
        case NextTurnAction::FoundReligion:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.isFoundingReligion();
        case NextTurnAction::EnhanceReligion:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.isEnhancingReligion();
        case NextTurnAction::ReformReligion:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.hasFreeBeliefs();
        case NextTurnAction::WorldCongressVote:
            return worldScreen.selectedGameView &&
                   worldScreen.selectedGameView->civView.mayVoteForDiplomaticVictory();
        case NextTurnAction::NextUnit:
            return worldScreen.game != nullptr && worldScreen.game->settings.checkForDueUnits &&
                   worldScreen.selectedGameView &&
                   view::dueUnitsCount(worldScreen.selectedGameView->civView) > 0;
        case NextTurnAction::MoveAutomatedUnits:
            return canMoveAutomatedUnits(worldScreen);
        case NextTurnAction::NextTurn:
            // When none of the others is active.
            return true;
    }
    return false;
}

void NextTurnActionUtil::action(NextTurnAction action, WorldScreen& worldScreen) {
    switch (action) {
        case NextTurnAction::Default:
        case NextTurnAction::Working:
        case NextTurnAction::Waiting:
            return;

        case NextTurnAction::RetryUpload:
            worldScreen.nextTurn();
            return;

        case NextTurnAction::AutoPlay:
            worldScreen.autoPlayHandle().stopAutoPlay();
            return;

        case NextTurnAction::ReviewTrade:
            // Let the normal popup queue revalidate the offers before showing them.
            worldScreen.deferTradeRequests = false;
            worldScreen.shouldUpdate = true;
            return;

        case NextTurnAction::PickGreatPerson:
            worldScreen.openGreatPersonPicker();
            return;

        case NextTurnAction::PickConstruction: {
            auto city = getCityWithNoProductionSet(worldScreen);
            if (!city.has_value()) {
                return;
            }
            worldScreen.getGame().pushScreen([cityVal = *city]() {
                return std::make_shared<cityscreen::CityScreen>(cityVal);
            });
            return;
        }

        case NextTurnAction::PickTech: {
            const auto hooks = getRuntimeHooks();
            if (hooks.createTechPickerScreen && worldScreen.selectedGameView) {
                auto& civ = worldScreen.selectedGameView->civView.getCiv();
                worldScreen.getGame().pushScreen(
                    [hooks, &civ]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return hooks.createTechPickerScreen(civ);
                    });
            }
            return;
        }

        case NextTurnAction::PickPolicy: {
            const auto hooks = getRuntimeHooks();
            if (hooks.createPolicyPickerScreen) {
                auto& selectedCiv = worldScreen.getSelectedCiv();
                const bool canChange = worldScreen.canChangeState();
                worldScreen.getGame().pushScreen(
                    [hooks, &selectedCiv, canChange]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return hooks.createPolicyPickerScreen(selectedCiv, canChange);
                    });
            }
            if (worldScreen.selectedGameView) {
                worldScreen.selectedGameView->civView.tryDismissPolicyPicker();
            }
            return;
        }

        case NextTurnAction::MoveSpies: {
            auto& selectedCiv = worldScreen.getSelectedCiv();
            worldScreen.getGame().pushScreen([&selectedCiv, &worldScreen]() {
                return std::make_shared<espionage::EspionageScreen>(selectedCiv, worldScreen);
            });
            if (worldScreen.selectedGameView) {
                worldScreen.selectedGameView->civView.tryDismissMoveSpies();
            }
            return;
        }

        case NextTurnAction::FoundPantheon:
        case NextTurnAction::ExpandPantheon: {
            const auto hooks = getRuntimeHooks();
            if (hooks.createPantheonPickerScreen && worldScreen.selectedGameView) {
                auto& civ = worldScreen.selectedGameView->civView.getCiv();
                worldScreen.getGame().pushScreen(
                    [hooks, &civ]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return hooks.createPantheonPickerScreen(civ);
                    });
            }
            return;
        }

        case NextTurnAction::FoundReligion:
            if (worldScreen.selectedGameView) {
                openReligionPicker(
                    worldScreen,
                    true,
                    worldScreen.selectedGameView->civView.getBeliefsToChooseAtFounding());
            }
            return;

        case NextTurnAction::EnhanceReligion:
            if (worldScreen.selectedGameView) {
                openReligionPicker(
                    worldScreen,
                    false,
                    worldScreen.selectedGameView->civView.getBeliefsToChooseAtEnhancing());
            }
            return;

        case NextTurnAction::ReformReligion:
            if (worldScreen.selectedGameView) {
                openReligionPicker(
                    worldScreen,
                    false,
                    worldScreen.selectedGameView->civView.freeBeliefsAsEnums());
            }
            return;

        case NextTurnAction::WorldCongressVote: {
            const auto hooks = getRuntimeHooks();
            if (hooks.createDiplomaticVotePickerScreen && worldScreen.selectedGameView) {
                auto& civ = worldScreen.selectedGameView->civView.getCiv();
                worldScreen.getGame().pushScreen(
                    [hooks, &civ]() -> std::shared_ptr<basescreen::BaseScreen> {
                        return hooks.createDiplomaticVotePickerScreen(civ);
                    });
            }
            return;
        }

        case NextTurnAction::NextUnit:
            worldScreen.switchToNextUnit(!worldScreen.getGame().settings.checkForDueUnitsCycles);
            return;

        case NextTurnAction::MoveAutomatedUnits:
            moveAutomatedUnits(worldScreen);
            return;

        case NextTurnAction::NextTurn:
            confirmedNextTurn(worldScreen);
            return;
    }
}

void NextTurnActionUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

NextTurnActionUtil::RuntimeHooks NextTurnActionUtil::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

void NextTurnActionUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen::status
