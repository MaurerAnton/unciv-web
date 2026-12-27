#include "unciv/ui/screens/newgamescreen/PlayerPickerTable.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/IdChecker.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/newgamescreen/NationTable.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

// UTF-8 hex escapes for U+2714 heavy checkmark and U+2718 heavy ballot x (pure ASCII source).
constexpr const char* kHeavyCheckmark = "\xE2\x9C\x94";
constexpr const char* kHeavyBallotX = "\xE2\x9C\x98";

std::mutex& playerPickerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PlayerPickerTable::RuntimeHooks& playerPickerHooksSlot() {
    static PlayerPickerTable::RuntimeHooks hooks;
    return hooks;
}

void assignNationTransientFromRuleset(models::metadata::Player& player,
                                      const models::ruleset::Ruleset* ruleset) {
    if (ruleset == nullptr) {
        return;
    }
    if (const auto* nationPtr = ruleset->nations.getPtr(player.chosenCiv)) {
        player.setNationTransient(
            std::make_shared<models::ruleset::nation::Nation>(*nationPtr));
    }
}

class AnyEventCallbackListener final : public gdx::EventListener {
public:
    explicit AnyEventCallbackListener(std::function<void()> cb) : cb_(std::move(cb)) {}

    bool handle(gdx::Event&) override {
        if (cb_) {
            cb_();
        }
        return true;
    }

private:
    std::function<void()> cb_;
};

} // namespace

// ============================================================================
// PlayerPickerTable hooks & static helpers
// ============================================================================

void PlayerPickerTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(playerPickerHooksMutex());
    playerPickerHooksSlot() = std::move(hooks);
}

PlayerPickerTable::RuntimeHooks PlayerPickerTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(playerPickerHooksMutex());
    return playerPickerHooksSlot();
}

void PlayerPickerTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(playerPickerHooksMutex());
    playerPickerHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& PlayerPickerTable::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const auto* s = hooks.getSkinStrings()) {
            return *s;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* s = extHooks.getSkinStrings()) {
            return *s;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

std::vector<logic::multiplayer::FriendList::Friend> PlayerPickerTable::currentFriendsList() {
    if (!UncivGame::isCurrentInitialized()) {
        return {};
    }
    logic::multiplayer::FriendList friendList;
    return friendList.listOfFriends;
}

// ============================================================================
// PlayerPickerTable construction & initialization
// ============================================================================

PlayerPickerTable::PlayerPickerTable(PreviousScreenContext previousScreenContext,
                                     models::metadata::GameParameters& gameParams,
                                     float blockWidth)
    : gdx::Table(),
      previousScreen(std::move(previousScreenContext)),
      gameParameters(&gameParams),
      playerListTable(std::make_shared<gdx::Table>()) {
    initialize(blockWidth);
}

PlayerPickerTable::PlayerPickerTable(IPreviousScreen& previousScreenRef,
                                     models::metadata::GameParameters& gameParams,
                                     float blockWidth)
    : gdx::Table(),
      gameParameters(&gameParams),
      playerListTable(std::make_shared<gdx::Table>()) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.resolvePreviousScreen) {
        previousScreen = hooks.resolvePreviousScreen(previousScreenRef);
    }
    previousScreen.rawPreviousScreen = &previousScreenRef;
    initialize(blockWidth);
}

void PlayerPickerTable::initialize(float blockWidth) {
    const float stageWidth = previousScreen.stage ? previousScreen.stage->getWidth() : 1280.0f;
    civBlocksWidth = (blockWidth <= 10.0f) ? (stageWidth / 3.0f - 5.0f) : blockWidth;

    if (gameParameters != nullptr) {
        for (auto& player : gameParameters->players) {
            // Stop people from getting other users' IDs and cheating with them in multiplayer games
            player.playerId.clear();
        }
        gameParameters->shufflePlayerOrder = false;
    }

    top();

    auto shuffleCheckbox = components::extensions::toCheckBox(
        "Shuffle Civ Order at Start",
        false,
        [this](bool checked) {
            if (gameParameters != nullptr) {
                gameParameters->shufflePlayerOrder = checked;
            }
        });
    add(shuffleCheckbox).padTop(5.0f).padBottom(5.0f).row();

    playerListScrollPane_ =
        std::make_shared<components::widgets::AutoScrollPane>(playerListTable);
    playerListScrollPane_->setOverscroll(false, false);
    add(playerListScrollPane_).width(civBlocksWidth);

    update();

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings();
    setBackground(skinStrings.getUiBackground(
        "NewGameScreen/PlayerPickerTable", std::nullopt, skinStrings.skinConfig.clearColor));
}

// ============================================================================
// PlayerPickerTable update & state management
// ============================================================================

void PlayerPickerTable::update(const std::string& desiredCiv) {
    playerListTable->clearChildren();
    if (gameParameters == nullptr) {
        return;
    }

    const models::ruleset::Ruleset* ruleset = previousScreen.ruleset;
    reassignRemovedModReferences();

    auto isChoosable = [](const models::ruleset::nation::Nation& nation) {
        return (nation.isMajorCiv() || nation.isSpectator()) &&
               !nation.hasUnique(models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames);
    };

    std::size_t newRulesetPlayableCivs = 0;
    if (ruleset != nullptr) {
        for (const auto& [name, nation] : ruleset->nations) {
            (void)name;
            if (isChoosable(nation)) {
                ++newRulesetPlayableCivs;
            }
        }
    }

    if (gameParameters->players.size() > newRulesetPlayableCivs && newRulesetPlayableCivs > 0) {
        utils::removeRange(gameParameters->players,
                           static_cast<int>(newRulesetPlayableCivs),
                           static_cast<int>(gameParameters->players.size()));
    }

    if (!desiredCiv.empty()) {
        assignDesiredCiv(desiredCiv);
    }

    for (std::size_t idx = 0; idx < gameParameters->players.size(); ++idx) {
        playerListTable->add(getPlayerTable(idx)).width(civBlocksWidth).padBottom(10.0f).row();
    }

    const bool isRandomNumberOfPlayers = gameParameters->randomNumberOfPlayers;
    if (isRandomNumberOfPlayers) {
        randomNumberLabel_ = std::make_shared<components::widgets::WrappableLabel>(
            "", civBlocksWidth - 20.0f, gdx::Color::GOLD);
        playerListTable->add(randomNumberLabel_).fillX().pad(0.0f, 10.0f, 20.0f, 10.0f).row();
        updateRandomNumberLabel();
    } else {
        randomNumberLabel_.reset();
    }

    if (!locked && gameParameters->players.size() < newRulesetPlayableCivs) {
        auto plusLabel = components::extensions::toLabel("+", images::ImageGetter::charcoal(), 30);
        plusLabel->setAlignment(gdx::Align::center);
        auto addPlayerButton = components::extensions::surroundWithCircle(plusLabel, 50.0f);
        components::input::onClick(*addPlayerButton, [this, isRandomNumberOfPlayers]() {
            if (gameParameters == nullptr) {
                return;
            }
            // no random mode - add first not spectator civ if still available
            models::metadata::Player newPlayer;
            if (noRandom || isRandomNumberOfPlayers) {
                const auto available = getAvailablePlayerCivs();
                if (!available.empty()) {
                    const auto* chosen = available.front();
                    newPlayer = models::metadata::Player(
                        std::make_shared<models::ruleset::nation::Nation>(*chosen),
                        chosen->name,
                        models::metadata::PlayerType::AI);
                } else {
                    // Spectators can only be Humans
                    newPlayer = models::metadata::Player(
                        Constants::spectator, models::metadata::PlayerType::Human);
                    assignNationTransientFromRuleset(newPlayer, previousScreen.ruleset);
                }
            } else {
                newPlayer = models::metadata::Player(); // normal: add random AI
            }
            gameParameters->players.push_back(std::move(newPlayer));
            update();
        });
        playerListTable->add(addPlayerButton).pad(10.0f);
    }

    // enable start game when at least one human player and they're not alone
    std::size_t humanPlayerCount = 0;
    for (const auto& player : gameParameters->players) {
        if (player.playerType == models::metadata::PlayerType::Human) {
            ++humanPlayerCount;
        }
    }
    const bool isValid =
        humanPlayerCount >= 1 && (isRandomNumberOfPlayers || gameParameters->players.size() >= 2);
    if (previousScreen.setRightSideButtonEnabled) {
        previousScreen.setRightSideButtonEnabled(isValid);
    }
}

void PlayerPickerTable::updateRandomNumberLabel() {
    if (!randomNumberLabel_ || gameParameters == nullptr) {
        return;
    }

    const std::string playerRange =
        (gameParameters->minNumberOfPlayers == gameParameters->maxNumberOfPlayers)
            ? models::translations::tr(gameParameters->minNumberOfPlayers)
            : (std::to_string(gameParameters->minNumberOfPlayers) + " - " +
               std::to_string(gameParameters->maxNumberOfPlayers));

    const std::string numberOfExplicitPlayersText =
        (gameParameters->players.size() == 1)
            ? std::string("The number of players will be adjusted")
            : ("These [" + std::to_string(gameParameters->players.size()) +
               "] players will be adjusted");

    const std::string text =
        "[" + numberOfExplicitPlayersText + "] to [" + playerRange +
        "] actual players by adding random AI's or by randomly omitting AI's.";

    randomNumberLabel_->setWrap(false);
    randomNumberLabel_->setAlignment(gdx::Align::center);
    randomNumberLabel_->setText(models::translations::tr(text));
    randomNumberLabel_->setWrap(true);
}

void PlayerPickerTable::reassignRemovedModReferences() {
    if (gameParameters == nullptr || previousScreen.ruleset == nullptr) {
        return;
    }
    const auto& nations = previousScreen.ruleset->nations;
    for (auto& player : gameParameters->players) {
        const auto* nation = nations.getPtr(player.chosenCiv);
        if (nation == nullptr || nation->isCityState() ||
            nation->hasUnique(models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            player.chosenCiv = Constants::random;
        }
    }
}

void PlayerPickerTable::assignDesiredCiv(const std::string& desiredCiv) {
    if (gameParameters == nullptr) {
        return;
    }
    // No auto-select if desiredCiv already used
    for (const auto& player : gameParameters->players) {
        if (player.chosenCiv == desiredCiv) {
            return;
        }
    }
    // Do auto-select, silently no-op if no suitable slot (human with 'random' choice)
    for (auto& player : gameParameters->players) {
        if (player.chosenCiv == Constants::random &&
            player.playerType == models::metadata::PlayerType::Human) {
            player.chosenCiv = desiredCiv;
            assignNationTransientFromRuleset(player, previousScreen.ruleset);
            break;
        }
    }
}

// ============================================================================
// Player row construction
// ============================================================================

std::shared_ptr<gdx::Table> PlayerPickerTable::getPlayerTable(std::size_t playerIndex) {
    auto playerTable = std::make_shared<gdx::Table>();
    playerTable->pad(5.0f);

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings();
    playerTable->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/PlayerPickerTable/PlayerTable",
        std::nullopt,
        components::extensions::darken(skinStrings.skinConfig.baseColor, 0.8f)));

    const models::metadata::Player& player = gameParameters->players[playerIndex];

    auto nationTable = getNationTable(player);
    playerTable->add(nationTable).left();

    auto playerTypeTextButton =
        components::extensions::toTextButton(models::metadata::playerTypeName(player.playerType));
    playerTable->add(playerTypeTextButton).width(100.0f).pad(5.0f).right();

    auto updatePlayerTypeButtonEnabled = [this, playerIndex, playerTypeTextButton]() {
        if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
            return;
        }
        const auto& currentPlayer = gameParameters->players[playerIndex];
        bool enabled = true;
        if (currentPlayer.playerType == models::metadata::PlayerType::AI) {
            // Can always change AI to Human
            enabled = true;
        } else if (currentPlayer.chosenCiv == Constants::spectator) {
            // Cannot change Spectator player to AI type
            enabled = false;
        } else if (gameParameters->randomNumberOfPlayers &&
                   currentPlayer.chosenCiv == Constants::random) {
            // In randomNumberOfPlayers mode, don't let the user choose random AI's
            enabled = false;
        } else {
            enabled = true;
        }
        components::extensions::setEnabled(*playerTypeTextButton, enabled);
    };
    updatePlayerTypeButtonEnabled();

    components::input::onClick(*nationTable, [this, playerIndex, updatePlayerTypeButtonEnabled]() {
        if (locked || gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
            return;
        }
        const auto& currentPlayer = gameParameters->players[playerIndex];
        const bool effectiveNoRandom =
            noRandom || (gameParameters->randomNumberOfPlayers &&
                         currentPlayer.playerType == models::metadata::PlayerType::AI);
        popupNationPicker(playerIndex, effectiveNoRandom);
        updatePlayerTypeButtonEnabled();
    });

    components::input::onClick(*playerTypeTextButton, [this, playerIndex]() {
        if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
            return;
        }
        auto& currentPlayer = gameParameters->players[playerIndex];
        currentPlayer.playerType =
            (currentPlayer.playerType == models::metadata::PlayerType::AI)
                ? models::metadata::PlayerType::Human
                : models::metadata::PlayerType::AI;
        update();
    });

    if (!locked) {
        auto minusLabel = components::extensions::toLabel(
            "-", images::ImageGetter::charcoal(), 30, gdx::Align::center);
        auto removeButton = components::extensions::surroundWithCircle(minusLabel, 40.0f);
        components::input::onClick(*removeButton, [this, playerIndex]() {
            if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
                return;
            }
            gameParameters->players.erase(
                gameParameters->players.begin() + static_cast<std::ptrdiff_t>(playerIndex));
            update();
        });
        playerTable->add(removeButton).pad(5.0f).right();
    }

    if (gameParameters->isOnlineMultiplayer &&
        player.playerType == models::metadata::PlayerType::Human) {
        addPlayerTableMultiplayerControls(*playerTable, playerIndex);
    }

    return playerTable;
}

void PlayerPickerTable::addPlayerTableMultiplayerControls(gdx::Table& playerTable,
                                                          std::size_t playerIndex) {
    playerTable.row();

    const std::string initialPlayerId = gameParameters->players[playerIndex].playerId;
    auto playerIdTextField = std::make_shared<components::widgets::UncivTextField>(
        "Please input Player ID!", initialPlayerId);
    playerTable.add(playerIdTextField).colspan(2).fillX().pad(5.0f);

    auto errorLabel = components::extensions::toLabel(kHeavyBallotX, gdx::Color::RED);
    playerTable.add(errorLabel).pad(5.0f).row();

    auto onPlayerIdTextUpdated = [this, playerIndex, playerIdTextField, errorLabel]() {
        if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
            return;
        }
        const std::string& rawText = playerIdTextField->getText();
        const auto friendOpt = logic::IdChecker::checkAndReturnPlayerUuid(rawText);
        if (friendOpt.has_value() && utils::isUUID(friendOpt->playerID)) {
            gameParameters->players[playerIndex].playerId = gdx::str::trim(rawText);
            errorLabel->setText(kHeavyCheckmark);
            components::extensions::setFontColor(*errorLabel, gdx::Color::GREEN);
        } else {
            errorLabel->setText(kHeavyBallotX);
            components::extensions::setFontColor(*errorLabel, gdx::Color::RED);
        }
    };
    onPlayerIdTextUpdated();
    playerIdTextField->addListener(std::make_shared<AnyEventCallbackListener>(onPlayerIdTextUpdated));
    playerIdTextField->setTextFieldListener(
        [onPlayerIdTextUpdated](gdx::TextField&, char) { onPlayerIdTextUpdated(); });

    const std::string currentUserId =
        UncivGame::isCurrentInitialized()
            ? UncivGame::current().settings.multiplayer.getUserId()
            : std::string();

    auto setCurrentUserButton = components::extensions::toTextButton("Set current user");
    components::input::onClick(
        *setCurrentUserButton, [playerIdTextField, currentUserId, onPlayerIdTextUpdated]() {
            playerIdTextField->setText(currentUserId);
            onPlayerIdTextUpdated();
        });
    playerTable.add(setCurrentUserButton).colspan(3).fillX().pad(5.0f).row();

    auto copyFromClipboardButton =
        components::extensions::toTextButton("Player ID from clipboard");
    components::input::onClick(
        *copyFromClipboardButton, [playerIdTextField, onPlayerIdTextUpdated]() {
            const std::string contents =
                gdx::Gdx::isInitialized() ? gdx::Gdx::app().getClipboard().getContents()
                                          : std::string();
            playerIdTextField->setText(contents);
            onPlayerIdTextUpdated();
        });
    playerTable.add(copyFromClipboardButton).right().colspan(3).fillX().pad(5.0f).row();

    // Check if friends list is empty before adding the select friend button
    if (!currentFriendsList().empty()) {
        auto selectPlayerFromFriendsList =
            components::extensions::toTextButton("Player ID from friends list");
        components::input::onClick(*selectPlayerFromFriendsList, [this, playerIndex]() {
            popupFriendPicker(playerIndex);
        });
        playerTable.add(selectPlayerFromFriendsList).left().colspan(3).fillX().pad(5.0f);
    }
}

std::shared_ptr<gdx::Table> PlayerPickerTable::getNationTable(
    const models::metadata::Player& player) const {
    auto nationTable = std::make_shared<gdx::Table>();
    const models::ruleset::nation::Nation* nation =
        previousScreen.ruleset ? previousScreen.ruleset->nations.getPtr(player.chosenCiv)
                               : nullptr;
    std::shared_ptr<images::Portrait> nationImage =
        (nation == nullptr) ? images::ImageGetter::getRandomNationPortrait(40.0f)
                            : images::ImageGetter::getNationPortrait(*nation, 40.0f);
    nationTable->add(nationImage).pad(5.0f);
    nationTable->add(components::extensions::toLabel(
                         player.chosenCiv,
                         gdx::Color::WHITE,
                         Constants::defaultFontSize,
                         gdx::Align::left,
                         /*hideIcons=*/true))
        .pad(5.0f);
    nationTable->setTouchable(gdx::Touchable::enabled);
    return nationTable;
}

// ============================================================================
// Popups & available civ / friend queries
// ============================================================================

void PlayerPickerTable::popupFriendPicker(std::size_t playerIndex) {
    if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
        return;
    }
    models::metadata::Player& player = gameParameters->players[playerIndex];
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openFriendSelectionPopup) {
        hooks.openFriendSelectionPopup(*this, player, previousScreen.asBaseScreen);
    } else {
        auto popup = std::make_shared<FriendSelectionPopup>(*this, player, previousScreen.stage);
        popup->open();
    }
    update();
}

void PlayerPickerTable::popupNationPicker(std::size_t playerIndex, bool effectiveNoRandom) {
    if (gameParameters == nullptr || playerIndex >= gameParameters->players.size()) {
        return;
    }
    models::metadata::Player& player = gameParameters->players[playerIndex];
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openNationPickerPopup) {
        hooks.openNationPickerPopup(*this, player, effectiveNoRandom);
    } else {
        openFallbackNationPickerPopup(playerIndex, effectiveNoRandom);
    }
    update();
}

void PlayerPickerTable::openFallbackNationPickerPopup(std::size_t playerIndex,
                                                      bool effectiveNoRandom) {
    if (!previousScreen.stage || !previousScreen.ruleset || gameParameters == nullptr ||
        playerIndex >= gameParameters->players.size()) {
        return;
    }

    gdx::Stage* stage = previousScreen.stage;
    const models::metadata::Player& player = gameParameters->players[playerIndex];
    const float partHeight = stage->getHeight() * 0.8f;

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("NationPickerPopup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto listTable = std::make_shared<gdx::Table>();
    std::vector<models::ruleset::nation::Nation> candidates;
    if (!effectiveNoRandom) {
        models::ruleset::nation::Nation randomNation;
        randomNation.name = Constants::random;
        randomNation.innerColor = std::vector<int>{255, 255, 255};
        randomNation.outerColor = std::vector<int>{0, 0, 0};
        randomNation.setTransients();
        candidates.push_back(std::move(randomNation));
    }
    if (const auto* spectator = previousScreen.ruleset->nations.getPtr(Constants::spectator)) {
        if (player.playerType != models::metadata::PlayerType::AI) {
            candidates.push_back(*spectator);
        }
    }
    for (const auto* avail : getAvailablePlayerCivs(player.chosenCiv)) {
        if (avail != nullptr) {
            candidates.push_back(*avail);
        }
    }

    std::weak_ptr<gdx::Table> weakPopup = popup;
    for (const auto& nation : candidates) {
        auto nationRow = std::make_shared<NationTable>(nation, civBlocksWidth, 0.0f);
        components::input::onClick(*nationRow, [this, playerIndex, nation, weakPopup]() {
            if (gameParameters != nullptr && playerIndex < gameParameters->players.size()) {
                auto& p = gameParameters->players[playerIndex];
                p.chosenCiv = nation.name;
                p.setNationTransient(
                    std::make_shared<models::ruleset::nation::Nation>(nation));
                if (auto lockedPopup = weakPopup.lock()) {
                    lockedPopup->remove();
                }
                update();
            }
        });
        listTable->add(nationRow).row();
    }

    auto scroll = std::make_shared<components::widgets::AutoScrollPane>(listTable);
    scroll->setOverscroll(false, false);

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.05f, 0.1f, 0.2f, 0.95f)));
    inner->pad(10.0f);
    inner->add(scroll).size(civBlocksWidth + 10.0f, partHeight).row();

    auto closeBtn = components::extensions::toTextButton(Constants::close);
    components::input::onActivation(*closeBtn, [weakPopup]() {
        if (auto lockedPopup = weakPopup.lock()) {
            lockedPopup->remove();
        }
    });
    inner->add(closeBtn).pad(5.0f);

    popup->add(inner);
    popup->pack();
    stage->addActor(popup);
}

std::vector<const models::ruleset::nation::Nation*> PlayerPickerTable::getAvailablePlayerCivs(
    const std::optional<std::string>& dontSkipNation) const {
    std::vector<const models::ruleset::nation::Nation*> result;
    if (previousScreen.ruleset == nullptr || gameParameters == nullptr) {
        return result;
    }

    for (const auto& [name, nation] : previousScreen.ruleset->nations) {
        (void)name;
        if (!nation.isMajorCiv()) {
            continue;
        }
        if (nation.hasUnique(models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            continue;
        }
        const bool keepNation =
            (dontSkipNation.has_value() && nation.name == *dontSkipNation) ||
            gameParameters->allowDuplicateCivs ||
            std::none_of(gameParameters->players.begin(),
                         gameParameters->players.end(),
                         [&nation](const models::metadata::Player& p) {
                             return p.chosenCiv == nation.name;
                         });
        if (keepNation) {
            result.push_back(&nation);
        }
    }
    return result;
}

std::vector<logic::multiplayer::FriendList::Friend> PlayerPickerTable::getAvailableFriends() const {
    std::vector<logic::multiplayer::FriendList::Friend> available = currentFriendsList();
    if (gameParameters == nullptr || !UncivGame::isCurrentInitialized()) {
        return available;
    }

    logic::multiplayer::FriendList friendList;
    const auto& setupPlayers = previousScreen.gameSetupInfo
                                   ? previousScreen.gameSetupInfo->gameParameters.players
                                   : gameParameters->players;

    for (std::size_t index = 0; index < gameParameters->players.size(); ++index) {
        if (index >= setupPlayers.size()) {
            break;
        }
        const std::string& currentFriendId = setupPlayers[index].playerId;
        const auto existingFriend = friendList.getFriendById(currentFriendId);
        if (existingFriend.has_value()) {
            auto it = std::find(available.begin(), available.end(), *existingFriend);
            if (it != available.end()) {
                available.erase(it);
            }
        }
    }
    return available;
}

// ============================================================================
// FriendSelectionPopup
// ============================================================================

gdx::Stage* FriendSelectionPopup::resolveStageFromScreen(basescreen::BaseScreen* screen) {
    if (screen == nullptr) {
        return nullptr;
    }
    const auto hooks = PlayerPickerTable::getRuntimeHooks();
    if (hooks.getBaseScreenStage) {
        if (gdx::Stage* st = hooks.getBaseScreenStage(*screen)) {
            return st;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        return gameHooks.getScreenStage(*screen);
    }
    return nullptr;
}

FriendSelectionPopup::FriendSelectionPopup(PlayerPickerTable& playerPicker,
                                           models::metadata::Player& player,
                                           basescreen::BaseScreen* screen)
    : FriendSelectionPopup(
          playerPicker,
          player,
          resolveStageFromScreen(screen) ? resolveStageFromScreen(screen)
                                         : playerPicker.previousScreen.stage) {}

FriendSelectionPopup::FriendSelectionPopup(PlayerPickerTable& playerPicker,
                                           models::metadata::Player& player,
                                           gdx::Stage* stage)
    : gdx::Table(),
      playerPicker_(&playerPicker),
      playerPtr_(&player),
      stageToShowOn_(stage) {
    if (playerPicker_ != nullptr && playerPicker_->gameParameters != nullptr) {
        const auto& players = playerPicker_->gameParameters->players;
        for (std::size_t i = 0; i < players.size(); ++i) {
            if (&players[i] == &player) {
                playerIndex_ = i;
                break;
            }
        }
    }
    initialize();
}

void FriendSelectionPopup::initialize() {
    setName("FriendSelectionPopup");
    setFillParent(true);
    setTouchable(gdx::Touchable::enabled);
    setBackground(std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.55f)));

    const float stageHeight = stageToShowOn_ ? stageToShowOn_->getHeight() : 720.0f;

    pickerPane_ = std::make_shared<gdx::Table>();
    pickerPane_->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.05f, 0.1f, 0.2f, 0.95f)));
    topTable_ = std::make_shared<gdx::Table>();
    bottomTable_ = std::make_shared<gdx::Table>();

    closeButton_ = components::extensions::toTextButton(Constants::close);
    rightSideButton_ = components::extensions::toTextButton("Select friend");
    components::extensions::disable(*rightSideButton_);

    auto topScroll = std::make_shared<components::widgets::AutoScrollPane>(topTable_);
    pickerPane_->add(topScroll).grow().row();

    bottomTable_->add(closeButton_).pad(10.0f).left();
    bottomTable_->add().growX();
    bottomTable_->add(rightSideButton_).pad(10.0f).right();
    pickerPane_->add(bottomTable_).growX();

    // Build friend list actor via hook (FriendPickerList) or built-in vertical button list.
    std::shared_ptr<gdx::Actor> friendListActor;
    const auto hooks = PlayerPickerTable::getRuntimeHooks();
    if (hooks.createFriendPickerList && playerPicker_ != nullptr) {
        friendListActor = hooks.createFriendPickerList(
            *playerPicker_, [this](const std::string& friendName) { friendSelected(friendName); });
    }
    if (!friendListActor) {
        auto listTable = std::make_shared<gdx::Table>();
        listTable->pad(10.0f, 0.0f, 10.0f, 0.0f);
        if (playerPicker_ != nullptr) {
            for (const auto& friendEntry : playerPicker_->getAvailableFriends()) {
                auto rowTable = std::make_shared<gdx::Table>();
                rowTable->pad(0.0f, 0.0f, 5.0f, 0.0f);
                auto friendButton = std::make_shared<gdx::TextButton>(friendEntry.name);
                rowTable->add(friendButton);
                const std::string friendName = friendEntry.name;
                components::input::onClick(*rowTable, [this, friendName]() {
                    friendSelected(friendName);
                });
                components::input::onClick(*friendButton, [this, friendName]() {
                    friendSelected(friendName);
                });
                listTable->add(rowTable).row();
            }
        }
        friendListActor = listTable;
    }

    topTable_->add(friendListActor);

    rightSideButton_->setText(models::translations::tr("Select friend"));
    components::input::onActivation(*closeButton_, [this]() { close(); });
    components::input::keyShortcuts(*closeButton_).add(components::input::KeyCharAndCode::BACK);

    add(pickerPane_)
        .width(700.0f)
        .fillX()
        .expandX()
        .minHeight(stageHeight * 0.5f)
        .maxHeight(stageHeight * 0.8f);

    components::input::onClick(*rightSideButton_, [this]() {
        close();
        if (selectedFriendId_.has_value()) {
            if (models::metadata::Player* targetPlayer = resolvePlayer()) {
                targetPlayer->playerId = *selectedFriendId_;
            }
            close();
            if (playerPicker_ != nullptr) {
                playerPicker_->update();
            }
        }
    });

    clickBehindToClose = true;
    addListener(std::make_shared<gdx::ClickListener>([this]() {
        if (clickBehindToClose) {
            // Note: Stage hit routes clicks on background outside pickerPane_ here.
            close();
        }
    }));
}

models::metadata::Player* FriendSelectionPopup::resolvePlayer() const {
    if (playerPicker_ != nullptr && playerPicker_->gameParameters != nullptr &&
        playerIndex_.has_value() && *playerIndex_ < playerPicker_->gameParameters->players.size()) {
        return &playerPicker_->gameParameters->players[*playerIndex_];
    }
    return playerPtr_;
}

void FriendSelectionPopup::open(bool force) {
    (void)force;
    if (stageToShowOn_ == nullptr) {
        return;
    }
    pack();
    if (auto self = std::dynamic_pointer_cast<FriendSelectionPopup>(shared_from_this())) {
        selfHold_ = self;
        stageToShowOn_->addActor(self);
    }
}

void FriendSelectionPopup::close() {
    remove();
    selfHold_.reset();
}

void FriendSelectionPopup::friendSelected(const std::string& friendName) {
    if (UncivGame::isCurrentInitialized()) {
        logic::multiplayer::FriendList friendsList;
        const auto friendOpt = friendsList.getFriendByName(friendName);
        if (friendOpt.has_value()) {
            selectedFriendId_ = friendOpt->playerID;
        }
    }
    if (rightSideButton_) {
        components::extensions::enable(*rightSideButton_);
        rightSideButton_->setText(models::translations::tr("Select [" + friendName + "]"));
    }
}

} // namespace unciv::ui::screens::newgamescreen
