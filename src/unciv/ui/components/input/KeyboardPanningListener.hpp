#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

#include <memory>
#include <unordered_set>
#include <utility>

namespace unciv::ui::components::input {

/**
 * Repeats an inner [gdx::Action] forever (or a finite count) until [finish] is called.
 * Mirrors `com.badlogic.gdx.scenes.scene2d.actions.RepeatAction`.
 */
class RepeatAction : public gdx::Action {
public:
    static constexpr int FOREVER = -1;

    explicit RepeatAction(std::shared_ptr<gdx::Action> action = nullptr, int repeatCount = FOREVER);
    ~RepeatAction() override = default;

    void setAction(std::shared_ptr<gdx::Action> action) { action_ = std::move(action); }
    const std::shared_ptr<gdx::Action>& getAction() const noexcept { return action_; }

    void setCount(int repeatCount) noexcept { repeatCount_ = repeatCount; }
    int getCount() const noexcept { return repeatCount_; }

    void finish() noexcept { finished_ = true; }
    bool isFinished() const noexcept { return finished_; }

    void restart() noexcept {
        executedCount_ = 0;
        finished_ = false;
    }

    bool act(float delta) override;

private:
    std::shared_ptr<gdx::Action> action_;
    int repeatCount_ = FOREVER;
    int executedCount_ = 0;
    bool finished_ = false;
};

/**
 * Input listener enabling smooth continuous map panning via arrow keys (and optionally WASD),
 * bound through user-configurable [KeyboardBindings].
 *
 * Mirrors `com.unciv.ui.components.input.KeyboardPanningListener` 1:1.
 */
class KeyboardPanningListener : public gdx::InputListener {
public:
    /** The delay between panning steps. */
    static constexpr float deltaTime = 0.01f;

    KeyboardPanningListener(widgets::ZoomableScrollPane& mapHolder, bool allowWASD);
    ~KeyboardPanningListener() override;

    bool keyDown(gdx::InputEvent& event, int keycode) override;
    bool keyUp(gdx::InputEvent& event, int keycode) override;

    /** Nullable event overload mirroring Kotlin `keyUp(event: InputEvent?, keycode: Int)`. */
    bool keyUp(gdx::InputEvent* event, int keycode);

    /** Stops the panning loop action, mirroring `Disposable.dispose()`. */
    void dispose();

private:
    void startLoop();
    void stopLoop();
    void whileKeyPressedLoop();

    widgets::ZoomableScrollPane& mapHolder_;
    std::unordered_set<int> pressedKeys_;
    std::shared_ptr<RepeatAction> infiniteAction_;

    int keycodeUp_ = 0;
    int keycodeLeft_ = 0;
    int keycodeDown_ = 0;
    int keycodeRight_ = 0;
    int keycodeUpAlt_ = 0;
    int keycodeLeftAlt_ = 0;
    int keycodeDownAlt_ = 0;
    int keycodeRightAlt_ = 0;
    std::unordered_set<int> allowedKeys_;
};

} // namespace unciv::ui::components::input
