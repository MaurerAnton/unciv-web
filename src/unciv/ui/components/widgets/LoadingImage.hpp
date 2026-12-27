#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <chrono>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Appearance configuration for `LoadingImage`.
 *
 * Declared outside `LoadingImage` so that `LoadingImage`'s constructor can use a default
 * argument `Style{}`: a nested class's default member initializers are not yet usable while
 * the enclosing class definition is still being parsed (all compilers reject it).
 * `LoadingImage::Style` remains available as an alias, so both spellings keep working.
 */
struct LoadingImageStyle {
    /** If not CLEAR, a Circle with this Color is layered at the bottom and default innerSizeFactor changes. */
    gdx::Color circleColor = gdx::Color::CLEAR;
    /** Color for the animated "Loading" icon (drawn on top). */
    gdx::Color loadingColor = gdx::Color::WHITE;
    /** If not CLEAR, another icon is layered between circle and loading, e.g. 'idle' or 'done'. */
    gdx::Color idleIconColor = gdx::Color::CLEAR;
    /** Minimum shown time in ms including fades. */
    int minShowTime = 0;

    /** Texture name for the circle (mirrors `ImageGetter.circleLocation`). */
    std::string circleImageName = "OtherIcons/Circle";
    /** Texture name for the idle icon (mirrors `ImageGetter.whiteDotLocation`). */
    std::string idleImageName = "OtherIcons/whiteDot";
    /** Texture name for the loading icon. */
    std::string loadingImageName = "OtherIcons/Loading";

    /** Size scale for icons (`innerSizeFactor * size`), NaN selects 1 without circle or 0.785 with circle. */
    float innerSizeFactor = std::numeric_limits<float>::quiet_NaN();
    /** Duration of fade-in and fade-out in seconds. */
    float fadeDuration = 0.2f;
    /** Duration of rotation - seconds per revolution. */
    float rotationDuration = 4.0f;
    /** While loading is shown, the idle icon is semitransparent. */
    float idleIconHiddenAlpha = 0.4f;
};

/**
 * Animated "double arrow" loading icon.
 *
 * - By default, shows an empty transparent square, or a circle and/or an "idle" icon.
 * - When `show()` is called, the double-arrow loading icon fades in and rotates.
 * - When `hide()` is called, the double-arrow fades out.
 * - When `Style::minShowTime` is set, `hide()` ensures the busy status remains visible at least
 *   that long (in ms, including fades).
 * - When `GameSettings::continuousRendering` is off, fade and rotation animations are disabled.
 * - `animated` is public and can be used to override the `continuousRendering` setting.
 *
 * Mirrors `com.unciv.ui.components.widgets.LoadingImage` 1:1.
 */
class LoadingImage : public gdx::WidgetGroup {
public:
    /**
     * Runtime hook decoupling `LoadingImage` from `ImageGetter::getImage`.
     */
    struct RuntimeHooks {
        /** Mirrors `ImageGetter.getImage(fileName)`. */
        std::function<std::shared_ptr<gdx::Image>(const std::string& fileName)> getImage;
    };

    /** Kept as `LoadingImage::Style` for existing callers; defined above for default-argument use. */
    using Style = LoadingImageStyle;

    bool animated = false;

    explicit LoadingImage(float size = 40.0f, Style style = Style{});
    ~LoadingImage() override = default;

    void show();
    void hide(std::function<void()> onComplete = nullptr);
    bool isShowing() const;

    // Widget API overrides
    float getPrefWidth() const override { return size_; }
    float getPrefHeight() const override { return size_; }
    virtual float getMaxWidth() const { return size_; }
    virtual float getMaxHeight() const { return size_; }

    /** Mirrors `Disposable.dispose()`. */
    void dispose();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class FadeoverAction;
    class SpinAction;

    void hideAnimated(std::function<void()> onComplete);
    void hideDelayed(std::function<void()> onComplete);
    void setHidden();
    float getWaitDuration() const;

    static std::shared_ptr<gdx::Image> resolveImage(const std::string& name);
    static void centerActor(gdx::Actor& child, const gdx::Actor& parent);

    float size_ = 40.0f;
    Style style_;
    std::shared_ptr<gdx::Image> circle_;
    std::shared_ptr<gdx::Image> idleIcon_;
    std::shared_ptr<gdx::Image> loadingIcon_;
    std::optional<std::chrono::steady_clock::time_point> loadingStarted_;
};

} // namespace unciv::ui::components::widgets
