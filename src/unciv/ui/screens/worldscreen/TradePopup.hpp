#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/view/GameView.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::diplomacyscreen {
class LeaderIntroTable;
} // namespace unciv::ui::screens::diplomacyscreen

namespace unciv::ui::screens::worldscreen {

/**
 * `Popup` communicating incoming trade offers of other civilizations to the player.
 *
 * Opened by `WorldScreen` for the first valid incoming trade request.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.TradePopup` 1:1.
 */
class TradePopup : public popups::Popup {
public:
    /**
     * Runtime callbacks decoupling `TradePopup` and `TradeThanksPopup` from the
     * not-yet-translated `WorldScreen` definition (`stage`, `selectedGameView`, `gameInfo`,
     * `game`, `shouldUpdate`, and `deferTradeRequests`).
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.stage`. */
        std::function<gdx::Stage*(WorldScreen& worldScreen)> getWorldScreenStage;

        /** Mirrors `&worldScreen.selectedGameView`. */
        std::function<view::GameView*(WorldScreen& worldScreen)> getWorldScreenGameView;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `&worldScreen.game`. */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.deferTradeRequests = value`. */
        std::function<void(WorldScreen& worldScreen, bool defer)>
            setWorldScreenDeferTradeRequests;
    };

    class TradeThanksPopup;

    logic::civilization::Civilization& viewingCiv;
    logic::trade::TradeRequest tradeRequest;

    explicit TradePopup(WorldScreen& worldScreen);
    ~TradePopup() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveWorldScreenStage(WorldScreen& worldScreen);
    static std::shared_ptr<logic::GameInfo> resolveWorldScreenGameInfo(
        const WorldScreen& worldScreen);
    static UncivGame* resolveWorldScreenGame(WorldScreen& worldScreen);
    static view::GameView* resolveWorldScreenGameView(WorldScreen& worldScreen);
    static logic::civilization::Civilization& resolveViewingCiv(WorldScreen& worldScreen);
    static logic::trade::TradeRequest extractFirstTradeRequest(
        logic::civilization::Civilization& civ);
    static void dispatchSetWorldScreenShouldUpdate(WorldScreen& worldScreen, bool value);
    static void dispatchSetWorldScreenDeferTradeRequests(WorldScreen& worldScreen, bool value);

    void finishTradeRequest();

    WorldScreen& worldScreen_;
};

/**
 * Confirmation popup displayed after accepting an incoming trade offer in `TradePopup`.
 *
 * Mirrors `TradePopup.TradeThanksPopup` 1:1.
 */
class TradePopup::TradeThanksPopup : public popups::Popup {
public:
    TradeThanksPopup(std::shared_ptr<diplomacyscreen::LeaderIntroTable> leaderIntroTable,
                     WorldScreen& worldScreen,
                     bool autoOpen = true);
    ~TradeThanksPopup() override = default;

    /**
     * Heap factory constructing a `std::shared_ptr<TradeThanksPopup>` and calling `open()`
     * afterwards so the Stage retains an owning `shared_ptr`.
     */
    static std::shared_ptr<TradeThanksPopup> createAndOpen(
        std::shared_ptr<diplomacyscreen::LeaderIntroTable> leaderIntroTable,
        WorldScreen& worldScreen);
};

} // namespace unciv::ui::screens::worldscreen
