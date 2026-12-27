#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <memory>

namespace unciv::ui::popups {

/**
 * Mini popup that displays "Loading..." and opens itself immediately.
 *
 * Not to be confused with `LoadingScreen`, which preserves the background as a screenshot
 * and uses this popup once the screenshot is on-screen.
 *
 * Mirrors `com.unciv.ui.popups.LoadingPopup` 1:1.
 */
class LoadingPopup : public Popup {
public:
    explicit LoadingPopup(screens::basescreen::BaseScreen& screen);
    explicit LoadingPopup(gdx::Stage& stage);
    ~LoadingPopup() override = default;

    /**
     * Preferred shared-ownership factory constructing the popup and opening it once its
     * `std::shared_ptr` control block is established so the stage retains ownership.
     */
    static std::shared_ptr<LoadingPopup> create(screens::basescreen::BaseScreen& screen);
    static std::shared_ptr<LoadingPopup> create(gdx::Stage& stage);

private:
    struct DeferOpenTag {};

    LoadingPopup(DeferOpenTag, screens::basescreen::BaseScreen& screen);
    LoadingPopup(DeferOpenTag, gdx::Stage& stage);

    void initializeContent();
};

} // namespace unciv::ui::popups
