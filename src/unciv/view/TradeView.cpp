#include "unciv/view/TradeView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/GameView.hpp"

#include <algorithm>

namespace unciv::view {

TradeView::TradeView(logic::civilization::Civilization& civ,
                     logic::civilization::Civilization& otherCiv,
                     GameView& gameView)
    : OwnedView<logic::civilization::Civilization>(civ, civ, false, gameView),
      civ_(&civ),
      otherCiv_(&otherCiv),
      tradeLogic_(std::make_shared<logic::trade::TradeLogic>(civ, otherCiv)) {}

logic::civilization::Civilization& TradeView::owner() const {
    return *civ_;
}

logic::trade::TradeOffersList& TradeView::ourAvailableOffers() const {
    return tradeLogic_->ourAvailableOffers;
}

logic::trade::TradeOffersList& TradeView::theirAvailableOffers() const {
    return tradeLogic_->theirAvailableOffers;
}

logic::trade::TradeOffersList& TradeView::ourStagedOffers() const {
    return tradeLogic_->currentTrade.ourOffers;
}

logic::trade::TradeOffersList& TradeView::theirStagedOffers() const {
    return tradeLogic_->currentTrade.theirOffers;
}

bool TradeView::hasPendingOfferFromUs() const {
    for (const auto& request : otherCiv_->tradeRequests) {
        if (request.requestingCiv == civ_->civID) {
            return true;
        }
    }
    return false;
}

bool TradeView::setStagedTrade(const logic::trade::Trade& trade) {
    tradeLogic_->currentTrade.set(trade);
    return true;
}

bool TradeView::tryLoadOurPendingOffer() {
    for (const auto& existing : otherCiv_->tradeRequests) {
        if (existing.requestingCiv == civ_->civID) {
            tradeLogic_->currentTrade.set(existing.trade.reverse());
            return true;
        }
    }
    return false;
}

bool TradeView::tryProposeStagedTrade() {
    if (tradeLogic_->currentTrade.ourOffers.isEmpty() &&
        tradeLogic_->currentTrade.theirOffers.isEmpty()) {
        return false;
    }
    otherCiv_->tradeRequests.emplace_back(civ_->civID, tradeLogic_->currentTrade.reverse());
    civ_->cache.updateCivResources();
    return true;
}

bool TradeView::tryRetractOffer() {
    if (!hasPendingOfferFromUs()) {
        return false;
    }
    auto& requests = otherCiv_->tradeRequests;
    requests.erase(
        std::remove_if(requests.begin(),
                       requests.end(),
                       [&](const logic::trade::TradeRequest& request) {
                           return request.requestingCiv == civ_->civID;
                       }),
        requests.end());
    civ_->cache.updateCivResources();
    return true;
}

} // namespace unciv::view
