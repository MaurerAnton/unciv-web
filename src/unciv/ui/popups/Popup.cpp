#include "unciv/ui/popups/Popup.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBindings.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/TextFieldWithFixes.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::popups {

namespace {

std::mutex& popupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Popup::RuntimeHooks& popupHooksSlot() {
    static Popup::RuntimeHooks hooks;
    return hooks;
}

const gdx::Skin& fallbackPopupSkin() {
    static const gdx::Skin instance;
    return instance;
}

} // namespace

class Popup::BehindClickListener final : public gdx::ClickListener {
public:
    explicit BehindClickListener(Popup* popup) : popup_(popup) {}

    void clicked(gdx::InputEvent& event, float /*x*/, float /*y*/) override {
        if (popup_ == nullptr) {
            return;
        }
        const bool forbidBehindClose =
            UncivGame::isCurrentInitialized() && GUI::getSettings().forbidPopupClickBehindToClose;
        if (!popup_->clickBehindToClose || forbidBehindClose) {
            return;
        }
        // Since Gdx doesn't limit events to the actually `hit` actors...
        if (event.target != popup_) {
            return;
        }
        auto selfGuard = popup_->weak_from_this().lock();
        auto closeCb = popup_->onCloseCallback;
        popup_->close();
        if (closeCb) {
            closeCb();
        }
    }

private:
    Popup* popup_ = nullptr;
};

void Popup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(popupHooksMutex());
    popupHooksSlot() = std::move(hooks);
}

Popup::RuntimeHooks Popup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(popupHooksMutex());
    return popupHooksSlot();
}

void Popup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(popupHooksMutex());
    popupHooksSlot() = RuntimeHooks{};
}

gdx::Stage& Popup::resolveStage(screens::basescreen::BaseScreen& screen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getScreenStage) {
        if (gdx::Stage* st = hooks.getScreenStage(screen)) {
            return *st;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        if (gdx::Stage* st = gameHooks.getScreenStage(screen)) {
            return *st;
        }
    }
    throw std::logic_error("Popup::resolveStage: no getScreenStage hook registered for BaseScreen");
}

const gdx::Skin& Popup::resolveSkin() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        if (const gdx::Skin* skin = hooks.getSkin()) {
            return *skin;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkin) {
        if (const gdx::Skin* skin = extHooks.getSkin()) {
            return *skin;
        }
    }
    return fallbackPopupSkin();
}

models::skins::SkinStrings Popup::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const models::skins::SkinStrings* ss = hooks.getSkinStrings()) {
            return *ss;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const models::skins::SkinStrings* ss = extHooks.getSkinStrings()) {
            return *ss;
        }
    }
    return models::skins::SkinStrings();
}

gdx::TextButton::TextButtonStyle Popup::getNamedTextButtonStyle(const std::string& styleName) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getNamedTextButtonStyle) {
        if (auto style = hooks.getNamedTextButtonStyle(styleName)) {
            return *style;
        }
    }

    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    gdx::TextButton::TextButtonStyle style =
        extHooks.getDefaultTextButtonStyle ? extHooks.getDefaultTextButtonStyle()
                                           : gdx::TextButton::TextButtonStyle{};

    const gdx::Skin& skin = resolveSkin();
    if (skin.defaultFont && !style.font) {
        style.font = skin.defaultFont;
    }

    auto colorIt = skin.colors.find(styleName);
    if (colorIt != skin.colors.end()) {
        style.fontColor = colorIt->second;
    } else if (styleName == "positive") {
        style.fontColor = gdx::Color::GREEN;
    } else if (styleName == "negative") {
        style.fontColor = gdx::Color::RED;
    }
    return style;
}

Popup::Popup(gdx::Stage& stageToShowOnRef, Scrollability scrollable, float maxSizePercentage)
    : stageToShowOn(stageToShowOnRef),
      maxPopupWidth(stageToShowOnRef.getWidth() * maxSizePercentage),
      maxPopupHeight(stageToShowOnRef.getHeight() * maxSizePercentage),
      innerTable(std::make_shared<gdx::Table>()) {
    // Set actor name for debugging
    setName("Popup");

    const models::skins::SkinStrings skinStrings = resolveSkinStrings();
    const gdx::Skin& skin = resolveSkin();

    if (scrollable != Scrollability::DevConsole) {
        gdx::Color bgTint = gdx::Color::GRAY.cpy();
        bgTint.a = 0.5f;
        setBackground(skinStrings.getUiBackground("General/Popup/Background", std::nullopt, bgTint));
    }

    innerTable->setBackground(skinStrings.getUiBackground(
        "General/Popup/InnerTable",
        std::nullopt,
        components::extensions::darken(skinStrings.skinConfig.baseColor, 0.5f)));
    innerTable->setTouchable(gdx::Touchable::enabled);

    auto wrapInScrollPane = [&skin](std::shared_ptr<gdx::Table> table) {
        auto pane = std::make_shared<components::widgets::AutoScrollPane>(std::move(table), skin);
        pane->setOverscroll(false, false);
        return pane;
    };

    switch (scrollable) {
        case Scrollability::None:
            topTable_ = innerTable;
            bottomTable = innerTable;
            topTableCell_ = &gdx::Table::add(innerTable);
            break;
        case Scrollability::All:
        case Scrollability::DevConsole:
            topTable_ = innerTable;
            bottomTable = innerTable;
            topTableCell_ = &gdx::Table::add(wrapInScrollPane(innerTable));
            break;
        case Scrollability::WithoutButtons:
            topTable_ = std::make_shared<gdx::Table>();
            topTable_->pad(20.0f, 20.0f, 0.0f, 20.0f);
            topTable_->defaults().fillX().pad(5.0f);
            bottomTable = std::make_shared<gdx::Table>();
            topTableCell_ = &innerTable->add(wrapInScrollPane(topTable_));
            innerTable->defaults().fillX();
            innerTable->row();
            innerTable->add(bottomTable);
            gdx::Table::add(innerTable);
            break;
    }

    bottomTable->pad(20.0f);
    bottomTable->defaults().pad(5.0f);
    if (topTableCell_ != nullptr) {
        topTableCell_->maxWidth(maxPopupWidth).maxHeight(maxPopupHeight);
    }

    gdx::Actor::setVisible(false);
    setTouchable(scrollable == Scrollability::DevConsole ? gdx::Touchable::childrenOnly
                                                         : gdx::Touchable::enabled);
    // Clicking behind gets special treatment
    gdx::Actor::addListener(getBehindClickListener());
    gdx::WidgetGroup::setFillParent(true);
}

Popup::Popup(screens::basescreen::BaseScreen& screen,
             Scrollability scrollable,
             float maxSizePercentage)
    : Popup(resolveStage(screen), scrollable, maxSizePercentage) {}

Popup::~Popup() {
    events.stopReceiving();
    if (getParent() != nullptr) {
        remove();
    }
}

void Popup::recalculateInnerTableMaxHeight() {
    if (topTable_.get() == bottomTable.get()) {
        return;
    }
    if (topTableCell_ != nullptr) {
        topTableCell_->maxHeight(maxPopupHeight - bottomTable->getPrefHeight());
    }
    innerTable->invalidate();
}

void Popup::recalculateInnerTableMaxWidth() {
    const float minWidth = std::min(innerTable->getMinWidth(), stageToShowOn.getWidth());
    if (minWidth < maxPopupWidth) {
        return;
    }
    if (topTableCell_ != nullptr) {
        topTableCell_->maxWidth(minWidth);
    }
    innerTable->invalidate();
}

void Popup::open(bool force) {
    if (auto self = weak_from_this().lock()) {
        stageToShowOn.addActor(std::move(self));
    } else {
        // Fallback for direct stack construction or calls inside a subclass constructor;
        // ~Popup() removes this actor before destruction.
        stageToShowOn.addActor(std::shared_ptr<gdx::Actor>(std::shared_ptr<void>{}, this));
    }
    recalculateInnerTableMaxHeight();
    innerTable->pack();
    recalculateInnerTableMaxWidth();
    pack();
    components::extensions::center(*this, stageToShowOn);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.subscribeVisibleAreaChanged) {
        hooks.subscribeVisibleAreaChanged(events, [this](const gdx::Rectangle& visibleArea) {
            fitOrCenterContentIntoVisibleArea(visibleArea);
        });
    }
    centerContentIntoVisibleArea(lastKnownVisibleArea());
    if (force || !hasOpenPopups(stageToShowOn)) {
        show();
    }
}

bool Popup::isMostOfScreen(const gdx::Rectangle& area) const {
    const float stageW = stageToShowOn.getWidth();
    const float stageH = stageToShowOn.getHeight();
    if (stageW <= 0.0f || stageH <= 0.0f) {
        return true;
    }
    return (area.width / stageW) > 0.9f && (area.height / stageH) > 0.9f;
}

gdx::Rectangle Popup::lastKnownVisibleArea() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStageVisibleArea) {
        if (auto area = hooks.getStageVisibleArea(stageToShowOn)) {
            return *area;
        }
    }
    return gdx::Rectangle(0.0f, 0.0f, stageToShowOn.getWidth(), stageToShowOn.getHeight());
}

void Popup::fitOrCenterContentIntoVisibleArea(const gdx::Rectangle& visibleArea) {
    if (isMostOfScreen(visibleArea)) {
        centerContentIntoVisibleArea(visibleArea);
    } else {
        fitContentIntoVisibleArea(visibleArea);
    }
}

void Popup::fitOrCenterContentIntoVisibleArea() {
    fitOrCenterContentIntoVisibleArea(lastKnownVisibleArea());
}

void Popup::fitContentIntoVisibleArea(const gdx::Rectangle& visibleArea) {
    // The content, when centered, has this margin around, padded by 5f
    const float xMargin = (stageToShowOn.getWidth() - innerTable->getPrefWidth()) / 2.0f - 5.0f;
    const float yMargin = (stageToShowOn.getHeight() - innerTable->getPrefHeight()) / 2.0f - 5.0f;
    const float visibleRight =
        stageToShowOn.getWidth() - components::extensions::rectRight(visibleArea);
    const float visibleTop =
        stageToShowOn.getHeight() - components::extensions::rectTop(visibleArea);
    const float maxPadX = std::max(0.0f, visibleArea.width);
    const float maxPadY = std::max(0.0f, visibleArea.height);
    // Push innerTable "out of the way" only if overlapping;
    // to push by distance X we pad by 2*X since innerTable is centered.
    padLeft(std::clamp((visibleArea.x - xMargin) * 2.0f, 0.0f, maxPadX));
    padBottom(std::clamp((visibleArea.y - yMargin) * 2.0f, 0.0f, maxPadY));
    padRight(std::clamp((visibleRight - xMargin) * 2.0f, 0.0f, maxPadX));
    padTop(std::clamp((visibleTop - yMargin) * 2.0f, 0.0f, maxPadY));
    invalidate();
}

void Popup::centerContentIntoVisibleArea(const gdx::Rectangle& visibleArea) {
    padLeft(visibleArea.x);
    padBottom(visibleArea.y);
    padRight(stageToShowOn.getWidth() - components::extensions::rectRight(visibleArea));
    padTop(stageToShowOn.getHeight() - components::extensions::rectTop(visibleArea));
    invalidate();
}

void Popup::show() {
    setVisible(true);
    const auto listenersCopy = showListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
}

void Popup::close() {
    auto selfGuard = weak_from_this().lock();
    events.stopReceiving();
    const auto listenersCopy = closeListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
    remove();

    if (auto root = stageToShowOn.getRoot()) {
        for (const auto& actor : root->getChildren()) {
            if (auto* nextPopup = dynamic_cast<Popup*>(actor.get())) {
                nextPopup->show();
                break;
            }
        }
    }
}

void Popup::setVisible(bool visible) {
    gdx::Actor::setVisible(visible);
}

std::shared_ptr<gdx::ClickListener> Popup::getBehindClickListener() {
    return std::make_shared<BehindClickListener>(this);
}

gdx::Cell& Popup::add(std::shared_ptr<gdx::Actor> actor) {
    return topTable_->add(std::move(actor));
}

gdx::Cell& Popup::add() {
    return topTable_->add(std::shared_ptr<gdx::Actor>{});
}

gdx::Cell& Popup::add(const std::string& text) {
    return topTable_->add(text);
}

gdx::Table& Popup::row() {
    return topTable_->row();
}

gdx::Cell& Popup::defaults() {
    return topTable_->defaults();
}

gdx::Cell& Popup::addSeparator(const gdx::Color& color, int colSpan, float height) {
    return components::extensions::addSeparator(*topTable_, color, colSpan, height);
}

void Popup::clear() {
    topTable_->clearChildren();
    topTable_->clearActions();
    topTable_->clearListeners();
    if (bottomTable.get() != topTable_.get()) {
        bottomTable->clearChildren();
        bottomTable->clearActions();
        bottomTable->clearListeners();
    }
    clickBehindToClose = false;
    onCloseCallback = nullptr;
}

gdx::Cell& Popup::addGoodSizedLabel(const std::string& text,
                                    int size,
                                    bool hideIcons,
                                    const gdx::Color& color) {
    auto label = components::extensions::toLabel(text, color, size, gdx::Align::center, hideIcons);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    return add(std::move(label)).width(stageToShowOn.getWidth() / 2.0f);
}

gdx::Cell& Popup::addButton(const std::string& text,
                            const std::optional<components::input::KeyCharAndCode>& key,
                            const std::optional<gdx::TextButton::TextButtonStyle>& style,
                            std::function<void()> action) {
    auto button = components::extensions::toTextButton(text, style);
    components::input::onActivation(*button, std::move(action));
    components::input::keyShortcuts(*button).add(key);
    return bottomTable->add(std::move(button));
}

gdx::Cell& Popup::addButton(const std::string& text, std::function<void()> action) {
    return addButton(text, std::nullopt, std::nullopt, std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text,
                            const components::input::KeyCharAndCode& key,
                            std::function<void()> action) {
    return addButton(text, std::optional<components::input::KeyCharAndCode>(key),
                     std::nullopt, std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text, char key, std::function<void()> action) {
    return addButton(text,
                     std::optional<components::input::KeyCharAndCode>(
                         components::input::KeyCharAndCode(key)),
                     std::nullopt,
                     std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text,
                            char key,
                            const std::optional<gdx::TextButton::TextButtonStyle>& style,
                            std::function<void()> action) {
    return addButton(text,
                     std::optional<components::input::KeyCharAndCode>(
                         components::input::KeyCharAndCode(key)),
                     style,
                     std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text, int key, std::function<void()> action) {
    return addButton(text,
                     std::optional<components::input::KeyCharAndCode>(
                         components::input::KeyCharAndCode(key)),
                     std::nullopt,
                     std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text,
                            int key,
                            const std::optional<gdx::TextButton::TextButtonStyle>& style,
                            std::function<void()> action) {
    return addButton(text,
                     std::optional<components::input::KeyCharAndCode>(
                         components::input::KeyCharAndCode(key)),
                     style,
                     std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text,
                            components::input::KeyboardBinding binding,
                            std::function<void()> action) {
    return addButton(text, binding, std::nullopt, std::move(action));
}

gdx::Cell& Popup::addButton(const std::string& text,
                            components::input::KeyboardBinding binding,
                            const std::optional<gdx::TextButton::TextButtonStyle>& style,
                            std::function<void()> action) {
    auto button = components::extensions::toTextButton(text, style);
    components::input::onActivation(*button, binding, std::move(action));
    return bottomTable->add(std::move(button));
}

gdx::Cell& Popup::addCloseButton(
    const std::string& text,
    const std::optional<components::input::KeyCharAndCode>& additionalKey,
    const std::optional<gdx::TextButton::TextButtonStyle>& style,
    std::function<void()> action) {
    clickBehindToClose = true;
    onCloseCallback = action;
    gdx::Cell& cell = addButton(text, additionalKey, style, [this, action = std::move(action)]() {
        auto selfGuard = weak_from_this().lock();
        close();
        if (action) {
            action();
        }
    });
    if (cell.actor) {
        components::input::keyShortcuts(*cell.actor).add(components::input::KeyCharAndCode::BACK);
    }
    return cell;
}

gdx::Cell& Popup::addCloseButton(const std::string& text,
                                 components::input::KeyboardBinding additionalKey,
                                 std::function<void()> action) {
    return addCloseButton(
        text,
        std::optional<components::input::KeyCharAndCode>(
            components::input::KeyboardBindings::getGlobal(additionalKey)),
        std::nullopt,
        std::move(action));
}

gdx::Cell& Popup::addOKButton(
    const std::string& text,
    const std::optional<components::input::KeyCharAndCode>& additionalKey,
    const std::optional<gdx::TextButton::TextButtonStyle>& style,
    std::function<bool()> validate,
    std::function<void()> action) {
    gdx::Cell& cell = addButton(
        text,
        additionalKey,
        style,
        [this, validate = std::move(validate), action = std::move(action)]() {
            auto selfGuard = weak_from_this().lock();
            if (!validate || validate()) {
                close();
                if (action) {
                    action();
                }
            }
        });
    if (cell.actor) {
        components::input::keyShortcuts(*cell.actor).add(components::input::KeyCharAndCode::RETURN);
    }
    return cell;
}

gdx::Cell& Popup::addOKButton(std::function<void()> action) {
    return addOKButton(Constants::OK, std::nullopt, std::nullopt, nullptr, std::move(action));
}

gdx::Cell& Popup::addOKButton(std::function<bool()> validate, std::function<void()> action) {
    return addOKButton(
        Constants::OK, std::nullopt, std::nullopt, std::move(validate), std::move(action));
}

gdx::Cell& Popup::addOKButton(const std::string& text, std::function<void()> action) {
    return addOKButton(text, std::nullopt, std::nullopt, nullptr, std::move(action));
}

gdx::Cell& Popup::addOKButton(const std::string& text,
                              components::input::KeyboardBinding additionalKey,
                              const std::optional<gdx::TextButton::TextButtonStyle>& style,
                              std::function<void()> action) {
    return addOKButton(
        text,
        std::optional<components::input::KeyCharAndCode>(
            components::input::KeyboardBindings::getGlobal(additionalKey)),
        style,
        nullptr,
        std::move(action));
}

gdx::Cell& Popup::addOKButton(const std::string& text,
                              components::input::KeyboardBinding additionalKey,
                              std::function<void()> action) {
    return addOKButton(text, additionalKey, std::nullopt, std::move(action));
}

void Popup::equalizeLastTwoButtonWidths() {
    const auto& cells = bottomTable->getCells();
    const std::size_t n = cells.size();
    if (n < 2) {
        throw std::logic_error("equalizeLastTwoButtonWidths requires at least two cells");
    }
    gdx::Cell* cell1 = cells[n - 2].get();
    gdx::Cell* cell2 = cells[n - 1].get();
    auto* btn1 = (cell1 && cell1->actor) ? dynamic_cast<gdx::Button*>(cell1->actor.get()) : nullptr;
    auto* btn2 = (cell2 && cell2->actor) ? dynamic_cast<gdx::Button*>(cell2->actor.get()) : nullptr;
    if (btn1 == nullptr || btn2 == nullptr) {
        throw std::logic_error("equalizeLastTwoButtonWidths requires the last two cells to be Buttons");
    }
    const float w1 = btn1->getWidth();
    const float w2 = btn2->getWidth();
    cell1->minWidth(w2);
    cell2->minWidth(w1);
}

void Popup::reuseWith(const std::string& newText, bool withCloseButton) {
    clear();
    addGoodSizedLabel(newText);
    if (withCloseButton) {
        addCloseButton();
    }
}

gdx::Actor* Popup::getKeyboardFocus() const {
    return stageToShowOn.getKeyboardFocus();
}

void Popup::setKeyboardFocus(gdx::Actor* value) {
    stageToShowOn.setKeyboardFocus(value);
    if (stageToShowOn.getKeyboardFocus() == value && value != nullptr) {
        if (auto* textField = dynamic_cast<components::widgets::TextFieldWithFixes*>(value)) {
            textField->selectAll();
        }
    }
}

gdx::ScrollPane* Popup::getScrollPane() const {
    return dynamic_cast<gdx::ScrollPane*>(topTable_->getParent());
}

Popup& Popup::pad(float value) {
    padTop_ = padLeft_ = padBottom_ = padRight_ = value;
    gdx::Table::pad(value);
    return *this;
}

Popup& Popup::pad(float top, float left, float bottom, float right) {
    padTop_ = top;
    padLeft_ = left;
    padBottom_ = bottom;
    padRight_ = right;
    gdx::Table::pad(padTop_, padLeft_, padBottom_, padRight_);
    return *this;
}

Popup& Popup::padLeft(float value) {
    padLeft_ = value;
    gdx::Table::pad(padTop_, padLeft_, padBottom_, padRight_);
    return *this;
}

Popup& Popup::padRight(float value) {
    padRight_ = value;
    gdx::Table::pad(padTop_, padLeft_, padBottom_, padRight_);
    return *this;
}

Popup& Popup::padTop(float value) {
    padTop_ = value;
    gdx::Table::pad(padTop_, padLeft_, padBottom_, padRight_);
    return *this;
}

Popup& Popup::padBottom(float value) {
    padBottom_ = value;
    gdx::Table::pad(padTop_, padLeft_, padBottom_, padRight_);
    return *this;
}

std::vector<Popup*> popups(const gdx::Stage& stage) {
    std::vector<Popup*> result;
    if (auto root = stage.getRoot()) {
        for (const auto& actor : root->getChildren()) {
            if (auto* popup = dynamic_cast<Popup*>(actor.get())) {
                result.push_back(popup);
            }
        }
    }
    return result;
}

std::vector<Popup*> popups(screens::basescreen::BaseScreen& screen) {
    return popups(Popup::resolveStage(screen));
}

Popup* activePopup(const gdx::Stage& stage) {
    Popup* active = nullptr;
    for (Popup* popup : popups(stage)) {
        if (popup != nullptr && popup->isVisible()) {
            active = popup;
        }
    }
    return active;
}

Popup* activePopup(screens::basescreen::BaseScreen& screen) {
    return activePopup(Popup::resolveStage(screen));
}

bool hasOpenPopups(const gdx::Stage& stage) {
    if (auto root = stage.getRoot()) {
        for (const auto& actor : root->getChildren()) {
            if (auto* popup = dynamic_cast<Popup*>(actor.get())) {
                if (popup->isVisible()) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool hasOpenPopups(screens::basescreen::BaseScreen& screen) {
    return hasOpenPopups(Popup::resolveStage(screen));
}

void closeAllPopups(gdx::Stage& stage) {
    const std::vector<Popup*> all = popups(stage);
    for (Popup* popup : all) {
        if (popup != nullptr) {
            popup->close();
        }
    }
}

void closeAllPopups(screens::basescreen::BaseScreen& screen) {
    closeAllPopups(Popup::resolveStage(screen));
}

} // namespace unciv::ui::popups
