#include "unciv/ui/screens/pickerscreens/UnitRenamePopup.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AskTextPopup.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

UnitRenamePopup::UnitRenamePopup(basescreen::BaseScreen& screenRef,
                                 view::MapUnitView unitView,
                                 std::function<void()> onCloseAction)
    : screen(screenRef), unit(std::move(unitView)), actionOnClose(std::move(onCloseAction)) {
    const std::string baseUnitName = unit.getBaseUnit().name;
    const std::string defaultName = models::translations::tr(baseUnitName, true);
    const std::string initialText = unit.instanceName().value_or(defaultName);

    auto unitIcon = components::extensions::surroundWithCircle(
        images::ImageGetter::getUnitIcon(unit.getBaseUnit()), 80.0f);

    auto popup = std::make_shared<popups::AskTextPopup>(
        screen,
        std::string("Choose name for [") + baseUnitName + "]",
        std::move(unitIcon),
        initialText,
        "Invalid input! Please enter a different string.",
        32,
        std::function<bool(const std::string&)>{},
        [unitCopy = unit, defaultName, onClose = actionOnClose](const std::string& userInput) mutable {
            // If the user inputs an empty string OR the original name, clear the unit
            // instanceName so the base name is used.
            if (userInput.empty() || userInput == defaultName) {
                unitCopy.trySetInstanceName(std::nullopt);
            } else {
                unitCopy.trySetInstanceName(userInput);
            }
            if (onClose) {
                onClose();
            }
        });
    popup->open();
}

} // namespace unciv::ui::screens::pickerscreens
