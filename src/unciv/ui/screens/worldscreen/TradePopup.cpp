#include "unciv/ui/screens/worldscreen/TradePopup.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"
#include "unciv/ui/screens/worldscreen/AlertPopup.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& tradePopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradePopup::RuntimeHooks& tradePopupHooksSlot() {
    static TradePopup::RuntimeHooks hooks;
    return hooks;
}

TradePopup::RuntimeHooks currentTradePopupHooks() {
    std::lock_guard<std::mutex> lock(tradePopupHooksMutex());
    return tradePopupHooksSlot();
}

} // namespace

TradePopup::TradePopup(WorldScreen& worldScreen)
    : popups::Popup(resolveWorldScreenStage(worldScreen)),
      viewingCiv(resolveViewingCiv(worldScreen)),
      tradeRequest(extractFirstTradeRequest(viewingCiv)),
      worldScreen_(worldScreen) {
    const std::shared_ptr<logic::GameInfo> gameInfo = resolveWorldScreenGameInfo(worldScreen_);
    if (!gameInfo) {
        throw std::logic_error("TradePopup: unable to resolve GameInfo");
    }

    logic::civilization::Civilization& requestingCiv =
        gameInfo->getCivilization(tradeRequest.requestingCiv);
    const models::ruleset::nation::Nation& nation = requestingCiv.getNation();
    const logic::trade::Trade trade = tradeRequest.trade;

    const gdx::OrderedMap<std::string, int> ourResources = viewingCiv.getCivResourcesByName();

    auto leaderIntroTable = std::make_shared<diplomacyscreen::LeaderIntroTable>(requestingCiv);
    add(leaderIntroTable);
    addSeparator();

    auto tradeOffersTable = std::make_shared<gdx::Table>();
    tradeOffersTable->defaults().pad(10.0f);
    tradeOffersTable->add(components::extensions::toLabel("[" + nation.name + "]'s trade offer"));
    // Empty column to separate offers columns better
    components::extensions::pad(tradeOffersTable->add(), 0.0f, 15.0f);
    tradeOffersTable->add(components::extensions::toLabel("Our trade offer"));
    tradeOffersTable->row();

    auto getOfferText = [&ourResources](const logic::trade::TradeOffer& offer) -> std::string {
        std::string tradeText = offer.getOfferText();
        if (offer.type == logic::trade::TradeOfferType::Luxury_Resource ||
            offer.type == logic::trade::TradeOfferType::Strategic_Resource) {
            std::string ownedValue = "null";
            if (const int* count = ourResources.getPtr(offer.name)) {
                ownedValue = std::to_string(*count);
            }
            tradeText +=
                "\n" + models::translations::tr("Owned by you: [" + ownedValue + "]");
        }
        return tradeText;
    };

    const int theirLastIndex = static_cast<int>(trade.theirOffers.size()) - 1;
    const int ourLastIndex = static_cast<int>(trade.ourOffers.size()) - 1;
    const int maxLastIndex = (std::max)(theirLastIndex, ourLastIndex);
    for (int i = 0; i <= maxLastIndex; ++i) {
        if (theirLastIndex < i) {
            tradeOffersTable->add();
        } else {
            tradeOffersTable->add(components::extensions::toLabel(
                getOfferText(trade.theirOffers[static_cast<std::size_t>(i)])));
        }
        tradeOffersTable->add();
        if (ourLastIndex < i) {
            tradeOffersTable->add();
        } else {
            tradeOffersTable->add(components::extensions::toLabel(
                getOfferText(trade.ourOffers[static_cast<std::size_t>(i)])));
        }
        tradeOffersTable->row();
    }
    tradeOffersTable->pack();

    const float scrollHeight =
        (std::min)(tradeOffersTable->getHeight(), stageToShowOn.getHeight() / 2.0f);
    add(std::make_shared<components::widgets::AutoScrollPane>(std::move(tradeOffersTable)))
        .height(scrollHeight)
        .row();

    addSeparator(gdx::Color::DARK_GRAY, 0, 1.0f);

    // Starting playback here assumes the TradePopup is shown immediately
    if (UncivGame* currentGame = UncivGame::currentOrNull();
        currentGame != nullptr && currentGame->musicController) {
        currentGame->musicController->playVoice(requestingCiv.civName + ".tradeRequest");
    }
    addGoodSizedLabel(nation.tradeRequest).pad(15.0f).row();

    WorldScreen* wsPtr = &worldScreen_;
    logic::civilization::Civilization* viewingCivPtr = &viewingCiv;
    logic::civilization::Civilization* requestingCivPtr = &requestingCiv;

    addButton("Sounds good!", 'y', [this,
                                    viewingCivPtr,
                                    requestingCivPtr,
                                    trade,
                                    leaderIntroTable,
                                    wsPtr]() {
        auto selfGuard = weak_from_this().lock();
        logic::trade::TradeLogic tradeLogic(*viewingCivPtr, *requestingCivPtr);
        tradeLogic.currentTrade.set(trade);
        tradeLogic.acceptTrade();
        finishTradeRequest();
        TradeThanksPopup::createAndOpen(leaderIntroTable, *wsPtr);
        requestingCivPtr->addNotification(
            "[" + viewingCivPtr->civName + "] has accepted your trade request",
            logic::civilization::NotificationCategory::Trade,
            std::vector<std::string>{viewingCivPtr->civName,
                                     logic::civilization::NotificationIcon::Trade});
    }).row();

    addButton("Not this time.", 'n', [this, viewingCivPtr, requestingCivPtr, wsPtr]() {
        auto selfGuard = weak_from_this().lock();
        tradeRequest.decline(*viewingCivPtr);
        finishTradeRequest();
        requestingCivPtr->addNotification(
            "[" + viewingCivPtr->civName + "] has denied your trade request",
            logic::civilization::NotificationCategory::Trade,
            std::vector<std::string>{viewingCivPtr->civName,
                                     logic::civilization::NotificationIcon::Trade});
        dispatchSetWorldScreenShouldUpdate(*wsPtr, true);
    }).row();

    addButton("How about something else...", 'e', [this,
                                                   viewingCivPtr,
                                                   requestingCivPtr,
                                                   trade,
                                                   gameInfo,
                                                   wsPtr]() {
        auto selfGuard = weak_from_this().lock();
        finishTradeRequest();
        if (UncivGame* currentGame = resolveWorldScreenGame(*wsPtr)) {
            currentGame->pushScreen([wsPtr, viewingCivPtr, requestingCivPtr, trade, gameInfo]() {
                if (view::GameView* gv = resolveWorldScreenGameView(*wsPtr)) {
                    return std::make_shared<diplomacyscreen::DiplomacyScreen>(
                        gv->civView,
                        std::optional<view::ForeignCivView>(
                            gv->getForeignCivView(*requestingCivPtr)),
                        std::optional<logic::trade::Trade>(trade));
                }
                view::CivView fallbackCivView(*viewingCivPtr, viewingCivPtr, false, nullptr);
                view::ForeignCivView fallbackForeignView(
                    *requestingCivPtr, viewingCivPtr, false, nullptr);
                return std::make_shared<diplomacyscreen::DiplomacyScreen>(
                    std::move(fallbackCivView),
                    std::optional<view::ForeignCivView>(std::move(fallbackForeignView)),
                    std::optional<logic::trade::Trade>(trade));
            });
        }
        dispatchSetWorldScreenShouldUpdate(*wsPtr, true);
    }).row();

    addCloseButton("Decide later", std::nullopt, std::nullopt, [wsPtr]() {
        dispatchSetWorldScreenDeferTradeRequests(*wsPtr, true);
        dispatchSetWorldScreenShouldUpdate(*wsPtr, true);
    });
}

void TradePopup::finishTradeRequest() {
    auto it = std::find(viewingCiv.tradeRequests.begin(),
                        viewingCiv.tradeRequests.end(),
                        tradeRequest);
    if (it != viewingCiv.tradeRequests.end()) {
        viewingCiv.tradeRequests.erase(it);
    }
    close();
}

gdx::Stage& TradePopup::resolveWorldScreenStage(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.getWorldScreenStage) {
        if (gdx::Stage* st = hooks.getWorldScreenStage(worldScreen)) {
            return *st;
        }
    }
    const auto alertHooks = AlertPopup::getRuntimeHooks();
    if (alertHooks.getWorldScreenStage) {
        if (gdx::Stage* st = alertHooks.getWorldScreenStage(worldScreen)) {
            return *st;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.worldScreenToBaseScreen && gameHooks.getScreenStage) {
        if (UncivGame* currentGame = UncivGame::currentOrNull()) {
            if (auto activeWs = currentGame->worldScreen();
                activeWs && activeWs.get() == &worldScreen) {
                if (auto base = gameHooks.worldScreenToBaseScreen(activeWs)) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                        return *st;
                    }
                }
            }
        }
    }
    throw std::logic_error(
        "TradePopup::resolveWorldScreenStage: no getWorldScreenStage hook registered");
}

std::shared_ptr<logic::GameInfo> TradePopup::resolveWorldScreenGameInfo(
    const WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

UncivGame* TradePopup::resolveWorldScreenGame(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* g = hooks.getWorldScreenGame(worldScreen)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

view::GameView* TradePopup::resolveWorldScreenGameView(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.getWorldScreenGameView) {
        if (view::GameView* gv = hooks.getWorldScreenGameView(worldScreen)) {
            return gv;
        }
    }
    const auto alertHooks = AlertPopup::getRuntimeHooks();
    if (alertHooks.getWorldScreenGameView) {
        if (view::GameView* gv = alertHooks.getWorldScreenGameView(worldScreen)) {
            return gv;
        }
    }
    return nullptr;
}

logic::civilization::Civilization& TradePopup::resolveViewingCiv(WorldScreen& worldScreen) {
    if (view::GameView* gv = resolveWorldScreenGameView(worldScreen)) {
        return gv->civView.getCiv();
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        if (logic::civilization::Civilization* civ =
                guiHooks.getWorldScreenSelectedCiv(worldScreen)) {
            return *civ;
        }
    }
    if (const std::shared_ptr<logic::GameInfo> info = resolveWorldScreenGameInfo(worldScreen)) {
        if (info->currentPlayerCiv != nullptr) {
            return *info->currentPlayerCiv;
        }
    }
    throw std::logic_error("TradePopup::resolveViewingCiv: unable to resolve viewing Civilization");
}

logic::trade::TradeRequest TradePopup::extractFirstTradeRequest(
    logic::civilization::Civilization& civ) {
    if (civ.tradeRequests.empty()) {
        throw std::out_of_range("TradePopup: viewingCiv.tradeRequests is empty");
    }
    return civ.tradeRequests.front();
}

void TradePopup::dispatchSetWorldScreenShouldUpdate(WorldScreen& worldScreen, bool value) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, value);
    }
}

void TradePopup::dispatchSetWorldScreenDeferTradeRequests(WorldScreen& worldScreen, bool value) {
    const RuntimeHooks hooks = currentTradePopupHooks();
    if (hooks.setWorldScreenDeferTradeRequests) {
        hooks.setWorldScreenDeferTradeRequests(worldScreen, value);
    }
}

void TradePopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradePopupHooksMutex());
    tradePopupHooksSlot() = std::move(hooks);
}

TradePopup::RuntimeHooks TradePopup::getRuntimeHooks() {
    return currentTradePopupHooks();
}

void TradePopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradePopupHooksMutex());
    tradePopupHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// TradePopup::TradeThanksPopup
// ============================================================================

TradePopup::TradeThanksPopup::TradeThanksPopup(
    std::shared_ptr<diplomacyscreen::LeaderIntroTable> leaderIntroTable,
    WorldScreen& worldScreen,
    bool autoOpen)
    : popups::Popup(TradePopup::resolveWorldScreenStage(worldScreen)) {
    add(std::move(leaderIntroTable));
    addSeparator().padBottom(15.0f);
    addGoodSizedLabel("Excellent!").row();
    WorldScreen* wsPtr = &worldScreen;
    addCloseButton(
        "Farewell.",
        std::optional<components::input::KeyCharAndCode>(components::input::KeyCharAndCode::SPACE),
        std::nullopt,
        [wsPtr]() {
            TradePopup::dispatchSetWorldScreenShouldUpdate(*wsPtr, true);
            // In all cases, worldScreen.shouldUpdate should be set to true when we remove
            // the last of the popups in order for the next trade to appear immediately.
        });
    if (autoOpen) {
        open();
    }
}

std::shared_ptr<TradePopup::TradeThanksPopup> TradePopup::TradeThanksPopup::createAndOpen(
    std::shared_ptr<diplomacyscreen::LeaderIntroTable> leaderIntroTable,
    WorldScreen& worldScreen) {
    auto popup = std::make_shared<TradeThanksPopup>(std::move(leaderIntroTable), worldScreen, false);
    popup->open();
    return popup;
}

} // namespace unciv::ui::screens::worldscreen
