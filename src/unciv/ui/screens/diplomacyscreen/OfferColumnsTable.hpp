#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/TradeView.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::diplomacyscreen {

class DiplomacyScreen;
class OffersListScroll;

/**
 * Holds the 4 columns of offers (ours/theirs x offered/available) in trade.
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.OfferColumnsTable` 1:1.
 */
class OfferColumnsTable : public gdx::Table {
public:
    OfferColumnsTable(view::TradeView& tradeView,
                      DiplomacyScreen& screen,
                      const view::ForeignCivView& ourCiv,
                      const view::ForeignCivView& theirCiv,
                      std::function<void()> onChange);
    ~OfferColumnsTable() override = default;

    void addOffer(const logic::trade::TradeOffer& offer,
                  logic::trade::TradeOffersList& offerList,
                  logic::trade::TradeOffersList& correspondingOfferList);

    void update();

private:
    void offerClickImplementation(const logic::trade::TradeOffer& offer,
                                  bool invert,
                                  logic::trade::TradeOffersList& list,
                                  logic::trade::TradeOffersList& counterList,
                                  const view::ForeignCivView& civ);

    void openGoldSelectionPopup(const logic::trade::TradeOffer& offer,
                                logic::trade::TradeOffersList& ourOffers,
                                int maxGold);

    view::TradeView* tradeView_ = nullptr;
    view::ForeignCivView ourCiv_;
    view::ForeignCivView theirCiv_;
    std::function<void()> onChange_;
    std::shared_ptr<OffersListScroll> ourAvailableOffersTable_;
    std::shared_ptr<OffersListScroll> ourOffersTable_;
    std::shared_ptr<OffersListScroll> theirOffersTable_;
    std::shared_ptr<OffersListScroll> theirAvailableOffersTable_;
};

} // namespace unciv::ui::screens::diplomacyscreen
