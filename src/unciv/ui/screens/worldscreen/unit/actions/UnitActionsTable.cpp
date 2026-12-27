#include "unciv/ui/screens/worldscreen/unit/actions/UnitActionsTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/UnitUpgradeMenu.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBar.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::unit::actions {

namespace {

std::mutex& unitActionsTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitActionsTable::RuntimeHooks& unitActionsTableHooksSlot() {
    static UnitActionsTable::RuntimeHooks hooks;
    return hooks;
}

UnitActionsTable::RuntimeHooks currentUnitActionsTableHooks() {
    std::lock_guard<std::mutex> lock(unitActionsTableHooksMutex());
    return unitActionsTableHooksSlot();
}

/**
 * Relative translation action mirroring LibGDX `Actions.moveBy(amountX, amountY, duration, interpolation)`.
 */
class MoveByAction : public gdx::Action {
public:
    MoveByAction(float amountX,
                 float amountY,
                 float duration = 0.0f,
                 gdx::Interpolation interpolation = gdx::Interpolation::linear)
        : amountX_(amountX),
          amountY_(amountY),
          duration_(duration),
          interpolation_(std::move(interpolation)) {}

    bool act(float delta) override {
        if (actor_ == nullptr) {
            return true;
        }
        if (duration_ <= 0.0f) {
            actor_->moveBy(amountX_, amountY_);
            return true;
        }
        elapsed_ += delta;
        const bool complete = elapsed_ >= duration_;
        const float percent = complete ? 1.0f : interpolation_.apply(elapsed_ / duration_);
        const float deltaPercent = percent - lastPercent_;
        lastPercent_ = percent;
        actor_->moveBy(amountX_ * deltaPercent, amountY_ * deltaPercent);
        return complete;
    }

private:
    float amountX_ = 0.0f;
    float amountY_ = 0.0f;
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    float lastPercent_ = 0.0f;
    gdx::Interpolation interpolation_;
};

std::shared_ptr<gdx::Action> makeMoveByAction(
    float amountX,
    float amountY,
    float duration = 0.0f,
    gdx::Interpolation interpolation = gdx::Interpolation::linear) {
    return std::make_shared<MoveByAction>(amountX, amountY, duration, std::move(interpolation));
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void UnitActionsTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitActionsTableHooksMutex());
    unitActionsTableHooksSlot() = std::move(hooks);
}

UnitActionsTable::RuntimeHooks UnitActionsTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitActionsTableHooksMutex());
    return unitActionsTableHooksSlot();
}

void UnitActionsTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitActionsTableHooksMutex());
    unitActionsTableHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// UnitActionsTable
// ============================================================================

UnitActionsTable::UnitActionsTable(WorldScreen& worldScreenRef)
    : gdx::Table(),
      worldScreen(worldScreenRef),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    defaults().left().padLeft(padBetweenButtons).padBottom(padBetweenButtons);
}

UnitActionsTable::~UnitActionsTable() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

void UnitActionsTable::changePage(int delta, const view::MapUnitView& unit) {
    if (delta == 0 || numPages_ <= 1) {
        return;
    }
    currentPage_ = (currentPage_ + delta) % numPages_;
    update(&unit);
}

void UnitActionsTable::update(const view::MapUnitView& unit) {
    update(&unit);
}

void UnitActionsTable::update(const std::optional<view::MapUnitView>& unit) {
    update(unit.has_value() ? &(*unit) : nullptr);
}

void UnitActionsTable::update(const view::MapUnitView* unit) {
    const std::size_t newUnitHash = (unit != nullptr) ? unit->hashCode() : 0;
    bool unitChanged = false;
    if (shownForUnitHash_ != newUnitHash) {
        unitChanged = true;
        currentPage_ = 0;
        shownForUnitHash_ = newUnitHash;
    }

    clearChildren();
    components::input::keyShortcuts(*this).clear();
    if (unit == nullptr) {
        return;
    }
    if (!resolveCanChangeState()) {
        return; // No actions when it is not your turn or spectator!
    }

    numPages_ = 0;
    std::array<std::deque<UiUnitAction>, maxAllowedPages> pageActionBuckets;

    auto freeSlotsOnPage = [&](int page) -> int {
        return buttonsPerPage_ -
               static_cast<int>(pageActionBuckets[static_cast<std::size_t>(page)].size()) -
               (numPages_ > 1 ? 1 : 0); // room for the navigation buttons
    };

    auto [nextPageAction, previousPageAction] = UiUnitActions::getPagingActions(*unit, *this);
    auto nextPageButton = getUnitActionButton(*unit, nextPageAction);
    auto previousPageButton = getUnitActionButton(*unit, previousPageAction);
    updateButtonsPerPage(*nextPageButton);

    std::vector<UiUnitAction> sortedUnitActions = UiUnitActions::getUnitActions(*unit);
    std::stable_sort(sortedUnitActions.begin(),
                     sortedUnitActions.end(),
                     [](const UiUnitAction& lhs, const UiUnitAction& rhs) {
                         return lhs.useFrequency > rhs.useFrequency;
                     });

    // Distribute sequentially into the buckets
    for (const UiUnitAction& unitAction : sortedUnitActions) {
        int actionPage = UiUnitActions::getActionDefaultPage(*unit, unitAction.uiType);
        if (actionPage < 0) {
            actionPage = 0;
        }
        while (actionPage < maxAllowedPages && freeSlotsOnPage(actionPage) <= 0) {
            ++actionPage;
        }
        if (actionPage >= maxAllowedPages) {
            break;
        }
        if (actionPage >= numPages_) {
            numPages_ = actionPage + 1;
        }
        pageActionBuckets[static_cast<std::size_t>(actionPage)].push_back(unitAction);
    }

    // Due to room reserved for paging buttons changing, buckets may now be too full
    for (int page = 0; page < maxAllowedPages - 1; ++page) {
        while (freeSlotsOnPage(page) < 0) {
            auto& bucket = pageActionBuckets[static_cast<std::size_t>(page)];
            if (bucket.empty()) {
                break;
            }
            UiUnitAction element = std::move(bucket.back());
            bucket.pop_back();
            pageActionBuckets[static_cast<std::size_t>(page + 1)].push_front(std::move(element));
            if (numPages_ < page + 2) {
                numPages_ = page + 2;
            }
        }
    }

    // Special case: Only the default two pages used and all actions would fit in one
    if (numPages_ == 2 &&
        buttonsPerPage_ >= maxSinglePageButtons &&
        static_cast<int>(pageActionBuckets[0].size() + pageActionBuckets[1].size()) <=
            maxSinglePageButtons) {
        for (UiUnitAction& act : pageActionBuckets[1]) {
            pageActionBuckets[0].push_back(std::move(act));
        }
        pageActionBuckets[1].clear();
        numPages_ = 1;
    }

    // Clamp currentPage
    if (currentPage_ < 0 || currentPage_ >= numPages_) {
        currentPage_ = 0;
    }

    // Actually show the buttons of currentPage
    for (const UiUnitAction& unitAction :
         pageActionBuckets[static_cast<std::size_t>(currentPage_)]) {
        std::shared_ptr<gdx::Button> button = getUnitActionButton(*unit, unitAction);
        std::optional<logic::map::mapunit::PossibleUpgrade> upgrade;
        if (unitAction.unitAction.has_value() &&
            unitAction.unitAction->type == models::UnitActionType::Upgrade &&
            unitAction.unitAction->id.has_value()) {
            const std::vector<logic::map::mapunit::PossibleUpgrade> possibleUpgrades =
                unit->getPossibleUpgrades();
            for (const auto& candidate : possibleUpgrades) {
                if (candidate.upgradedUnit != nullptr &&
                    candidate.upgradedUnit->name == *unitAction.unitAction->id) {
                    upgrade = candidate;
                    break;
                }
            }
        }
        if (upgrade.has_value()) {
            // Bound even when the button is disabled, so override disabled/touchable to allow
            // the context menu handler through while normal click stays ignored (action == null).
            button->setDisabled(false);
            button->setTouchable(gdx::Touchable::enabled);
            popups::AnimatedMenuPopup::addContextMenu(
                *button,
                [this,
                 buttonPtr = button.get(),
                 unitCopy = *unit,
                 upgradeCopy = *upgrade,
                 enableAction = static_cast<bool>(unitAction.action)]()
                    -> std::shared_ptr<popups::AnimatedMenuPopup> {
                    gdx::Stage* stagePtr = resolveStage();
                    if (stagePtr == nullptr) {
                        return nullptr;
                    }
                    return popups::UnitUpgradeMenu::create(
                        *stagePtr,
                        *buttonPtr,
                        unitCopy,
                        upgradeCopy,
                        enableAction,
                        true,
                        [this]() { setWorldScreenShouldUpdate(true); });
                });
        }
        add(std::move(button)).colspan(2).row();
    }

    // Show page navigation
    if (currentPage_ > 0) {
        add(std::move(previousPageButton));
    }
    if (currentPage_ < numPages_ - 1) {
        add(std::move(nextPageButton));
    }

    // Animate buttons
    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.unitActionsTableAnimation) {
        if (unitChanged || animationNotFinished_) {
            float delay = 0.0f;
            for (const std::shared_ptr<gdx::Actor>& child : getChildren()) {
                if (auto btn = std::dynamic_pointer_cast<gdx::Button>(child)) {
                    animateButton(btn, delay);
                    delay += 0.05f;
                }
            }
        }
    }

    pack();

    // Bind all currently invisible actions to their keys
    for (int page = 0; page < maxAllowedPages; ++page) {
        if (page == currentPage_) {
            continue; // these are already done
        }
        for (const UiUnitAction& unitAction : pageActionBuckets[static_cast<std::size_t>(page)]) {
            if (!unitAction.action) {
                continue;
            }
            components::input::keyShortcuts(*this).add(
                UiUnitActionTypeUtil::binding(unitAction.uiType),
                [this, unitAction, unitCopy = *unit]() { activateAction(unitAction, unitCopy); });
        }
    }
}

void UnitActionsTable::updateButtonsPerPage(const gdx::Button& button) {
    const float upperLimit = resolveTechPolicyAndDiplomacyY();
    const float lowerLimit = getY();
    const float availableHeight = upperLimit - lowerLimit - padBetweenButtons;
    const float buttonHeight = button.getHeight() + padBetweenButtons;
    if (buttonHeight <= 0.0f) {
        buttonsPerPage_ = maxButtonsPerPage;
        return;
    }
    const int computed = static_cast<int>(availableHeight / buttonHeight);
    buttonsPerPage_ = gdx::MathUtils::clamp(computed, minButtonsPerPage, maxButtonsPerPage);
}

std::shared_ptr<gdx::Button> UnitActionsTable::getUnitActionButton(
    const view::MapUnitView& unit, const UiUnitAction& unitAction) {
    std::shared_ptr<gdx::Actor> icon = unitAction.getIcon();
    // If peripheral keyboard not detected, hotkeys will not be displayed
    const components::input::KeyboardBinding binding =
        UiUnitActionTypeUtil::binding(unitAction.uiType);

    const gdx::Color fontColor = unitAction.isCurrentAction ? gdx::Color::YELLOW : gdx::Color::WHITE;
    auto actionButton = std::make_shared<images::IconTextButton>(
        unitAction.title, std::move(icon), Constants::defaultFontSize, fontColor);
    if (actionButton->labelCell != nullptr) {
        actionButton->labelCell->padTop(0.0f); // aligned with icon
    }

    if (unitAction.uiType == UiUnitActionType::Promote && static_cast<bool>(unitAction.action)) {
        actionButton->setColor(components::extensions::brighten(gdx::Color::GREEN, 0.5f));
    }

    actionButton->pack();

    if (!unitAction.action) {
        components::extensions::disable(*actionButton);
    } else {
        components::input::onActivation(
            *actionButton,
            unitAction.uncivSound,
            binding,
            [this, unitAction, unit]() { activateAction(unitAction, unit); });
    }

    return actionButton;
}

void UnitActionsTable::activateAction(const UiUnitAction& unitAction,
                                      const view::MapUnitView& unit) {
    if (!unitAction.confirmation.has_value()) {
        invokeAction(unitAction, unit);
        return;
    }
    const models::UnitActionConfirmation& confirmation = *unitAction.confirmation;
    auto onConfirm = [this, unitAction, unit]() { invokeAction(unitAction, unit); };
    if (basescreen::BaseScreen* baseScreen = resolveBaseScreen()) {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *baseScreen, confirmation.question, confirmation.confirmText, std::move(onConfirm));
        popup->open();
    } else if (gdx::Stage* stagePtr = resolveStage()) {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *stagePtr, confirmation.question, confirmation.confirmText, std::move(onConfirm));
        popup->open();
    }
}

void UnitActionsTable::invokeAction(const UiUnitAction& unitAction,
                                    const view::MapUnitView& unit) {
    if (!unitAction.action) {
        return;
    }
    unitAction.action();
    setWorldScreenShouldUpdate(true);
    // Keep the unit action/selection overlay from the previous unit open even when selecting
    // another unit, but close it once the user actually performs an action with the new unit.
    removeWorldScreenMapUnitActionOverlay();
    // Skip always moves on to the next unit, regardless of the "Auto Unit Cycle" setting
    if (unitAction.uiType == UiUnitActionType::Skip && !unit.due()) {
        switchWorldScreenToNextUnit();
        return;
    }
    if (!UncivGame::isCurrentInitialized() || !UncivGame::current().settings.autoUnitCycle) {
        return;
    }
    if (unit.isDestroyed() ||
        (UiUnitActionTypeUtil::isSkippingToNextUnit(unitAction.uiType) && !unit.isIdle())) {
        switchWorldScreenToNextUnit();
    } else {
        setWorldScreenBottomUnitTableShouldUpdate(true);
    }
}

void UnitActionsTable::animateButton(const std::shared_ptr<gdx::Button>& button, float delay) {
    if (!button) {
        return;
    }
    button->getColor().a = 0.0f;
    std::weak_ptr<gdx::Button> weakButton = button;
    std::shared_ptr<std::atomic<bool>> alive = aliveToken_;

    std::vector<std::shared_ptr<gdx::Action>> seq;
    seq.reserve(3);
    seq.push_back(gdx::Actions::run([this, alive]() {
        if (alive && alive->load()) {
            animationNotFinished_ = true;
        }
    }));
    seq.push_back(gdx::Actions::run([weakButton, delay]() {
        auto btn = weakButton.lock();
        if (!btn) {
            return;
        }
        btn->addAction(makeMoveByAction(-150.0f, 0.0f));
        btn->addAction(gdx::Actions::alpha(1.0f, 0.15f));
        btn->addAction(gdx::Actions::delay(
            delay, makeMoveByAction(150.0f, 0.0f, 0.15f, gdx::Interpolation::smooth)));
    }));
    seq.push_back(gdx::Actions::run([this, alive]() {
        if (alive && alive->load()) {
            animationNotFinished_ = false;
        }
    }));

    button->addAction(gdx::Actions::sequence(std::move(seq)));
}

// ============================================================================
// WorldScreen resolution helpers
// ============================================================================

bool UnitActionsTable::resolveCanChangeState() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.canChangeState) {
        return hooks.canChangeState(worldScreen);
    }
    return topbar::WorldScreenTopBar::resolveCanChangeState(worldScreen);
}

gdx::Stage* UnitActionsTable::resolveStage() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.getStage) {
        if (gdx::Stage* stage = hooks.getStage(worldScreen)) {
            return stage;
        }
    }
    return topbar::WorldScreenTopBar::resolveStage(worldScreen, getStage());
}

basescreen::BaseScreen* UnitActionsTable::resolveBaseScreen() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.asBaseScreen) {
        if (basescreen::BaseScreen* base = hooks.asBaseScreen(worldScreen)) {
            return base;
        }
    }
    return topbar::WorldScreenTopBar::resolveBaseScreen(worldScreen);
}

float UnitActionsTable::resolveTechPolicyAndDiplomacyY() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.getTechPolicyAndDiplomacyY) {
        return hooks.getTechPolicyAndDiplomacyY(worldScreen);
    }
    return topbar::WorldScreenTopBar::resolveStageHeight(worldScreen, getStage());
}

void UnitActionsTable::setWorldScreenShouldUpdate(bool value) const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen, value);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, value);
    }
}

void UnitActionsTable::removeWorldScreenMapUnitActionOverlay() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.removeUnitActionOverlay) {
        hooks.removeUnitActionOverlay(worldScreen);
    }
}

void UnitActionsTable::switchWorldScreenToNextUnit() const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.switchToNextUnit) {
        hooks.switchToNextUnit(worldScreen);
    }
}

void UnitActionsTable::setWorldScreenBottomUnitTableShouldUpdate(bool value) const {
    const RuntimeHooks hooks = currentUnitActionsTableHooks();
    if (hooks.setBottomUnitTableShouldUpdate) {
        hooks.setBottomUnitTableShouldUpdate(worldScreen, value);
    }
}

} // namespace unciv::ui::screens::worldscreen::unit::actions
