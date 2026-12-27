#include "unciv/logic/automation/civilization/TradeAutomation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"

#include <algorithm>
#include <vector>

namespace unciv::logic::automation::civilization {

void TradeAutomation::respondToTradeRequests(logic::civilization::Civilization& civInfo,
                                             bool tradeAndChangeState) {
    using logic::civilization::NotificationCategory;
    using logic::civilization::NotificationIcon;
    using logic::trade::TradeEvaluation;
    using logic::trade::TradeLogic;

    if (civInfo.gameInfo == nullptr) {
        return;
    }

    const auto tradeRequestsSnapshot = civInfo.tradeRequests;
    for (const auto& tradeRequest : tradeRequestsSnapshot) {
        auto& otherCiv = civInfo.gameInfo->getCivilization(tradeRequest.requestingCiv);
        // Treat 'no trade' state as if all trades are invalid so AI does not update cooldowns
        if (!tradeAndChangeState ||
            !TradeEvaluation().isTradeValid(tradeRequest.trade, civInfo, otherCiv)) {
            continue;
        }

        TradeLogic tradeLogic(civInfo, otherCiv);
        tradeLogic.currentTrade.set(tradeRequest.trade);

        // Remove this pending request before accepting so resource recalculation does not
        // double-count both the accepted trade and the pending request.
        if (auto it = std::find(
                civInfo.tradeRequests.begin(), civInfo.tradeRequests.end(), tradeRequest);
            it != civInfo.tradeRequests.end()) {
            civInfo.tradeRequests.erase(it);
        }

        if (TradeEvaluation().isTradeAcceptable(tradeLogic.currentTrade, civInfo, otherCiv)) {
            tradeLogic.acceptTrade();
            otherCiv.addNotification("[" + civInfo.civName + "] has accepted your trade request",
                                     NotificationCategory::Trade,
                                     {NotificationIcon::Trade, civInfo.civName});
        } else {
            const auto counteroffer = getCounteroffer(civInfo, tradeRequest);
            if (counteroffer.has_value()) {
                otherCiv.addNotification(
                    "[" + civInfo.civName + "] has made a counteroffer to your trade request",
                    NotificationCategory::Trade,
                    {NotificationIcon::Trade, civInfo.civName});
                otherCiv.tradeRequests.push_back(*counteroffer);
            } else {
                otherCiv.addNotification("[" + civInfo.civName + "] has denied your trade request",
                                         NotificationCategory::Trade,
                                         {civInfo.civName, NotificationIcon::Trade});
                tradeRequest.decline(civInfo);
            }
        }
    }
    civInfo.tradeRequests.clear();
}

std::optional<logic::trade::TradeRequest> TradeAutomation::getCounteroffer(
    logic::civilization::Civilization& civInfo,
    const logic::trade::TradeRequest& tradeRequest) {
    using logic::trade::TradeEvaluation;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeOfferTypeUtil;
    using logic::trade::TradeRequest;

    if (civInfo.gameInfo == nullptr) {
        return std::nullopt;
    }

    auto& otherCiv = civInfo.gameInfo->getCivilization(tradeRequest.requestingCiv);
    TradeEvaluation evaluation;
    int deltaInOurFavor =
        evaluation.getTradeAcceptability(tradeRequest.trade, civInfo, otherCiv, true);
    if (deltaInOurFavor > 0) {
        // They seem very interested in this deal; push slightly further in our favor
        deltaInOurFavor = static_cast<int>(static_cast<float>(deltaInOurFavor) / 1.1f);
    }

    TradeLogic tradeLogic(civInfo, otherCiv);
    tradeLogic.currentTrade.set(tradeRequest.trade);

    struct PricedOffer {
        TradeOffer offer;
        int value = 0;
    };

    // What do they have that we would want?
    std::vector<PricedOffer> potentialAsks;
    std::vector<PricedOffer> counterofferAsks;
    std::vector<TradeOffer> counterofferGifts;

    const auto upsertPricedOffer = [](std::vector<PricedOffer>& list,
                                      const TradeOffer& offer,
                                      int value) {
        for (auto& existing : list) {
            if (existing.offer == offer) {
                existing.value = value;
                return;
            }
        }
        list.push_back(PricedOffer{offer, value});
    };

    for (const auto& offer : tradeLogic.theirAvailableOffers) {
        if (offer.type == TradeOfferType::Gold || offer.type == TradeOfferType::Gold_Per_Turn) {
            bool alreadyOfferingSameGoldType = false;
            for (const auto& ourOffer : tradeRequest.trade.ourOffers) {
                if (ourOffer.type == offer.type) {
                    alreadyOfferingSameGoldType = true;
                    break;
                }
            }
            if (alreadyOfferingSameGoldType) {
                continue; // Do not counteroffer straight gold for gold
            }
        }
        if (!offer.isTradable()) {
            continue; // e.g. resources gained by trade or city-states
        }
        if (offer.type == TradeOfferType::City) {
            continue; // Players generally do not want to give up cities in counteroffers
        }
        if (offer.type == TradeOfferType::Luxury_Resource) {
            continue; // Do not ask for luxuries as counteroffer if not offered already
        }
        bool alreadyInTheirOffers = false;
        for (const auto& theirOffer : tradeLogic.currentTrade.theirOffers) {
            if (theirOffer.type == offer.type && theirOffer.name == offer.name) {
                alreadyInTheirOffers = true;
                break;
            }
        }
        if (alreadyInTheirOffers) {
            continue; // Avoid duplicate open borders, war declarations, etc.
        }
        if (offer.type == TradeOfferType::Treaty) {
            continue; // Do not counter with a defensive pact or research agreement
        }

        const int value =
            evaluation.evaluateBuyCostWithInflation(offer, civInfo, otherCiv, tradeRequest.trade);
        if (value > 0) {
            upsertPricedOffer(potentialAsks, offer, value);
        }
    }

    while (!potentialAsks.empty() && deltaInOurFavor < 0) {
        // Keep adding their cheapest acceptable offer until we cross the threshold
        auto minIt = potentialAsks.begin();
        for (auto it = potentialAsks.begin(); it != potentialAsks.end(); ++it) {
            if (it->value < minIt->value) {
                minIt = it;
            }
        }
        deltaInOurFavor += minIt->value;
        upsertPricedOffer(counterofferAsks, minIt->offer, minIt->value);
        potentialAsks.erase(minIt);
    }
    if (deltaInOurFavor < 0) {
        return std::nullopt; // Could not form an acceptable deal
    }

    // Remove the highest-valued offer still within our surplus until barely acceptable
    while (deltaInOurFavor > 0) {
        auto bestRemoveIt = counterofferAsks.end();
        for (auto it = counterofferAsks.begin(); it != counterofferAsks.end(); ++it) {
            if (it->value <= deltaInOurFavor &&
                (bestRemoveIt == counterofferAsks.end() || it->value > bestRemoveIt->value)) {
                bestRemoveIt = it;
            }
        }
        if (bestRemoveIt == counterofferAsks.end()) {
            break; // Nothing more can be removed whole
        }
        deltaInOurFavor -= bestRemoveIt->value;
        counterofferAsks.erase(bestRemoveIt);
    }

    // Only ask for enough copies of each resource to reach its maximum value
    for (auto& pricedAsk : counterofferAsks) {
        if (pricedAsk.offer.type != TradeOfferType::Luxury_Resource &&
            pricedAsk.offer.type != TradeOfferType::Strategic_Resource) {
            continue;
        }
        const int originalValue = pricedAsk.value;
        while (pricedAsk.offer.amount > 1 &&
               originalValue ==
                   evaluation.evaluateBuyCostWithInflation(
                       TradeOffer(pricedAsk.offer.name,
                                  pricedAsk.offer.type,
                                  pricedAsk.offer.amount - 1,
                                  pricedAsk.offer.duration),
                       civInfo,
                       otherCiv,
                       tradeRequest.trade)) {
            --pricedAsk.offer.amount;
        }
    }

    // Adjust any gold asked for (GPT first, then lump-sum gold)
    std::vector<PricedOffer*> goldAsks;
    for (auto& pricedAsk : counterofferAsks) {
        if (pricedAsk.offer.type == TradeOfferType::Gold_Per_Turn ||
            pricedAsk.offer.type == TradeOfferType::Gold) {
            goldAsks.push_back(&pricedAsk);
        }
    }
    std::stable_sort(goldAsks.begin(),
                     goldAsks.end(),
                     [](const PricedOffer* a, const PricedOffer* b) {
                         return TradeOfferTypeUtil::ordinal(a->offer.type) >
                                TradeOfferTypeUtil::ordinal(b->offer.type);
                     });

    std::vector<TradeOffer> toRemove;
    for (PricedOffer* goldAsk : goldAsks) {
        const int valueOfOne = evaluation.evaluateBuyCostWithInflation(
            TradeOffer(goldAsk->offer.name, goldAsk->offer.type, 1, goldAsk->offer.duration),
            civInfo,
            otherCiv,
            tradeRequest.trade);
        if (valueOfOne <= 0) {
            continue;
        }
        const int amountCanBeRemoved = deltaInOurFavor / valueOfOne;
        if (amountCanBeRemoved >= goldAsk->offer.amount) {
            deltaInOurFavor -= goldAsk->value;
            toRemove.push_back(goldAsk->offer);
        } else {
            deltaInOurFavor -= valueOfOne * amountCanBeRemoved;
            goldAsk->offer.amount -= amountCanBeRemoved;
        }
    }
    (void)toRemove; // Preserves upstream TradeAutomation.kt parity where toRemove is not purged

    // If the delta is still heavily in our favor, consider sweetening the deal with gold
    if (deltaInOurFavor >= 100) {
        deltaInOurFavor = (deltaInOurFavor * 2) / 3; // Only compensate part of it
        // First give some GPT, then lump-sum gold - only if they are not already offering the same
        std::vector<TradeOffer> ourGoldOffers;
        for (const auto& offer : tradeLogic.ourAvailableOffers) {
            if (offer.isTradable() &&
                (offer.type == TradeOfferType::Gold ||
                 offer.type == TradeOfferType::Gold_Per_Turn)) {
                ourGoldOffers.push_back(offer);
            }
        }
        std::stable_sort(ourGoldOffers.begin(),
                         ourGoldOffers.end(),
                         [](const TradeOffer& a, const TradeOffer& b) {
                             return TradeOfferTypeUtil::ordinal(a.type) >
                                    TradeOfferTypeUtil::ordinal(b.type);
                         });

        for (const auto& ourGold : ourGoldOffers) {
            bool theirHasSameType = false;
            for (const auto& theirOffer : tradeLogic.currentTrade.theirOffers) {
                if (theirOffer.type == ourGold.type) {
                    theirHasSameType = true;
                    break;
                }
            }
            bool asksHaveSameType = false;
            for (const auto& ask : counterofferAsks) {
                if (ask.offer.type == ourGold.type) {
                    asksHaveSameType = true;
                    break;
                }
            }
            if (!theirHasSameType && !asksHaveSameType) {
                const int valueOfOne = evaluation.evaluateSellCostWithInflation(
                    TradeOffer(ourGold.name, ourGold.type, 1, ourGold.duration),
                    civInfo,
                    otherCiv,
                    tradeRequest.trade);
                if (valueOfOne <= 0) {
                    continue;
                }
                const int amountToGive = std::min(deltaInOurFavor / valueOfOne, ourGold.amount);
                deltaInOurFavor -= amountToGive * valueOfOne;
                if (amountToGive > 0) {
                    counterofferGifts.emplace_back(
                        ourGold.name, ourGold.type, amountToGive, ourGold.duration);
                }
            }
        }
    }

    for (const auto& ask : counterofferAsks) {
        tradeLogic.currentTrade.theirOffers.add(ask.offer);
    }
    tradeLogic.currentTrade.ourOffers.addAll(counterofferGifts);

    // Trades are reversed so when they receive it, ourOffers become theirOffers
    return TradeRequest(civInfo.civID, tradeLogic.currentTrade.reverse());
}

void TradeAutomation::exchangeLuxuries(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using logic::trade::TradeRequest;

    const auto knownCivs = civInfo.getKnownCivs();

    for (auto* otherCiv : knownCivs) {
        if (otherCiv == nullptr || !otherCiv->isMajorCiv || otherCiv->isAtWarWith(civInfo)) {
            continue;
        }
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo == nullptr || ourDiplo->hasFlag(DiplomacyFlags::DeclinedLuxExchange)) {
            continue;
        }

        const bool isEnemy = ourDiplo->isRelationshipLevelLE(RelationshipLevel::Enemy);
        bool alreadyHasRequestFromUs = false;
        for (const auto& req : otherCiv->tradeRequests) {
            if (req.requestingCiv == civInfo.civID) {
                alreadyHasRequestFromUs = true;
                break;
            }
        }
        if (isEnemy || alreadyHasRequestFromUs) {
            continue;
        }

        const auto trades = potentialLuxuryTrades(civInfo, *otherCiv);
        for (const auto& trade : trades) {
            otherCiv->tradeRequests.emplace_back(civInfo.civID, trade.reverse());
        }
    }
}

std::vector<logic::trade::Trade> TradeAutomation::potentialLuxuryTrades(
    logic::civilization::Civilization& civInfo,
    logic::civilization::Civilization& otherCivInfo) {
    using logic::trade::Trade;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;

    TradeLogic tradeLogic(civInfo, otherCivInfo);

    std::vector<TradeOffer> weHaveTheyDont;
    for (const auto& offer : tradeLogic.ourAvailableOffers) {
        if (offer.type != TradeOfferType::Luxury_Resource || offer.amount <= 1) {
            continue;
        }
        bool theyAlreadyHave = false;
        for (const auto& theirOffer : tradeLogic.theirAvailableOffers) {
            if (theirOffer.name == offer.name &&
                theirOffer.type == TradeOfferType::Luxury_Resource) {
                theyAlreadyHave = true;
                break;
            }
        }
        if (!theyAlreadyHave) {
            weHaveTheyDont.push_back(offer);
        }
    }

    std::vector<TradeOffer> theyHaveWeDont;
    for (const auto& offer : tradeLogic.theirAvailableOffers) {
        if (offer.type != TradeOfferType::Luxury_Resource || offer.amount <= 1) {
            continue;
        }
        bool weAlreadyHave = false;
        for (const auto& ourOffer : tradeLogic.ourAvailableOffers) {
            if (ourOffer.name == offer.name && ourOffer.type == TradeOfferType::Luxury_Resource) {
                weAlreadyHave = true;
                break;
            }
        }
        if (!weAlreadyHave) {
            theyHaveWeDont.push_back(offer);
        }
    }

    // Prioritize resources that trigger We Love The King Day in our cities
    const auto countDemandingCities = [&](const std::string& resourceName) -> int {
        int count = 0;
        for (const auto& cityPtr : civInfo.cities) {
            if (cityPtr && cityPtr->demandedResource == resourceName) {
                ++count;
            }
        }
        return count;
    };

    std::stable_sort(theyHaveWeDont.begin(),
                     theyHaveWeDont.end(),
                     [&](const TradeOffer& a, const TradeOffer& b) {
                         return countDemandingCities(a.name) > countDemandingCities(b.name);
                     });

    std::vector<Trade> trades;
    const std::size_t tradeCount = std::min(weHaveTheyDont.size(), theyHaveWeDont.size());
    trades.reserve(tradeCount);
    for (std::size_t i = 0; i < tradeCount; ++i) {
        Trade trade;
        trade.ourOffers.add(weHaveTheyDont[i].copyWithAmount(1));
        trade.theirOffers.add(theyHaveWeDont[i].copyWithAmount(1));
        trades.push_back(std::move(trade));
    }
    return trades;
}

} // namespace unciv::logic::automation::civilization
