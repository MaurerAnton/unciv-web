#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PickerPane.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Base class for full-screen picker UIs wrapping a `PickerPane` over `BaseScreen`.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PickerScreen : BaseScreen()` 1:1.
 */
class PickerScreen : public basescreen::BaseScreen {
public:
    std::shared_ptr<PickerPane> pickerPane;

    /** @see PickerPane::closeButton */
    std::shared_ptr<gdx::TextButton> closeButton;
    /** @see PickerPane::descriptionLabel */
    std::shared_ptr<PickerPane::DescriptionLabel> descriptionLabel;
    /** @see PickerPane::rightSideGroup */
    std::shared_ptr<PickerPane::VerticalGroup> rightSideGroup;
    /** @see PickerPane::rightSideButton */
    std::shared_ptr<gdx::TextButton> rightSideButton;

    /** @see PickerPane::topTable */
    std::shared_ptr<gdx::Table> topTable;
    /** @see PickerPane::bottomTable */
    std::shared_ptr<gdx::Table> bottomTable;
    /** @see PickerPane::scrollPane */
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    /** @see PickerPane::splitPane */
    std::shared_ptr<PickerPane::SplitPane> splitPane;

    explicit PickerScreen(bool disableScroll = false);
    ~PickerScreen() override = default;

    /**
     * Initializes the Close button's action (and the Back/ESC handler)
     * to return to the previous screen if specified, or else to the world screen.
     */
    void setDefaultCloseAction();

    /** Enables or disables `rightSideButton`. See `pick` for a way to set the text. */
    void setRightSideButtonEnabled(bool enabled);

    /** Sets the text of `rightSideButton` and enables it if it's the player's turn. */
    void pick(const std::string& rightButtonText);

protected:
    /** @see PickerPane::descriptionScroll */
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;

private:
    /**
     * Make sure that anyone relying on sizes of the tables within this class during construction
     * gets correct size readings (see `PolicyPickerScreen`).
     */
    void ensureLayout();
};

} // namespace unciv::ui::screens::pickerscreens
