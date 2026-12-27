#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <utility>

namespace unciv::ui::components::widgets {

bool AutoScrollPane::isDescendantOf(const gdx::Actor* actor, const gdx::Actor* ancestor) {
    if (actor == nullptr || ancestor == nullptr) {
        return false;
    }
    const gdx::Actor* current = actor;
    while (current != nullptr) {
        if (current == ancestor) {
            return true;
        }
        current = current->getParent();
    }
    return false;
}

void AutoScrollPane::MouseOverListener::enter(gdx::InputEvent& event,
                                              float x,
                                              float y,
                                              int pointer,
                                              gdx::Actor* fromActor) {
    (void)x;
    (void)y;
    (void)pointer;
    auto* thisScroll = dynamic_cast<AutoScrollPane*>(event.listenerActor);
    if (thisScroll == nullptr) {
        return;
    }
    gdx::Stage* stage = thisScroll->getStage();
    if (stage == nullptr) {
        return;
    }
    if (fromActor != nullptr && isDescendantOf(fromActor, thisScroll)) {
        return;
    }
    if (thisScroll->savedFocus_ == nullptr) {
        thisScroll->savedFocus_ = stage->getScrollFocus();
    }
    stage->setScrollFocus(thisScroll);
}

void AutoScrollPane::MouseOverListener::exit(gdx::InputEvent& event,
                                             float x,
                                             float y,
                                             int pointer,
                                             gdx::Actor* toActor) {
    (void)x;
    (void)y;
    (void)pointer;
    auto* thisScroll = dynamic_cast<AutoScrollPane*>(event.listenerActor);
    if (thisScroll == nullptr) {
        return;
    }
    gdx::Stage* stage = thisScroll->getStage();
    if (stage == nullptr) {
        return;
    }
    if (toActor != nullptr && isDescendantOf(toActor, thisScroll)) {
        return;
    }
    if (stage->getScrollFocus() == thisScroll) {
        stage->setScrollFocus(thisScroll->savedFocus_);
    }
    thisScroll->savedFocus_ = nullptr;
}

AutoScrollPane::ScrollPaneStyle AutoScrollPane::styleFromSkin(const gdx::Skin& skin,
                                                              const std::string& styleName) {
    ScrollPaneStyle result;
    const auto bgIt = skin.drawables.find(styleName);
    if (bgIt != skin.drawables.end()) {
        result.background = bgIt->second;
    }
    const auto scrollIt = skin.drawables.find("Scrollbar");
    if (scrollIt != skin.drawables.end()) {
        result.vScrollKnob = scrollIt->second;
        result.hScrollKnob = scrollIt->second;
    }
    return result;
}

AutoScrollPane::AutoScrollPane(std::shared_ptr<gdx::Actor> widget, ScrollPaneStyle style)
    : gdx::ScrollPane(std::move(widget)),
      style_(std::move(style)) {
    ensureListener();
}

AutoScrollPane::AutoScrollPane(std::shared_ptr<gdx::Actor> widget, const gdx::Skin& skin)
    : AutoScrollPane(std::move(widget), styleFromSkin(skin, "default")) {}

AutoScrollPane::AutoScrollPane(std::shared_ptr<gdx::Actor> widget,
                               const gdx::Skin& skin,
                               const std::string& styleName)
    : AutoScrollPane(std::move(widget), styleFromSkin(skin, styleName)) {}

void AutoScrollPane::setStyle(ScrollPaneStyle style) {
    style_ = std::move(style);
    invalidateHierarchy();
}

void AutoScrollPane::setScrollingDisabled(bool x, bool y) {
    scrollingDisabledX_ = x;
    scrollingDisabledY_ = y;
    gdx::ScrollPane::setScrollingDisabled(x, y);
    ensureListener();
}

void AutoScrollPane::ensureListener() {
    std::shared_ptr<gdx::EventListener> existingListener;
    for (const auto& listener : getListeners()) {
        if (dynamic_cast<MouseOverListener*>(listener.get()) != nullptr) {
            existingListener = listener;
            break;
        }
    }

    if (scrollingDisabledX_ && scrollingDisabledY_) {
        if (existingListener != nullptr) {
            removeListener(existingListener);
            mouseOverListener_.reset();
        }
    } else {
        if (existingListener == nullptr) {
            mouseOverListener_ = std::make_shared<MouseOverListener>();
            addListener(mouseOverListener_);
        }
    }
}

} // namespace unciv::ui::components::widgets
