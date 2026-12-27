#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/screenreader/ScreenReaderNode.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::screenreader {

/// Keyboard control and announcements for screen reader users.
///
/// Keys, only while ScreenReader::isEnabled() - Unciv's own shortcuts keep working:
/// - Tab / Shift+Tab: next / previous control
/// - Enter: press it, or go to the next value of a dropdown or slider (Shift+Enter: the previous value)
/// - Alt+R: read the whole screen or popup
///
/// Screen changes and popups are announced as they happen.
class ScreenReaderController {
public:
    /// Call when switching to a new screen's stage; announces the screen title and returns
    /// an InputMultiplexer wrapping the screen reader key handler and the stage.
    static std::shared_ptr<gdx::InputMultiplexer> onScreenChanged(
        gdx::Stage* newStage,
        const std::string& screenName = ""
    );
    static std::shared_ptr<gdx::InputMultiplexer> onScreenChanged(
        gdx::Stage& newStage,
        const std::string& screenName = ""
    );
    static std::shared_ptr<gdx::InputMultiplexer> onScreenChanged(
        gdx::Stage& newStage,
        const gdx::Screen& screen
    );

    /// Builds an InputMultiplexer that lets screen reader navigation inspect keys before stage.
    static std::shared_ptr<gdx::InputMultiplexer> inputFor(gdx::Stage* stage);
    static std::shared_ptr<gdx::InputMultiplexer> inputFor(gdx::Stage& stage);

    /// Call every frame while rendering the active stage to poll screen reader availability
    /// and announce popup openings/closings.
    static void onRender(gdx::Stage* stage);
    static void onRender(gdx::Stage& stage);

    /// Clears controller state (active stage, announced root, focus).
    static void reset();

private:
    static constexpr std::int64_t screenTitleDuration = 1000;

    static void welcome();
    static void announcePopupChange(gdx::Stage& stage);
    static bool handleKey(gdx::Stage& stage, int keycode);
    static std::string whatChanged(const ScreenReaderNode& before, gdx::Group* oldRoot);
    static void clearFocus();
    static gdx::Actor* getFocus(gdx::Group* activeRoot);
    static gdx::Actor* findReplacement(const std::vector<gdx::Actor*>& controls, const std::string& label);
    static void moveFocus(gdx::Group* activeRoot, int step);
    static bool isShiftKeyPressed();
    static bool isAltKeyPressed();
};

} // namespace unciv::screenreader
