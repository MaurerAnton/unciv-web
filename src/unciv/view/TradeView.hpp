#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/view/OwnedView.hpp"

#include <memory>

namespace unciv::view {

class GameView;

/**
 * View of a trade negotiation between [civ] (always the viewer's own civ) and [otherCiv].
 * Always built fresh, same as [logic::trade::TradeLogic] itself - staged offers live in this
 * instance only.
 *
 * Mirrors `com.unciv.view.TradeView` 1:1.
 */
class TradeView : public OwnedView<logic::civilization::Civilization> {
public:
    TradeView(logic::civilization::Civilization& civ,
              logic::civilization::Civilization& otherCiv,
              GameView& gameView);

    TradeView(const TradeView&) = default;
    TradeView& operator=(const TradeView&) = default;
    TradeView(TradeView&&) noexcept = default;
    TradeView& operator=(TradeView&&) noexcept = default;
    ~TradeView() override = default;

    logic::civilization::Civilization& owner() const override;

    // Data retrieval - lists are the live mutable instances, callers may add/remove offers directly.
    logic::trade::TradeOffersList& ourAvailableOffers() const;
    logic::trade::TradeOffersList& theirAvailableOffers() const;
    logic::trade::TradeOffersList& ourStagedOffers() const;
    logic::trade::TradeOffersList& theirStagedOffers() const;
    bool hasPendingOfferFromUs() const;

    // Actions - staging
    bool setStagedTrade(const logic::trade::Trade& trade);

    /**
     * Restores a trade we already sent to [otherCiv] (if any) into staging, so it can be
     * re-displayed or retracted.
     */
    bool tryLoadOurPendingOffer();

    // Actions - proposing
    bool tryProposeStagedTrade();
    bool tryRetractOffer();

private:
    logic::civilization::Civilization* civ_ = nullptr;
    logic::civilization::Civilization* otherCiv_ = nullptr;
    std::shared_ptr<logic::trade::TradeLogic> tradeLogic_;
};

} // namespace unciv::view
