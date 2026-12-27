#include "unciv/ui/screens/worldscreen/status/MultiplayerStatusButton.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/MultiplayerStatusPopup.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace unciv::ui::screens::worldscreen::status {

namespace {

components::widgets::LoadingImage::Style makeMultiplayerLoadingStyle() {
    components::widgets::LoadingImage::Style style;
    style.idleImageName = "OtherIcons/Multiplayer";
    style.idleIconColor = gdx::Color::WHITE;
    style.minShowTime = 500;
    return style;
}

} // namespace

// ============================================================================
// MultiplayerStatusButton::TurnIndicator
// ============================================================================

MultiplayerStatusButton::TurnIndicator::TurnIndicator()
    : gameAmount(std::make_shared<gdx::Label>("2", basescreen::BaseScreen::defaultLabelStyle)),
      image(images::ImageGetter::getImage("OtherIcons/ExclamationMark")),
      flash(
          "StatusButton color flash",
          [weakImage = std::weak_ptr<gdx::Image>(image),
           weakAmount = std::weak_ptr<gdx::Label>(gameAmount)]() {
              if (auto img = weakImage.lock()) {
                  img->setColor(gdx::Color::WHITE);
              }
              if (auto amt = weakAmount.lock()) {
                  amt->setColor(gdx::Color::WHITE);
              }
          },
          [weakImage = std::weak_ptr<gdx::Image>(image),
           weakAmount = std::weak_ptr<gdx::Label>(gameAmount)]() {
              if (auto img = weakImage.lock()) {
                  img->setColor(gdx::Color::ORANGE);
              }
              if (auto amt = weakAmount.lock()) {
                  amt->setColor(gdx::Color::ORANGE);
              }
          }) {
    if (image) {
        components::extensions::setSize(*image, 30.0f);
        addActor(image);
    }
}

MultiplayerStatusButton::TurnIndicator::~TurnIndicator() {
    dispose();
}

void MultiplayerStatusButton::TurnIndicator::update(int gamesWithUpdates) {
    if (gamesWithUpdates < 2) {
        if (gameAmount) {
            gameAmount->remove();
        }
    } else if (gameAmount) {
        gameAmount->setText(models::translations::tr(gamesWithUpdates));
        // Mirror libGDX Group.addActorAt semantics (remove before re-inserting at index 0).
        gameAmount->remove();
        addActorAt(0, gameAmount);
    }
    invalidateHierarchy();
}

void MultiplayerStatusButton::TurnIndicator::dispose() {
    flash.stop();
}

float MultiplayerStatusButton::TurnIndicator::getPrefWidth() const {
    float totalWidth = 0.0f;
    for (const auto& child : children_) {
        if (!child) {
            continue;
        }
        const float cw = child->getWidth() > 0.0f ? child->getWidth() : child->getPrefWidth();
        totalWidth += cw;
    }
    return totalWidth;
}

float MultiplayerStatusButton::TurnIndicator::getPrefHeight() const {
    float maxHeight = 0.0f;
    for (const auto& child : children_) {
        if (!child) {
            continue;
        }
        const float ch = child->getHeight() > 0.0f ? child->getHeight() : child->getPrefHeight();
        maxHeight = std::max(maxHeight, ch);
    }
    return maxHeight;
}

void MultiplayerStatusButton::TurnIndicator::layout() {
    const float h = std::max(getHeight(), getPrefHeight());
    float curX = 0.0f;
    for (const auto& child : children_) {
        if (!child) {
            continue;
        }
        const float cw = child->getWidth() > 0.0f ? child->getWidth() : child->getPrefWidth();
        const float ch = child->getHeight() > 0.0f ? child->getHeight() : child->getPrefHeight();
        child->setBounds(curX, (h - ch) * 0.5f, cw, ch);
        child->validate();
        curX += cw;
    }
}

// ============================================================================
// MultiplayerStatusButton
// ============================================================================

MultiplayerStatusButton::MultiplayerStatusButton(
    basescreen::BaseScreen& screen,
    std::shared_ptr<logic::multiplayer::MultiplayerGamePreview> curGame)
    : gdx::Button(basescreen::BaseScreen::defaultButtonStyle),
      curGameName_(curGame ? std::optional<std::string>(curGame->name) : std::nullopt),
      loadingImage_(std::make_shared<components::widgets::LoadingImage>(
          40.0f, makeMultiplayerLoadingStyle())),
      turnIndicator_(std::make_shared<TurnIndicator>()),
      gameNamesWithCurrentTurn_(getInitialGamesWithCurrentTurn()),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    turnIndicatorCell_ = &add().padTop(10.0f).padBottom(10.0f);
    add(loadingImage_).pad(5.0f);

    // No flash since this is just the initial construction.
    updateTurnIndicator(false);

    auto token = aliveToken_;
    events_.receive<logic::multiplayer::MultiplayerGameUpdated>(
        [this, token](const logic::multiplayer::MultiplayerGameUpdated& event) {
            if (!token->load()) {
                return;
            }
            const bool shouldUpdate = logic::multiplayer::isUsersTurn(event.preview)
                                          ? gameNamesWithCurrentTurn_.insert(event.name).second
                                          : (gameNamesWithCurrentTurn_.erase(event.name) > 0);
            if (shouldUpdate) {
                utils::Concurrency::runOnGLThread([this, token]() {
                    if (!token->load()) {
                        return;
                    }
                    updateTurnIndicator();
                });
            }
        });

    auto curGameFilter = [this](const logic::multiplayer::HasMultiplayerGameName& event) -> bool {
        return curGameName_.has_value() && event.getName() == *curGameName_;
    };

    events_.receive<logic::multiplayer::MultiplayerGameNameChanged>(
        curGameFilter,
        [this](const logic::multiplayer::MultiplayerGameNameChanged& event) {
            curGameName_ = event.newName;
        });

    events_.receive<logic::multiplayer::MultiplayerGameUpdateStarted>(
        curGameFilter,
        [this]() { startLoading(); });

    events_.receive<logic::multiplayer::MultiplayerGameUpdateEnded>(
        curGameFilter,
        [this]() { stopLoading(); });

    basescreen::BaseScreen* screenPtr = &screen;
    components::input::onClick(*this, [screenPtr]() {
        if (screenPtr != nullptr) {
            auto popup = std::make_shared<MultiplayerStatusPopup>(*screenPtr);
            popup->open();
        }
    });
}

MultiplayerStatusButton::~MultiplayerStatusButton() {
    dispose();
}

void MultiplayerStatusButton::startLoading() {
    if (loadingImage_) {
        loadingImage_->show();
    }
}

void MultiplayerStatusButton::stopLoading() {
    if (loadingImage_) {
        loadingImage_->hide();
    }
}

std::unordered_set<std::string> MultiplayerStatusButton::getInitialGamesWithCurrentTurn() const {
    if (!UncivGame::isCurrentInitialized() || !UncivGame::current().onlineMultiplayer) {
        return {};
    }
    return findGamesToBeNotifiedAbout(UncivGame::current().onlineMultiplayer->games());
}

std::unordered_set<std::string> MultiplayerStatusButton::findGamesToBeNotifiedAbout(
    const gdx::OrderedSet<std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>>& games)
    const {
    std::unordered_set<std::string> result;
    for (const auto& game : games) {
        if (!game) {
            continue;
        }
        if (curGameName_.has_value() && game->name == *curGameName_) {
            continue;
        }
        if (game->preview.has_value() && logic::multiplayer::isUsersTurn(*game->preview)) {
            result.insert(game->name);
        }
    }
    return result;
}

void MultiplayerStatusButton::updateTurnIndicator(bool flash) {
    if (turnIndicatorCell_ != nullptr) {
        if (gameNamesWithCurrentTurn_.empty()) {
            turnIndicatorCell_->clearActor();
        } else {
            turnIndicatorCell_->setActor(turnIndicator_);
            if (turnIndicator_) {
                turnIndicator_->update(static_cast<int>(gameNamesWithCurrentTurn_.size()));
            }
        }
    }

    // Flash so the user sees a better update.
    if (flash && turnIndicator_) {
        turnIndicator_->flash.start(
            std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(3)));
    }
}

void MultiplayerStatusButton::dispose() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
    events_.stopReceiving();
    if (turnIndicator_) {
        turnIndicator_->dispose();
    }
    if (loadingImage_) {
        loadingImage_->dispose();
    }
}

} // namespace unciv::ui::screens::worldscreen::status
