#include "unciv/logic/automation/civilization/MotivationToAttackAutomation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_set>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex g_motivationHooksMutex;
MotivationToAttackAutomation::RuntimeHooks g_motivationHooks;

const logic::civilization::Civilization& unwrapForeignCivView(
    const view::ForeignCivView& targetCivView) {
    auto hooks = MotivationToAttackAutomation::getRuntimeHooks();
    if (!hooks.getForeignCivViewCiv) {
        throw std::logic_error(
            "MotivationToAttackAutomation::RuntimeHooks::getForeignCivViewCiv is not registered");
    }
    const auto* civ = hooks.getForeignCivViewCiv(targetCivView);
    if (civ == nullptr) {
        throw std::logic_error("ForeignCivView unwrapped to null Civilization");
    }
    return *civ;
}

} // namespace

void MotivationToAttackAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(g_motivationHooksMutex);
    g_motivationHooks = std::move(hooks);
}

MotivationToAttackAutomation::RuntimeHooks MotivationToAttackAutomation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_motivationHooksMutex);
    return g_motivationHooks;
}

void MotivationToAttackAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_motivationHooksMutex);
    g_motivationHooks = RuntimeHooks{};
}

float MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
    const logic::civilization::Civilization& civInfo,
    const view::ForeignCivView& targetCivView,
    float atLeast) {
    return hasAtLeastMotivationToAttack(civInfo, unwrapForeignCivView(targetCivView), atLeast);
}

float MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& targetCiv,
    float atLeast) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* diplomacyManager = civInfo.getDiplomacyManager(targetCiv);
    if (diplomacyManager == nullptr) {
        throw std::logic_error(
            "MotivationToAttackAutomation: missing DiplomacyManager between civilizations");
    }
    const auto& personality = civInfo.getPersonality();

    const auto neighboringCities = ThreatManager::getNeighboringCitiesOfOtherCivs(civInfo);
    std::vector<std::pair<logic::city::City*, logic::city::City*>> targetCitiesWithOurCity;
    std::vector<logic::city::City*> targetCities;
    std::unordered_set<const logic::city::City*> targetCitiesSet;
    for (const auto& pair : neighboringCities) {
        if (pair.first != nullptr && pair.second != nullptr && pair.second->civ == &targetCiv) {
            targetCitiesWithOurCity.push_back(pair);
            targetCities.push_back(pair.second);
            targetCitiesSet.insert(pair.second);
        }
    }

    if (targetCitiesWithOurCity.empty()) {
        return 0.0f;
    }

    bool allUncapturableWithoutDying = true;
    for (logic::city::City* targetCity : targetCities) {
        if (!hasNoUnitsThatCanAttackCityWithoutDying(civInfo, *targetCity)) {
            allUncapturableWithoutDying = false;
            break;
        }
    }
    if (allUncapturableWithoutDying) {
        return 0.0f;
    }

    constexpr float baseForce = 100.0f;

    const float ourCombatStrength = calculateSelfCombatStrength(civInfo, baseForce);
    const float theirCombatStrength =
        calculateCombatStrengthWithProtectors(targetCiv, baseForce, civInfo);

    std::vector<std::pair<std::string, float>> modifiers;

    // If our personality favors declaring war, give a higher base motivation (less negative)
    modifiers.emplace_back(
        "Base motivation",
        -(15.0f * personality.inverseScaledFocus(PersonalityValue::DeclareWar)));

    modifiers.emplace_back(
        "Relative combat strength",
        getCombatStrengthModifier(
            civInfo,
            targetCiv,
            ourCombatStrength,
            theirCombatStrength +
                0.8f * static_cast<float>(ThreatManager::getCombinedForceOfWarringCivs(civInfo))));

    // Kept high because the AI currently struggles to fight across multiple fronts simultaneously
    int ourConcurrentMajorWars = 0;
    for (const auto* warCiv : civInfo.getCivsAtWarWith()) {
        if (warCiv != nullptr && warCiv->isMajorCiv && warCiv != &targetCiv) {
            ++ourConcurrentMajorWars;
        }
    }
    modifiers.emplace_back("Concurrent wars", -static_cast<float>(ourConcurrentMajorWars) * 20.0f);

    int theirConcurrentMajorWars = 0;
    for (const auto* warCiv : targetCiv.getCivsAtWarWith()) {
        if (warCiv != nullptr && warCiv->isMajorCiv) {
            ++theirConcurrentMajorWars;
        }
    }
    modifiers.emplace_back(
        "Their concurrent wars", static_cast<float>(theirConcurrentMajorWars) * 3.0f);

    modifiers.emplace_back(
        "Their allies",
        getDefensivePactAlliesScore(targetCiv, civInfo, baseForce, ourCombatStrength));

    bool hasOtherNeighborThreat = false;
    for (const auto* neighbor : ThreatManager::getNeighboringCivilizations(civInfo)) {
        if (neighbor != nullptr && neighbor != &targetCiv && neighbor->isMajorCiv) {
            const auto* neighborDiplo = civInfo.getDiplomacyManager(*neighbor);
            if (neighborDiplo != nullptr &&
                neighborDiplo->isRelationshipLevelLT(RelationshipLevel::Friend)) {
                hasOtherNeighborThreat = true;
                break;
            }
        }
    }
    if (!hasOtherNeighborThreat) {
        modifiers.emplace_back("No other threats", 10.0f);
    }

    if (targetCiv.isMajorCiv) {
        const float scoreRatioModifier = getScoreRatioModifier(targetCiv, civInfo);
        modifiers.emplace_back("Relative score", scoreRatioModifier);

        if (civInfo.stats.getUnitSupplyDeficit() != 0) {
            modifiers.emplace_back(
                "Over unit supply",
                std::min(static_cast<float>(civInfo.stats.getUnitSupplyDeficit()) * 2.0f, 20.0f));
        } else if (targetCiv.stats.getUnitSupplyDeficit() == 0 && !targetCiv.isCityState) {
            modifiers.emplace_back(
                "Relative production", getProductionRatioModifier(civInfo, targetCiv));
        }
    }

    int minTargetCityDistance = std::numeric_limits<int>::max();
    for (const auto& [ourCity, theirCity] : targetCitiesWithOurCity) {
        const int dist = theirCity->getCenterTile().aerialDistanceTo(ourCity->getCenterTile());
        if (dist < minTargetCityDistance) {
            minTargetCityDistance = dist;
        }
    }

    // Defensive civs should avoid fighting civilizations that are farther away and pose no threat
    float farAwayBase = 0.0f;
    if (minTargetCityDistance > 20) {
        farAwayBase = -10.0f;
    } else if (minTargetCityDistance > 14) {
        farAwayBase = -8.0f;
    } else if (minTargetCityDistance > 10) {
        farAwayBase = -3.0f;
    }
    modifiers.emplace_back(
        "Far away cities",
        farAwayBase * personality.inverseScaledFocus(PersonalityValue::Aggressive));

    // Defensive civs want to deal with nearby cities to protect themselves
    if (minTargetCityDistance < 6) {
        modifiers.emplace_back(
            "Close cities",
            5.0f * personality.inverseScaledFocus(PersonalityValue::Aggressive));
    }

    if (diplomacyManager->hasFlag(DiplomacyFlags::ResearchAgreement)) {
        modifiers.emplace_back(
            "Research Agreement",
            -5.0f * personality.scaledFocus(PersonalityValue::Science) *
                personality.scaledFocus(PersonalityValue::Commerce));
    }

    if (diplomacyManager->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
        modifiers.emplace_back(
            "Declaration of Friendship",
            -10.0f * personality.scaledFocus(PersonalityValue::Loyal));
    }

    if (diplomacyManager->hasFlag(DiplomacyFlags::DefensivePact)) {
        modifiers.emplace_back(
            "Defensive Pact",
            -15.0f * personality.scaledFocus(PersonalityValue::Loyal));
    }

    modifiers.emplace_back("Relationship", getRelationshipModifier(*diplomacyManager));

    if (diplomacyManager->hasFlag(DiplomacyFlags::Denunciation)) {
        modifiers.emplace_back(
            "Denunciation",
            5.0f * personality.inverseScaledFocus(PersonalityValue::Diplomacy));
    }

    if (diplomacyManager->hasFlag(DiplomacyFlags::WaryOf) &&
        diplomacyManager->getFlag(DiplomacyFlags::WaryOf) < 0) {
        // Completely defensive civs will plan defensively and have a 0 here
        modifiers.emplace_back(
            "PlanningAttack",
            -static_cast<float>(diplomacyManager->getFlag(DiplomacyFlags::WaryOf)) *
                personality.scaledFocus(PersonalityValue::Aggressive) / 2.0f);
    } else {
        int attacksPlanned = 0;
        for (const auto& [otherId, dm] : civInfo.diplomacy) {
            (void)otherId;
            if (dm.hasFlag(DiplomacyFlags::WaryOf) && dm.getFlag(DiplomacyFlags::WaryOf) < 0) {
                ++attacksPlanned;
            }
        }
        modifiers.emplace_back(
            "PlanningAttackAgainstOtherCivs",
            -static_cast<float>(attacksPlanned) * 5.0f *
                personality.inverseScaledFocus(PersonalityValue::Aggressive));
    }

    const auto tradeResources = diplomacyManager->resourcesFromTrade();
    bool receivingTradeResources = false;
    for (const auto& supply : tradeResources) {
        if (supply.amount > 0) {
            receivingTradeResources = true;
            break;
        }
    }
    if (receivingTradeResources) {
        modifiers.emplace_back(
            "Receiving trade resources",
            -8.0f * personality.scaledFocus(PersonalityValue::Commerce));
    }

    // If their target cities do not include their capital and have no non-target neighbors,
    // those cities are likely isolated and make a strong target.
    const logic::city::City* targetCapital = targetCiv.getCapital(true);
    if (!targetCitiesSet.contains(targetCapital)) {
        bool allIsolated = true;
        for (const logic::city::City* theirCity : targetCities) {
            for (const logic::city::City* neighborCity : theirCity->getNeighboringCities()) {
                if (neighborCity != nullptr && !targetCitiesSet.contains(neighborCity)) {
                    allIsolated = false;
                    break;
                }
            }
            if (!allIsolated) {
                break;
            }
        }
        if (allIsolated) {
            modifiers.emplace_back(
                "Isolated city",
                10.0f * personality.scaledFocus(PersonalityValue::Aggressive));
        }
    }

    if (targetCiv.isCityState) {
        const auto protectors = targetCiv.cityStateFunctions.getProtectorCivs();
        modifiers.emplace_back(
            "Protectors",
            -static_cast<float>(protectors.size()) * 3.0f *
                personality.scaledFocus(PersonalityValue::Diplomacy));
        // The more we have invested in this city-state, the less attractive attacking it becomes
        const auto* csDiplo = targetCiv.getDiplomacyManager(civInfo);
        if (csDiplo != nullptr) {
            modifiers.emplace_back(
                "Influence",
                -csDiplo->getInfluence() / 10.0f *
                    personality.scaledFocus(PersonalityValue::Diplomacy));
        }
        if (targetCiv.getAllyCiv() == &civInfo) {
            modifiers.emplace_back(
                "Allied City-state",
                -20.0f * personality.scaledFocus(PersonalityValue::Diplomacy));
        }
    }

    auto wonderModifiers = getWonderBasedMotivations(targetCiv);
    modifiers.insert(modifiers.end(),
                     std::make_move_iterator(wonderModifiers.begin()),
                     std::make_move_iterator(wonderModifiers.end()));

    modifiers.emplace_back("War with allies", getAlliedWarMotivation(civInfo, targetCiv));

    // Remove zero-effect modifiers (preserved for debugging parity)
    std::erase_if(modifiers, [](const auto& pair) { return pair.second == 0.0f; });

    float motivationSoFar = 0.0f;
    for (const auto& [label, val] : modifiers) {
        (void)label;
        motivationSoFar += val;
    }

    // Short-circuit to avoid A-star / BFS pathfinding
    if (motivationSoFar < atLeast) {
        return motivationSoFar;
    }

    motivationSoFar += getAttackPathsModifier(civInfo, targetCiv, targetCitiesWithOurCity);

    return motivationSoFar;
}

float MotivationToAttackAutomation::calculateCombatStrengthWithProtectors(
    const logic::civilization::Civilization& otherCiv,
    float baseForce,
    const logic::civilization::Civilization& civInfo) {
    using logic::civilization::RankingType;

    float theirCombatStrength = calculateSelfCombatStrength(otherCiv, baseForce);

    // For city-states, also consider their protectors
    if (otherCiv.isCityState) {
        const auto protectors = otherCiv.cityStateFunctions.getProtectorCivs();
        if (!protectors.empty()) {
            int protectorForceSum = 0;
            for (const auto* protector : protectors) {
                if (protector != nullptr && protector != &civInfo) {
                    protectorForceSum += protector->getStatForRanking(RankingType::Force);
                }
            }
            theirCombatStrength += static_cast<float>(protectorForceSum);
        }
    }
    return theirCombatStrength;
}

float MotivationToAttackAutomation::calculateSelfCombatStrength(
    const logic::civilization::Civilization& civInfo,
    float baseForce) {
    using logic::civilization::RankingType;

    float ourCombatStrength =
        static_cast<float>(civInfo.getStatForRanking(RankingType::Force)) + baseForce;
    if (logic::city::City* capital = civInfo.getCapital(); capital != nullptr) {
        ourCombatStrength += static_cast<float>(battle::CityCombatant(*capital).getCityStrength());
    }
    return ourCombatStrength;
}

std::vector<std::pair<std::string, float>> MotivationToAttackAutomation::getWonderBasedMotivations(
    const logic::civilization::Civilization& otherCiv) {
    using models::ruleset::Building;
    using models::ruleset::unique::UniqueType;
    using models::ruleset::unit::BaseUnit;

    int wonderCount = 0;
    std::vector<std::pair<std::string, float>> modifiers;
    for (const auto& cityPtr : otherCiv.cities) {
        if (!cityPtr) {
            continue;
        }
        const auto& construction = cityPtr->cityConstructions.getCurrentConstruction();
        if (const auto* building = dynamic_cast<const Building*>(&construction);
            building != nullptr && building->hasUnique(UniqueType::TriggersCulturalVictory)) {
            modifiers.emplace_back("About to win", 15.0f);
        }
        if (const auto* unit = dynamic_cast<const BaseUnit*>(&construction);
            unit != nullptr && unit->hasUnique(UniqueType::AddInCapital)) {
            modifiers.emplace_back("About to win", 15.0f);
        }
        for (const Building* built : cityPtr->cityConstructions.getBuiltBuildings()) {
            if (built != nullptr && built->type() == Building::BuildingType::Wonder) {
                ++wonderCount;
            }
        }
    }

    // The more wonders they have, the more beneficial it is to conquer them
    if (wonderCount > 0) {
        modifiers.emplace_back("Owned Wonders", static_cast<float>(wonderCount));
    }
    return modifiers;
}

float MotivationToAttackAutomation::getAlliedWarMotivation(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* otherDiplo = civInfo.getDiplomacyManager(otherCiv);
    if (otherDiplo == nullptr) {
        return 0.0f;
    }

    float alliedWarMotivation = 0.0f;
    for (const auto* thirdCiv : otherDiplo->getCommonKnownCivs()) {
        if (thirdCiv == nullptr) {
            continue;
        }
        const auto* thirdCivDiploManager = civInfo.getDiplomacyManager(*thirdCiv);
        if (thirdCivDiploManager == nullptr ||
            thirdCivDiploManager->isRelationshipLevelLT(RelationshipLevel::Friend)) {
            continue;
        }

        const auto* thirdToOtherDiplo = thirdCiv->getDiplomacyManager(otherCiv);
        if (thirdToOtherDiplo != nullptr &&
            thirdToOtherDiplo->hasFlag(DiplomacyFlags::Denunciation)) {
            alliedWarMotivation += 2.0f;
        }

        if (thirdCiv->isAtWarWith(otherCiv)) {
            if (thirdCivDiploManager->hasFlag(DiplomacyFlags::DefensivePact)) {
                alliedWarMotivation += 15.0f;
            } else if (thirdCivDiploManager->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
                alliedWarMotivation += 5.0f;
            } else {
                alliedWarMotivation += 2.0f;
            }
        }
    }
    return alliedWarMotivation * civInfo.getPersonality().scaledFocus(PersonalityValue::Loyal);
}

float MotivationToAttackAutomation::getRelationshipModifier(
    const logic::civilization::diplomacy::DiplomacyManager& diplomacyManager) {
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    float relationshipModifier = 0.0f;
    switch (diplomacyManager.relationshipIgnoreAfraid()) {
        case RelationshipLevel::Unforgivable:
            relationshipModifier = 10.0f;
            break;
        case RelationshipLevel::Enemy:
            relationshipModifier = 5.0f;
            break;
        case RelationshipLevel::Competitor:
            relationshipModifier = 2.0f;
            break;
        case RelationshipLevel::Favorable:
            relationshipModifier = -2.0f;
            break;
        case RelationshipLevel::Friend:
            relationshipModifier = -5.0f;
            break;
        case RelationshipLevel::Ally:
            // Kept moderate so Ally + DoF still allows declaring war for an isolated city
            relationshipModifier = -10.0f;
            break;
        default:
            relationshipModifier = 0.0f;
            break;
    }
    return relationshipModifier *
           diplomacyManager.getCivInfo().getPersonality().scaledFocus(PersonalityValue::Loyal);
}

float MotivationToAttackAutomation::getProductionRatioModifier(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::RankingType;

    // If either civ is suffering from a supply deficit, raw production is not directly queried here
    const float productionRatio =
        static_cast<float>(civInfo.getStatForRanking(RankingType::Production)) /
        static_cast<float>(otherCiv.getStatForRanking(RankingType::Production));

    if (productionRatio > 2.0f) return 10.0f;
    if (productionRatio > 1.5f) return 5.0f;
    if (productionRatio > 1.2f) return 3.0f;
    if (productionRatio > 0.8f) return 0.0f;
    if (productionRatio > 0.5f) return -5.0f;
    if (productionRatio > 0.25f) return -10.0f;
    return -15.0f;
}

float MotivationToAttackAutomation::getScoreRatioModifier(
    const logic::civilization::Civilization& otherCiv,
    const logic::civilization::Civilization& civInfo) {
    using logic::civilization::RankingType;

    // Bias towards attacking high-score rivals rather than weaker low-score civs
    const float scoreRatio =
        static_cast<float>(otherCiv.getStatForRanking(RankingType::Score)) /
        static_cast<float>(civInfo.getStatForRanking(RankingType::Score));

    if (scoreRatio > 2.0f) return 15.0f;
    if (scoreRatio > 1.5f) return 10.0f;
    if (scoreRatio > 1.25f) return 5.0f;
    if (scoreRatio > 1.0f) return 2.0f;
    if (scoreRatio > 0.8f) return 0.0f;
    if (scoreRatio > 0.5f) return -2.0f;
    if (scoreRatio > 0.25f) return -5.0f;
    return -10.0f;
}

float MotivationToAttackAutomation::getDefensivePactAlliesScore(
    const logic::civilization::Civilization& otherCiv,
    const logic::civilization::Civilization& civInfo,
    float baseForce,
    float ourCombatStrength) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;

    float theirAlliesValue = 0.0f;
    for (const auto& [thirdId, thirdDiplo] : otherCiv.diplomacy) {
        (void)thirdId;
        if (!thirdDiplo.hasFlag(DiplomacyFlags::DefensivePact)) {
            continue;
        }
        const auto* thirdCiv = thirdDiplo.getOtherCivOrNull();
        if (thirdCiv == nullptr || thirdCiv == &civInfo) {
            continue;
        }
        // Deterrence comes from the ally's own force, not the target's
        const float thirdCivCombatStrengthRatio =
            (static_cast<float>(thirdCiv->getStatForRanking(RankingType::Force)) + baseForce) /
            ourCombatStrength;
        if (thirdCivCombatStrengthRatio > 5.0f) {
            theirAlliesValue += -15.0f;
        } else if (thirdCivCombatStrengthRatio > 2.5f) {
            theirAlliesValue += -10.0f;
        } else if (thirdCivCombatStrengthRatio > 2.0f) {
            theirAlliesValue += -8.0f;
        } else if (thirdCivCombatStrengthRatio > 1.5f) {
            theirAlliesValue += -5.0f;
        } else if (thirdCivCombatStrengthRatio > 0.8f) {
            theirAlliesValue += -2.0f;
        }
    }
    return theirAlliesValue;
}

float MotivationToAttackAutomation::getCombatStrengthModifier(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& targetCiv,
    float ourCombatStrength,
    float theirCombatStrength) {
    float combatStrengthRatio = ourCombatStrength / theirCombatStrength;

    // At higher difficulty levels the AI gets a unit production boost; scale down
    // perceived superiority against human targets to avoid over-aggression.
    if (civInfo.isAI() && targetCiv.isHuman() && civInfo.gameInfo != nullptr) {
        combatStrengthRatio *=
            std::pow(civInfo.gameInfo->getDifficulty().aiUnitCostModifier, 1.5f);
    }

    if (combatStrengthRatio > 5.0f) return 20.0f;
    if (combatStrengthRatio > 4.0f) return 15.0f;
    if (combatStrengthRatio > 3.0f) return 12.0f;
    if (combatStrengthRatio > 2.0f) return 10.0f;
    if (combatStrengthRatio > 1.8f) return 8.0f;
    if (combatStrengthRatio > 1.6f) return 6.0f;
    if (combatStrengthRatio > 1.4f) return 4.0f;
    if (combatStrengthRatio > 1.2f) return 2.0f;
    if (combatStrengthRatio > 0.8f) return -5.0f;
    if (combatStrengthRatio > 0.6f) return -10.0f;
    if (combatStrengthRatio > 0.4f) return -20.0f;
    return -40.0f;
}

bool MotivationToAttackAutomation::hasNoUnitsThatCanAttackCityWithoutDying(
    const logic::civilization::Civilization& civInfo,
    logic::city::City& theirCity) {
    battle::CityCombatant defender(theirCity);
    for (map::mapunit::MapUnit* unit : civInfo.units.getCivUnits()) {
        if (unit == nullptr || !unit->isMilitary()) {
            continue;
        }
        const int damageReceivedWhenAttacking =
            battle::BattleDamage::calculateDamageToAttacker(
                battle::MapUnitCombatant(*unit), defender);
        if (damageReceivedWhenAttacking < 100) {
            return false;
        }
    }
    return true;
}

float MotivationToAttackAutomation::getAttackPathsModifier(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv,
    const std::vector<std::pair<logic::city::City*, logic::city::City*>>&
        targetCitiesWithOurCity) {
    const auto isTileCanMoveThrough = [&](const logic::civilization::Civilization& civ,
                                          const map::tile::Tile& tile) -> bool {
        const auto* owner = tile.getOwner();
        return !tile.isImpassible() &&
               (owner == &otherCiv || owner == nullptr ||
                civ.diplomacyFunctions.canPassThroughTiles(*owner));
    };

    const auto isLandTileCanMoveThrough = [&](const logic::civilization::Civilization& civ,
                                              const map::tile::Tile& tile) -> bool {
        return tile.isLand && isTileCanMoveThrough(civ, tile);
    };

    const bool useAStar =
        UncivGame::isCurrentInitialized() && UncivGame::current().settings.useAStarPathfinding;

    std::vector<std::vector<map::tile::Tile*>> attackPaths;
    float attackPathModifiers = -3.0f;

    // Group target pairs by our attacking city, preserving insertion order
    gdx::OrderedMap<logic::city::City*, std::vector<logic::city::City*>> groupedByOurCity;
    for (const auto& [ourCity, theirCity] : targetCitiesWithOurCity) {
        if (ourCity != nullptr && theirCity != nullptr) {
            groupedByOurCity[ourCity].push_back(theirCity);
        }
    }

    for (const auto& [cityToAttackFrom, targets] : groupedByOurCity) {
        float cityAttackValue = 0.0f;
        map::tile::Tile& originTile = cityToAttackFrom->getCenterTile();

        // Only paths shorter than 16 tiles are accepted below, and those never leave this radius.
        const auto isInAttackRange = [&](const map::tile::Tile& tile) -> bool {
            return tile.aerialDistanceTo(originTile) < 16;
        };

        // Prefer land routes over sea routes; take the best attack value for this city
        for (logic::city::City* cityToAttack : targets) {
            map::tile::Tile& destTile = cityToAttack->getCenterTile();

            const auto landAttackPath =
                useAStar
                    ? cityToAttackFrom->getLandAttackPath(*cityToAttack, 17)
                    : map::MapPathing::getConnection(
                          civInfo,
                          originTile,
                          destTile,
                          [&](const logic::civilization::Civilization& civ,
                              const map::tile::Tile& tile) -> bool {
                              return isLandTileCanMoveThrough(civ, tile) && isInAttackRange(tile);
                          });
            if (landAttackPath.has_value() && landAttackPath->size() < 16) {
                attackPaths.push_back(*landAttackPath);
                cityAttackValue = 3.0f;
                break;
            }

            if (cityAttackValue > 0.0f) {
                continue;
            }

            const auto landAndSeaAttackPath =
                useAStar
                    ? cityToAttackFrom->getAmphibiousAttackPath(*cityToAttack, 17)
                    : map::MapPathing::getConnection(
                          civInfo,
                          originTile,
                          destTile,
                          [&](const logic::civilization::Civilization& civ,
                              const map::tile::Tile& tile) -> bool {
                              return isTileCanMoveThrough(civ, tile) && isInAttackRange(tile);
                          });
            if (landAndSeaAttackPath.has_value() && landAndSeaAttackPath->size() < 16) {
                attackPaths.push_back(*landAndSeaAttackPath);
                cityAttackValue += 1.0f;
            }
        }
        attackPathModifiers += cityAttackValue;
    }

    if (attackPaths.empty()) {
        // Perform a full BFS from our capital to find any possible attack path
        logic::city::City* capital = civInfo.getCapital(true);
        if (capital == nullptr) {
            return -50.0f;
        }
        map::BFS reachableEnemyCitiesBfs(
            capital->getCenterTile(),
            [&](map::tile::Tile& tile) -> bool { return isTileCanMoveThrough(civInfo, tile); });
        reachableEnemyCitiesBfs.stepToEnd();

        int minAttackDistance = std::numeric_limits<int>::max();
        bool anyReachable = false;
        for (const auto& enemyCityPtr : otherCiv.cities) {
            if (!enemyCityPtr) {
                continue;
            }
            map::tile::Tile& enemyCenter = enemyCityPtr->getCenterTile();
            if (reachableEnemyCitiesBfs.hasReachedTile(enemyCenter)) {
                anyReachable = true;
                const int pathLen =
                    static_cast<int>(reachableEnemyCitiesBfs.getPathTo(enemyCenter).size());
                if (pathLen < minAttackDistance) {
                    minAttackDistance = pathLen;
                }
            }
        }
        if (!anyReachable) {
            return -50.0f; // Cannot reach any enemy city; no point in war
        }

        // Penalize long attack paths, capped so distant conflicts are not discarded unconditionally
        attackPathModifiers -= static_cast<float>(std::clamp(minAttackDistance - 10, 0, 30));
    }

    return attackPathModifiers;
}

} // namespace unciv::logic::automation::civilization
