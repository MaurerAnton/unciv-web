#include "unciv/logic/automation/civilization/DeclareWarTargetAutomation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/DeclareWarPlanEvaluator.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex g_declareWarTargetHooksMutex;
DeclareWarTargetAutomation::RuntimeHooks g_declareWarTargetHooks;

logic::civilization::Civilization& unwrapCivView(view::CivView& civView) {
    auto hooks = DeclareWarTargetAutomation::getRuntimeHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error(
            "DeclareWarTargetAutomation::RuntimeHooks::getCivViewCiv is not registered");
    }
    auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error("CivView unwrapped to null Civilization");
    }
    return *civ;
}

} // namespace

void DeclareWarTargetAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(g_declareWarTargetHooksMutex);
    g_declareWarTargetHooks = std::move(hooks);
}

DeclareWarTargetAutomation::RuntimeHooks DeclareWarTargetAutomation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_declareWarTargetHooksMutex);
    return g_declareWarTargetHooks;
}

void DeclareWarTargetAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_declareWarTargetHooksMutex);
    g_declareWarTargetHooks = RuntimeHooks{};
}

void DeclareWarTargetAutomation::chooseDeclareWarTarget(
    view::CivView& civView,
    const std::vector<std::pair<logic::civilization::Civilization*, float>>& civAttackMotivations) {
    chooseDeclareWarTarget(unwrapCivView(civView), civAttackMotivations);
}

void DeclareWarTargetAutomation::chooseDeclareWarTarget(
    logic::civilization::Civilization& civInfo,
    const std::vector<std::pair<logic::civilization::Civilization*, float>>& civAttackMotivations) {
    using logic::civilization::RankingType;

    std::vector<std::pair<logic::civilization::Civilization*, float>> highestValueTargets;
    highestValueTargets.reserve(civAttackMotivations.size());
    for (const auto& entry : civAttackMotivations) {
        if (entry.first != nullptr) {
            highestValueTargets.push_back(entry);
        }
    }

    std::stable_sort(highestValueTargets.begin(),
                     highestValueTargets.end(),
                     [](const auto& a, const auto& b) {
                         return a.first->getStatForRanking(RankingType::Score) >
                                b.first->getStatForRanking(RankingType::Score);
                     });

    for (const auto& target : highestValueTargets) {
        if (tryDeclareWarWithPlan(civInfo, *target.first, target.second)) {
            return; // Successfully found and initiated a war plan
        }
    }
}

bool DeclareWarTargetAutomation::tryDeclareWarWithPlan(
    logic::civilization::Civilization& civInfo,
    logic::civilization::Civilization& target,
    float motivation) {
    if (!target.isCityState) {
        if (motivation > 5.0f && tryTeamWar(civInfo, target, motivation)) {
            return true;
        }
        if (motivation >= 15.0f && tryJoinWar(civInfo, target, motivation)) {
            return true;
        }
    }

    if (motivation >= 20.0f && declareWar(civInfo, target, motivation)) {
        return true;
    }

    if (motivation >= 15.0f && prepareWar(civInfo, target, motivation)) {
        return true;
    }

    return false;
}

bool DeclareWarTargetAutomation::tryTeamWar(logic::civilization::Civilization& civInfo,
                                            logic::civilization::Civilization& target,
                                            float motivation) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    const auto* targetDiplo = civInfo.getDiplomacyManager(target);
    if (targetDiplo == nullptr || civInfo.gameInfo == nullptr) {
        return false;
    }

    std::vector<logic::civilization::Civilization*> potentialAllies;
    for (auto* thirdCiv : targetDiplo->getCommonKnownCivs()) {
        if (thirdCiv == nullptr || !thirdCiv->isMajorCiv) {
            continue;
        }
        const auto* dm = civInfo.getDiplomacyManager(*thirdCiv);
        if (dm == nullptr) {
            continue;
        }
        if (!dm->hasFlag(DiplomacyFlags::DeclinedJoinWarOffer) &&
            dm->isRelationshipLevelGE(RelationshipLevel::Neutral) &&
            !thirdCiv->isAtWarWith(target)) {
            potentialAllies.push_back(thirdCiv);
        }
    }

    std::stable_sort(potentialAllies.begin(),
                     potentialAllies.end(),
                     [](const auto* a, const auto* b) {
                         return a->getStatForRanking(RankingType::Force) >
                                b->getStatForRanking(RankingType::Force);
                     });

    for (auto* thirdCiv : potentialAllies) {
        if (DeclareWarPlanEvaluator::evaluateTeamWarPlan(civInfo, target, *thirdCiv, motivation) <=
            0.0f) {
            continue;
        }

        // Send them a joint war declaration offer
        TradeLogic tradeLogic(civInfo, *thirdCiv);
        tradeLogic.currentTrade.ourOffers.add(
            TradeOffer(target.civID, TradeOfferType::WarDeclaration, civInfo.gameInfo->speed));
        tradeLogic.currentTrade.theirOffers.add(
            TradeOffer(target.civID, TradeOfferType::WarDeclaration, civInfo.gameInfo->speed));

        thirdCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
        return true;
    }

    return false;
}

bool DeclareWarTargetAutomation::tryJoinWar(logic::civilization::Civilization& civInfo,
                                            logic::civilization::Civilization& target,
                                            float motivation) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    const auto* targetDiplo = civInfo.getDiplomacyManager(target);
    if (targetDiplo == nullptr || civInfo.gameInfo == nullptr) {
        return false;
    }

    std::vector<logic::civilization::Civilization*> potentialAllies;
    for (auto* thirdCiv : targetDiplo->getCommonKnownCivs()) {
        if (thirdCiv == nullptr || !thirdCiv->isMajorCiv) {
            continue;
        }
        const auto* dm = civInfo.getDiplomacyManager(*thirdCiv);
        if (dm == nullptr) {
            continue;
        }
        // Only consider allies already at war with the target
        if (!dm->hasFlag(DiplomacyFlags::DeclinedJoinWarOffer) &&
            dm->isRelationshipLevelGE(RelationshipLevel::Favorable) &&
            thirdCiv->isAtWarWith(target)) {
            potentialAllies.push_back(thirdCiv);
        }
    }

    std::stable_sort(potentialAllies.begin(),
                     potentialAllies.end(),
                     [](const auto* a, const auto* b) {
                         return a->getStatForRanking(RankingType::Force) >
                                b->getStatForRanking(RankingType::Force);
                     });

    for (auto* thirdCiv : potentialAllies) {
        if (DeclareWarPlanEvaluator::evaluateJoinWarPlan(civInfo, target, *thirdCiv, motivation) <=
            0.0f) {
            continue;
        }

        // Offer to join their ongoing war against target
        TradeLogic tradeLogic(civInfo, *thirdCiv);
        tradeLogic.currentTrade.ourOffers.add(
            TradeOffer(target.civID, TradeOfferType::WarDeclaration, civInfo.gameInfo->speed));
        thirdCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
        return true;
    }

    return false;
}

bool DeclareWarTargetAutomation::declareWar(logic::civilization::Civilization& civInfo,
                                            logic::civilization::Civilization& target,
                                            float motivation) {
    if (DeclareWarPlanEvaluator::evaluateDeclareWarPlan(civInfo, target, motivation) > 0.0f) {
        auto* diploManager = civInfo.getDiplomacyManager(target);
        if (diploManager != nullptr) {
            diploManager->declareWar();
            return true;
        }
    }
    return false;
}

bool DeclareWarTargetAutomation::prepareWar(logic::civilization::Civilization& civInfo,
                                            logic::civilization::Civilization& target,
                                            float motivation) {
    using logic::civilization::diplomacy::DiplomacyFlags;

    // Negative values in WaryOf encode silent war preparation without adding save-file fields
    auto* diploManager = civInfo.getDiplomacyManager(target);
    if (diploManager == nullptr) {
        return false;
    }
    if (DeclareWarPlanEvaluator::evaluateStartPreparingWarPlan(civInfo, target, motivation) >
        0.0f) {
        diploManager->setFlag(DiplomacyFlags::WaryOf, -1);
        return true;
    }
    return false;
}

} // namespace unciv::logic::automation::civilization
