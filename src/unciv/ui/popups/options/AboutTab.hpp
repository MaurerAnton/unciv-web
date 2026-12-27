#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <memory>

namespace unciv::ui::popups::options {

/**
 * The "About" tab inside [OptionsPopup], also exposing [asTable] for standalone popups.
 *
 * Mirrors `com.unciv.ui.popups.options.AboutTab` 1:1.
 */
class AboutTab : public OptionsPopupTab {
public:
    explicit AboutTab(OptionsPopup& optionsPopup);
    ~AboutTab() override = default;

    /** Get "About" content in a separate Table without the [OptionsPopupTab] contract. */
    static std::shared_ptr<gdx::Table> asTable();

private:
    static void renderTo(gdx::Table& table);
};

} // namespace unciv::ui::popups::options
