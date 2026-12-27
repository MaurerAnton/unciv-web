#include "unciv/logic/automation/civilization/DeclareWarPlanEvaluator.hpp"

#include "unciv/logic/automation/civilization/MotivationToAttackAutomation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"

#include <algorithm>
#include <stdexcept>

namespace unciv::logic::automation::civilization {

namespace {

bool isNeighborOf(const logic::civilization::Civilization& civ,
                  const logic::civilization::Civilization& target) {
    const auto neighbors = ThreatManager::getNeighboringCivilizations(civ);
    for (const auto* neighbor : neighbors) {
        if (neighbor == &target) {
            return true;
        }
    }
    return false;
}

int sumWarringForce(const logic::civilization::Civilization& civ) {
    using logic::civilization::RankingType;

    int total = 0;
    for (const auto* warCiv : civ.getCivsAtWarWith()) {
        if (warCiv != nullptr) {
            total += warCiv->getStatForRanking(RankingType::Force);
        }
    }
    return total;
}

} // namespace

float DeclareWarPlanEvaluator::evaluateTeamWarPlan(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& target,
    const logic::civilization::Civilization& teamCiv,
    std::optional<float> givenMotivation) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* teamCivDiplo = civInfo.getDiplomacyManager(teamCiv);
    if (teamCivDiplo == nullptr) {
        throw std::logic_error("DeclareWarPlanEvaluator::evaluateTeamWarPlan: missing DiplomacyManager");
    }
    if (civInfo.getPersonality()[PersonalityValue::DeclareWar] == 0.0f) {
        return -1000.0f;
    }
    if (teamCivDiplo->isRelationshipLevelLT(RelationshipLevel::Neutral)) {
        return -1000.0f;
    }

    float motivation =
        givenMotivation.has_value()
            ? *givenMotivation
            : MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, target, 0.0f);

    if (teamCivDiplo->isRelationshipLevelEQ(RelationshipLevel::Neutral)) {
        motivation -= 5.0f;
    }
    // Make sure that they can actually help us with the target
    if (!isNeighborOf(teamCiv, target)) {
        motivation -= 40.0f;
    }

    const int civForce = civInfo.getStatForRanking(RankingType::Force);
    const int targetForce = target.getStatForRanking(RankingType::Force);
    const float teamCivForce = std::max(
        static_cast<float>(teamCiv.getStatForRanking(RankingType::Force)) -
            0.8f * static_cast<float>(ThreatManager::getCombinedForceOfWarringCivs(teamCiv)),
        100.0f);

    // A higher motivation means that we can be riskier
    float multiplier = 0.8f;
    if (motivation < 5.0f) {
        multiplier = 1.2f;
    } else if (motivation < 10.0f) {
        multiplier = 1.1f;
    } else if (motivation < 20.0f) {
        multiplier = 1.0f;
    }

    const float combinedForce = static_cast<float>(civForce) + teamCivForce;
    if (combinedForce < static_cast<float>(targetForce) * multiplier) {
        // We are weaker than them even with combined forces; twice our combined force gives -30
        motivation -=
            30.0f * ((static_cast<float>(targetForce) * multiplier) / combinedForce - 1.0f);
    } else if (combinedForce > static_cast<float>(targetForce * 2)) {
        // Why gang up on such a weaker enemy when we can declare war ourselves
        motivation -= 20.0f * (combinedForce / static_cast<float>(targetForce) - 1.0f);
    }

    const int civScore = civInfo.getStatForRanking(RankingType::Score);
    const int teamCivScore = teamCiv.getStatForRanking(RankingType::Score);
    const int targetCivScore = target.getStatForRanking(RankingType::Score);

    if (static_cast<float>(teamCivScore) > static_cast<float>(civScore) * 1.4f &&
        teamCivScore >= targetCivScore) {
        // If teamCiv has more score than us and the target they are likely in a good position already
        motivation -=
            20.0f * ((static_cast<float>(teamCivScore) / (static_cast<float>(civScore) * 1.4f)) - 1.0f);
    }

    return motivation - 20.0f;
}

float DeclareWarPlanEvaluator::evaluateJoinWarPlan(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& target,
    const logic::civilization::Civilization& civToJoin,
    std::optional<float> givenMotivation) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* thirdCivDiplo = civInfo.getDiplomacyManager(civToJoin);
    if (thirdCivDiplo == nullptr) {
        throw std::logic_error("DeclareWarPlanEvaluator::evaluateJoinWarPlan: missing DiplomacyManager");
    }
    if (civInfo.getPersonality()[PersonalityValue::DeclareWar] == 0.0f) {
        return -1000.0f;
    }
    if (thirdCivDiplo->isRelationshipLevelLE(RelationshipLevel::Favorable)) {
        return -1000.0f;
    }

    float motivation =
        givenMotivation.has_value()
            ? *givenMotivation
            : MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, target, 0.0f);

    // We need to be able to trust the thirdCiv at least somewhat
    if (thirdCivDiplo->diplomaticStatus != DiplomaticStatus::DefensivePact &&
        thirdCivDiplo->opinionOfOtherCiv() + motivation * 2.0f < 80.0f) {
        motivation -= 80.0f - (thirdCivDiplo->opinionOfOtherCiv() + motivation * 2.0f);
    }
    if (!isNeighborOf(civToJoin, target)) {
        motivation -= 20.0f;
    }

    const float targetForce = std::max(
        static_cast<float>(target.getStatForRanking(RankingType::Force)) -
            0.8f * static_cast<float>(sumWarringForce(target)),
        100.0f);
    const int civForce = civInfo.getStatForRanking(RankingType::Force);

    // They need to be at least half the target's size, and we need to be stronger together
    const float civToJoinForce = std::max(
        static_cast<float>(civToJoin.getStatForRanking(RankingType::Force)) -
            0.8f * static_cast<float>(sumWarringForce(civToJoin)),
        100.0f);
    if (civToJoinForce < targetForce / 2.0f) {
        // Clamp to avoid runaway extreme ratios
        motivation -= 10.0f * std::clamp(targetForce / civToJoinForce, -1000.0f, 1000.0f);
    }

    // A higher motivation means that we can be riskier
    float multiplier = 0.8f;
    if (motivation < 10.0f) {
        multiplier = 1.4f;
    } else if (motivation < 15.0f) {
        multiplier = 1.3f;
    } else if (motivation < 20.0f) {
        multiplier = 1.2f;
    } else if (motivation < 25.0f) {
        multiplier = 1.0f;
    }

    const float combinedForce = civToJoinForce + static_cast<float>(civForce);
    if (combinedForce < targetForce * multiplier) {
        motivation -=
            std::clamp(20.0f * (targetForce * multiplier) / combinedForce, -1000.0f, 1000.0f);
    }

    return motivation - 15.0f;
}

float DeclareWarPlanEvaluator::evaluateJoinOurWarPlan(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& target,
    const logic::civilization::Civilization& civToJoin,
    std::optional<float> givenMotivation) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::RelationshipLevel;

    const auto* thirdCivDiplo = civInfo.getDiplomacyManager(civToJoin);
    if (thirdCivDiplo == nullptr) {
        throw std::logic_error(
            "DeclareWarPlanEvaluator::evaluateJoinOurWarPlan: missing DiplomacyManager");
    }
    if (thirdCivDiplo->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
        return -1000.0f;
    }

    float motivation = givenMotivation.value_or(0.0f);
    if (!isNeighborOf(civToJoin, target)) {
        motivation -= 50.0f;
    }

    const int targetForce = target.getStatForRanking(RankingType::Force);
    const int civForce = civInfo.getStatForRanking(RankingType::Force);

    // If we have more force than all enemies and overpower this enemy then we do not need help
    if (civForce - ThreatManager::getCombinedForceOfWarringCivs(civInfo) > targetForce * 2) {
        return 0.0f;
    }

    // They should be at least half the target's size
    const float thirdCivForce = std::max(
        static_cast<float>(civToJoin.getStatForRanking(RankingType::Force)) -
            0.8f * static_cast<float>(sumWarringForce(civToJoin)),
        100.0f);
    motivation +=
        std::min(20.0f * (1.0f - thirdCivForce / static_cast<float>(targetForce)), 40.0f);

    // If we have less relative force than the target then we have more motivation to accept
    motivation +=
        20.0f * std::clamp(1.0f - static_cast<float>(civForce) / static_cast<float>(targetForce),
                           -40.0f,
                           40.0f);

    return motivation - 20.0f;
}

float DeclareWarPlanEvaluator::evaluateDeclareWarPlan(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& target,
    std::optional<float> givenMotivation) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using models::ruleset::nation::PersonalityValue;

    if (civInfo.getPersonality()[PersonalityValue::DeclareWar] == 0.0f) {
        return -1000.0f;
    }
    const float motivation =
        givenMotivation.has_value()
            ? *givenMotivation
            : MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, target, 0.0f);

    const auto* diploManager = civInfo.getDiplomacyManager(target);
    if (diploManager == nullptr) {
        throw std::logic_error(
            "DeclareWarPlanEvaluator::evaluateDeclareWarPlan: missing DiplomacyManager");
    }

    if (diploManager->hasFlag(DiplomacyFlags::WaryOf) &&
        diploManager->getFlag(DiplomacyFlags::WaryOf) < 0) {
        const float turnsToPlan = std::max(10.0f - (motivation / 10.0f), 3.0f);
        const float turnsToWait =
            turnsToPlan + static_cast<float>(diploManager->getFlag(DiplomacyFlags::WaryOf));
        return motivation - turnsToWait * 3.0f;
    }

    return motivation - 40.0f;
}

float DeclareWarPlanEvaluator::evaluateStartPreparingWarPlan(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& target,
    std::optional<float> givenMotivation) {
    using logic::civilization::diplomacy::DiplomacyFlags;

    const float motivation =
        givenMotivation.has_value()
            ? *givenMotivation
            : MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, target, 0.0f);

    // Negative values in WaryOf encode active war preparation without adding extra save-file fields
    const auto* diploManager = civInfo.getDiplomacyManager(target);
    if (diploManager == nullptr) {
        throw std::logic_error(
            "DeclareWarPlanEvaluator::evaluateStartPreparingWarPlan: missing DiplomacyManager");
    }
    if (diploManager->hasFlag(DiplomacyFlags::WaryOf)) {
        return 0.0f;
    }

    return motivation - 15.0f;
}

} // namespace unciv::logic::automation::civilization
