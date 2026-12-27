#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::popups {

/**
 * Popup prompting the user for a multiplayer server password and authenticating asynchronously.
 *
 * Mirrors `com.unciv.ui.popups.AuthPopup` 1:1.
 */
class AuthPopup : public Popup {
public:
    explicit AuthPopup(gdx::Stage& stage, std::function<void(bool)> authSuccessful = nullptr);
    explicit AuthPopup(screens::basescreen::BaseScreen& screen,
                       std::function<void(bool)> authSuccessful = nullptr);
    ~AuthPopup() override;

private:
    void addComponents(const std::string& headerLabelText);

    std::function<void(bool)> authSuccessful_;
    std::shared_ptr<components::widgets::UncivTextField> passwordField_;
    std::shared_ptr<gdx::TextButton> button_;
    gdx::TextButton::TextButtonStyle negativeButtonStyle_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::popups
