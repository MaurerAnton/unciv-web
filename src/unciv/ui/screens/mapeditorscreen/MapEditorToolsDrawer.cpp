#include "unciv/ui/screens/mapeditorscreen/MapEditorToolsDrawer.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Math.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/mapeditorscreen/EditorMapHolder.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorMainTabs.hpp"

#include <cmath>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

class CenteredArrowContainer : public gdx::Container {
public:
    CenteredArrowContainer(std::shared_ptr<gdx::Actor> actor, float size)
        : gdx::Container(std::move(actor)), iconSize_(size) {
        setSize(size, size);
        setOrigin(gdx::Align::center);
    }

    float getPrefWidth() const override { return iconSize_; }
    float getPrefHeight() const override { return iconSize_; }

    void layout() override {
        const auto child = getActor();
        if (!child) return;
        const float cw = child->getWidth() > 0.0f ? child->getWidth() : iconSize_;
        const float ch = child->getHeight() > 0.0f ? child->getHeight() : iconSize_;
        child->setBounds((getWidth() - cw) * 0.5f, (getHeight() - ch) * 0.5f, cw, ch);
        child->validate();
    }

private:
    float iconSize_ = 10.0f;
};

} // namespace

// ============================================================================
// SplitAmountAction
// ============================================================================

MapEditorToolsDrawer::SplitAmountAction::SplitAmountAction(MapEditorToolsDrawer& drawer,
                                                           float endAmount)
    : components::widgets::ZoomableScrollPane::FloatAction(
          drawer.getSplitAmount(), endAmount, MapEditorToolsDrawer::animationDuration),
      drawer_(drawer) {}

bool MapEditorToolsDrawer::SplitAmountAction::act(float delta) {
    const bool result = components::widgets::ZoomableScrollPane::FloatAction::act(delta);
    drawer_.setSplitAmount(getValue());
    return result;
}

// ============================================================================
// DrawerDragListener
// ============================================================================

bool MapEditorToolsDrawer::DrawerDragListener::touchDown(gdx::InputEvent& event,
                                                         float x,
                                                         float y,
                                                         int pointer,
                                                         int button) {
    (void)event;
    (void)y;
    if (draggingPointer_ != -1) {
        return false;
    }
    if (pointer == 0 && button != 0) {
        return false;
    }
    if (x < drawer_.getX() || x > drawer_.getX() + drawer_.handleWidth_) {
        return false;
    }
    if (drawer_.mapHolder_ != nullptr) {
        drawer_.mapHolder_->killListeners();
    }
    draggingPointer_ = pointer;
    lastX_ = x;
    handleX_ = drawer_.getX();
    oldSplitAmount_ = drawer_.splitAmount_;
    return true;
}

void MapEditorToolsDrawer::DrawerDragListener::touchUp(gdx::InputEvent& event,
                                                       float x,
                                                       float y,
                                                       int pointer,
                                                       int button) {
    (void)event;
    (void)x;
    (void)y;
    (void)button;
    if (pointer != draggingPointer_) {
        return;
    }
    if (drawer_.mapHolder_ != nullptr) {
        drawer_.mapHolder_->resurrectListeners();
    }
    draggingPointer_ = -1;
    if (oldSplitAmount_ < 0.0f) {
        return;
    }
    const float target = drawer_.splitAmount_ > 0.5f ? 0.0f : 1.0f;
    drawer_.addAction(std::make_shared<SplitAmountAction>(drawer_, target));
}

void MapEditorToolsDrawer::DrawerDragListener::touchDragged(gdx::InputEvent& event,
                                                            float x,
                                                            float y,
                                                            int pointer) {
    (void)event;
    (void)y;
    if (pointer != draggingPointer_) {
        return;
    }
    const float delta = x - lastX_;
    lastX_ = x;
    handleX_ += delta;
    drawer_.setSplitAmount(drawer_.xToSplitAmount(handleX_));
    if (oldSplitAmount_ >= 0.0f &&
        std::fabs(oldSplitAmount_ - drawer_.splitAmount_) >= MapEditorToolsDrawer::clickEpsilon) {
        oldSplitAmount_ = -1.0f;
    }
}

// ============================================================================
// MapEditorToolsDrawer
// ============================================================================

std::shared_ptr<MapEditorToolsDrawer> MapEditorToolsDrawer::create(
    std::shared_ptr<MapEditorMainTabs> tabs,
    gdx::Stage& initStage,
    EditorMapHolder& mapHolder) {
    auto drawer = std::make_shared<MapEditorToolsDrawer>(std::move(tabs), initStage, mapHolder);
    drawer->attachToStage(initStage);
    return drawer;
}

MapEditorToolsDrawer::MapEditorToolsDrawer(std::shared_ptr<MapEditorMainTabs> tabs,
                                           gdx::Stage& initStage,
                                           EditorMapHolder& mapHolder)
    : mapHolder_(&mapHolder),
      handleWidth_(gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop ? 10.0f : 25.0f),
      arrowSize_(gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop ? 10.0f : 20.0f),
      arrowIcon_(images::ImageGetter::getImage(arrowImage)) {
    setTouchable(gdx::Touchable::childrenOnly);

    arrowIcon_->setSize(arrowSize_, arrowSize_);
    arrowIcon_->setOrigin(gdx::Align::center);
    arrowIcon_->setRotation(180.0f);

    auto arrowWrapper = std::make_shared<CenteredArrowContainer>(arrowIcon_, arrowSize_);

    gdx::Color tintColor = gdx::Color::WHITE;
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkin) {
        if (const gdx::Skin* skinPtr = extHooks.getSkin()) {
            tintColor = skinPtr->getColor("color");
        }
    }

    models::skins::SkinStrings localSkinStrings;
    const models::skins::SkinStrings* skinStringsPtr = &localSkinStrings;
    if (extHooks.getSkinStrings) {
        if (const models::skins::SkinStrings* hookedStrings = extHooks.getSkinStrings()) {
            skinStringsPtr = hookedStrings;
        }
    }

    add(std::move(arrowWrapper)).align(gdx::Align::center).width(handleWidth_).fillY();
    setBackground(skinStringsPtr->getUiBackground(
        "MapEditor/MapEditorToolsDrawer/Handle", std::nullopt, tintColor));

    add(std::move(tabs)).height(initStage.getHeight()).fill().top();
    pack();
    setPosition(initStage.getWidth(), 0.0f, gdx::Align::bottomRight);
}

void MapEditorToolsDrawer::attachToStage(gdx::Stage& initStage) {
    if (attachedToStage_) {
        return;
    }
    attachedToStage_ = true;
    initStage.addActor(shared_from_this());
    stageListener_ = std::make_shared<DrawerDragListener>(*this);
    if (const auto root = initStage.getRoot()) {
        root->addListener(stageListener_);
    }
}

void MapEditorToolsDrawer::setSplitAmount(float value) {
    splitAmount_ = value;
    reposition();
}

float MapEditorToolsDrawer::splitAmountToX() const {
    const gdx::Stage* st = getStage();
    if (st == nullptr) {
        return getX();
    }
    return st->getWidth() - getWidth() + (1.0f - splitAmount_) * (getWidth() - handleWidth_);
}

float MapEditorToolsDrawer::xToSplitAmount(float x) const {
    const gdx::Stage* st = getStage();
    if (st == nullptr) {
        return splitAmount_;
    }
    const float denom = getWidth() - handleWidth_;
    if (gdx::MathUtils::isZero(denom)) {
        return splitAmount_;
    }
    return gdx::MathUtils::clamp(1.0f - (x + getWidth() - st->getWidth()) / denom, 0.0f, 1.0f);
}

void MapEditorToolsDrawer::reposition() {
    if (getStage() == nullptr) {
        return;
    }
    if (splitAmount_ == 0.0f) {
        arrowIcon_->setRotation(0.0f);
        arrowIcon_->setVisible(true);
    } else if (splitAmount_ == 1.0f) {
        arrowIcon_->setRotation(180.0f);
        arrowIcon_->setVisible(true);
    } else {
        arrowIcon_->setVisible(false);
    }
    setPosition(splitAmountToX(), 0.0f, gdx::Align::bottomLeft);
}

} // namespace unciv::ui::screens::mapeditorscreen
