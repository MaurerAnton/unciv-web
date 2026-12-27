#include "unciv/ui/screens/pickerscreens/CityRenamePopup.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"

#include <string>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

CityRenamePopup::CityRenamePopup(basescreen::BaseScreen& screenRef,
                                 view::CityView cityViewVal,
                                 std::function<void()> actionOnCloseCb)
    : screen(screenRef),
      cityView(std::move(cityViewVal)),
      actionOnClose(std::move(actionOnCloseCb)) {
    popup_ = std::make_shared<popups::AskTextPopup>(
        screen,
        "Please enter a new name for your city",
        nullptr,
        models::translations::tr(cityView.name(), true),
        "Invalid input! Please enter a different string.",
        32,
        [](const std::string& text) { return !text.empty(); },
        [cityViewCopy = cityView, onClose = actionOnClose](const std::string& text) mutable {
            cityViewCopy.tryRenameCity(text);
            if (onClose) {
                onClose();
            }
        });
    popup_->open();
}

void CityRenamePopup::registerRuntimeHooks() {
    auto hooks = cityscreen::CityScreen::getRuntimeHooks();
    if (!hooks.openCityRenamePopup) {
        hooks.openCityRenamePopup = [](basescreen::BaseScreen& targetScreen,
                                       view::CityView targetCityView,
                                       std::function<void()> onClose) {
            CityRenamePopup(targetScreen, std::move(targetCityView), std::move(onClose));
        };
        cityscreen::CityScreen::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::ui::screens::pickerscreens
