#include "unciv/ui/popups/AskTextPopup.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <utility>

namespace unciv::ui::popups {

std::shared_ptr<gdx::Group> AskTextPopup::defaultIcon() {
    auto pencil = images::ImageGetter::getImage("OtherIcons/Pencil");
    pencil->setColor(images::ImageGetter::charcoal());
    return components::extensions::surroundWithCircle(std::move(pencil), 80.0f);
}

AskTextPopup::AskTextPopup(screens::basescreen::BaseScreen& screen,
                           const std::string& label,
                           std::shared_ptr<gdx::Group> icon,
                           const std::string& defaultText,
                           const std::string& errorText,
                           int maxLength,
                           std::function<bool(const std::string&)> validate,
                           std::function<void(const std::string&)> actionOnOk)
    : Popup(screen) {
    initialize(label,
               std::move(icon),
               defaultText,
               errorText,
               maxLength,
               std::move(validate),
               std::move(actionOnOk));
}

AskTextPopup::AskTextPopup(gdx::Stage& stageToShowOn,
                           const std::string& label,
                           std::shared_ptr<gdx::Group> icon,
                           const std::string& defaultText,
                           const std::string& errorText,
                           int maxLength,
                           std::function<bool(const std::string&)> validate,
                           std::function<void(const std::string&)> actionOnOk)
    : Popup(stageToShowOn) {
    initialize(label,
               std::move(icon),
               defaultText,
               errorText,
               maxLength,
               std::move(validate),
               std::move(actionOnOk));
}

void AskTextPopup::initialize(const std::string& label,
                              std::shared_ptr<gdx::Group> icon,
                              const std::string& defaultText,
                              const std::string& errorText,
                              int maxLength,
                              std::function<bool(const std::string&)> validate,
                              std::function<void(const std::string&)> actionOnOk) {
    setName("AskTextPopup");

    if (!icon) {
        icon = defaultIcon();
    }

    auto wrapper = std::make_shared<gdx::Table>();
    wrapper->add(std::move(icon)).padRight(10.0f);
    wrapper->add(components::extensions::toLabel(label));
    add(std::move(wrapper)).colspan(2).row();

    auto nameField = std::make_shared<components::widgets::UncivTextField>(label, defaultText);
    const std::string disallowed = illegalChars;
    nameField->setTextFieldFilter(
        [disallowed](const components::widgets::TextFieldWithFixes&, char ch) {
            return disallowed.find(ch) == std::string::npos;
        });
    nameField->setMaxLength(maxLength);

    add(nameField).growX().colspan(2).row();

    auto errorLabel = components::extensions::toLabel(errorText);
    errorLabel->setColor(gdx::Color::RED);

    addCloseButton();
    addOKButton(
        [this, nameField, errorLabel, validate = std::move(validate)]() -> bool {
            const bool errorFound = validate && !validate(nameField->getText());
            if (errorFound) {
                row();
                add(errorLabel).colspan(2).center();
            }
            return !errorFound;
        },
        [nameField, actionOnOk = std::move(actionOnOk)]() {
            if (actionOnOk) {
                actionOnOk(nameField->getText());
            }
        });
    equalizeLastTwoButtonWidths();
    setKeyboardFocus(nameField.get());
}

} // namespace unciv::ui::popups
