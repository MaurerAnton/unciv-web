#pragma once

#include "gdx/Scene2D.hpp"

#include <memory>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Standard LibGdx ScrollPane widgets support vertical scrolling by a mouse wheel only once
 * they have scroll focus (e.g. once dragged or clicked). Users expect the mouse wheel to
 * scroll a pane as soon as the mouse points to it.
 *
 * This subclass attaches a MouseOverListener that saves the previous stage scroll focus on
 * pointer enter and restores it on exit, and detaches that listener whenever both scrolling
 * axes are disabled (preventing nested disabled panes from stealing focus).
 *
 * Mirrors `com.unciv.ui.components.widgets.AutoScrollPane` 1:1.
 */
class AutoScrollPane : public gdx::ScrollPane {
public:
    /** Lightweight style descriptor mirroring `com.badlogic.gdx.scenes.scene2d.ui.ScrollPane.ScrollPaneStyle`. */
    struct ScrollPaneStyle {
        std::shared_ptr<gdx::Drawable> background;
        std::shared_ptr<gdx::Drawable> corner;
        std::shared_ptr<gdx::Drawable> hScroll;
        std::shared_ptr<gdx::Drawable> hScrollKnob;
        std::shared_ptr<gdx::Drawable> vScroll;
        std::shared_ptr<gdx::Drawable> vScrollKnob;
    };

    explicit AutoScrollPane(std::shared_ptr<gdx::Actor> widget = nullptr,
                            ScrollPaneStyle style = ScrollPaneStyle{});
    AutoScrollPane(std::shared_ptr<gdx::Actor> widget, const gdx::Skin& skin);
    AutoScrollPane(std::shared_ptr<gdx::Actor> widget,
                   const gdx::Skin& skin,
                   const std::string& styleName);

    ~AutoScrollPane() override = default;

    /**
     * Disables or enables scrolling along the X and Y axes and updates mouse-over focus
     * listening accordingly.
     *
     * Note: `gdx::ScrollPane::setScrollingDisabled` is non-virtual; callers holding an
     * `AutoScrollPane` directly invoke this overload which also updates the base class state.
     */
    void setScrollingDisabled(bool x, bool y);

    bool isScrollingDisabledX() const noexcept { return scrollingDisabledX_; }
    bool isScrollingDisabledY() const noexcept { return scrollingDisabledY_; }

    const ScrollPaneStyle& getStyle() const noexcept { return style_; }
    void setStyle(ScrollPaneStyle style);

    /** Returns true if `actor` equals `ancestor` or has `ancestor` in its parent chain. */
    static bool isDescendantOf(const gdx::Actor* actor, const gdx::Actor* ancestor);

private:
    /** This listener grabs scroll focus on mouse-over and restores previous focus on exit. */
    class MouseOverListener : public gdx::ClickListener {
    public:
        void enter(gdx::InputEvent& event, float x, float y, int pointer,
                   gdx::Actor* fromActor) override;
        void exit(gdx::InputEvent& event, float x, float y, int pointer,
                  gdx::Actor* toActor) override;
    };

    void ensureListener();
    static ScrollPaneStyle styleFromSkin(const gdx::Skin& skin, const std::string& styleName);

    ScrollPaneStyle style_;
    gdx::Actor* savedFocus_ = nullptr;
    bool scrollingDisabledX_ = false;
    bool scrollingDisabledY_ = false;
    std::shared_ptr<MouseOverListener> mouseOverListener_;
};

} // namespace unciv::ui::components::widgets
