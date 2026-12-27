#pragma once

#include "unciv/ui/popups/AskTextPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CityView.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::pickerscreens {

/**
 * Popup to allow renaming a `cityView`.
 *
 * Note - The translated name will be offered, and translation markers are removed.
 * The saved name will not treat translation in any way, so possibly the user will see
 * their text unexpectedly translated if there is a translation entry for it.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.CityRenamePopup` 1:1.
 */
class CityRenamePopup {
public:
    basescreen::BaseScreen& screen;
    view::CityView cityView;
    std::function<void()> actionOnClose;

    CityRenamePopup(basescreen::BaseScreen& screenRef,
                    view::CityView cityViewVal,
                    std::function<void()> actionOnCloseCb);

    const std::shared_ptr<popups::AskTextPopup>& getPopup() const noexcept { return popup_; }

    /**
     * Registers `CityRenamePopup` on `CityScreen::RuntimeHooks::openCityRenamePopup` while
     * preserving any already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

private:
    std::shared_ptr<popups::AskTextPopup> popup_;
};

} // namespace unciv::ui::screens::pickerscreens
