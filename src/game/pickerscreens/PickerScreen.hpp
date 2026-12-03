#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "game/CameraStageBaseScreen.hpp"
#include "game/TextButton.hpp"
#include "game/UnCivGame.hpp"
#include "models/LinqCollection.hpp"

namespace unciv {
namespace game {

// PickerScreen - matches original project's PickerScreen class.
// Every picker shares the same layout: the scrollable top table with the
// choices, a close button, the description of the currently selected choice and
// the confirmation button on the right. Commit 2b8fefe67 moved that layout here
// so that ImprovementPickerScreen could stop building it by hand.
class PickerScreen : public CameraStageBaseScreen {
public:
    // Close button, description and confirmation button, upstream's
    // closeButton / descriptionLabel / rightSideButton.
    TextButton closeButton{"Close", ""};
    std::string descriptionLabel;
    TextButton rightSideButton{"", ""};

    // Fraction of the screen taken by the scrolling top table.
    float screenSplit = 0.85f;

    // Upstream's topTable: one row per selectable choice.
    std::vector<TextButton> topTable;

    // Older name kept for the screens that only need the captions.
    LinqCollection<std::string> items;
    std::string selectedItem;

    PickerScreen(UnCivGame* game);

    void update() override;
    void addItems();
    void selectItem(const std::string& item);

    // Adds one choice row; the callback is what selecting it does.
    void addChoice(const std::string& text, std::function<void()> onSelect);

    // Enables/disables the confirmation button like upstream's setTouchable.
    void setRightSideButtonEnabled(bool enabled);
};

} // namespace game
} // namespace unciv
