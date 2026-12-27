#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/trade/Trade.hpp"

#include <optional>
#include <vector>

namespace unciv::logic::automation::civilization {

/**
 * AI trade automation: evaluates incoming trade requests (accepting, constructing
 * gold/resource counteroffers, or declining with cooldown flags) and proactively proposes
 * mutual surplus luxury exchanges with known major civilizations.
 *
 * Mirrors `com.unciv.logic.automation.civilization.TradeAutomation` 1:1.
 */
class TradeAutomation {
public:
    TradeAutomation() = delete;

    static void respondToTradeRequests(logic::civilization::Civilization& civInfo,
                                       bool tradeAndChangeState);

    static void exchangeLuxuries(logic::civilization::Civilization& civInfo);

private:
    /**
     * Builds a [TradeRequest] with the same `ourOffers` as [tradeRequest] and enough `theirOffers`
     * added (plus optional gold sweetening) to make the deal acceptable, or `std::nullopt` if
     * no valid counteroffer can be formed.
     */
    static std::optional<logic::trade::TradeRequest> getCounteroffer(
        logic::civilization::Civilization& civInfo,
        const logic::trade::TradeRequest& tradeRequest);

    static std::vector<logic::trade::Trade> potentialLuxuryTrades(
        logic::civilization::Civilization& civInfo,
        logic::civilization::Civilization& otherCivInfo);
};

} // namespace unciv::logic::automation::civilization
