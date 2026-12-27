#include "models/Diplomacy.hpp"

#include <algorithm>
#include <cmath>
#include "models/CivilizationInfo.hpp"
#include "models/DisplayName.hpp"
#include "models/GameBasics.hpp"
#include "models/TileResource.hpp"

namespace unciv {

nlohmann::json TradeDeal::toJson() const {
    return {
        {"fromCiv", fromCiv},
        {"toCiv", toCiv},
        {"resource", resource},
        {"turnsRemaining", turnsRemaining}
    };
}

TradeDeal TradeDeal::fromJson(const nlohmann::json& j) {
    TradeDeal d;
    d.fromCiv = j.value("fromCiv", "");
    d.toCiv = j.value("toCiv", "");
    d.resource = j.value("resource", "");
    d.turnsRemaining = j.value("turnsRemaining", 0);
    return d;
}

nlohmann::json DiplomaticRelation::toJson() const {
    return {
        {"civA", civA},
        {"civB", civB},
        {"state", static_cast<int>(state)},
        {"openBordersAtoB", openBordersAtoB},
        {"openBordersBtoA", openBordersBtoA},
        {"openBordersTurnsAtoB", openBordersTurnsAtoB},
        {"openBordersTurnsBtoA", openBordersTurnsBtoA},
        {"peaceTreatyTurns", peaceTreatyTurns},
        {"friendshipTurns", friendshipTurns},
        {"denouncedAToBTurns", denouncedAToBTurns},
        {"denouncedBToATurns", denouncedBToATurns},
        {"turnsAtWar", turnsAtWar},
        {"warCasualtiesA", warCasualtiesA},
        {"warCasualtiesB", warCasualtiesB},
        {"tradeBonus", tradeBonus},
        {"warmongerPenaltyA", warmongerPenaltyA},
        {"warmongerPenaltyB", warmongerPenaltyB},
        {"metOnTurn", metOnTurn}
    };
}

DiplomaticRelation DiplomaticRelation::fromJson(const nlohmann::json& j) {
    DiplomaticRelation r;
    r.civA = j.value("civA", "");
    r.civB = j.value("civB", "");
    r.state = static_cast<DiplomaticState>(j.value("state", 0));
    r.openBordersAtoB = j.value("openBordersAtoB", false);
    r.openBordersBtoA = j.value("openBordersBtoA", false);
    r.openBordersTurnsAtoB = j.value("openBordersTurnsAtoB", 0);
    r.openBordersTurnsBtoA = j.value("openBordersTurnsBtoA", 0);
    r.peaceTreatyTurns = j.value("peaceTreatyTurns", 0);
    r.friendshipTurns = j.value("friendshipTurns", 0);
    r.denouncedAToBTurns = j.value("denouncedAToBTurns", 0);
    r.denouncedBToATurns = j.value("denouncedBToATurns", 0);
    r.turnsAtWar = j.value("turnsAtWar", 0);
    r.warCasualtiesA = j.value("warCasualtiesA", 0);
    r.warCasualtiesB = j.value("warCasualtiesB", 0);
    r.tradeBonus = j.value("tradeBonus", 0);
    r.warmongerPenaltyA = j.value("warmongerPenaltyA", 0);
    r.warmongerPenaltyB = j.value("warmongerPenaltyB", 0);
    r.metOnTurn = j.value("metOnTurn", -1);
    return r;
}

std::string DiplomacyManager::relationKey(const std::string& a, const std::string& b) {
    return a < b ? (a + "|" + b) : (b + "|" + a);
}

DiplomaticRelation* DiplomacyManager::getRelation(const std::string& a, const std::string& b) {
    if (a.empty() || b.empty() || a == b) return nullptr;
    auto it = relations.find(relationKey(a, b));
    return it == relations.end() ? nullptr : &it->second;
}

const DiplomaticRelation* DiplomacyManager::getRelation(const std::string& a,
                                                        const std::string& b) const {
    if (a.empty() || b.empty() || a == b) return nullptr;
    auto it = relations.find(relationKey(a, b));
    return it == relations.end() ? nullptr : &it->second;
}

DiplomaticRelation& DiplomacyManager::getOrCreateRelation(const std::string& a,
                                                          const std::string& b) {
    const std::string key = relationKey(a, b);
    auto it = relations.find(key);
    if (it != relations.end()) return it->second;
    DiplomaticRelation rel;
    if (a < b) { rel.civA = a; rel.civB = b; }
    else { rel.civA = b; rel.civB = a; }
    return relations.emplace(key, std::move(rel)).first->second;
}

bool DiplomacyManager::haveMet(const std::string& a, const std::string& b) const {
    const DiplomaticRelation* rel = getRelation(a, b);
    return rel && rel->state != DiplomaticState::Unmet;
}

bool DiplomacyManager::areAtWar(const std::string& a, const std::string& b) const {
    const DiplomaticRelation* rel = getRelation(a, b);
    return rel && rel->state == DiplomaticState::War;
}

bool DiplomacyManager::hasOpenBorders(const std::string& visitorCiv,
                                      const std::string& hostCiv) const {
    if (visitorCiv == hostCiv) return true;
    const DiplomaticRelation* rel = getRelation(visitorCiv, hostCiv);
    if (!rel || rel->state != DiplomaticState::Peace) return false;
    if (hostCiv == rel->civA) return rel->openBordersAtoB;
    return rel->openBordersBtoA;
}

bool DiplomacyManager::areFriends(const std::string& a, const std::string& b) const {
    const DiplomaticRelation* rel = getRelation(a, b);
    return rel && rel->state == DiplomaticState::Peace && rel->friendshipTurns > 0;
}

bool DiplomacyManager::hasDenounced(const std::string& byCiv,
                                    const std::string& targetCiv) const {
    const DiplomaticRelation* rel = getRelation(byCiv, targetCiv);
    if (!rel) return false;
    return (byCiv == rel->civA) ? (rel->denouncedAToBTurns > 0) : (rel->denouncedBToATurns > 0);
}

int DiplomacyManager::peaceTreatyTurnsLeft(const std::string& a, const std::string& b) const {
    const DiplomaticRelation* rel = getRelation(a, b);
    return rel ? rel->peaceTreatyTurns : 0;
}

bool DiplomacyManager::meet(CivilizationInfo* a, CivilizationInfo* b, int turn) {
    if (!a || !b || a == b) return false;
    DiplomaticRelation& rel = getOrCreateRelation(a->civName, b->civName);
    if (rel.state != DiplomaticState::Unmet) return false;
    rel.state = DiplomaticState::Peace;
    rel.metOnTurn = turn;
    auto announce = [&](CivilizationInfo* listener, const CivilizationInfo* other) {
        if (!listener->isPlayer) return;
        std::string msg = "We have met ";
        if (!other->leaderName.empty()) msg += other->leaderName + " of ";
        msg += other->civName + "!";
        if (!other->Cities.empty() && other->Cities[0])
            listener->addNotification(msg, other->Cities[0]->cityLocation);
        else
            listener->addNotification(msg);
    };
    announce(a, b);
    announce(b, a);
    return true;
}

bool DiplomacyManager::canDeclareWar(const std::string& a, const std::string& b) const {
    const DiplomaticRelation* rel = getRelation(a, b);
    if (!rel || rel->state != DiplomaticState::Peace) return false;
    return rel->peaceTreatyTurns <= 0;
}

bool DiplomacyManager::declareWar(CivilizationInfo* aggressor, CivilizationInfo* target,
                                  int turn, const std::vector<CivilizationInfo*>& allCivs) {
    if (!aggressor || !target || aggressor == target) return false;
    if (!haveMet(aggressor->civName, target->civName)) meet(aggressor, target, turn);
    DiplomaticRelation& rel = getOrCreateRelation(aggressor->civName, target->civName);
    if (rel.state == DiplomaticState::War) return false;
    if (rel.peaceTreatyTurns > 0) return false;

    rel.state = DiplomaticState::War;
    rel.openBordersAtoB = false;
    rel.openBordersBtoA = false;
    rel.openBordersTurnsAtoB = 0;
    rel.openBordersTurnsBtoA = 0;
    rel.friendshipTurns = 0;
    rel.turnsAtWar = 0;
    rel.warCasualtiesA = 0;
    rel.warCasualtiesB = 0;

    if (aggressor->civName == rel.civA) rel.warmongerPenaltyA += 25;
    else rel.warmongerPenaltyB += 25;

    // Cancel active resource deals between the warring parties.
    activeDeals.erase(
        std::remove_if(activeDeals.begin(), activeDeals.end(), [&](const TradeDeal& d) {
            return (d.fromCiv == aggressor->civName && d.toCiv == target->civName) ||
                   (d.fromCiv == target->civName && d.toCiv == aggressor->civName);
        }),
        activeDeals.end());

    // Third-party met civilizations note the war declaration.
    for (CivilizationInfo* other : allCivs) {
        if (!other || other == aggressor || other == target) continue;
        if (!haveMet(other->civName, aggressor->civName)) continue;
        DiplomaticRelation& third = getOrCreateRelation(other->civName, aggressor->civName);
        if (aggressor->civName == third.civA) third.warmongerPenaltyA += 10;
        else third.warmongerPenaltyB += 10;
    }

    if (target->isPlayer)
        target->addNotification(aggressor->civName + " has declared war on us!");
    if (aggressor->isPlayer)
        aggressor->addNotification("We have declared war on " + target->civName + "!");
    return true;
}

void DiplomacyManager::recordCasualty(const std::string& loserCiv, const std::string& winnerCiv,
                                      int weight) {
    DiplomaticRelation* rel = getRelation(loserCiv, winnerCiv);
    if (!rel || rel->state != DiplomaticState::War) return;
    if (loserCiv == rel->civA) rel->warCasualtiesA += weight;
    else rel->warCasualtiesB += weight;
}

OpinionBreakdown DiplomacyManager::getOpinion(const CivilizationInfo* aiCiv,
                                              const CivilizationInfo* aboutCiv) const {
    OpinionBreakdown out;
    if (!aiCiv || !aboutCiv || aiCiv == aboutCiv) return out;
    const DiplomaticRelation* rel = getRelation(aiCiv->civName, aboutCiv->civName);
    if (!rel || rel->state == DiplomaticState::Unmet) return out;

    const bool aboutIsA = (aboutCiv->civName == rel->civA);
    auto add = [&](const std::string& label, int delta) {
        if (delta == 0) return;
        out.factors.emplace_back(label, delta);
        out.total += delta;
    };

    if (rel->state == DiplomaticState::War) add("At war", -50);
    if (rel->friendshipTurns > 0) add("Declaration of Friendship", +35);
    if (rel->openBordersAtoB && rel->openBordersBtoA) add("Mutual Open Borders", +12);
    else if ((aboutIsA && rel->openBordersAtoB) || (!aboutIsA && rel->openBordersBtoA))
        add("Open Borders", +8);
    if (rel->tradeBonus > 0) add("Fair trade history", std::min(25, rel->tradeBonus));

    const int denouncedByAbout = aboutIsA ? rel->denouncedAToBTurns : rel->denouncedBToATurns;
    const int denouncedByAi = aboutIsA ? rel->denouncedBToATurns : rel->denouncedAToBTurns;
    if (denouncedByAbout > 0) add("They denounced us", -35);
    if (denouncedByAi > 0) add("We denounced them", -25);

    const int warmonger = aboutIsA ? rel->warmongerPenaltyA : rel->warmongerPenaltyB;
    if (warmonger > 0) add("Warmongering", -std::min(60, warmonger));

    // Relative military comparison: weak neighbors invite opportunism, strong ones earn respect.
    const int aiMil = std::max(1, aiCiv->getMilitaryStrength());
    const int aboutMil = std::max(1, aboutCiv->getMilitaryStrength());
    if (aiMil > aboutMil * 2) add("They covet our lands", -10);
    else if (aboutMil > aiMil * 2 && warmonger == 0) add("Respect for military", +5);

    if (rel->state == DiplomaticState::War) out.attitude = "Hostile";
    else if (out.total >= 35) out.attitude = "Friendly";
    else if (out.total >= 5) out.attitude = "Cordial";
    else if (out.total >= -20) out.attitude = "Neutral";
    else if (out.total >= -45) out.attitude = "Guarded";
    else out.attitude = "Hostile";

    return out;
}

PeaceEvaluation DiplomacyManager::evaluatePeace(const CivilizationInfo* proposer,
                                                const CivilizationInfo* responder) const {
    PeaceEvaluation eval;
    if (!proposer || !responder) return eval;
    const DiplomaticRelation* rel = getRelation(proposer->civName, responder->civName);
    if (!rel || rel->state != DiplomaticState::War) {
        eval.reason = "Not at war.";
        return eval;
    }
    if (rel->turnsAtWar < 5) {
        eval.willAccept = false;
        eval.reason = "The war has only just begun (" +
                      std::to_string(5 - rel->turnsAtWar) + " more turns before peace talks).";
        return eval;
    }

    const bool responderIsA = (responder->civName == rel->civA);
    const int responderLosses = responderIsA ? rel->warCasualtiesA : rel->warCasualtiesB;
    const int proposerLosses = responderIsA ? rel->warCasualtiesB : rel->warCasualtiesA;

    const float respStr = static_cast<float>(std::max(1, responder->getMilitaryStrength())) +
                          static_cast<float>(responder->Cities.size()) * 15.0f;
    const float propStr = static_cast<float>(std::max(1, proposer->getMilitaryStrength())) +
                          static_cast<float>(proposer->Cities.size()) * 15.0f;
    const float ratio = propStr / respStr;
    const int lossBalance = responderLosses - proposerLosses;

    // If proposer is clearly winning or the war has dragged on, responder accepts straight peace
    // (or even offers gold reparations).
    if (ratio >= 1.35f || lossBalance >= 20 || responder->Cities.size() <= 1) {
        eval.willAccept = true;
        int reparations = std::min(static_cast<int>(responder->civStats.gold * 0.5f),
                                   std::max(0, lossBalance * 4));
        eval.goldFromProposer = -reparations;
        eval.reason = reparations > 0
            ? responder->civName + " is willing to pay " + std::to_string(reparations) + " gold for peace."
            : responder->civName + " accepts a straight peace treaty.";
        return eval;
    }

    if (ratio >= 0.85f || rel->turnsAtWar >= 12) {
        eval.willAccept = true;
        eval.goldFromProposer = 0;
        eval.reason = responder->civName + " agrees to end hostilities.";
        return eval;
    }

    // Responder is ahead: demands gold tribute.
    const int demand = std::max(50, std::min(250, static_cast<int>((1.0f / std::max(0.25f, ratio)) * 60.0f)));
    eval.willAccept = proposer->civStats.gold >= demand;
    eval.goldFromProposer = demand;
    eval.reason = responder->civName + " demands " + std::to_string(demand) + " gold for peace.";
    return eval;
}

bool DiplomacyManager::makePeace(CivilizationInfo* a, CivilizationInfo* b, int goldFromAToB,
                                 int turn) {
    (void)turn;
    if (!a || !b || a == b) return false;
    DiplomaticRelation* rel = getRelation(a->civName, b->civName);
    if (!rel || rel->state != DiplomaticState::War) return false;
    if (goldFromAToB > 0 && a->civStats.gold < goldFromAToB) return false;
    if (goldFromAToB < 0 && b->civStats.gold < -goldFromAToB) goldFromAToB = -static_cast<int>(b->civStats.gold);

    a->civStats.gold -= goldFromAToB;
    b->civStats.gold += goldFromAToB;
    rel->state = DiplomaticState::Peace;
    rel->peaceTreatyTurns = 10;
    rel->turnsAtWar = 0;
    rel->warCasualtiesA = 0;
    rel->warCasualtiesB = 0;

    if (a->isPlayer) a->addNotification("We have signed a peace treaty with " + b->civName + ".");
    if (b->isPlayer) b->addNotification("We have signed a peace treaty with " + a->civName + ".");
    return true;
}

bool DiplomacyManager::proposeOpenBorders(CivilizationInfo* proposer, CivilizationInfo* target,
                                          int goldOffered, bool mutual, std::string& reply) {
    if (!proposer || !target || proposer == target) { reply = "Invalid target."; return false; }
    DiplomaticRelation* rel = getRelation(proposer->civName, target->civName);
    if (!rel || rel->state != DiplomaticState::Peace) {
        reply = "Open Borders requires peace.";
        return false;
    }
    if (goldOffered < 0 || proposer->civStats.gold < goldOffered) {
        reply = "Not enough gold.";
        return false;
    }
    const OpinionBreakdown op = getOpinion(target, proposer);
    const int minOpinion = mutual ? -15 : 10;
    const int requiredGold = mutual ? (op.total < 0 ? 50 : 0) : 50;
    if (op.total < minOpinion && goldOffered < requiredGold + 50) {
        reply = target->civName + " does not trust us enough for Open Borders.";
        return false;
    }
    if (goldOffered < requiredGold) {
        reply = target->civName + " requires at least " + std::to_string(requiredGold) + " gold.";
        return false;
    }

    proposer->civStats.gold -= goldOffered;
    target->civStats.gold += goldOffered;
    const bool targetIsA = (target->civName == rel->civA);
    if (targetIsA) {
        rel->openBordersAtoB = true;
        rel->openBordersTurnsAtoB = 30;
        if (mutual) {
            rel->openBordersBtoA = true;
            rel->openBordersTurnsBtoA = 30;
        }
    } else {
        rel->openBordersBtoA = true;
        rel->openBordersTurnsBtoA = 30;
        if (mutual) {
            rel->openBordersAtoB = true;
            rel->openBordersTurnsAtoB = 30;
        }
    }
    rel->tradeBonus = std::min(25, rel->tradeBonus + 5);
    reply = mutual ? "Mutual Open Borders agreed for 30 turns."
                   : target->civName + " granted Open Borders for 30 turns.";
    if (proposer->isPlayer) proposer->addNotification(reply);
    return true;
}

bool DiplomacyManager::proposeFriendship(CivilizationInfo* proposer, CivilizationInfo* target,
                                         std::string& reply) {
    if (!proposer || !target || proposer == target) { reply = "Invalid target."; return false; }
    DiplomaticRelation* rel = getRelation(proposer->civName, target->civName);
    if (!rel || rel->state != DiplomaticState::Peace) {
        reply = "Must be at peace to declare friendship.";
        return false;
    }
    if (rel->friendshipTurns > 0) {
        reply = "Already have a Declaration of Friendship.";
        return false;
    }
    const OpinionBreakdown op = getOpinion(target, proposer);
    if (op.total < 0) {
        reply = target->civName + " declined our Declaration of Friendship.";
        return false;
    }
    rel->friendshipTurns = 30;
    reply = target->civName + " accepted a Declaration of Friendship!";
    if (proposer->isPlayer) proposer->addNotification(reply);
    return true;
}

bool DiplomacyManager::denounce(CivilizationInfo* proposer, CivilizationInfo* target,
                                std::string& reply) {
    if (!proposer || !target || proposer == target) { reply = "Invalid target."; return false; }
    DiplomaticRelation* rel = getRelation(proposer->civName, target->civName);
    if (!rel || rel->state == DiplomaticState::Unmet) {
        reply = "We have not met this civilization.";
        return false;
    }
    rel->friendshipTurns = 0;
    if (proposer->civName == rel->civA) rel->denouncedAToBTurns = 30;
    else rel->denouncedBToATurns = 30;
    reply = "We have publicly denounced " + target->civName + ".";
    if (proposer->isPlayer) proposer->addNotification(reply);
    return true;
}

bool DiplomacyManager::proposeResourceTrade(CivilizationInfo* proposer, CivilizationInfo* target,
                                            const std::string& offerResource,
                                            const std::string& requestResource,
                                            int goldFromProposer, std::string& reply) {
    if (!proposer || !target || proposer == target) { reply = "Invalid target."; return false; }
    DiplomaticRelation* rel = getRelation(proposer->civName, target->civName);
    if (!rel || rel->state != DiplomaticState::Peace) {
        reply = "Trading requires peace.";
        return false;
    }
    if (offerResource.empty() && requestResource.empty()) {
        reply = "Select at least one resource to trade.";
        return false;
    }
    if (goldFromProposer > 0 && proposer->civStats.gold < goldFromProposer) {
        reply = "Not enough gold.";
        return false;
    }
    if (goldFromProposer < 0 && target->civStats.gold < -goldFromProposer) {
        reply = target->civName + " does not have that much gold.";
        return false;
    }

    auto countOf = [](const CivilizationInfo* civ, const std::string& resType) {
        if (resType.empty()) return 0;
        for (const auto& [res, amt] : civ->GetCivResources()) {
            if (res && (res->type == resType || res->name == resType)) return amt;
        }
        return 0;
    };

    if (!offerResource.empty() && countOf(proposer, offerResource) < 1) {
        reply = "We do not have " + DisplayName(offerResource) + " available.";
        return false;
    }
    if (!requestResource.empty() && countOf(target, requestResource) < 1) {
        reply = target->civName + " does not have " + DisplayName(requestResource) + ".";
        return false;
    }

    const OpinionBreakdown op = getOpinion(target, proposer);
    if (op.total < -35) {
        reply = target->civName + " refuses to trade with us.";
        return false;
    }

    // Value calculation from target's perspective.
    int valueToTarget = goldFromProposer;
    if (!offerResource.empty()) {
        // Target values a resource it doesn't already own much more highly.
        const bool targetHas = countOf(target, offerResource) > 0;
        valueToTarget += targetHas ? 60 : 200;
    }
    int costToTarget = 0;
    if (!requestResource.empty()) {
        const int targetAmt = countOf(target, requestResource);
        // Giving away their only copy of a luxury/strategic resource is expensive.
        costToTarget += (targetAmt > 1) ? 180 : 320;
    }
    if (op.total < 0) costToTarget += 30;
    if (op.total >= 25) costToTarget -= 20;

    if (valueToTarget < costToTarget) {
        reply = target->civName + " finds this trade unfair (needs ~" +
                std::to_string(costToTarget - valueToTarget) + " more gold value).";
        return false;
    }

    proposer->civStats.gold -= goldFromProposer;
    target->civStats.gold += goldFromProposer;
    if (!offerResource.empty()) {
        activeDeals.push_back(TradeDeal{proposer->civName, target->civName, offerResource, 30});
    }
    if (!requestResource.empty()) {
        activeDeals.push_back(TradeDeal{target->civName, proposer->civName, requestResource, 30});
    }
    rel->tradeBonus = std::min(25, rel->tradeBonus + 8);
    reply = "Trade deal with " + target->civName + " accepted for 30 turns!";
    if (proposer->isPlayer) proposer->addNotification(reply);
    return true;
}

std::unordered_map<std::string, int> DiplomacyManager::getImportedResources(
    const std::string& civName) const {
    std::unordered_map<std::string, int> result;
    for (const TradeDeal& d : activeDeals) {
        if (d.toCiv == civName && d.turnsRemaining > 0 && !d.resource.empty())
            result[d.resource] += 1;
    }
    return result;
}

std::unordered_map<std::string, int> DiplomacyManager::getExportedResources(
    const std::string& civName) const {
    std::unordered_map<std::string, int> result;
    for (const TradeDeal& d : activeDeals) {
        if (d.fromCiv == civName && d.turnsRemaining > 0 && !d.resource.empty())
            result[d.resource] += 1;
    }
    return result;
}

void DiplomacyManager::nextTurn(const std::vector<CivilizationInfo*>& allCivs) {
    auto findCiv = [&](const std::string& name) -> CivilizationInfo* {
        for (CivilizationInfo* c : allCivs)
            if (c && c->civName == name) return c;
        return nullptr;
    };

    for (auto& [key, rel] : relations) {
        if (rel.state == DiplomaticState::War) {
            rel.turnsAtWar++;
        } else {
            if (rel.peaceTreatyTurns > 0) rel.peaceTreatyTurns--;
        }
        if (rel.openBordersTurnsAtoB > 0 && --rel.openBordersTurnsAtoB == 0)
            rel.openBordersAtoB = false;
        if (rel.openBordersTurnsBtoA > 0 && --rel.openBordersTurnsBtoA == 0)
            rel.openBordersBtoA = false;
        if (rel.friendshipTurns > 0) rel.friendshipTurns--;
        if (rel.denouncedAToBTurns > 0) rel.denouncedAToBTurns--;
        if (rel.denouncedBToATurns > 0) rel.denouncedBToATurns--;
        // Slowly decay warmonger penalties during peace.
        if (rel.state == DiplomaticState::Peace) {
            if (rel.warmongerPenaltyA > 0 && rel.metOnTurn >= 0) rel.warmongerPenaltyA = std::max(0, rel.warmongerPenaltyA - 1);
            if (rel.warmongerPenaltyB > 0 && rel.metOnTurn >= 0) rel.warmongerPenaltyB = std::max(0, rel.warmongerPenaltyB - 1);
        }
    }

    for (auto it = activeDeals.begin(); it != activeDeals.end();) {
        if (--it->turnsRemaining <= 0) {
            CivilizationInfo* toCiv = findCiv(it->toCiv);
            if (toCiv && toCiv->isPlayer)
                toCiv->addNotification("Our trade deal for " + DisplayName(it->resource) +
                                       " with " + it->fromCiv + " has expired.");
            it = activeDeals.erase(it);
        } else {
            ++it;
        }
    }
}

nlohmann::json DiplomacyManager::toJson() const {
    nlohmann::json j;
    j["relations"] = nlohmann::json::array();
    for (const auto& [key, rel] : relations) j["relations"].push_back(rel.toJson());
    j["activeDeals"] = nlohmann::json::array();
    for (const TradeDeal& d : activeDeals) j["activeDeals"].push_back(d.toJson());
    return j;
}

void DiplomacyManager::fromJson(const nlohmann::json& j) {
    relations.clear();
    activeDeals.clear();
    if (j.contains("relations") && j["relations"].is_array()) {
        for (const auto& item : j["relations"]) {
            DiplomaticRelation rel = DiplomaticRelation::fromJson(item);
            if (!rel.civA.empty() && !rel.civB.empty())
                relations[relationKey(rel.civA, rel.civB)] = std::move(rel);
        }
    }
    if (j.contains("activeDeals") && j["activeDeals"].is_array()) {
        for (const auto& item : j["activeDeals"])
            activeDeals.push_back(TradeDeal::fromJson(item));
    }
}

} // namespace unciv
