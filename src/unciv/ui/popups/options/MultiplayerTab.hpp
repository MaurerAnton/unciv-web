#pragma once

#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/TextFieldWithFixes.hpp"
#include "unciv/ui/popups/options/MultiplayerSelectBoxHelpers.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * The "Multiplayer" tab inside [OptionsPopup], configuring status button visibility,
 * refresh intervals, Android turn checker options, turn notification sounds, custom
 * multiplayer server URL validation and connection probing, and server password management.
 *
 * Mirrors `com.unciv.ui.popups.options.MultiplayerTab` 1:1.
 */
class MultiplayerTab : public OptionsPopupTab, public MultiplayerSelectBoxHelpers {
public:
    explicit MultiplayerTab(OptionsPopup& optionsPopup);
    ~MultiplayerTab() override = default;

    void lateInitialize() override;

private:
    logic::multiplayer::storage::MultiplayerServer* getMpServer() const;

    void addMultiplayerServerOptions(
        const std::vector<std::shared_ptr<RefreshSelectOptions>>& toUpdate);

    std::shared_ptr<RefreshSelectOptions> addTurnCheckerOptions();

    void successfullyConnectedToServer(
        std::function<void(bool connectionSuccess, std::optional<bool> authSuccess)> action);

    void setPassword(const std::string& password, OptionsPopup& popup);

    void successfullySetPassword(
        const std::string& password,
        std::function<void(bool success, std::exception_ptr error)> action);

    static void fixTextFieldUrlOnType(components::widgets::TextFieldWithFixes& textField);
    static std::string collapseMultipleSlashes(const std::string& input);
    static std::string validateAndNormalizeServerUrl(const std::string& rawUrl);

    models::metadata::GameSettings::GameSettingsMultiplayer& mpSettings_;
};

} // namespace unciv::ui::popups::options
