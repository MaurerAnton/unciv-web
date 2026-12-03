#include "game/pickerscreens/PickerScreen.hpp"
#include "game/UnCivGame.hpp"

namespace unciv {
namespace game {

PickerScreen::PickerScreen(UnCivGame* game) : CameraStageBaseScreen(game) {
    closeButton = TextButton("Close", skin);
    closeButton.onClick = [this]() {
        if (this->game) this->game->setWorldScreen();
    };

    rightSideButton = TextButton("", skin);
    rightSideButton.setEnabled(false);

    update();
}

void PickerScreen::update() {
    // The close and confirmation buttons frame the description label, exactly
    // like upstream's buttonTable in the bottom (1 - screenSplit) of the screen.
}

void PickerScreen::addItems() {
    // Base screens list their own choices through addChoice().
}

void PickerScreen::selectItem(const std::string& item) {
    selectedItem = item;
}

void PickerScreen::addChoice(const std::string& text, std::function<void()> onSelect) {
    TextButton button(text, skin);
    button.onClick = std::move(onSelect);
    topTable.push_back(std::move(button));
}

void PickerScreen::setRightSideButtonEnabled(bool enabled) {
    rightSideButton.setEnabled(enabled);
}

} // namespace game
} // namespace unciv
