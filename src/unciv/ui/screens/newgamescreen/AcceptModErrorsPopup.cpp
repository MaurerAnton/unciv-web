#include "unciv/ui/screens/newgamescreen/AcceptModErrorsPopup.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/input/KeyboardBindings.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& acceptModErrorsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AcceptModErrorsPopup::RuntimeHooks& acceptModErrorsHooksSlot() {
    static AcceptModErrorsPopup::RuntimeHooks hooks;
    return hooks;
}

AcceptModErrorsPopup::RuntimeHooks currentAcceptModErrorsHooks() {
    std::lock_guard<std::mutex> lock(acceptModErrorsHooksMutex());
    return acceptModErrorsHooksSlot();
}

const models::skins::SkinStrings& resolveSkinStrings(
    const AcceptModErrorsPopup::RuntimeHooks& hooks) {
    if (hooks.getSkinStrings) {
        if (const auto* ss = hooks.getSkinStrings()) {
            return *ss;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* ss = extHooks.getSkinStrings()) {
            return *ss;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

gdx::Stage* resolveStageFromScreen(basescreen::BaseScreen* screen,
                                   const AcceptModErrorsPopup::RuntimeHooks& hooks) {
    if (screen == nullptr) {
        return nullptr;
    }
    if (hooks.getScreenStage) {
        if (gdx::Stage* st = hooks.getScreenStage(*screen)) {
            return st;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        if (gdx::Stage* st = gameHooks.getScreenStage(*screen)) {
            return st;
        }
    }
    return nullptr;
}

} // namespace

void AcceptModErrorsPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(acceptModErrorsHooksMutex());
    acceptModErrorsHooksSlot() = std::move(hooks);
}

AcceptModErrorsPopup::RuntimeHooks AcceptModErrorsPopup::getRuntimeHooks() {
    return currentAcceptModErrorsHooks();
}

void AcceptModErrorsPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(acceptModErrorsHooksMutex());
    acceptModErrorsHooksSlot() = RuntimeHooks{};
}

std::string AcceptModErrorsPopup::formatModCheckResult(const std::string& modCheckResult) {
    // Guillemets U+00AB (\xC2\xAB) and U+00BB (\xC2\xBB) are mapped to Gdx color markup brackets
    // by ColorMarkupLabel after translation.
    std::string warnings = gdx::str::replaceAll(
        modCheckResult, "Error:", "\xC2\xAB" "RED" "\xC2\xBB" "Error" "\xC2\xAB\xC2\xBB:");
    warnings = gdx::str::replaceAll(
        warnings, "Warning:", "\xC2\xAB" "GOLD" "\xC2\xBB" "Warning" "\xC2\xAB\xC2\xBB:");
    warnings = gdx::str::replaceAll(
        warnings, "OK:", "\xC2\xAB" "GREEN" "\xC2\xBB" "OK" "\xC2\xAB\xC2\xBB:");
    return warnings;
}

AcceptModErrorsPopup::AcceptModErrorsPopup(basescreen::BaseScreen& screen,
                                           const std::string& modCheckResult,
                                           std::function<void()> action)
    : AcceptModErrorsPopup(&screen, modCheckResult, std::move(action)) {}

AcceptModErrorsPopup::AcceptModErrorsPopup(basescreen::BaseScreen* screen,
                                           const std::string& modCheckResult,
                                           std::function<void()> action) {
    const RuntimeHooks hooks = currentAcceptModErrorsHooks();
    gdx::Stage* stage = resolveStageFromScreen(screen, hooks);
    initialize(screen, stage, modCheckResult, std::move(action));
}

AcceptModErrorsPopup::AcceptModErrorsPopup(gdx::Stage& stageToShowOn,
                                           const std::string& modCheckResult,
                                           std::function<void()> action) {
    initialize(nullptr, &stageToShowOn, modCheckResult, std::move(action));
}

std::shared_ptr<AcceptModErrorsPopup> AcceptModErrorsPopup::create(
    basescreen::BaseScreen& screen,
    const std::string& modCheckResult,
    std::function<void()> action) {
    auto popup = std::make_shared<AcceptModErrorsPopup>(screen, modCheckResult, std::move(action));
    if (!popup->attachedToStage_) {
        popup->open(true);
    }
    return popup;
}

std::shared_ptr<AcceptModErrorsPopup> AcceptModErrorsPopup::create(
    gdx::Stage& stageToShowOn,
    const std::string& modCheckResult,
    std::function<void()> action) {
    auto popup =
        std::make_shared<AcceptModErrorsPopup>(stageToShowOn, modCheckResult, std::move(action));
    if (!popup->attachedToStage_) {
        popup->open(true);
    }
    return popup;
}

void AcceptModErrorsPopup::initialize(basescreen::BaseScreen* screen,
                                      gdx::Stage* stage,
                                      const std::string& modCheckResult,
                                      std::function<void()> action) {
    screen_ = screen;
    stageToShowOn_ = stage;

    const float stageWidth = (stageToShowOn_ != nullptr) ? stageToShowOn_->getWidth() : 1280.0f;
    const float stageHeight = (stageToShowOn_ != nullptr) ? stageToShowOn_->getHeight() : 720.0f;
    maxPopupWidth_ = stageWidth * 0.9f;
    maxPopupHeight_ = stageHeight * 0.9f;

    buildConfirmPopupShell(std::move(action));

    // Mirrors AcceptModErrorsPopup.init
    clickBehindToClose_ = false;
    topTable_->row(); // skip the empty question label
    const float maxRowWidth = std::max(0.0f, stageWidth * 0.9f - 50.0f); // total padding is 2*(20+5)
    if (scrollPane_) {
        scrollPane_->setScrollingDisabled(true, false);
    }

    // Note - using the version of ColorMarkupLabel that supports guillemet color markup,
    // keeping question neutral so it is not overly garish.
    const std::string question =
        "Are you really sure you want to play with the following known problems?";
    questionLabel_ = std::make_shared<components::widgets::ColorMarkupLabel>(
        question, Constants::headingFontSize);
    const float wrapWidth =
        gdx::MathUtils::clamp(questionLabel_->getPrefWidth(), maxRowWidth / 2.0f, maxRowWidth);
    questionLabel_->setAlignment(gdx::Align::center);
    if (questionLabel_->getPrefWidth() > wrapWidth) {
        questionLabel_->setWrap(true);
        topTable_->add(questionLabel_).width(wrapWidth).padBottom(15.0f).row();
    } else {
        topTable_->add(questionLabel_).padBottom(15.0f).row();
    }

    const std::string warnings = formatModCheckResult(modCheckResult);
    warningsLabel_ = std::make_shared<components::widgets::ColorMarkupLabel>(warnings);
    warningsLabel_->setWrap(true);
    topTable_->add(warningsLabel_).width(wrapWidth);

    const RuntimeHooks hooks = currentAcceptModErrorsHooks();
    if (screen_ != nullptr && hooks.closeAllPopups) {
        hooks.closeAllPopups(*screen_); // Toasts too
    } else if (stageToShowOn_ != nullptr) {
        if (auto root = stageToShowOn_->getRoot()) {
            const auto childrenCopy = root->getChildren();
            for (const auto& child : childrenCopy) {
                if (auto existing = std::dynamic_pointer_cast<AcceptModErrorsPopup>(child)) {
                    if (existing.get() != this) {
                        existing->close();
                    }
                }
            }
        }
    }

    open(true);
}

void AcceptModErrorsPopup::buildConfirmPopupShell(std::function<void()> action) {
    setName("AcceptModErrorsPopup");

    const RuntimeHooks hooks = currentAcceptModErrorsHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);

    gdx::Color overlayTint = gdx::Color::GRAY.cpy();
    overlayTint.a = 0.5f;
    setBackground(skinStrings.getUiBackground("General/Popup/Background", std::nullopt, overlayTint));

    innerTable_ = std::make_shared<gdx::Table>();
    innerTable_->setBackground(skinStrings.getUiBackground(
        "General/Popup/InnerTable",
        std::nullopt,
        components::extensions::darken(skinStrings.skinConfig.baseColor, 0.5f)));
    innerTable_->setTouchable(gdx::Touchable::enabled);

    // Scrollability::WithoutButtons layout matching ConfirmPopup -> Popup
    topTable_ = std::make_shared<gdx::Table>();
    topTable_->pad(20.0f, 20.0f, 0.0f, 20.0f);
    topTable_->defaults().fillX().pad(5.0f);

    bottomTable_ = std::make_shared<gdx::Table>();
    bottomTable_->pad(20.0f);
    bottomTable_->defaults().pad(5.0f);

    scrollPane_ = std::make_shared<components::widgets::AutoScrollPane>(topTable_);
    scrollPane_->setOverscroll(false, false);

    topTableCell_ = &innerTable_->add(scrollPane_);
    topTableCell_->maxWidth(maxPopupWidth_).maxHeight(maxPopupHeight_);
    innerTable_->defaults().fillX();
    innerTable_->row();
    innerTable_->add(bottomTable_);
    gdx::Table::add(innerTable_);

    setVisible(false);
    setTouchable(gdx::Touchable::enabled);
    setFillParent(true);

    // Behind-click listener mirroring Popup.getBehindClickListener()
    auto behindListener = std::make_shared<gdx::ClickListener>();
    behindListener->onClick = [this](gdx::InputEvent& ev, float, float) {
        const bool forbidBehind = UncivGame::isCurrentInitialized() &&
                                  GUI::getSettings().forbidPopupClickBehindToClose;
        if (!clickBehindToClose_ || forbidBehind) {
            return;
        }
        if (ev.target != this) {
            return;
        }
        close();
    };
    addListener(std::move(behindListener));

    // ConfirmPopup.init: empty question promptLabel, Cancel button, negative Accept button
    promptLabel_ = components::extensions::toLabel("");
    promptLabel_->setAlignment(gdx::Align::center);
    topTable_->add(promptLabel_).colspan(2).row();

    // addCloseButton(Constants.cancel, KeyboardBinding.Cancel, action = {})
    clickBehindToClose_ = true;
    cancelButton_ = components::extensions::toTextButton(Constants::cancel);
    components::input::onActivation(*cancelButton_, [this]() { close(); });
    components::input::keyShortcuts(*cancelButton_)
        .add(components::input::KeyboardBindings::getGlobal(
            components::input::KeyboardBinding::Cancel));
    components::input::keyShortcuts(*cancelButton_).add(components::input::KeyCharAndCode::BACK);
    bottomTable_->add(cancelButton_);

    // addOKButton("Accept", KeyboardBinding.Confirm, negativeStyle, action = action)
    std::optional<gdx::TextButton::TextButtonStyle> confirmStyle;
    if (hooks.getTextButtonStyle) {
        confirmStyle = hooks.getTextButtonStyle("negative");
    }
    confirmButton_ = components::extensions::toTextButton("Accept", confirmStyle);
    components::input::onActivation(*confirmButton_, [this, onConfirm = std::move(action)]() {
        auto selfGuard = weak_from_this().lock();
        close();
        if (onConfirm) {
            onConfirm();
        }
    });
    components::input::keyShortcuts(*confirmButton_)
        .add(components::input::KeyboardBindings::getGlobal(
            components::input::KeyboardBinding::Confirm));
    components::input::keyShortcuts(*confirmButton_)
        .add(components::input::KeyCharAndCode::RETURN);
    bottomTable_->add(confirmButton_);

    equalizeLastTwoButtonWidths();
}

void AcceptModErrorsPopup::equalizeLastTwoButtonWidths() {
    const auto& cells = bottomTable_->getCells();
    if (cells.size() < 2) {
        return;
    }
    gdx::Cell* cell1 = cells[cells.size() - 2].get();
    gdx::Cell* cell2 = cells[cells.size() - 1].get();
    if (cell1 == nullptr || cell2 == nullptr || !cell1->actor || !cell2->actor) {
        return;
    }
    const float w1 = cell1->actor->getWidth();
    const float w2 = cell2->actor->getWidth();
    cell1->minWidth(w2);
    cell2->minWidth(w1);
}

void AcceptModErrorsPopup::recalculateInnerTableMaxHeight() {
    if (topTable_.get() == bottomTable_.get() || topTableCell_ == nullptr) {
        return;
    }
    topTableCell_->maxHeight(std::max(0.0f, maxPopupHeight_ - bottomTable_->getPrefHeight()));
    innerTable_->invalidate();
}

void AcceptModErrorsPopup::recalculateInnerTableMaxWidth() {
    if (stageToShowOn_ == nullptr || topTableCell_ == nullptr) {
        return;
    }
    const float minW = std::min(innerTable_->getMinWidth(), stageToShowOn_->getWidth());
    if (minW < maxPopupWidth_) {
        return;
    }
    topTableCell_->maxWidth(minW);
    innerTable_->invalidate();
}

void AcceptModErrorsPopup::open(bool force) {
    auto selfPtr = weak_from_this().lock();
    if (stageToShowOn_ != nullptr && selfPtr && !attachedToStage_) {
        const RuntimeHooks hooks = currentAcceptModErrorsHooks();
        if (hooks.openPopupOnStage) {
            hooks.openPopupOnStage(*stageToShowOn_, selfPtr, force);
        } else {
            stageToShowOn_->addActor(selfPtr);
        }
        attachedToStage_ = true;
    }

    recalculateInnerTableMaxHeight();
    innerTable_->pack();
    recalculateInnerTableMaxWidth();
    pack();

    if (stageToShowOn_ != nullptr) {
        components::extensions::center(*this, *stageToShowOn_);
    }

    opened_ = true;
    if (force || !isVisible()) {
        show();
    }
}

void AcceptModErrorsPopup::show() {
    setVisible(true);
    const auto listenersCopy = showListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
}

void AcceptModErrorsPopup::close() {
    auto selfGuard = weak_from_this().lock();
    opened_ = false;
    attachedToStage_ = false;
    setVisible(false);
    const auto listenersCopy = closeListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
    remove();
}

} // namespace unciv::ui::screens::newgamescreen
