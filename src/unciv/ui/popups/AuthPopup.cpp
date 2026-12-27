#include "unciv/ui/popups/AuthPopup.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace unciv::ui::popups {

AuthPopup::AuthPopup(gdx::Stage& stage, std::function<void(bool)> authSuccessful)
    : Popup(stage),
      authSuccessful_(std::move(authSuccessful)),
      passwordField_(std::make_shared<components::widgets::UncivTextField>("Password")),
      button_(components::extensions::toTextButton("Authenticate")),
      negativeButtonStyle_(getNamedTextButtonStyle("negative")),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    setName("AuthPopup");
    passwordField_->setPasswordMode(true);

    components::input::onClick(*button_, [this, alive = aliveToken_]() {
        const std::string password = passwordField_->getText();
        utils::Concurrency::run([this, alive, password]() {
            try {
                if (!UncivGame::isCurrentInitialized() || !UncivGame::current().onlineMultiplayer) {
                    throw std::runtime_error("Online multiplayer is not initialized");
                }
                UncivGame::current().onlineMultiplayer->multiplayerServer.authenticate(password);
                utils::Concurrency::runOnGLThread([this, alive]() {
                    if (!alive || !alive->load()) {
                        return;
                    }
                    auto selfGuard = weak_from_this().lock();
                    if (authSuccessful_) {
                        authSuccessful_(true);
                    }
                    close();
                });
            } catch (const std::exception&) {
                utils::Concurrency::runOnGLThread([this, alive]() {
                    if (!alive || !alive->load()) {
                        return;
                    }
                    clear();
                    addComponents("Authentication failed");
                });
            }
        });
    });

    addComponents("Please enter your server password");
}

AuthPopup::AuthPopup(screens::basescreen::BaseScreen& screen,
                     std::function<void(bool)> authSuccessful)
    : AuthPopup(resolveStage(screen), std::move(authSuccessful)) {}

AuthPopup::~AuthPopup() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

void AuthPopup::addComponents(const std::string& headerLabelText) {
    addGoodSizedLabel(headerLabelText).colspan(2).row();
    add(passwordField_).colspan(2).growX().pad(16.0f, 0.0f, 16.0f, 0.0f).row();
    addCloseButton(Constants::close, std::nullopt, negativeButtonStyle_, [this]() {
        if (authSuccessful_) {
            authSuccessful_(false);
        }
    }).growX().padRight(8.0f);
    add(button_).growX().padLeft(8.0f);
}

} // namespace unciv::ui::popups
