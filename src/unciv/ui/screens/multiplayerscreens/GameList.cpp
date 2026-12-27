#include "unciv/ui/screens/multiplayerscreens/GameList.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace unciv::ui::screens::multiplayerscreens {

namespace {

// Container adding right-side padding matching `Container(image).apply { padRight(5f) }`.
class RightPaddedContainer : public gdx::Container {
public:
    RightPaddedContainer(std::shared_ptr<gdx::Actor> content, float padRightPx)
        : gdx::Container(std::move(content)), padRight_(padRightPx) {}

    float getPrefWidth() const override {
        const auto actor = getActor();
        return (actor ? actor->getWidth() : 0.0f) + padRight_;
    }

    float getPrefHeight() const override {
        const auto actor = getActor();
        return actor ? actor->getHeight() : 0.0f;
    }

    void layout() override {
        const auto actor = getActor();
        if (!actor) return;
        actor->setBounds(0.0f, 0.0f, actor->getWidth(), actor->getHeight());
        actor->validate();
    }

private:
    float padRight_ = 0.0f;
};

std::shared_ptr<gdx::TextButton> createGameButton(const std::string& gameName) {
    gdx::TextButton::TextButtonStyle style;
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getDefaultTextButtonStyle) {
        style = extHooks.getDefaultTextButtonStyle();
    }
    return std::make_shared<gdx::TextButton>(gameName, std::move(style));
}

} // namespace

// ============================================================================
// GameList::StatusIndicatorsGroup
// ============================================================================

float GameList::StatusIndicatorsGroup::getPrefWidth() const {
    float totalWidth = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        totalWidth += child->getPrefWidth();
    }
    return totalWidth;
}

float GameList::StatusIndicatorsGroup::getPrefHeight() const {
    float maxHeight = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        maxHeight = std::max(maxHeight, child->getPrefHeight());
    }
    return maxHeight;
}

void GameList::StatusIndicatorsGroup::layout() {
    const float h = std::max(getHeight(), getPrefHeight());
    float curX = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        const float cw = child->getPrefWidth();
        const float ch = child->getPrefHeight();
        child->setBounds(curX, (h - ch) * 0.5f, cw, ch);
        child->validate();
        curX += cw;
    }
}

// ============================================================================
// GameList::GameDisplay
// ============================================================================

GameList::GameDisplay::GameDisplay(std::string multiplayerGameName,
                                   std::optional<logic::GameInfoPreview> initialPreview,
                                   std::exception_ptr error,
                                   std::function<void(const std::string&)> onSelected)
    : preview(std::move(initialPreview)),
      gameButton(createGameButton(multiplayerGameName)),
      turnIndicator(createIndicator("OtherIcons/ExclamationMark")),
      errorIndicator(createIndicator("StatIcons/Malcontent")),
      refreshIndicator(createIndicator("EmojiIcons/Turn")),
      statusIndicators(std::make_shared<StatusIndicatorsGroup>()),
      gameName_(std::move(multiplayerGameName)),
      onSelected_(std::move(onSelected)) {
    pad(0.0f, 0.0f, 5.0f, 0.0f);

    updateTurnIndicator();
    updateErrorIndicator(error != nullptr);
    add(statusIndicators);
    add(gameButton);
    components::input::onClick(*this, [this]() {
        if (onSelected_) {
            onSelected_(gameName_);
        }
    });
    components::input::onClick(*gameButton, [this]() {
        if (onSelected_) {
            onSelected_(gameName_);
        }
    });

    auto isOurGame = [name = gameName_](const logic::multiplayer::HasMultiplayerGameName& ev) {
        return ev.getName() == name;
    };

    events.receive<logic::multiplayer::MultiplayerGameUpdateStarted>(
        isOurGame,
        [this]() {
            if (refreshIndicator && refreshIndicator->getParent() != statusIndicators.get()) {
                statusIndicators->addActor(refreshIndicator);
            }
        });
    events.receive<logic::multiplayer::MultiplayerGameUpdateEnded>(
        isOurGame,
        [this]() {
            if (refreshIndicator) {
                refreshIndicator->remove();
            }
        });
    events.receive<logic::multiplayer::MultiplayerGameUpdated>(
        isOurGame,
        [this](const logic::multiplayer::MultiplayerGameUpdated& ev) {
            preview = ev.preview;
            updateTurnIndicator();
        });
    events.receive<logic::multiplayer::MultiplayerGameUpdateSucceeded>(
        isOurGame,
        [this]() { updateErrorIndicator(false); });
    events.receive<logic::multiplayer::MultiplayerGameUpdateFailed>(
        isOurGame,
        [this]() { updateErrorIndicator(true); });
}

void GameList::GameDisplay::updateTurnIndicator() {
    if (!turnIndicator || !statusIndicators) {
        return;
    }
    if (isPlayersTurn()) {
        if (turnIndicator->getParent() != statusIndicators.get()) {
            statusIndicators->addActor(turnIndicator);
        }
    } else {
        turnIndicator->remove();
    }
}

void GameList::GameDisplay::updateErrorIndicator(bool hasError) {
    if (!errorIndicator || !statusIndicators) {
        return;
    }
    if (hasError) {
        if (errorIndicator->getParent() != statusIndicators.get()) {
            statusIndicators->addActor(errorIndicator);
        }
    } else {
        errorIndicator->remove();
    }
}

std::shared_ptr<gdx::Actor> GameList::GameDisplay::createIndicator(const std::string& imagePath) {
    auto image = images::ImageGetter::getImage(imagePath);
    components::extensions::setSize(*image, 50.0f);
    return std::make_shared<RightPaddedContainer>(std::move(image), 5.0f);
}

bool GameList::GameDisplay::isPlayersTurn() const {
    return preview.has_value() && logic::multiplayer::isUsersTurn(*preview);
}

int GameList::GameDisplay::compareTo(const GameDisplay& other) const {
    const bool ours = isPlayersTurn();
    const bool theirs = other.isPlayersTurn();
    if (ours != theirs) {
        // Games where it's the player's turn are displayed first, thus must get the lower number
        return ours ? -1 : 1;
    }
    if (gameName_ < other.gameName_) return -1;
    if (gameName_ > other.gameName_) return 1;
    return 0;
}

// ============================================================================
// GameList
// ============================================================================

GameList::GameList(std::function<void(const std::string&)> onSelectedCallback)
    : onSelected(std::move(onSelectedCallback)) {
    padTop(10.0f);
    padBottom(10.0f);

    events_.receive<logic::multiplayer::MultiplayerGameNameChanged>([this]() { update(); });

    update();
}

void GameList::update() {
    clearChildren();
    gameDisplays_.clear();

    if (!UncivGame::isCurrentInitialized() ||
        !UncivGame::current().isOnlineMultiplayerInitialized()) {
        return;
    }

    std::vector<std::shared_ptr<GameDisplay>> sortedDisplays;
    const auto trackedGames = UncivGame::current().onlineMultiplayer->games();
    sortedDisplays.reserve(trackedGames.size());

    for (const auto& mpGame : trackedGames) {
        if (!mpGame) continue;
        auto gameDisplay =
            std::make_shared<GameDisplay>(mpGame->name, mpGame->preview, mpGame->error, onSelected);
        gameDisplays_.insertOrAssign(mpGame->name, gameDisplay);
        sortedDisplays.push_back(std::move(gameDisplay));
    }

    std::stable_sort(sortedDisplays.begin(), sortedDisplays.end(),
                     [](const std::shared_ptr<GameDisplay>& lhs,
                        const std::shared_ptr<GameDisplay>& rhs) {
                         return lhs->compareTo(*rhs) < 0;
                     });

    for (auto& display : sortedDisplays) {
        addActor(std::move(display));
    }
    invalidateHierarchy();
}

float GameList::getPrefWidth() const {
    float maxWidth = 0.0f;
    for (const auto& child : children_) {
        if (!child) continue;
        maxWidth = std::max(maxWidth, child->getPrefWidth());
    }
    return maxWidth;
}

float GameList::getPrefHeight() const {
    float totalHeight = padTop_ + padBottom_;
    for (const auto& child : children_) {
        if (!child) continue;
        totalHeight += child->getPrefHeight();
    }
    return totalHeight;
}

void GameList::layout() {
    const float prefW = std::max(getWidth(), getPrefWidth());
    float currentY = std::max(getHeight(), getPrefHeight()) - padTop_;
    for (const auto& child : children_) {
        if (!child) continue;
        const float cw = child->getPrefWidth();
        const float ch = child->getPrefHeight();
        currentY -= ch;
        const float cx = (prefW - cw) * 0.5f;
        child->setBounds(cx, currentY, cw, ch);
        child->validate();
    }
}

} // namespace unciv::ui::screens::multiplayerscreens
