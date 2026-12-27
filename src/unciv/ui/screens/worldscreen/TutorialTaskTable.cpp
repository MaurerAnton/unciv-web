#include "unciv/ui/screens/worldscreen/TutorialTaskTable.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/RenderEvent.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& tutorialTaskHooksMutex() {
    static std::mutex m;
    return m;
}

TutorialTaskTable::RuntimeHooks& tutorialTaskHooksStorage() {
    static TutorialTaskTable::RuntimeHooks hooks;
    return hooks;
}

/**
 * `AutoScrollPane` specialization reporting its child actor's preferred dimensions and
 * retaining the `scrollbarsVisible` hint mirrored from LibGDX `ScrollPane`.
 */
class TutorialTaskScrollPane : public components::widgets::AutoScrollPane {
public:
    using AutoScrollPane::AutoScrollPane;

    void setScrollbarsVisible(bool visible) noexcept { scrollbarsVisible_ = visible; }
    bool areScrollbarsVisible() const noexcept { return scrollbarsVisible_; }

    float getPrefWidth() const override {
        const auto child = getActor();
        return child ? child->getPrefWidth() : width_;
    }

    float getPrefHeight() const override {
        const auto child = getActor();
        return child ? child->getPrefHeight() : height_;
    }

private:
    bool scrollbarsVisible_ = false;
};

} // namespace

void TutorialTaskTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tutorialTaskHooksMutex());
    tutorialTaskHooksStorage() = std::move(hooks);
}

TutorialTaskTable::RuntimeHooks TutorialTaskTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tutorialTaskHooksMutex());
    return tutorialTaskHooksStorage();
}

void TutorialTaskTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tutorialTaskHooksMutex());
    tutorialTaskHooksStorage() = RuntimeHooks{};
}

TutorialTaskTable::TutorialTaskTable(WorldScreen& worldScreenRef)
    : worldScreen_(worldScreenRef) {
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TutorialTaskTable",
        std::nullopt,
        components::extensions::darken(
            basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.5f)));

    // Register onClick once here: onClick appends to the actions of this actor instead of
    // replacing them, so an update registering it again would stack up one more toggle per
    // update - and a tap runs all of them, an even count leaving the card unchanged. Rebuilds
    // therefore use clearChildren(), which drops cells only and preserves listeners.
    components::input::onClick(*this, [this]() {
        if (UncivGame* currentGame = UncivGame::currentOrNull()) {
            currentGame->isTutorialTaskCollapsed = !currentGame->isTutorialTaskCollapsed;
        } else if (UncivGame* wsGame = resolveGame()) {
            wsGame->isTutorialTaskCollapsed = !wsGame->isTutorialTaskCollapsed;
        }
        update();
    });
}

void TutorialTaskTable::update() {
    const models::ruleset::Event* task = getCurrentTask();
    if (task == nullptr) {
        setInvisible();
        return;
    }

    const UncivGame* currentGame =
        UncivGame::currentOrNull() != nullptr ? UncivGame::currentOrNull() : resolveGame();
    const bool isCollapsed = (currentGame != nullptr) && currentGame->isTutorialTaskCollapsed;

    if (!isCollapsed) {
        if (!buildTask(*task)) {
            setInvisible();
            return;
        }
    } else {
        buildCollapsedIcon();
    }

    pack();

    // Only claim the mouse wheel when there actually is something to scroll.
    const auto& currentChildren = getChildren();
    if (!currentChildren.empty() && currentChildren.front() != nullptr) {
        gdx::Actor* firstChild = currentChildren.front().get();
        if (auto* autoPane = dynamic_cast<components::widgets::AutoScrollPane*>(firstChild)) {
            autoPane->setScrollingDisabled(true, autoPane->getPrefHeight() <= autoPane->getHeight());
        } else if (auto* pane = dynamic_cast<gdx::ScrollPane*>(firstChild)) {
            pane->setScrollingDisabled(true, pane->getPrefHeight() <= pane->getHeight());
        }
    }

    if (const gdx::Stage* activeStage = resolveStage()) {
        components::extensions::centerX(*this, *activeStage);
    }
    setY(resolveTopBarYForTutorialTask() - getHeight());
    setVisible(true);
}

void TutorialTaskTable::layout() {
    gdx::Table::layout();

    // Ensure the scroll pane cell respects `maxHeight_` during layout so `scrollPane->getHeight()`
    // accurately reflects the capped height when deciding whether vertical scrolling is needed.
    const auto& tableCells = getCells();
    if (!tableCells.empty() && tableCells.front() != nullptr) {
        const gdx::Cell& firstCell = *tableCells.front();
        if (firstCell.actor != nullptr && firstCell.maxHeight_.has_value()) {
            const float cap = *firstCell.maxHeight_;
            if (cap > 0.0f && firstCell.actor->getHeight() > cap) {
                firstCell.actor->setBounds(
                    firstCell.actor->getX(),
                    firstCell.padBottom_,
                    firstCell.actor->getWidth(),
                    cap);
                firstCell.actor->validate();
            }
        }
    }
}

void TutorialTaskTable::setInvisible() {
    setVisible(false);
    clearChildren();
    contentHash_ = 0;
}

const models::ruleset::Event* TutorialTaskTable::getCurrentTask() const {
    const logic::civilization::Civilization* viewingCiv = resolveViewingCiv();
    UncivGame* game = resolveGame();
    const std::shared_ptr<logic::GameInfo> gameInfo = resolveGameInfo();
    if (viewingCiv == nullptr || game == nullptr || gameInfo == nullptr) {
        return nullptr;
    }

    if (!game->settings.showTutorials || viewingCiv->isDefeated()) {
        return nullptr;
    }

    if (!game->settings.tutorialTasksCompleted.contains("Create a trade route")) {
        for (const auto& entry : viewingCiv->cache.citiesConnectedToCapitalToMediums) {
            if (entry.first != nullptr && entry.first->civ == viewingCiv) {
                game->settings.addCompletedTutorialTask("Create a trade route");
                break;
            }
        }
    }

    const models::ruleset::unique::GameContext& stateForConditionals = viewingCiv->state;
    for (const auto& entry : gameInfo->ruleset.events) {
        const models::ruleset::Event& ev = entry.second;
        if (ev.presentation == models::ruleset::Event::Presentation::Floating &&
            ev.isAvailable(stateForConditionals)) {
            return &ev;
        }
    }
    return nullptr;
}

bool TutorialTaskTable::buildTask(const models::ruleset::Event& task) {
    const float taskWidth = getTaskWidth();
    // Identity hash of the Event instance combined with the integer task width:
    // a width change requires rebuilding because RenderEvent bakes labelWidth into its
    // child WrappableLabel preferred widths at construction time.
    const std::size_t identityHash =
        static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(&task));
    std::size_t hash =
        identityHash * static_cast<std::size_t>(31) +
        static_cast<std::size_t>(static_cast<std::int32_t>(taskWidth));
    if (hash == 0) {
        hash = 1;
    }

    if (hash != contentHash_) {
        auto renderEvent = std::make_shared<RenderEvent>(
            task,
            worldScreen_,
            taskWidth,
            [this](const models::ruleset::EventChoice&) {
                markWorldScreenShouldUpdate();
            });
        if (!renderEvent->isValid) {
            return false;
        }
        clearChildren();
        // A mod can give a task several paragraphs: scroll instead of running off the screen.
        auto scrollPane = std::make_shared<TutorialTaskScrollPane>(
            renderEvent, basescreen::BaseScreen::getSkin());
        // The card floats over the map, so keep scrollbars visible when scrollable.
        scrollPane->setFadeScrollBars(false);
        scrollPane->setScrollbarsVisible(true);
        scrollPane->setOverscroll(false, false);
        add(scrollPane).pad(contentPad).fill();
        contentHash_ = hash;
    }

    // Not part of the hash: the room at the bottom changes with the selection, not with the task.
    // Changing a Cell does not invalidate its Table, so the pack() afterwards would reuse the old size.
    const auto& tableCells = getCells();
    if (!tableCells.empty() && tableCells.front() != nullptr) {
        tableCells.front()->maxHeight(getTaskHeight(taskWidth));
    }
    invalidate();
    return true;
}

void TutorialTaskTable::buildCollapsedIcon() {
    clearChildren();
    auto icon = images::ImageGetter::getImage("OtherIcons/HiddenTutorialTask");
    if (icon != nullptr) {
        icon->setSize(collapsedIconSize, collapsedIconSize);
    }
    add(icon).pad(collapsedPad);
    contentHash_ = 0;
}

float TutorialTaskTable::getTaskWidth() const {
    const gdx::Stage* activeStage = resolveStage();
    const float stageWidth = activeStage != nullptr ? activeStage->getWidth() : 0.0f;
    const float fullWidth = stageWidth * 0.5f; // RenderEvent's own default
    const gdx::Actor* techPolicyAndDiplomacy = resolveTechPolicyAndDiplomacy();
    const gdx::Actor* statusButtons = resolveStatusButtons();

    const float leftBlocked =
        (techPolicyAndDiplomacy != nullptr && techPolicyAndDiplomacy->isVisible())
            ? (techPolicyAndDiplomacy->getX() + techPolicyAndDiplomacy->getWidth())
            : 0.0f;
    const float rightBlocked =
        (statusButtons != nullptr && statusButtons->isVisible())
            ? (stageWidth - statusButtons->getX())
            : 0.0f;
    const float blockedPerSide = (std::max)(leftBlocked, rightBlocked);

    // Content width: minus the card's own padding on both sides, and as much again on both
    // sides so the card keeps a gap to the buttons instead of touching them.
    const float freeWidth = stageWidth - 2.0f * blockedPerSide - contentPad * 4.0f;
    return (freeWidth < fullWidth / 2.0f) ? fullWidth : (std::min)(fullWidth, freeWidth);
}

float TutorialTaskTable::getTaskHeight(float taskWidth) const {
    const gdx::Stage* activeStage = resolveStage();
    const float stageWidth = activeStage != nullptr ? activeStage->getWidth() : 0.0f;
    const float cardLeft = (stageWidth - taskWidth) / 2.0f - contentPad;
    const float cardRight = stageWidth - cardLeft;

    const std::vector<const gdx::Actor*> bottomWidgets = resolveBottomWidgets();
    float blockedFromBottom = 0.0f;
    bool foundOverlapping = false;
    for (const gdx::Actor* widget : bottomWidgets) {
        if (widget != nullptr && widget->isVisible() &&
            widget->getX() < cardRight && widget->getX() + widget->getWidth() > cardLeft) {
            const float widgetTop = widget->getY() + widget->getHeight();
            if (!foundOverlapping || widgetTop > blockedFromBottom) {
                blockedFromBottom = widgetTop;
                foundOverlapping = true;
            }
        }
    }

    // Content height: room left, less the card's own padding top and bottom and a gap to
    // whatever is below. Keep a positive floor of collapsedIconSize because maxHeight == 0
    // means unconstrained in LibGDX Table layout.
    const float availableHeight =
        resolveTopBarYForTutorialTask() - blockedFromBottom - contentPad * 3.0f;
    return (std::max)(availableHeight, collapsedIconSize);
}

gdx::Stage* TutorialTaskTable::resolveStage() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenStage) {
        if (gdx::Stage* stage = hooks.getWorldScreenStage(worldScreen_)) {
            return stage;
        }
    }
    return getStage();
}

UncivGame* TutorialTaskTable::resolveGame() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* game = hooks.getWorldScreenGame(worldScreen_)) {
            return game;
        }
    }
    return UncivGame::currentOrNull();
}

std::shared_ptr<logic::GameInfo> TutorialTaskTable::resolveGameInfo() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen_)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

logic::civilization::Civilization* TutorialTaskTable::resolveViewingCiv() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenViewingCiv) {
        return hooks.getWorldScreenViewingCiv(worldScreen_);
    }
    return nullptr;
}

void TutorialTaskTable::markWorldScreenShouldUpdate() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(worldScreen_, true);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen_, true);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen_, true);
        return;
    }
    GUI::setUpdateWorldOnNextRender();
}

float TutorialTaskTable::resolveTopBarYForTutorialTask() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getTopBarYForTutorialTask) {
        return hooks.getTopBarYForTutorialTask(worldScreen_);
    }
    if (const gdx::Stage* activeStage = resolveStage()) {
        return activeStage->getHeight();
    }
    return 0.0f;
}

const gdx::Actor* TutorialTaskTable::resolveTechPolicyAndDiplomacy() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getTechPolicyAndDiplomacy) {
        return hooks.getTechPolicyAndDiplomacy(worldScreen_);
    }
    return nullptr;
}

const gdx::Actor* TutorialTaskTable::resolveStatusButtons() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStatusButtons) {
        return hooks.getStatusButtons(worldScreen_);
    }
    return nullptr;
}

std::vector<const gdx::Actor*> TutorialTaskTable::resolveBottomWidgets() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getBottomWidgets) {
        return hooks.getBottomWidgets(worldScreen_);
    }
    return {};
}

} // namespace unciv::ui::screens::worldscreen
