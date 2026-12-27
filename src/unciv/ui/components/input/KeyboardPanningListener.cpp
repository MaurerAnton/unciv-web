#include "unciv/ui/components/input/KeyboardPanningListener.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/input/KeyboardBindings.hpp"

#include <functional>
#include <utility>

namespace unciv::ui::components::input {

namespace {

/**
 * Delay action that resets elapsed time whenever completed so it can be re-executed by
 * [RepeatAction], matching LibGDX `DelayAction.restart()` inside `RepeatAction.delegate`.
 */
class ResettableDelayRunAction final : public gdx::Action {
public:
    ResettableDelayRunAction(float durationSeconds, std::function<void()> callback)
        : duration_(durationSeconds), callback_(std::move(callback)) {}

    bool act(float delta) override {
        elapsed_ += delta;
        if (elapsed_ < duration_) {
            return false;
        }
        elapsed_ = 0.0f;
        if (callback_) {
            callback_();
        }
        return true;
    }

private:
    float duration_ = 0.0f;
    float elapsed_ = 0.0f;
    std::function<void()> callback_;
};

} // namespace

RepeatAction::RepeatAction(std::shared_ptr<gdx::Action> action, int repeatCount)
    : action_(std::move(action)), repeatCount_(repeatCount) {}

bool RepeatAction::act(float delta) {
    if (finished_ || !action_) {
        return true;
    }
    if (executedCount_ == repeatCount_) {
        return true;
    }
    action_->setActor(actor_);
    if (action_->act(delta)) {
        if (finished_) {
            return true;
        }
        if (repeatCount_ > 0) {
            ++executedCount_;
        }
        if (executedCount_ == repeatCount_) {
            return true;
        }
    }
    return false;
}

KeyboardPanningListener::KeyboardPanningListener(
    widgets::ZoomableScrollPane& mapHolder, bool allowWASD)
    : mapHolder_(mapHolder),
      keycodeUp_(KeyboardBindings::getGlobal(KeyboardBinding::PanUp).code),
      keycodeLeft_(KeyboardBindings::getGlobal(KeyboardBinding::PanLeft).code),
      keycodeDown_(KeyboardBindings::getGlobal(KeyboardBinding::PanDown).code),
      keycodeRight_(KeyboardBindings::getGlobal(KeyboardBinding::PanRight).code),
      keycodeUpAlt_(KeyboardBindings::getGlobal(KeyboardBinding::PanUpAlternate).code),
      keycodeLeftAlt_(KeyboardBindings::getGlobal(KeyboardBinding::PanLeftAlternate).code),
      keycodeDownAlt_(KeyboardBindings::getGlobal(KeyboardBinding::PanDownAlternate).code),
      keycodeRightAlt_(KeyboardBindings::getGlobal(KeyboardBinding::PanRightAlternate).code) {
    allowedKeys_.insert(keycodeUp_);
    allowedKeys_.insert(keycodeLeft_);
    allowedKeys_.insert(keycodeDown_);
    allowedKeys_.insert(keycodeRight_);
    if (allowWASD) {
        allowedKeys_.insert(keycodeUpAlt_);
        allowedKeys_.insert(keycodeLeftAlt_);
        allowedKeys_.insert(keycodeDownAlt_);
        allowedKeys_.insert(keycodeRightAlt_);
    }
}

KeyboardPanningListener::~KeyboardPanningListener() {
    dispose();
}

bool KeyboardPanningListener::keyDown(gdx::InputEvent& event, int keycode) {
    if (dynamic_cast<const gdx::TextField*>(event.target) != nullptr) {
        return false;
    }
    if (allowedKeys_.find(keycode) == allowedKeys_.end()) {
        return false;
    }
    // Without the following Ctrl-S would leave WASD map scrolling stuck.
    // _Not_ obsolete with keyboard shortcut refactoring.
    if (gdx::Gdx::isInitialized() && extensions::isControlKeyPressed(gdx::Gdx::input())) {
        return false;
    }
    pressedKeys_.insert(keycode);
    startLoop();
    return true;
}

bool KeyboardPanningListener::keyUp(gdx::InputEvent& event, int keycode) {
    return keyUp(&event, keycode);
}

bool KeyboardPanningListener::keyUp(gdx::InputEvent* event, int keycode) {
    (void)event;
    if (allowedKeys_.find(keycode) == allowedKeys_.end()) {
        return false;
    }
    pressedKeys_.erase(keycode);
    if (pressedKeys_.empty()) {
        stopLoop();
    }
    return true;
}

void KeyboardPanningListener::startLoop() {
    if (infiniteAction_) {
        return;
    }
    // Create a fresh action instance because removeAction() detaches the previous instance.
    auto stepAction = std::make_shared<ResettableDelayRunAction>(
        deltaTime, [this]() { whileKeyPressedLoop(); });
    infiniteAction_ = std::make_shared<RepeatAction>(std::move(stepAction), RepeatAction::FOREVER);
    mapHolder_.addAction(infiniteAction_);
}

void KeyboardPanningListener::stopLoop() {
    if (!infiniteAction_) {
        return;
    }
    // Stop the loop otherwise it keeps going even after removal.
    infiniteAction_->finish();
    // Remove and clear the action.
    mapHolder_.removeAction(infiniteAction_);
    infiniteAction_.reset();
}

void KeyboardPanningListener::whileKeyPressedLoop() {
    float deltaX = 0.0f;
    float deltaY = 0.0f;
    for (int keycode : pressedKeys_) {
        if (keycode == keycodeUp_ || keycode == keycodeUpAlt_) {
            deltaY -= 1.0f;
        } else if (keycode == keycodeDown_ || keycode == keycodeDownAlt_) {
            deltaY += 1.0f;
        } else if (keycode == keycodeLeft_ || keycode == keycodeLeftAlt_) {
            deltaX += 1.0f;
        } else if (keycode == keycodeRight_ || keycode == keycodeRightAlt_) {
            deltaX -= 1.0f;
        }
    }
    mapHolder_.doKeyOrMousePanning(deltaX, deltaY);
}

void KeyboardPanningListener::dispose() {
    stopLoop();
}

} // namespace unciv::ui::components::input
