#include "unciv/ui/popups/ConfirmPopup.hpp"

#include "unciv/Constants.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <utility>

namespace unciv::ui::popups {

ConfirmPopup::ConfirmPopup(gdx::Stage& stageToShowOn,
                           const std::string& question,
                           const std::string& confirmText,
                           bool isConfirmPositive,
                           std::function<void()> restoreDefault,
                           std::function<void()> action)
    : Popup(stageToShowOn),
      promptLabel_(components::extensions::toLabel(question)) {
    setName("ConfirmPopup");
    promptLabel_->setAlignment(gdx::Align::center);
    add(promptLabel_).colspan(2).row();
    addCloseButton(Constants::cancel,
                   components::input::KeyboardBinding::Cancel,
                   std::move(restoreDefault));
    const std::string confirmStyleName = isConfirmPositive ? "positive" : "negative";
    const gdx::TextButton::TextButtonStyle confirmStyle =
        getNamedTextButtonStyle(confirmStyleName);
    addOKButton(confirmText,
                components::input::KeyboardBinding::Confirm,
                confirmStyle,
                std::move(action));
    equalizeLastTwoButtonWidths();
}

ConfirmPopup::ConfirmPopup(gdx::Stage& stageToShowOn,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> action)
    : ConfirmPopup(stageToShowOn, question, confirmText, false, {}, std::move(action)) {}

ConfirmPopup::ConfirmPopup(screens::basescreen::BaseScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           bool isConfirmPositive,
                           std::function<void()> restoreDefault,
                           std::function<void()> action)
    : ConfirmPopup(resolveStage(screen),
                   question,
                   confirmText,
                   isConfirmPositive,
                   std::move(restoreDefault),
                   std::move(action)) {}

ConfirmPopup::ConfirmPopup(screens::basescreen::BaseScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> action)
    : ConfirmPopup(resolveStage(screen), question, confirmText, false, {}, std::move(action)) {}

} // namespace unciv::ui::popups
