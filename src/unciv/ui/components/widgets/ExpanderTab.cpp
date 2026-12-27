#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& expanderTabStateMutex() {
    static std::mutex mtx;
    return mtx;
}

ExpanderTab::RuntimeHooks& expanderTabHooksSlot() {
    static ExpanderTab::RuntimeHooks hooks;
    return hooks;
}

std::unordered_map<std::string, bool>& persistedStatesSlot() {
    static std::unordered_map<std::string, bool> states;
    return states;
}

ExpanderTab::RuntimeHooks currentExpanderTabHooks() {
    std::lock_guard<std::mutex> lock(expanderTabStateMutex());
    return expanderTabHooksSlot();
}

} // namespace

// Mirrors LibGDX FloatAction(start = 90f, end = 0f, duration = 0.2f, Interpolation.linear) with isReverse.
class ExpanderTab::ArrowFloatAction : public gdx::Action {
public:
    ArrowFloatAction(ExpanderTab& owner,
                     float startVal,
                     float endVal,
                     float duration,
                     const gdx::Interpolation& interpolation,
                     bool reverse)
        : owner_(owner),
          start_(startVal),
          end_(endVal),
          duration_(duration),
          interpolation_(interpolation),
          reverse_(reverse) {}

    bool act(float delta) override {
        if (complete_) {
            return true;
        }
        time_ += delta;
        complete_ = (time_ >= duration_);
        float percent = 1.0f;
        if (!complete_ && duration_ > 0.0f) {
            percent = interpolation_.apply(time_ / duration_);
        }
        if (reverse_) {
            percent = 1.0f - percent;
        }
        value_ = start_ + (end_ - start_) * percent;
        if (owner_.headerIcon) {
            owner_.headerIcon->setRotation(value_);
        }
        if (complete_) {
            owner_.contentWrapper_->clearChildren();
            if (owner_.isOpen_) {
                owner_.contentWrapper_->add(owner_.innerTable);
            }
            if (owner_.onChange_) {
                owner_.onChange_();
            }
        }
        return complete_;
    }

private:
    ExpanderTab& owner_;
    float start_ = 90.0f;
    float end_ = 0.0f;
    float duration_ = 0.2f;
    float time_ = 0.0f;
    float value_ = 90.0f;
    gdx::Interpolation interpolation_;
    bool reverse_ = false;
    bool complete_ = false;
};

void ExpanderTab::HeaderTable::setWidth(float w) {
    const bool changed = (getWidth() != w);
    gdx::Table::setWidth(w);
    if (changed) {
        sizeChanged();
    }
}

void ExpanderTab::HeaderTable::setHeight(float h) {
    const bool changed = (getHeight() != h);
    gdx::Table::setHeight(h);
    if (changed) {
        sizeChanged();
    }
}

void ExpanderTab::HeaderTable::setSize(float w, float h) {
    const bool changed = (getWidth() != w || getHeight() != h);
    gdx::Table::setSize(w, h);
    if (changed) {
        sizeChanged();
    }
}

void ExpanderTab::HeaderTable::setBounds(float x, float y, float w, float h) {
    const bool changed = (getWidth() != w || getHeight() != h);
    gdx::Table::setBounds(x, y, w, h);
    if (changed) {
        sizeChanged();
    }
}

void ExpanderTab::HeaderTable::sizeChanged() {
    owner_.positionToggleHitArea();
}

ExpanderTab::ToggleClickableCircle::ToggleClickableCircle(float size) {
    setTouchable(gdx::Touchable::enabled);
    setTransform(false);
    setSize(size, size);
}

void ExpanderTab::ToggleClickableCircle::setWidth(float w) {
    gdx::Group::setWidth(w);
    updateMetrics();
}

void ExpanderTab::ToggleClickableCircle::setHeight(float h) {
    gdx::Group::setHeight(h);
    updateMetrics();
}

void ExpanderTab::ToggleClickableCircle::setSize(float w, float h) {
    gdx::Group::setSize(w, h);
    updateMetrics();
}

void ExpanderTab::ToggleClickableCircle::setBounds(float x, float y, float w, float h) {
    gdx::Group::setBounds(x, y, w, h);
    updateMetrics();
}

void ExpanderTab::ToggleClickableCircle::updateMetrics() {
    center_.set(getWidth() * 0.5f, getHeight() * 0.5f);
    const float radiusDiameter = std::max(getHeight(), getWidth());
    maxDst2_ = radiusDiameter * radiusDiameter * 0.25f;
}

gdx::Actor* ExpanderTab::ToggleClickableCircle::hit(float x, float y, bool touchable) {
    if (touchable && getTouchable() != gdx::Touchable::enabled) {
        return nullptr;
    }
    if (!isVisible()) {
        return nullptr;
    }
    return center_.dst2(x, y) < maxDst2_ ? this : nullptr;
}

const gdx::Color& ExpanderTab::arrowColor() {
    static const gdx::Color kColor(1.0f, 0.96f, 0.75f, 1.0f);
    return kColor;
}

std::optional<bool> ExpanderTab::wasOpen(const std::string& persistenceID) {
    std::lock_guard<std::mutex> lock(expanderTabStateMutex());
    const auto& states = persistedStatesSlot();
    const auto it = states.find(persistenceID);
    if (it == states.end()) {
        return std::nullopt;
    }
    return it->second;
}

void ExpanderTab::clearPersistedStates() {
    std::lock_guard<std::mutex> lock(expanderTabStateMutex());
    persistedStatesSlot().clear();
}

void ExpanderTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(expanderTabStateMutex());
    expanderTabHooksSlot() = std::move(hooks);
}

ExpanderTab::RuntimeHooks ExpanderTab::getRuntimeHooks() {
    return currentExpanderTabHooks();
}

void ExpanderTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(expanderTabStateMutex());
    expanderTabHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& ExpanderTab::resolveSkinStrings() {
    const RuntimeHooks hooks = currentExpanderTabHooks();
    if (hooks.getSkinStrings) {
        if (const auto* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    static const models::skins::SkinStrings fallbackSkinStrings;
    return fallbackSkinStrings;
}

std::shared_ptr<gdx::Image> ExpanderTab::resolveImage(const std::string& path) {
    const RuntimeHooks hooks = currentExpanderTabHooks();
    if (hooks.getImage) {
        if (auto img = hooks.getImage(path)) {
            return img;
        }
    }
    auto fallback = std::make_shared<gdx::Image>();
    fallback->setName(path);
    return fallback;
}

std::shared_ptr<gdx::Label> ExpanderTab::resolveLabel(const std::string& text,
                                                      int fontSize,
                                                      bool hideIcons) {
    const RuntimeHooks hooks = currentExpanderTabHooks();
    if (hooks.createLabel) {
        if (auto lbl = hooks.createLabel(text, fontSize, hideIcons)) {
            return lbl;
        }
    }
    auto lbl = std::make_shared<gdx::Label>(models::translations::tr(text, hideIcons));
    if (fontSize != Constants::defaultFontSize) {
        lbl->setFontScale(static_cast<float>(fontSize) / 100.0f);
    }
    return lbl;
}

ExpanderTab::ExpanderTab(Config config)
    : title(std::move(config.title)),
      header(std::make_shared<HeaderTable>(*this)),
      headerContent(std::make_shared<gdx::Table>()),
      headerIcon(resolveImage(kArrowImage)),
      innerTable(std::make_shared<gdx::Table>()),
      persistenceID_(std::move(config.persistenceID)),
      onChange_(std::move(config.onChange)),
      headerLabel_(resolveLabel(title, config.fontSize, true)),
      contentWrapper_(std::make_shared<gdx::Table>()) {
    if (persistenceID_.has_value()) {
        const auto saved = wasOpen(*persistenceID_);
        isOpen_ = saved.has_value() ? *saved : config.startsOutOpened;
    } else {
        isOpen_ = config.startsOutOpened;
    }

    const float effectiveTopPad = config.topPad.value_or(config.defaultPad);
    header->defaults().pad(config.headerPad);
    if (config.expanderHeight > 0.0f) {
        header->defaults().height(config.expanderHeight);
    }
    headerIcon->setSize(kArrowSize, kArrowSize);
    headerIcon->setOrigin(gdx::Align::center);
    headerIcon->setRotation(0.0f);
    headerIcon->setColor(arrowColor());

    const auto& skinStrings = resolveSkinStrings();
    header->setBackground(skinStrings.getUiBackground(
        "General/ExpanderTab", std::nullopt, skinStrings.skinConfig.baseColor));

    if (config.icon) {
        header->add(config.icon);
    }
    header->add(headerLabel_);
    header->add(headerContent).growX();
    header->add(headerIcon).size(kArrowSize).align(gdx::Align::center);
    header->setTouchable(gdx::Touchable::enabled);

    const RuntimeHooks hooks = currentExpanderTabHooks();
    if (hooks.bindOnActivation) {
        hooks.bindOnActivation(*header, [this]() { toggle(); });
    } else {
        fallbackHeaderClickListener_ = std::make_shared<gdx::ClickListener>([this]() { toggle(); });
        header->addListener(fallbackHeaderClickListener_);
    }

    if (!config.toggleKeyName.empty() && config.toggleKeyName != "None" &&
        hooks.addToggleKeyShortcut) {
        hooks.addToggleKeyShortcut(*header, config.toggleKeyName);
    }

    if (config.expanderWidth != 0.0f) {
        defaults().minWidth(config.expanderWidth);
    }
    defaults().growX();
    contentWrapper_->defaults().growX().pad(
        effectiveTopPad, config.defaultPad, config.defaultPad, config.defaultPad);
    innerTable->defaults().growX();

    gdx::Cell& headerCell = add(header).fill().row();
    add(contentWrapper_);
    contentWrapper_->add(innerTable); // update() will revert this if closed
    if (config.initContent) {
        config.initContent(*innerTable);
    }
    if (config.expanderWidth == 0.0f) {
        // Measure content width incl. pad, set header to same width
        contentWrapper_->pack();
        headerCell.minWidth(contentWrapper_->getWidth());
    }
    update(/*noAnimation=*/true);
}

ExpanderTab::ExpanderTab(std::string titleValue,
                         int fontSize,
                         std::shared_ptr<gdx::Actor> icon,
                         bool startsOutOpened,
                         float defaultPad,
                         std::optional<float> topPad,
                         float headerPad,
                         float expanderWidth,
                         float expanderHeight,
                         std::optional<std::string> persistenceID,
                         std::string toggleKeyName,
                         std::function<void()> onChange,
                         std::function<void(gdx::Table&)> initContent)
    : ExpanderTab(Config{
          std::move(titleValue),
          fontSize,
          std::move(icon),
          startsOutOpened,
          defaultPad,
          topPad,
          headerPad,
          expanderWidth,
          expanderHeight,
          std::move(persistenceID),
          std::move(toggleKeyName),
          std::move(onChange),
          std::move(initContent),
      }) {}

void ExpanderTab::setOpen(bool value) {
    if (value == isOpen_) {
        return;
    }
    isOpen_ = value;
    update(/*noAnimation=*/false);
}

bool ExpanderTab::isHeaderIconVisible() const {
    return headerIcon ? headerIcon->isVisible() : false;
}

void ExpanderTab::setHeaderIconVisible(bool visible) {
    if (headerIcon) {
        headerIcon->setVisible(visible);
    }
}

void ExpanderTab::update(bool noAnimation) {
    if (persistenceID_.has_value()) {
        std::lock_guard<std::mutex> lock(expanderTabStateMutex());
        persistedStatesSlot()[*persistenceID_] = isOpen_;
    }

    const bool continuousRendering =
        UncivGame::isCurrentInitialized() && UncivGame::current().settings.continuousRendering;
    if (noAnimation || !continuousRendering) {
        contentWrapper_->clearChildren();
        if (isOpen_) {
            contentWrapper_->add(innerTable);
        }
        if (headerIcon) {
            headerIcon->setRotation(isOpen_ ? 90.0f : 0.0f);
        }
        if (!noAnimation && onChange_) {
            onChange_();
        }
        return;
    }

    addAction(std::make_shared<ArrowFloatAction>(
        *this, 90.0f, 0.0f, kAnimationDuration, gdx::Interpolation::linear, isOpen_));
}

void ExpanderTab::toggle() {
    setOpen(!isOpen_);

    // In the common case where the expander is hosted in a Table within a ScrollPane,
    // try scrolling our header so it is visible (when toggled by keyboard).
    gdx::Group* parentGroup = getParent();
    if (auto* parentTable = dynamic_cast<gdx::Table*>(parentGroup)) {
        if (auto* scrollPane = dynamic_cast<gdx::ScrollPane*>(parentTable->getParent())) {
            tryAutoScroll(*scrollPane);
            return;
        }
    }
    // Also handle Actor.addBorder wrapping this expander in a single-cell padded border Table.
    if (testForBorderedTable()) {
        gdx::Group* grandParent = parentGroup->getParent();
        if (auto* scrollPane = dynamic_cast<gdx::ScrollPane*>(grandParent->getParent())) {
            tryAutoScroll(*scrollPane);
        }
    }
}

bool ExpanderTab::testForBorderedTable() const {
    gdx::Group* parentGroup = getParent();
    if (dynamic_cast<gdx::Table*>(parentGroup) == nullptr) {
        return false;
    }
    auto* borderTable = dynamic_cast<gdx::Table*>(parentGroup->getParent());
    if (borderTable == nullptr) {
        return false;
    }
    if (dynamic_cast<gdx::ScrollPane*>(borderTable->getParent()) == nullptr) {
        return false;
    }
    if (borderTable->getCells().size() != 1 || borderTable->getBackground() == nullptr) {
        return false;
    }
    // In upstream LibGDX: borderTable.padTop == 2f. `gdx::Table` keeps padTop_ private,
    // so check vertical padding difference between prefHeight and inner cell height (~4f = 2f top + 2f bottom).
    const auto& onlyCell = borderTable->getCells().front();
    const float childPrefH =
        onlyCell && onlyCell->actor ? onlyCell->actor->getPrefHeight() : 0.0f;
    const float verticalPad = borderTable->getPrefHeight() - childPrefH;
    return std::fabs(verticalPad - 4.0f) <= 0.01f;
}

void ExpanderTab::tryAutoScroll(gdx::ScrollPane& scrollPane) {
    if (const auto* autoPane = dynamic_cast<const AutoScrollPane*>(&scrollPane)) {
        if (autoPane->isScrollingDisabledY()) {
            return;
        }
    }
    const float heightToShow = header->getHeight();
    const gdx::Group* parentGroup = getParent();
    const float parentOffsetY =
        (scrollPane.getActor().get() == parentGroup || parentGroup == nullptr)
            ? 0.0f
            : parentGroup->getY();
    const float yToShow = getY() + getHeight() - heightToShow + parentOffsetY;
    scrollPane.scrollTo(0.0f, yToShow, header->getWidth(), heightToShow);
}

void ExpanderTab::setText(const std::string& text) {
    if (headerLabel_) {
        headerLabel_->setText(text);
    }
}

void ExpanderTab::toggleOnIconOnly() {
    if (toggleHitArea_ != nullptr) {
        throw std::logic_error("You can only call Expander.toggleOnIconOnly once");
    }

    const RuntimeHooks hooks = currentExpanderTabHooks();
    if (hooks.clearTapActivationActions) {
        hooks.clearTapActivationActions(*header);
    }
    if (fallbackHeaderClickListener_) {
        header->removeListener(fallbackHeaderClickListener_);
        fallbackHeaderClickListener_.reset();
    }

    toggleHitArea_ = std::make_shared<ToggleClickableCircle>(header->getHeight());
    if (hooks.bindOnActivation) {
        hooks.bindOnActivation(*toggleHitArea_, [this]() { toggle(); });
    } else {
        toggleHitArea_->addListener(std::make_shared<gdx::ClickListener>([this]() { toggle(); }));
    }
    header->addActor(toggleHitArea_);
    positionToggleHitArea();
}

void ExpanderTab::positionToggleHitArea() {
    if (!toggleHitArea_) {
        return;
    }
    const float headerH = header->getHeight();
    toggleHitArea_->setSize(headerH, headerH);
    toggleHitArea_->setPosition(header->getWidth(), headerH, gdx::Align::topRight);
}

gdx::Cell& ExpanderTab::resetFixedSize(gdx::Cell& cell) {
    // Mirrors resetting min/pref/max width and height back to actor-derived Value defaults.
    cell.minHeight_.reset();
    cell.height_.reset();
    cell.maxHeight_.reset();
    cell.minWidth_.reset();
    cell.width_.reset();
    cell.maxWidth_.reset();
    return cell;
}

void ExpanderTab::setDynamicHeaderSize() {
    const auto& headerCells = header->getCells();
    if (headerCells.size() > 0 && headerCells[0] != nullptr) {
        resetFixedSize(*headerCells[0]).center();
    }
    if (headerCells.size() > 1 && headerCells[1] != nullptr) {
        resetFixedSize(*headerCells[1]).center();
    }
}

} // namespace unciv::ui::components::widgets
