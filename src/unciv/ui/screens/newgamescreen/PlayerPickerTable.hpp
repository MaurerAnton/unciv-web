#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/multiplayer/FriendList.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens {
namespace newgamescreen {
class IPreviousScreen;
class NationPickerPopup;
} // namespace newgamescreen
namespace pickerscreens {
class PickerScreen;
class PickerPane;
} // namespace pickerscreens
namespace multiplayerscreens {
class FriendPickerList;
} // namespace multiplayerscreens
} // namespace unciv::ui::screens

namespace unciv::ui::screens::newgamescreen {

/**
 * This Table is used to pick or edit players information for new game creation.
 * Could be inserted to [NewGameScreen], or any other BaseScreen
 * which provides [GameSetupInfo] and [Ruleset].
 * Upon player changes updates property [gameParameters]. Also updates available nations when mod changes.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.PlayerPickerTable` 1:1.
 */
class PlayerPickerTable : public gdx::Table {
public:
    /**
     * Concrete screen context mirroring `IPreviousScreen` plus optional `BaseScreen` /
     * `PickerScreen` capabilities without requiring their definitions to be complete.
     */
    struct PreviousScreenContext {
        models::metadata::GameSetupInfo* gameSetupInfo = nullptr;
        gdx::Stage* stage = nullptr;
        models::ruleset::Ruleset* ruleset = nullptr;
        IPreviousScreen* rawPreviousScreen = nullptr;
        basescreen::BaseScreen* asBaseScreen = nullptr;
        std::function<void(bool)> setRightSideButtonEnabled;
    };

    /**
     * Runtime callbacks decoupling `PlayerPickerTable` and `FriendSelectionPopup` from
     * not-yet-translated UI modules (`IPreviousScreen`, `BaseScreen`, `PickerPane`,
     * `NationPickerPopup`, `FriendPickerList`).
     */
    struct RuntimeHooks {
        /** Resolves `PreviousScreenContext` from an opaque `IPreviousScreen&`. */
        std::function<PreviousScreenContext(IPreviousScreen& previousScreen)> resolvePreviousScreen;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `NationPickerPopup(playerPicker, player, noRandom).open()`. */
        std::function<void(PlayerPickerTable& playerPicker,
                           models::metadata::Player& player,
                           bool noRandom)>
            openNationPickerPopup;

        /** Mirrors `FriendSelectionPopup(playerPicker, player, screen).open()`. */
        std::function<void(PlayerPickerTable& playerPicker,
                           models::metadata::Player& player,
                           basescreen::BaseScreen* screen)>
            openFriendSelectionPopup;

        /** Mirrors `FriendPickerList(playerPicker, onSelected)`. */
        std::function<std::shared_ptr<gdx::Actor>(
            PlayerPickerTable& playerPicker,
            std::function<void(const std::string&)> onSelected)>
            createFriendPickerList;

        /** Optional stage resolver for `BaseScreen*` used by `FriendSelectionPopup`. */
        std::function<gdx::Stage*(basescreen::BaseScreen& screen)> getBaseScreenStage;
    };

    PreviousScreenContext previousScreen;
    models::metadata::GameParameters* gameParameters = nullptr;

    std::shared_ptr<gdx::Table> playerListTable;
    float civBlocksWidth = 0.0f;

    /** Locks player table for editing (used for scenarios). */
    bool locked = false;

    /** No random civilization is available (potentially used during map editing). */
    bool noRandom = false;

    PlayerPickerTable(PreviousScreenContext previousScreenContext,
                      models::metadata::GameParameters& gameParams,
                      float blockWidth = 0.0f);

    PlayerPickerTable(IPreviousScreen& previousScreenRef,
                      models::metadata::GameParameters& gameParams,
                      float blockWidth = 0.0f);

    ~PlayerPickerTable() override = default;

    /** Rebinds the edited [GameParameters] (mirrors `playerPickerTable.gameParameters = ...`). */
    void setGameParameters(models::metadata::GameParameters& newGameParameters) noexcept {
        gameParameters = &newGameParameters;
    }

    const std::shared_ptr<components::widgets::AutoScrollPane>& getPlayerListScrollPane() const noexcept {
        return playerListScrollPane_;
    }

    /**
     * Updates view of main player table. Used when mod picked or player changed.
     * Also sets desired civilization, that is preferable for human players.
     * @param desiredCiv desired civilization name
     */
    void update(const std::string& desiredCiv = "");

    void updateRandomNumberLabel();

    /**
     * Returns a list of available civilizations for all players, according
     * to current ruleset, with exception of city state nations, spectator and barbarians.
     *
     * Skips nations already chosen by a player, unless parameter [dontSkipNation] says to keep a
     * specific one.
     */
    std::vector<const models::ruleset::nation::Nation*> getAvailablePlayerCivs(
        const std::optional<std::string>& dontSkipNation = std::nullopt) const;

    /**
     * Returns a list of available friends, skipping friends already chosen.
     */
    std::vector<logic::multiplayer::FriendList::Friend> getAvailableFriends() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initialize(float blockWidth);
    void reassignRemovedModReferences();
    void assignDesiredCiv(const std::string& desiredCiv);

    std::shared_ptr<gdx::Table> getPlayerTable(std::size_t playerIndex);
    void addPlayerTableMultiplayerControls(gdx::Table& playerTable, std::size_t playerIndex);
    std::shared_ptr<gdx::Table> getNationTable(const models::metadata::Player& player) const;

    void popupFriendPicker(std::size_t playerIndex);
    void popupNationPicker(std::size_t playerIndex, bool effectiveNoRandom);
    void openFallbackNationPickerPopup(std::size_t playerIndex, bool effectiveNoRandom);

    static const models::skins::SkinStrings& resolveSkinStrings();
    static std::vector<logic::multiplayer::FriendList::Friend> currentFriendsList();

    std::shared_ptr<components::widgets::AutoScrollPane> playerListScrollPane_;
    std::shared_ptr<components::widgets::WrappableLabel> randomNumberLabel_;
};

/**
 * Modal popup listing available multiplayer friends to fill a player's UUID field.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.FriendSelectionPopup : Popup(screen)` 1:1.
 */
class FriendSelectionPopup : public gdx::Table {
public:
    bool clickBehindToClose = true;

    FriendSelectionPopup(PlayerPickerTable& playerPicker,
                         models::metadata::Player& player,
                         basescreen::BaseScreen* screen);

    FriendSelectionPopup(PlayerPickerTable& playerPicker,
                         models::metadata::Player& player,
                         gdx::Stage* stage);

    ~FriendSelectionPopup() override = default;

    /** Opens the popup on its target stage (mirrors `Popup.open`). */
    void open(bool force = false);

    /** Closes the popup and removes it from its stage (mirrors `Popup.close`). */
    void close();

    /** Selects a friend by name and updates the right-side confirmation button. */
    void friendSelected(const std::string& friendName);

    const std::optional<std::string>& getSelectedFriendId() const noexcept {
        return selectedFriendId_;
    }

    const std::shared_ptr<gdx::TextButton>& getRightSideButton() const noexcept {
        return rightSideButton_;
    }

    const std::shared_ptr<gdx::TextButton>& getCloseButton() const noexcept {
        return closeButton_;
    }

private:
    void initialize();
    models::metadata::Player* resolvePlayer() const;
    static gdx::Stage* resolveStageFromScreen(basescreen::BaseScreen* screen);

    PlayerPickerTable* playerPicker_ = nullptr;
    models::metadata::Player* playerPtr_ = nullptr;
    std::optional<std::size_t> playerIndex_ = std::nullopt;
    gdx::Stage* stageToShowOn_ = nullptr;

    std::shared_ptr<gdx::Table> pickerPane_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<gdx::TextButton> closeButton_;
    std::shared_ptr<gdx::TextButton> rightSideButton_;
    std::optional<std::string> selectedFriendId_ = std::nullopt;
    std::shared_ptr<FriendSelectionPopup> selfHold_;
};

} // namespace unciv::ui::screens::newgamescreen
