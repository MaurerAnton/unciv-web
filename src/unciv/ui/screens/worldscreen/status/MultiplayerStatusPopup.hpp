#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::worldscreen::status {

/**
 * Popup listing tracked online multiplayer games in a [PickerPane] so the player can inspect
 * status details and switch directly to another multiplayer game.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.MultiplayerStatusPopup : Popup(screen)` 1:1.
 */
class MultiplayerStatusPopup : public popups::Popup {
public:
    /**
     * Adapter exposing the `PickerPane` surface used by [MultiplayerStatusPopup], decoupling
     * this module from the not-yet-translated `pickerscreens::PickerPane` while providing a
     * complete built-in Scene2D `PickerPane` layout when no hook is registered.
     */
    struct PickerPaneHandle {
        std::shared_ptr<gdx::Table> actor;
        std::shared_ptr<gdx::Table> topTable;
        std::shared_ptr<gdx::Table> bottomTable;
        std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
        std::shared_ptr<gdx::TextButton> closeButton;
        std::shared_ptr<gdx::Label> descriptionLabel;
        std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;
        std::shared_ptr<gdx::Group> rightSideGroup;
        std::shared_ptr<gdx::TextButton> rightSideButton;
        std::function<void(bool enabled)> setRightSideButtonEnabledFn;

        void setRightSideButtonEnabled(bool enabled);
    };

    /**
     * Runtime hooks decoupling [MultiplayerStatusPopup] from `pickerscreens::PickerPane`.
     */
    struct RuntimeHooks {
        /** Mirrors `PickerPane()`. */
        std::function<PickerPaneHandle()> createPickerPane;
    };

    PickerPaneHandle pickerPane;
    std::shared_ptr<logic::multiplayer::MultiplayerGamePreview> selectedGame;

    explicit MultiplayerStatusPopup(basescreen::BaseScreen& screen);
    ~MultiplayerStatusPopup() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static PickerPaneHandle createDefaultPickerPane();
    void gameSelected(const std::string& gameName);
};

} // namespace unciv::ui::screens::worldscreen::status
