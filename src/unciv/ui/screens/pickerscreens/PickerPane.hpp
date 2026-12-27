#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/images/IconTextButton.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Vertically stacked layout group mirroring LibGDX `VerticalGroup` for arranging
 * right-side action buttons in `PickerPane`.
 */
class PickerVerticalGroup : public gdx::WidgetGroup {
public:
    PickerVerticalGroup() = default;
    ~PickerVerticalGroup() override = default;

    PickerVerticalGroup& space(float spacing);
    PickerVerticalGroup& pad(float padding);
    PickerVerticalGroup& left();
    PickerVerticalGroup& right();
    PickerVerticalGroup& center();
    PickerVerticalGroup& fill();

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;

private:
    float space_ = 0.0f;
    float padTop_ = 0.0f;
    float padBottom_ = 0.0f;
    float padLeft_ = 0.0f;
    float padRight_ = 0.0f;
    int align_ = gdx::Align::center;
    bool fill_ = false;
};

/**
 * Two-pane splitter widget mirroring LibGDX `SplitPane` for dividing `PickerPane`
 * into its upper `scrollPane` and lower `bottomTable`.
 */
class PickerSplitPane : public gdx::WidgetGroup {
public:
    PickerSplitPane(std::shared_ptr<gdx::Actor> firstWidget,
                    std::shared_ptr<gdx::Actor> secondWidget,
                    bool vertical,
                    const gdx::Skin* skin = nullptr);
    ~PickerSplitPane() override = default;

    float getSplitAmount() const noexcept { return splitAmount_; }
    void setSplitAmount(float value);

    bool isVertical() const noexcept { return vertical_; }

    const std::shared_ptr<gdx::Actor>& getFirstWidget() const noexcept { return firstWidget_; }
    const std::shared_ptr<gdx::Actor>& getSecondWidget() const noexcept { return secondWidget_; }

    void setFirstWidget(std::shared_ptr<gdx::Actor> widget);
    void setSecondWidget(std::shared_ptr<gdx::Actor> widget);

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

private:
    static constexpr float kDefaultHandleSize = 4.0f;

    float getHandleSize() const;

    std::shared_ptr<gdx::Actor> firstWidget_;
    std::shared_ptr<gdx::Actor> secondWidget_;
    std::shared_ptr<gdx::Drawable> handleDrawable_;
    bool vertical_ = true;
    float splitAmount_ = 0.5f;
};

/**
 * Reusable split-pane picker widget with a scrollable top choices area and a bottom bar
 * containing a close button, scrollable wrapped description label, and right-side action button.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PickerPane : Table()` 1:1.
 */
class PickerPane : public gdx::Table {
public:
    using VerticalGroup = PickerVerticalGroup;
    using SplitPane = PickerSplitPane;

    /** Icon size used in `getPickerOptionButton`. */
    static constexpr float pickerOptionIconSize = 30.0f;

    /**
     * This Label adjusts the Y scroll of its ascendant ScrollPane when its text is set:
     * - short texts stay top-aligned with `closeButton`
     * - taller texts scroll some of the wrapper top padding out
     * - still taller texts scroll most but not all of the top padding out
     *
     * This also ensures vertical scroll is reset when changing description.
     */
    class DescriptionLabel : public gdx::Label {
    public:
        explicit DescriptionLabel(PickerPane* owner);
        ~DescriptionLabel() override = default;

        void setText(const std::string& newText);

    private:
        PickerPane* owner_ = nullptr;
    };

    /**
     * The close button on the lower left of `bottomTable`, see `PickerScreen::setDefaultCloseAction`.
     * Note if you don't use that helper, you'll need to do both click and keyboard support yourself.
     */
    std::shared_ptr<gdx::TextButton> closeButton;

    /** A scrollable wrapped Label you can use to show descriptions in `bottomTable`, starts empty. */
    std::shared_ptr<DescriptionLabel> descriptionLabel;

    /** Wraps `descriptionLabel` - a subclass may replace the content, but beware: zero padding around this. */
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;

    /** A wrapper containing `rightSideButton`. You can add buttons, they will be arranged vertically. */
    std::shared_ptr<VerticalGroup> rightSideGroup;

    /** A button on the lower right of `bottomTable` you can use for an "OK"-type action, starts disabled. */
    std::shared_ptr<gdx::TextButton> rightSideButton;

    /**
     * The table displaying the choices from which to pick (usually).
     * Also the element which most of the screen real estate is devoted to displaying.
     */
    std::shared_ptr<gdx::Table> topTable;

    /** Holds the Close button, description label, and action button. */
    std::shared_ptr<gdx::Table> bottomTable;

    /** A ScrollPane scrolling `topTable`, disabled by the `disableScroll` parameter. */
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;

    /** A fixed SplitPane holding `scrollPane` and `bottomTable`. */
    std::shared_ptr<SplitPane> splitPane;

    explicit PickerPane(bool disableScroll = false);
    ~PickerPane() override = default;

    void layout() override;

    /** Enables or disables `rightSideButton`. See `pick` for a way to set the text. */
    void setRightSideButtonEnabled(bool enabled);

    /** Sets the text of `rightSideButton` (does not autotranslate) and enables it if it's the player's turn. */
    void pick(const std::string& rightButtonText);

    /** Return a button for picker screens that display a list of big buttons with icons and labels. */
    static std::shared_ptr<images::IconTextButton> getPickerOptionButton(
        std::shared_ptr<gdx::Actor> icon,
        const std::string& label);

private:
    static constexpr float screenSplit_ = 0.85f;
    static constexpr float maxBottomTableHeight_ = 150.0f; // about 7 lines of normal text
};

} // namespace unciv::ui::screens::pickerscreens
