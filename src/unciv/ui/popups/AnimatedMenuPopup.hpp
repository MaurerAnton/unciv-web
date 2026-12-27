#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::popups {

/**
 * A popup menu that animates on open/close, centered on a given position (unlike other `Popup`s
 * which are always stage-centered).
 *
 * Provide content by overriding [createContentTable]. The popup opens automatically once created
 * (via `Concurrency::runOnGLThread`). Meant to be used for small menus; otherwise use
 * `ScrollableAnimatedMenuPopup`.
 *
 * Mirrors `com.unciv.ui.popups.AnimatedMenuPopup` 1:1.
 */
class AnimatedMenuPopup : public Popup {
public:
    static constexpr const char* indicatorAndroid = "OtherIcons/ContextMenuAvailableA";

    /**
     * Indicator helper utilities mirroring `AnimatedMenuPopup.Helpers`.
     */
    class Helpers {
    public:
        Helpers() = delete;

        static void addIndicator(gdx::Group& actor, float indicatorMinSizeRelative);
        static void adjustPosition(gdx::Actor& actor);

    private:
        static float getIndicatorSize(const gdx::Group& actor, float indicatorMinSizeRelative);
        static void addIndicatorAndroid(gdx::Group& actor, float indicatorMinSizeRelative);
        static void addIndicatorDesktop(gdx::Group& actor, float indicatorMinSizeRelative);
    };

    /**
     * Constructor taking a target `Actor` for alignment.
     * @param stage The stage this will be shown on, passed to `Popup` and used for clamping position.
     * @param actor Target actor. This popup will be shown centered relative to it.
     * @param align Edge/corner alignment on [actor] (defaults to `gdx::Align::topRight`).
     */
    AnimatedMenuPopup(gdx::Stage& stage,
                      const gdx::Actor& actor,
                      int align = gdx::Align::topRight);

    ~AnimatedMenuPopup() override;

    /**
     * Will be notified after this Popup is closed, the animation finished, and cleanup is done
     * (removed from stage).
     */
    std::function<void()> afterCloseCallback;

    /**
     * Allows differentiating the close reason in [afterCloseCallback] or `closeListeners`.
     * When still `false` in a callback, ESC/BACK or the click-behind listener closed this.
     */
    bool anyButtonWasClicked() const noexcept { return anyButtonWasClicked_; }

    /**
     * Provides the Popup content.
     *
     * Call `AnimatedMenuPopup::createContentTable()` to fetch an empty default with prepared
     * padding and background. Return `nullptr` to abort menu creation.
     */
    virtual std::shared_ptr<gdx::Table> createContentTable();

    /**
     * Creates a button for use in overrides of [createContentTable].
     * On activation, sets [anyButtonWasClicked], calls [action], then closes the Popup.
     */
    std::shared_ptr<gdx::TextButton> getButton(const std::string& text,
                                               components::input::KeyboardBinding binding,
                                               std::function<void()> action);

    void close() override;

    /** Returns the aligned stage coordinates for [actor] at [align]. */
    static gdx::Vector2 getAlignedPosition(const gdx::Actor& actor, int align);

    /**
     * Attaches a context menu indicator and right-click/long-press handler invoking [factory].
     * Mirrors `AnimatedMenuPopup.Companion.addContextMenu`.
     */
    static void addContextMenu(gdx::Group& group,
                               float indicatorMinSizeRelative,
                               std::function<std::shared_ptr<AnimatedMenuPopup>()> factory);

    static void addContextMenu(gdx::Group& group,
                               std::function<std::shared_ptr<AnimatedMenuPopup>()> factory);

    /**
     * Re-aligns Android context menu indicator children inside [group].
     * Mirrors `AnimatedMenuPopup.Companion.adjustContextMenuIndicators`.
     */
    static void adjustContextMenuIndicators(gdx::Group& group);

protected:
    /** Tag selecting deferred GL-thread scheduling for `create(...)` factory helpers. */
    struct DeferShowTag {};

    AnimatedMenuPopup(gdx::Stage& stage, gdx::Vector2 position);
    AnimatedMenuPopup(DeferShowTag, gdx::Stage& stage, gdx::Vector2 position);
    AnimatedMenuPopup(DeferShowTag,
                      gdx::Stage& stage,
                      const gdx::Actor& actor,
                      int align = gdx::Align::topRight);

    /** Schedules `createAndShow` on the GL thread holding a strong self-reference if managed by `shared_ptr`. */
    void scheduleCreateAndShow(gdx::Vector2 position);
    void scheduleCreateAndShow();

    const gdx::Vector2& initialPosition() const noexcept { return initialPosition_; }

private:
    static constexpr const char* indicatorDesktop_ = "OtherIcons/ContextMenuAvailableD";
    static constexpr float maxIndicatorSize_ = 32.0f;
    static constexpr float indicatorXOffsetRelativeAndroid_ = 0.15f;
    static constexpr float indicatorXOffsetRelativeDesktop_ = 0.35f;
    static constexpr float animationDuration_ = 0.33f;

    class AnimatedBackgroundDrawable;

    void initializeMenuCommon();
    void createAndShow(gdx::Vector2 position);
    const components::SmallButtonStyle& getSmallButtonStyle();

    std::shared_ptr<gdx::Container> container_;
    gdx::Color backgroundColor_{0.0f, 0.0f, 0.0f, 0.0f};
    std::optional<components::SmallButtonStyle> smallButtonStyle_;
    bool anyButtonWasClicked_ = false;
    gdx::Vector2 initialPosition_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

// Free-function mirrors of Kotlin `Group` extension functions in `AnimatedMenuPopup.Companion`.
void addContextMenu(gdx::Group& group,
                    float indicatorMinSizeRelative,
                    std::function<std::shared_ptr<AnimatedMenuPopup>()> factory);

void addContextMenu(gdx::Group& group,
                    std::function<std::shared_ptr<AnimatedMenuPopup>()> factory);

void adjustContextMenuIndicators(gdx::Group& group);

} // namespace unciv::ui::popups
