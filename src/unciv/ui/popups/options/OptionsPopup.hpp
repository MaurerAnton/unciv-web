#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/ui/popups/options/OptionsPopupPages.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::popups::options {

class OptionsPopupTab;

/**
 * The Options (Settings) Popup.
 *
 * Mirrors `com.unciv.ui.popups.options.OptionsPopup : Popup(screen.stage, Scrollability.None), OptionsPopupHelpers` 1:1.
 * Implemented as a `gdx::Table` subclass placed on `stageToShowOn`, integrating with
 * `BaseScreen`/`WorldScreen`/`MainMenuScreen` via [OptionsPopupHelpers::RuntimeHooks].
 */
class OptionsPopup : public gdx::Table, public OptionsPopupHelpers {
public:
    /** Default selected page (`OptionsPopup.defaultPage`). */
    static constexpr OptionsPopupPages defaultPage = OptionsPopupPages::Gameplay;

    /** Stage that owns this popup when opened (`Popup.stageToShowOn`). */
    gdx::Stage* stageToShowOn = nullptr;

    /** Active game instance (`OptionsPopup.game`). */
    UncivGame* game = nullptr;

    /** Active game settings (`OptionsPopup.settings`). */
    models::metadata::GameSettings* settings = nullptr;

    /** Inner content table mirroring `Popup.innerTable`. */
    std::shared_ptr<gdx::Table> innerTable;

    /** Whether clicking outside [innerTable] closes this popup (`Popup.clickBehindToClose`). */
    bool clickBehindToClose = true;

    /** Main tabbed pager hosting all visible [OptionsPopupTab] pages (`OptionsPopup.tabs`). */
    std::shared_ptr<components::widgets::TabbedPager> tabs;

    /** Minimum width for right-hand control widgets (`OptionsPopup.rightWidgetMinWidth`). */
    float rightWidgetMinWidth = 240.0f;

    /** Minimum width of the tab pager (`OptionsPopup.tabMinWidth`). */
    float tabMinWidth = 0.0f;

    /** Callbacks invoked when this popup is shown (`Popup.showListeners`). */
    std::vector<std::function<void()>> showListeners;

    /** Callbacks invoked when this popup is closed (`Popup.closeListeners`). */
    std::vector<std::function<void()>> closeListeners;

    /**
     * Primary constructor mirroring `OptionsPopup(screen, selectPage, withDebug, onClose, subSelect)`.
     */
    explicit OptionsPopup(screens::basescreen::BaseScreen* screen,
                          OptionsPopupPages selectPage = defaultPage,
                          bool withDebug = false,
                          std::function<void()> onClose = {},
                          std::optional<std::string> subSelect = std::nullopt);

    /**
     * Standalone constructor allowing direct instantiation on a `gdx::Stage` and `UncivGame`
     * without requiring a concrete `BaseScreen` subclass.
     */
    OptionsPopup(gdx::Stage* stage,
                 UncivGame* gameInstance,
                 bool isPortrait = false,
                 OptionsPopupPages selectPage = defaultPage,
                 bool withDebug = false,
                 std::function<void()> onClose = {},
                 std::optional<std::string> subSelect = std::nullopt);

    ~OptionsPopup() override = default;

    // OptionsPopupHelpers overrides
    float getRightWidgetMinWidth() const override { return rightWidgetMinWidth; }
    OptionsPopupPages getActivePage() const override;

    /** Opens this popup onto [stageToShowOn], packs, centers, and triggers [setVisible](true). */
    virtual void open(bool force = false);

    /** Closes this popup, clears music change callbacks, saves settings, and triggers [onClose]. */
    virtual void close();

    /**
     * Shows or hides this popup; on first show, applies `subSelect` and activates `selectPage`.
     * Mirrors `OptionsPopup.setVisible(visible: Boolean)`.
     */
    void setVisible(bool visible);

    bool isOpen() const noexcept { return isOpen_; }

    const gdx::OrderedMap<OptionsPopupPages, std::shared_ptr<OptionsPopupTab>>&
    getPageIndex() const noexcept {
        return pageIndex_;
    }

private:
    void initialize(screens::basescreen::BaseScreen* screen, bool isPortrait, bool withDebug);

    OptionsPopupPages selectPage_ = defaultPage;
    std::function<void()> onClose_;
    std::optional<std::string> subSelect_;
    gdx::OrderedMap<OptionsPopupPages, std::shared_ptr<OptionsPopupTab>> pageIndex_;
    bool isOpen_ = false;
};

} // namespace unciv::ui::popups::options
