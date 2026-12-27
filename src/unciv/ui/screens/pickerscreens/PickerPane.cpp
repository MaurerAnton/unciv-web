#include "unciv/ui/screens/pickerscreens/PickerPane.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

// ============================================================================
// PickerVerticalGroup
// ============================================================================

PickerVerticalGroup& PickerVerticalGroup::space(float spacing) {
    space_ = spacing;
    invalidateHierarchy();
    return *this;
}

PickerVerticalGroup& PickerVerticalGroup::pad(float padding) {
    padTop_ = padding;
    padBottom_ = padding;
    padLeft_ = padding;
    padRight_ = padding;
    invalidateHierarchy();
    return *this;
}

PickerVerticalGroup& PickerVerticalGroup::left() {
    align_ = (align_ | gdx::Align::left) & ~gdx::Align::right;
    invalidate();
    return *this;
}

PickerVerticalGroup& PickerVerticalGroup::right() {
    align_ = (align_ | gdx::Align::right) & ~gdx::Align::left;
    invalidate();
    return *this;
}

PickerVerticalGroup& PickerVerticalGroup::center() {
    align_ = gdx::Align::center;
    invalidate();
    return *this;
}

PickerVerticalGroup& PickerVerticalGroup::fill() {
    fill_ = true;
    invalidate();
    return *this;
}

float PickerVerticalGroup::getPrefWidth() const {
    float maxChildWidth = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        maxChildWidth = std::max(maxChildWidth, child->getPrefWidth());
    }
    return maxChildWidth + padLeft_ + padRight_;
}

float PickerVerticalGroup::getPrefHeight() const {
    float totalHeight = padTop_ + padBottom_;
    bool first = true;
    for (const auto& child : children_) {
        if (!child) continue;
        if (!first) {
            totalHeight += space_;
        }
        first = false;
        totalHeight += child->getPrefHeight();
    }
    return totalHeight;
}

void PickerVerticalGroup::layout() {
    const float groupWidth = std::max(getWidth(), getPrefWidth());
    const float groupHeight = std::max(getHeight(), getPrefHeight());
    const float innerWidth = std::max(0.0f, groupWidth - padLeft_ - padRight_);

    // LibGDX VerticalGroup stacks children from top to bottom.
    float curY = groupHeight - padTop_;
    bool first = true;
    for (const auto& child : children_) {
        if (!child) continue;
        if (!first) {
            curY -= space_;
        }
        first = false;

        const float childHeight = child->getPrefHeight();
        const float childWidth = fill_ ? innerWidth : child->getPrefWidth();
        float childX = padLeft_;
        if ((align_ & gdx::Align::right) != 0) {
            childX = padLeft_ + (innerWidth - childWidth);
        } else if ((align_ & gdx::Align::left) == 0) {
            childX = padLeft_ + (innerWidth - childWidth) * 0.5f;
        }
        curY -= childHeight;
        child->setBounds(childX, curY, childWidth, childHeight);
        child->validate();
    }
}

// ============================================================================
// PickerSplitPane
// ============================================================================

PickerSplitPane::PickerSplitPane(std::shared_ptr<gdx::Actor> firstWidget,
                                 std::shared_ptr<gdx::Actor> secondWidget,
                                 bool vertical,
                                 const gdx::Skin* skin)
    : firstWidget_(std::move(firstWidget)),
      secondWidget_(std::move(secondWidget)),
      vertical_(vertical) {
    if (skin != nullptr) {
        const auto it = skin->drawables.find("Rectangle");
        if (it != skin->drawables.end()) {
            handleDrawable_ = it->second;
        }
    }
    setTransform(false);
    if (firstWidget_) {
        addActor(firstWidget_);
    }
    if (secondWidget_) {
        addActor(secondWidget_);
    }
    invalidateHierarchy();
}

void PickerSplitPane::setSplitAmount(float value) {
    splitAmount_ = std::clamp(value, 0.0f, 1.0f);
    invalidate();
}

void PickerSplitPane::setFirstWidget(std::shared_ptr<gdx::Actor> widget) {
    if (firstWidget_) {
        removeActor(firstWidget_.get());
    }
    firstWidget_ = std::move(widget);
    if (firstWidget_) {
        addActor(firstWidget_);
    }
    invalidateHierarchy();
}

void PickerSplitPane::setSecondWidget(std::shared_ptr<gdx::Actor> widget) {
    if (secondWidget_) {
        removeActor(secondWidget_.get());
    }
    secondWidget_ = std::move(widget);
    if (secondWidget_) {
        addActor(secondWidget_);
    }
    invalidateHierarchy();
}

float PickerSplitPane::getHandleSize() const {
    if (handleDrawable_) {
        const float raw = vertical_ ? handleDrawable_->getMinHeight()
                                    : handleDrawable_->getMinWidth();
        if (raw > 0.0f) {
            return raw;
        }
    }
    return kDefaultHandleSize;
}

float PickerSplitPane::getPrefWidth() const {
    const float w1 = firstWidget_ ? firstWidget_->getPrefWidth() : 0.0f;
    const float w2 = secondWidget_ ? secondWidget_->getPrefWidth() : 0.0f;
    if (vertical_) {
        return std::max(w1, w2);
    }
    return w1 + w2 + getHandleSize();
}

float PickerSplitPane::getPrefHeight() const {
    const float h1 = firstWidget_ ? firstWidget_->getPrefHeight() : 0.0f;
    const float h2 = secondWidget_ ? secondWidget_->getPrefHeight() : 0.0f;
    if (vertical_) {
        return h1 + h2 + getHandleSize();
    }
    return std::max(h1, h2);
}

void PickerSplitPane::layout() {
    const float handleSize = getHandleSize();
    if (vertical_) {
        const float available = std::max(0.0f, getHeight() - handleSize);
        const float firstHeight = std::max(0.0f, available * splitAmount_);
        const float secondHeight = std::max(0.0f, available - firstHeight);
        // LibGDX places the second widget at the bottom of a vertical SplitPane.
        if (secondWidget_) {
            secondWidget_->setBounds(0.0f, 0.0f, getWidth(), secondHeight);
            secondWidget_->validate();
        }
        if (firstWidget_) {
            firstWidget_->setBounds(0.0f, secondHeight + handleSize, getWidth(), firstHeight);
            firstWidget_->validate();
        }
    } else {
        const float available = std::max(0.0f, getWidth() - handleSize);
        const float firstWidth = std::max(0.0f, available * splitAmount_);
        const float secondWidth = std::max(0.0f, available - firstWidth);
        if (firstWidget_) {
            firstWidget_->setBounds(0.0f, 0.0f, firstWidth, getHeight());
            firstWidget_->validate();
        }
        if (secondWidget_) {
            secondWidget_->setBounds(firstWidth + handleSize, 0.0f, secondWidth, getHeight());
            secondWidget_->validate();
        }
    }
}

void PickerSplitPane::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::WidgetGroup::draw(batch, parentAlpha);
    if (!handleDrawable_ || !isVisible()) {
        return;
    }
    const float handleSize = getHandleSize();
    if (vertical_) {
        const float available = std::max(0.0f, getHeight() - handleSize);
        const float secondHeight = std::max(0.0f, available - available * splitAmount_);
        handleDrawable_->draw(batch, getX(), getY() + secondHeight, getWidth(), handleSize);
    } else {
        const float available = std::max(0.0f, getWidth() - handleSize);
        const float firstWidth = std::max(0.0f, available * splitAmount_);
        handleDrawable_->draw(batch, getX() + firstWidth, getY(), handleSize, getHeight());
    }
}

// ============================================================================
// PickerPane::DescriptionLabel
// ============================================================================

PickerPane::DescriptionLabel::DescriptionLabel(PickerPane* owner)
    : gdx::Label("", basescreen::BaseScreen::defaultLabelStyle), owner_(owner) {}

void PickerPane::DescriptionLabel::setText(const std::string& newText) {
    gdx::Label::setText(newText);
    if (owner_ == nullptr || !owner_->descriptionScroll) {
        return;
    }
    owner_->descriptionScroll->validate();
    const float targetScrollY = std::clamp(
        getPrefHeight() + 10.0f - owner_->descriptionScroll->getHeight(), 0.0f, 8.0f);
    owner_->descriptionScroll->setScrollY(targetScrollY);
    owner_->descriptionScroll->updateVisualScroll();
}

// ============================================================================
// PickerPane
// ============================================================================

PickerPane::PickerPane(bool disableScroll)
    : closeButton(components::extensions::toTextButton(Constants::close)),
      descriptionLabel(std::make_shared<DescriptionLabel>(this)),
      rightSideGroup(std::make_shared<VerticalGroup>()),
      rightSideButton(components::extensions::toTextButton("")),
      topTable(std::make_shared<gdx::Table>()),
      bottomTable(std::make_shared<gdx::Table>()),
      scrollPane(std::make_shared<components::widgets::AutoScrollPane>(topTable)),
      splitPane(std::make_shared<SplitPane>(
          scrollPane, bottomTable, true, &basescreen::BaseScreen::getSkin())) {
    bottomTable->add(closeButton).pad(10.0f);

    descriptionLabel->setWrap(true);
    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>(
        std::move(descriptionWithPad), basescreen::BaseScreen::getSkin());
    bottomTable->add(descriptionScroll).grow();

    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    bottomTable->add(rightSideGroup).pad(10.0f).right();

    scrollPane->setScrollingDisabled(disableScroll, disableScroll); // lock scrollPane
    if (disableScroll) {
        scrollPane->clearListeners(); // remove focus capture of AutoScrollPane too
    }
    add(splitPane).expand().fill();
}

void PickerPane::layout() {
    gdx::Table::layout();
    bottomTable->setHeight(std::min(bottomTable->getHeight(), maxBottomTableHeight_));
    const float combinedHeight = scrollPane->getHeight() + bottomTable->getHeight();
    const float ratio = combinedHeight > 0.0f
        ? (scrollPane->getHeight() / combinedHeight)
        : screenSplit_;
    splitPane->setSplitAmount(std::max(ratio, screenSplit_));
    splitPane->validate();
}

void PickerPane::setRightSideButtonEnabled(bool enabled) {
    components::extensions::setEnabled(*rightSideButton, enabled);
}

void PickerPane::pick(const std::string& rightButtonText) {
    if (GUI::isMyTurn()) {
        components::extensions::enable(*rightSideButton);
    }
    rightSideButton->setText(rightButtonText);
}

std::shared_ptr<images::IconTextButton> PickerPane::getPickerOptionButton(
    std::shared_ptr<gdx::Actor> icon,
    const std::string& label) {
    auto button = std::make_shared<images::IconTextButton>(label, std::move(icon));
    if (button->iconCell != nullptr) {
        button->iconCell->size(pickerOptionIconSize).pad(10.0f);
    }
    if (button->labelCell != nullptr) {
        button->labelCell->pad(10.0f);
    }
    return button;
}

} // namespace unciv::ui::screens::pickerscreens
