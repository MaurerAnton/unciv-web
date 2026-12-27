#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"

namespace unciv::ui::screens::pickerscreens {

PickerScreen::PickerScreen(bool disableScroll)
    : basescreen::BaseScreen(),
      pickerPane(std::make_shared<PickerPane>(disableScroll)),
      closeButton(pickerPane->closeButton),
      descriptionLabel(pickerPane->descriptionLabel),
      rightSideGroup(pickerPane->rightSideGroup),
      rightSideButton(pickerPane->rightSideButton),
      topTable(pickerPane->topTable),
      bottomTable(pickerPane->bottomTable),
      scrollPane(pickerPane->scrollPane),
      splitPane(pickerPane->splitPane),
      descriptionScroll(pickerPane->descriptionScroll) {
    pickerPane->setFillParent(true);
    stage->addActor(pickerPane);
    ensureLayout();
}

void PickerScreen::ensureLayout() {
    pickerPane->validate();
}

void PickerScreen::setDefaultCloseAction() {
    components::input::onActivation(*pickerPane->closeButton, [this]() {
        getGame().popScreen();
    });
    components::input::keyShortcuts(*pickerPane->closeButton).add(
        components::input::KeyCharAndCode::BACK);
}

void PickerScreen::setRightSideButtonEnabled(bool enabled) {
    pickerPane->setRightSideButtonEnabled(enabled);
}

void PickerScreen::pick(const std::string& rightButtonText) {
    pickerPane->pick(rightButtonText);
}

} // namespace unciv::ui::screens::pickerscreens
