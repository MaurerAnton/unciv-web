#include "unciv/logic/automation/civilization/DiplomacyAutomation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/DeclareWarPlanEvaluator.hpp"
#include "unciv/logic/automation/civilization/DeclareWarTargetAutomation.hpp"
#include "unciv/logic/automation/civilization/MotivationToAttackAutomation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex g_diplomacyHooksMutex;
DiplomacyAutomation::RuntimeHooks g_diplomacyHooks;

logic::civilization::Civilization& unwrapCivView(view::CivView& civView) {
    auto hooks = DiplomacyAutomation::getRuntimeHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error("DiplomacyAutomation::RuntimeHooks::getCivViewCiv is not registered");
    }
    auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error("CivView unwrapped to null Civilization");
    }
    return *civ;
}

const logic::civilization::Civilization& unwrapCivViewConst(const view::CivView& civView) {
    auto hooks = DiplomacyAutomation::getRuntimeHooks();
    if (hooks.getCivViewCivConst) {
        const auto* civ = hooks.getCivViewCivConst(civView);
        if (civ == nullptr) {
            throw std::logic_error("CivView unwrapped to null Civilization");
        }
        return *civ;
    }
    if (hooks.getCivViewCiv) {
        auto* civ = hooks.getCivViewCiv(const_cast<view::CivView&>(civView));
        if (civ == nullptr) {
            throw std::logic_error("CivView unwrapped to null Civilization");
        }
        return *civ;
    }
    throw std::logic_error(
        "DiplomacyAutomation::RuntimeHooks::getCivViewCivConst is not registered");
}

} // namespace

void DiplomacyAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(g_diplomacyHooksMutex);
    g_diplomacyHooks = std::move(hooks);
}

DiplomacyAutomation::RuntimeHooks DiplomacyAutomation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_diplomacyHooksMutex);
    return g_diplomacyHooks;
}

void DiplomacyAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_diplomacyHooksMutex);
    g_diplomacyHooks = RuntimeHooks{};
}

// --- View overloads ---

void DiplomacyAutomation::offerDeclarationOfFriendship(view::CivView& civView) {
    offerDeclarationOfFriendship(unwrapCivView(civView));
}

bool DiplomacyAutomation::wantsToSignDeclarationOfFrienship(
    const view::CivView& civView,
    const logic::civilization::Civilization& otherCiv) {
    return wantsToSignDeclarationOfFrienship(unwrapCivViewConst(civView), otherCiv);
}

void DiplomacyAutomation::offerToEstablishEmbassy(view::CivView& civView) {
    offerToEstablishEmbassy(unwrapCivView(civView));
}

void DiplomacyAutomation::offerOpenBorders(view::CivView& civView) {
    offerOpenBorders(unwrapCivView(civView));
}

bool DiplomacyAutomation::wantsToAcceptEmbassy(
    const view::CivView& civView,
    const logic::civilization::Civilization& otherCiv) {
    return wantsToAcceptEmbassy(unwrapCivViewConst(civView), otherCiv);
}

bool DiplomacyAutomation::wantsToOpenBorders(
    const view::CivView& civView,
    const logic::civilization::Civilization& otherCiv) {
    return wantsToOpenBorders(unwrapCivViewConst(civView), otherCiv);
}

void DiplomacyAutomation::offerResearchAgreement(view::CivView& civView) {
    offerResearchAgreement(unwrapCivView(civView));
}

void DiplomacyAutomation::offerDefensivePact(view::CivView& civView) {
    offerDefensivePact(unwrapCivView(civView));
}

bool DiplomacyAutomation::wantsToSignDefensivePact(
    const view::CivView& civView,
    const logic::civilization::Civilization& otherCiv) {
    return wantsToSignDefensivePact(unwrapCivViewConst(civView), otherCiv);
}

void DiplomacyAutomation::declareWar(view::CivView& civView) {
    declareWar(unwrapCivView(civView));
}

void DiplomacyAutomation::offerPeaceTreaty(view::CivView& civView) {
    offerPeaceTreaty(unwrapCivView(civView));
}

void DiplomacyAutomation::askForHelp(view::CivView& civView) {
    askForHelp(unwrapCivView(civView));
}

void DiplomacyAutomation::checkMilitaryPresenceNearBorder(view::CivView& civView) {
    checkMilitaryPresenceNearBorder(unwrapCivView(civView));
}

void DiplomacyAutomation::denounce(view::CivView& civView) {
    denounce(unwrapCivView(civView));
}

// --- Core Civilization implementations ---

void DiplomacyAutomation::offerDeclarationOfFriendship(logic::civilization::Civilization& civInfo) {
    using logic::civilization::AlertType;
    using logic::civilization::PopupAlert;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using models::ruleset::nation::PersonalityValue;

    std::vector<logic::civilization::Civilization*> civsThatWeCanDeclareFriendshipWith;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo != nullptr &&
            civInfo.diplomacyFunctions.canSignDeclarationOfFriendshipWith(*otherCiv) &&
            !ourDiplo->hasFlag(DiplomacyFlags::DeclinedDeclarationOfFriendship)) {
            civsThatWeCanDeclareFriendshipWith.push_back(otherCiv);
        }
    }

    std::stable_sort(civsThatWeCanDeclareFriendshipWith.begin(),
                     civsThatWeCanDeclareFriendshipWith.end(),
                     [&](const auto* a, const auto* b) {
                         const auto* da = a->getDiplomacyManager(civInfo);
                         const auto* db = b->getDiplomacyManager(civInfo);
                         return da->relationshipLevel() > db->relationshipLevel();
                     });

    for (auto* otherCiv : civsThatWeCanDeclareFriendshipWith) {
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo == nullptr) {
            continue;
        }
        auto rng = ourDiplo->state().stateBasedRandom(
            "DiplomacyAutomation.offerDeclarationOfFriendship");
        // Default setting is 2, scaled according to leader diplomacy focus
        if (static_cast<float>(rng.nextInt(1, 11)) <=
                2.0f * civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy) &&
            wantsToSignDeclarationOfFrienship(civInfo, *otherCiv)) {
            otherCiv->popupAlerts.emplace_back(AlertType::DeclarationOfFriendship, civInfo.civID);
        }
    }
}

bool DiplomacyAutomation::wantsToSignDeclarationOfFrienship(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomaticModifiers;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* diploManager = civInfo.getDiplomacyManager(otherCiv);
    if (diploManager == nullptr) {
        throw std::logic_error(
            "DiplomacyAutomation::wantsToSignDeclarationOfFrienship: missing DiplomacyManager");
    }
    if (diploManager->hasFlag(DiplomacyFlags::DeclinedDeclarationOfFriendship)) {
        return false;
    }
    // Shortcut: if below Favorable, do not consider it
    if (diploManager->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
        return false;
    }

    int numOfFriends = 0;
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        if (dm.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            ++numOfFriends;
        }
    }

    int otherCivNumberOfFriends = 0;
    for (const auto& [id, dm] : otherCiv.diplomacy) {
        (void)id;
        if (dm.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            ++otherCivNumberOfFriends;
        }
    }

    int knownCivs = 0;
    for (const auto* known : civInfo.getKnownCivs()) {
        if (known != nullptr && known->isMajorCiv && known->isAlive()) {
            ++knownCivs;
        }
    }

    int majorCivCount = 0;
    int deadCivs = 0;
    if (civInfo.gameInfo != nullptr) {
        for (const auto& civPtr : civInfo.gameInfo->civilizations) {
            if (civPtr && civPtr->isMajorCiv) {
                ++majorCivCount;
                if (!civPtr->isAlive()) {
                    ++deadCivs;
                }
            }
        }
    }
    const int allCivs = majorCivCount - 1; // Don't include us
    const int allAliveCivs = allCivs - deadCivs;

    // Motivation should remain roughly constant as total civ count changes
    float motivation = diploManager->opinionOfOtherCiv() - 40.0f;

    // Warmongers do not make good allies
    if (diploManager->hasModifier(DiplomaticModifiers::WarMongerer)) {
        motivation += diploManager->getModifier(DiplomaticModifiers::WarMongerer) *
                      civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    }

    // Stronger civs compel friendliness; very weak civs offer little friendship value
    switch (Automation::threatAssessment(civInfo, otherCiv)) {
        case ThreatLevel::VeryHigh:
            motivation += 10.0f;
            break;
        case ThreatLevel::High:
            motivation += 5.0f;
            break;
        case ThreatLevel::VeryLow:
            motivation -= 5.0f;
            break;
        default:
            break;
    }

    // Try to ally with a quarter of the alive civs in play
    const float civsToAllyWith =
        0.25f * static_cast<float>(allAliveCivs) *
        civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    if (static_cast<float>(numOfFriends) < civsToAllyWith) {
        // Goes from 10 to 0 once the civ reaches 1/4 of all alive civs as friends
        motivation += (10.0f - 10.0f * static_cast<float>(numOfFriends) / civsToAllyWith);
    } else {
        // Goes from 0 to -120 as the civ gets more friends, offset by civsToAllyWith
        motivation -=
            (120.0f * (static_cast<float>(numOfFriends) - civsToAllyWith) /
             (static_cast<float>(knownCivs) - civsToAllyWith));
    }

    // The more friends they already have, the less we want to sign friendship (promotes blocs)
    motivation -= static_cast<float>(otherCivNumberOfFriends * 10);

    // Goes from 0 to -50 as more civs die to prevent stalemate among a coalition of friends
    motivation -= 50.0f * static_cast<float>(deadCivs) / static_cast<float>(allCivs);

    // Become more desperate as we have more wars
    int activeMajorWars = 0;
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        const auto* thirdCiv = dm.getOtherCivOrNull();
        if (thirdCiv != nullptr && thirdCiv->isMajorCiv &&
            dm.diplomaticStatus == DiplomaticStatus::War) {
            ++activeMajorWars;
        }
    }
    motivation += static_cast<float>(activeMajorWars * 10);

    // Wait to declare friendships until more civs are met (from -30 to 0 at 75% met)
    const float civsToKnow = 0.75f * static_cast<float>(allAliveCivs);
    motivation -=
        std::max((civsToKnow - static_cast<float>(knownCivs)) / civsToKnow * 30.0f, 0.0f);

    // If they are the only non-friendly civ near us, they are our only expansion target
    bool hasOtherNonFavorableMajorNeighbor = false;
    for (const auto* neighbor : ThreatManager::getNeighboringCivilizations(civInfo)) {
        if (neighbor != nullptr && neighbor->isMajorCiv && neighbor != &otherCiv) {
            const auto* neighborDiplo = civInfo.getDiplomacyManager(*neighbor);
            if (neighborDiplo != nullptr &&
                neighborDiplo->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
                hasOtherNonFavorableMajorNeighbor = true;
                break;
            }
        }
    }
    if (!hasOtherNonFavorableMajorNeighbor) {
        motivation -= 20.0f;
    }

    motivation -=
        MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
            civInfo, otherCiv, motivation / 2.0f) *
        2.0f;

    return motivation > 0.0f;
}

void DiplomacyAutomation::offerToEstablishEmbassy(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::trade::TradeEvaluation;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    if (civInfo.getCapital(false) == nullptr || civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<logic::civilization::Civilization*> civsThatWeCanEstablishEmbassyWith;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo != nullptr &&
            civInfo.diplomacyFunctions.canEstablishEmbassyWith(*otherCiv) &&
            !ourDiplo->hasFlag(DiplomacyFlags::DeclinedEmbassy) &&
            !areWeOfferingTrade(civInfo, *otherCiv, Constants::acceptEmbassy)) {
            civsThatWeCanEstablishEmbassyWith.push_back(otherCiv);
        }
    }

    std::stable_sort(civsThatWeCanEstablishEmbassyWith.begin(),
                     civsThatWeCanEstablishEmbassyWith.end(),
                     [&](const auto* a, const auto* b) {
                         const auto* da = a->getDiplomacyManager(civInfo);
                         const auto* db = b->getDiplomacyManager(civInfo);
                         return da->relationshipLevel() > db->relationshipLevel();
                     });

    for (auto* otherCiv : civsThatWeCanEstablishEmbassyWith) {
        auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo == nullptr) {
            continue;
        }
        auto rng =
            ourDiplo->state().stateBasedRandom("DiplomacyAutomation.offerToEstablishEmbassy");
        // Default setting is 3
        if (rng.nextInt(1, 11) < 7) {
            continue;
        }
        if (wantsToAcceptEmbassy(civInfo, *otherCiv)) {
            TradeLogic tradeLogic(civInfo, *otherCiv);
            TradeOffer embassyOffer(
                Constants::acceptEmbassy, TradeOfferType::Embassy, civInfo.gameInfo->speed);
            tradeLogic.currentTrade.theirOffers.add(embassyOffer);

            // If possible offer mutual embassies (Civ V behavior) so we do not waste gold
            if (otherCiv->diplomacyFunctions.canEstablishEmbassyWith(civInfo)) {
                tradeLogic.currentTrade.ourOffers.add(embassyOffer);
            } else {
                // Otherwise offer GPT (preferred) or flat gold for an embassy in their capital
                const int embassyValue = TradeEvaluation().evaluateBuyCostWithInflation(
                    embassyOffer, civInfo, *otherCiv, tradeLogic.currentTrade);
                const int dealDuration = civInfo.gameInfo->speed.dealDuration;
                const int embassyGptValue = dealDuration > 0 ? (embassyValue / dealDuration) : 0;
                const int ourGpt = static_cast<int>(civInfo.stats.statsForNextTurn.gold);
                if (embassyGptValue >= 1 && embassyGptValue <= ourGpt) {
                    tradeLogic.currentTrade.ourOffers.add(TradeOffer(Constants::goldPerTurn,
                                                                     TradeOfferType::Gold_Per_Turn,
                                                                     embassyGptValue,
                                                                     civInfo.gameInfo->speed));
                } else if (civInfo.gold >= embassyValue && ourGpt >= 0) {
                    tradeLogic.currentTrade.ourOffers.add(TradeOffer(Constants::flatGold,
                                                                     TradeOfferType::Gold,
                                                                     embassyValue,
                                                                     civInfo.gameInfo->speed));
                }
                // Otherwise let them make a counteroffer
            }

            otherCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
        } else {
            // Remember this for a few turns to save computation power
            ourDiplo->setFlag(DiplomacyFlags::DeclinedEmbassy, 5);
        }
    }
}

void DiplomacyAutomation::offerOpenBorders(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;
    using models::ruleset::unique::UniqueType;

    if (!civInfo.hasUnique(UniqueType::EnablesOpenBorders) || civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<logic::civilization::Civilization*> civsThatWeCanOpenBordersWith;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* ourDiploManager = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiploManager == nullptr) {
            continue;
        }
        if (otherCiv->isMajorCiv && !civInfo.isAtWarWith(*otherCiv) &&
            otherCiv->hasUnique(UniqueType::EnablesOpenBorders) &&
            !ourDiploManager->hasOpenBorders &&
            !ourDiploManager->otherCivDiplomacy().hasOpenBorders &&
            civInfo.diplomacyFunctions.meetsEmbassyRequirementFor(*otherCiv) &&
            !ourDiploManager->hasFlag(DiplomacyFlags::DeclinedOpenBorders) &&
            !areWeOfferingTrade(civInfo, *otherCiv, Constants::openBorders)) {
            civsThatWeCanOpenBordersWith.push_back(otherCiv);
        }
    }

    std::stable_sort(civsThatWeCanOpenBordersWith.begin(),
                     civsThatWeCanOpenBordersWith.end(),
                     [&](const auto* a, const auto* b) {
                         const auto* da = a->getDiplomacyManager(civInfo);
                         const auto* db = b->getDiplomacyManager(civInfo);
                         return da->relationshipLevel() > db->relationshipLevel();
                     });

    for (auto* otherCiv : civsThatWeCanOpenBordersWith) {
        auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo == nullptr) {
            continue;
        }
        auto rng = ourDiplo->state().stateBasedRandom("DiplomacyAutomation.offerOpenBorders");
        // Default setting is 3
        if (rng.nextInt(1, 11) < 7) {
            continue;
        }
        if (wantsToOpenBorders(civInfo, *otherCiv)) {
            TradeLogic tradeLogic(civInfo, *otherCiv);
            tradeLogic.currentTrade.ourOffers.add(TradeOffer(
                Constants::openBorders, TradeOfferType::Agreement, civInfo.gameInfo->speed));
            tradeLogic.currentTrade.theirOffers.add(TradeOffer(
                Constants::openBorders, TradeOfferType::Agreement, civInfo.gameInfo->speed));

            otherCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
        } else {
            // Remember this for a few turns to save computation power
            ourDiplo->setFlag(DiplomacyFlags::DeclinedOpenBorders, 5);
        }
    }
}

bool DiplomacyAutomation::wantsToAcceptEmbassy(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;

    const auto* theirDiploManager = otherCiv.getDiplomacyManager(civInfo);
    const auto* ourDiploManager = civInfo.getDiplomacyManager(otherCiv);
    if (theirDiploManager == nullptr || ourDiploManager == nullptr) {
        throw std::logic_error(
            "DiplomacyAutomation::wantsToAcceptEmbassy: missing DiplomacyManager");
    }
    if (ourDiploManager->hasFlag(DiplomacyFlags::DeclinedEmbassy)) {
        return false;
    }
    if (theirDiploManager->isRelationshipLevelLT(RelationshipLevel::Afraid)) {
        return false;
    }

    // Seeing their capital can give an advantage later on, especially with espionage enabled
    const auto* ourCapital = civInfo.getCapital();
    if (ourCapital != nullptr && !ourCapital->getCenterTile().isExplored(otherCiv)) {
        return true;
    }

    // Have we not discovered their capital yet?
    const auto* theirCapital = otherCiv.getCapital();
    if (theirCapital != nullptr && !theirCapital->getCenterTile().isExplored(civInfo)) {
        // If they are afraid of us, deny embassy
        if (theirDiploManager->relationshipLevel() == RelationshipLevel::Afraid) {
            return false;
        }

        // If we are much stronger than them, deny embassy
        const int ourCombatStrength = civInfo.getStatForRanking(RankingType::Force);
        const int theirCombatStrength = otherCiv.getStatForRanking(RankingType::Force);
        const int ourAbsoluteAdvantage = ourCombatStrength - theirCombatStrength;
        const float percentageAdvantage =
            static_cast<float>(ourAbsoluteAdvantage) / static_cast<float>(theirCombatStrength);
        if (static_cast<double>(percentageAdvantage) > 0.5) {
            return false;
        }
    }

    return true; // Relationship is Afraid or greater
}

bool DiplomacyAutomation::wantsToOpenBorders(const logic::civilization::Civilization& civInfo,
                                             const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* ourDiploManager = civInfo.getDiplomacyManager(otherCiv);
    if (ourDiploManager == nullptr) {
        throw std::logic_error("DiplomacyAutomation::wantsToOpenBorders: missing DiplomacyManager");
    }
    if (ourDiploManager->hasFlag(DiplomacyFlags::DeclinedOpenBorders)) {
        return false;
    }
    if (ourDiploManager->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
        return false;
    }
    // Do not accept if they are at war with our friends; they might use our land to attack them
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        const auto* thirdCiv = dm.getOtherCivOrNull();
        if (thirdCiv != nullptr && dm.isRelationshipLevelGE(RelationshipLevel::Friend) &&
            thirdCiv->isAtWarWith(otherCiv)) {
            return false;
        }
    }
    // Being able to see their cities can give us an advantage later on, especially with espionage
    int nonVisibleCities = 0;
    for (const auto& cityPtr : otherCiv.cities) {
        if (cityPtr && !cityPtr->getCenterTile().isVisible(civInfo)) {
            ++nonVisibleCities;
        }
    }
    if (static_cast<float>(nonVisibleCities) > static_cast<float>(otherCiv.cities.size()) * 0.8f) {
        return true;
    }
    if (MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
            civInfo,
            otherCiv,
            ourDiploManager->opinionOfOtherCiv() *
                civInfo.getPersonality().scaledFocus(PersonalityValue::Commerce) / 2.0f) > 0.0f) {
        return false;
    }
    return true;
}

void DiplomacyAutomation::offerResearchAgreement(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    if (!civInfo.diplomacyFunctions.canSignResearchAgreement() || civInfo.gameInfo == nullptr) {
        return; // Do not waste time
    }

    std::vector<logic::civilization::Civilization*> civsThatWeCanSignResearchAgreementWith;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo != nullptr &&
            civInfo.diplomacyFunctions.canSignResearchAgreementWith(*otherCiv) &&
            !ourDiplo->hasFlag(DiplomacyFlags::DeclinedResearchAgreement) &&
            !areWeOfferingTrade(civInfo, *otherCiv, Constants::researchAgreement)) {
            civsThatWeCanSignResearchAgreementWith.push_back(otherCiv);
        }
    }

    std::stable_sort(civsThatWeCanSignResearchAgreementWith.begin(),
                     civsThatWeCanSignResearchAgreementWith.end(),
                     [](const auto* a, const auto* b) {
                         return a->stats.statsForNextTurn.science >
                                b->stats.statsForNextTurn.science;
                     });

    for (auto* otherCiv : civsThatWeCanSignResearchAgreementWith) {
        // Always offer a mutual research agreement we can sign: balanced deal with shared science
        // and improved diplomatic relations.
        TradeLogic tradeLogic(civInfo, *otherCiv);
        const int cost = civInfo.diplomacyFunctions.getResearchAgreementCost(*otherCiv);
        TradeOffer tradeOffer(
            Constants::researchAgreement, TradeOfferType::Treaty, cost, civInfo.gameInfo->speed);

        tradeLogic.currentTrade.ourOffers.add(tradeOffer);
        tradeLogic.currentTrade.theirOffers.add(tradeOffer);
        otherCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
    }
}

void DiplomacyAutomation::offerDefensivePact(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;
    using models::ruleset::nation::PersonalityValue;

    if (!civInfo.diplomacyFunctions.canSignDefensivePact() || civInfo.gameInfo == nullptr) {
        return; // Do not waste time
    }

    const float opinionThreshold =
        70.0f * civInfo.getPersonality().inverseScaledFocus(PersonalityValue::Aggressive);

    std::vector<logic::civilization::Civilization*> civsThatWeCanSignDefensivePactWith;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        const auto* ourDiploManager = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiploManager != nullptr &&
            civInfo.diplomacyFunctions.canSignDefensivePactWith(*otherCiv) &&
            !ourDiploManager->hasFlag(DiplomacyFlags::DeclinedDefensivePact) &&
            ourDiploManager->opinionOfOtherCiv() > opinionThreshold &&
            !areWeOfferingTrade(civInfo, *otherCiv, Constants::defensivePact)) {
            civsThatWeCanSignDefensivePactWith.push_back(otherCiv);
        }
    }

    for (auto* otherCiv : civsThatWeCanSignDefensivePactWith) {
        auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (ourDiplo == nullptr) {
            continue;
        }
        auto rng = ourDiplo->state().stateBasedRandom("DiplomacyAutomation.offerDefensivePact");
        // Default setting is 3, adjusted by leader loyalty
        if (static_cast<float>(rng.nextInt(1, 11)) <=
            7.0f * civInfo.getPersonality().inverseScaledFocus(PersonalityValue::Loyal)) {
            continue;
        }
        if (wantsToSignDefensivePact(civInfo, *otherCiv)) {
            TradeLogic tradeLogic(civInfo, *otherCiv);
            TradeOffer tradeOffer(
                Constants::defensivePact, TradeOfferType::Treaty, civInfo.gameInfo->speed);

            tradeLogic.currentTrade.ourOffers.add(tradeOffer);
            tradeLogic.currentTrade.theirOffers.add(tradeOffer);
            otherCiv->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
        } else {
            // Remember this for a few turns to save computation power
            ourDiplo->setFlag(DiplomacyFlags::DeclinedDefensivePact, 5);
        }
    }
}

bool DiplomacyAutomation::wantsToSignDefensivePact(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomaticModifiers;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* ourDiploManager = civInfo.getDiplomacyManager(otherCiv);
    if (ourDiploManager == nullptr) {
        throw std::logic_error(
            "DiplomacyAutomation::wantsToSignDefensivePact: missing DiplomacyManager");
    }
    if (ourDiploManager->hasFlag(DiplomacyFlags::DeclinedDefensivePact)) {
        return false;
    }
    if (ourDiploManager->opinionOfOtherCiv() <
        65.0f * civInfo.getPersonality().inverseScaledFocus(PersonalityValue::Aggressive)) {
        return false;
    }

    const auto commonKnownCivs = ourDiploManager->getCommonKnownCivs();
    for (const auto* thirdCiv : commonKnownCivs) {
        if (thirdCiv == nullptr) {
            continue;
        }
        // If they have bad relations with any of our friends, do not consider it
        const auto* ourToThird = civInfo.getDiplomacyManager(*thirdCiv);
        const auto* thirdToOther = thirdCiv->getDiplomacyManager(otherCiv);
        if (ourToThird != nullptr && thirdToOther != nullptr &&
            ourToThird->hasFlag(DiplomacyFlags::DeclarationOfFriendship) &&
            thirdToOther->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
            return false;
        }

        // If we have bad relations with any of their friends, do not consider it
        const auto* otherToThird = otherCiv.getDiplomacyManager(*thirdCiv);
        const auto* thirdToUs = thirdCiv->getDiplomacyManager(civInfo);
        if (otherToThird != nullptr && thirdToUs != nullptr &&
            otherToThird->hasFlag(DiplomacyFlags::DeclarationOfFriendship) &&
            thirdToUs->isRelationshipLevelLT(RelationshipLevel::Neutral)) {
            return false;
        }
    }

    int defensivePacts = 0;
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        if (dm.hasFlag(DiplomacyFlags::DefensivePact)) {
            ++defensivePacts;
        }
    }

    int otherCivNonOverlappingDefensivePacts = 0;
    for (const auto& [id, dm] : otherCiv.diplomacy) {
        (void)id;
        if (!dm.hasFlag(DiplomacyFlags::DefensivePact)) {
            continue;
        }
        const auto* partner = dm.getOtherCivOrNull();
        const auto* partnerToUs = partner != nullptr ? partner->getDiplomacyManager(civInfo) : nullptr;
        if (partnerToUs == nullptr || !partnerToUs->hasFlag(DiplomacyFlags::DefensivePact)) {
            ++otherCivNonOverlappingDefensivePacts;
        }
    }

    int majorCivCount = 0;
    int deadCivs = 0;
    if (civInfo.gameInfo != nullptr) {
        for (const auto& civPtr : civInfo.gameInfo->civilizations) {
            if (civPtr && civPtr->isMajorCiv) {
                ++majorCivCount;
                if (!civPtr->isAlive()) {
                    ++deadCivs;
                }
            }
        }
    }
    const int allCivs = majorCivCount - 1; // Don't include us
    const int allAliveCivs = allCivs - deadCivs;

    // Must already be near Ally level (~80 opinion)
    float motivation = ourDiploManager->opinionOfOtherCiv() - 80.0f;

    // Warmongers do not make good allies
    if (ourDiploManager->hasModifier(DiplomaticModifiers::WarMongerer)) {
        motivation += ourDiploManager->getModifier(DiplomaticModifiers::WarMongerer) *
                      civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    }

    // Stronger partners are valued more; weaker partners less
    switch (Automation::threatAssessment(civInfo, otherCiv)) {
        case ThreatLevel::VeryHigh:
            motivation += 10.0f;
            break;
        case ThreatLevel::High:
            motivation += 5.0f;
            break;
        case ThreatLevel::Low:
            motivation -= 3.0f;
            break;
        case ThreatLevel::VeryLow:
            motivation -= 7.0f;
            break;
        default:
            break;
    }

    // Avoid being dragged into third-party battles from non-overlapping defensive pacts
    motivation -= static_cast<float>(15 * otherCivNonOverlappingDefensivePacts);

    // Become more desperate as we have more wars
    int activeMajorWars = 0;
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        const auto* thirdCiv = dm.getOtherCivOrNull();
        if (thirdCiv != nullptr && thirdCiv->isMajorCiv &&
            dm.diplomaticStatus == DiplomaticStatus::War) {
            ++activeMajorWars;
        }
    }
    motivation += static_cast<float>(activeMajorWars * 5);

    // Target defensive pacts with roughly 1/5 of all alive civs
    const float civsToAllyWith =
        0.20f * static_cast<float>(allAliveCivs) *
        civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    // Goes from 0 to -40 as the civ gets more allies, offset by civsToAllyWith
    motivation -= std::max(
        40.0f * (static_cast<float>(defensivePacts) - civsToAllyWith) /
            (static_cast<float>(allAliveCivs) - civsToAllyWith),
        0.0f);

    return motivation > 0.0f;
}

void DiplomacyAutomation::declareWar(logic::civilization::Civilization& civInfo) {
    using models::ruleset::nation::PersonalityValue;

    const auto knownCivs = civInfo.getKnownCivs();
    if (civInfo.cities.empty() || knownCivs.empty()) {
        return;
    }
    if (civInfo.getPersonality()[PersonalityValue::DeclareWar] == 0.0f) {
        return;
    }
    if (civInfo.getHappiness() <= 0) {
        return;
    }

    int ourMilitaryUnits = 0;
    for (const auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr && !unit->isCivilian()) {
            ++ourMilitaryUnits;
        }
    }
    if (ourMilitaryUnits < static_cast<int>(civInfo.cities.size())) {
        return;
    }
    // Stop AI declaring war at the beginning of games before empires are established
    if (ourMilitaryUnits < 4) {
        return;
    }

    int totalPopulation = 0;
    for (const auto& cityPtr : civInfo.cities) {
        if (cityPtr) {
            totalPopulation += cityPtr->population.population;
        }
    }
    if (totalPopulation < 12) {
        return; // Far too early to start a war
    }

    // Evaluate eligible war targets (must know the location of at least one of their cities)
    std::vector<logic::civilization::Civilization*> targetCivs;
    for (auto* otherCiv : knownCivs) {
        if (otherCiv == nullptr || otherCiv->isDefeated() || otherCiv == &civInfo ||
            otherCiv->cities.empty()) {
            continue;
        }
        const auto* dm = civInfo.getDiplomacyManager(*otherCiv);
        if (dm == nullptr || !dm->canDeclareWar()) {
            continue;
        }
        bool knowsAnyCity = false;
        for (const auto& cityPtr : otherCiv->cities) {
            if (cityPtr && civInfo.hasExplored(cityPtr->getCenterTile())) {
                knowsAnyCity = true;
                break;
            }
        }
        if (!knowsAnyCity) {
            continue;
        }
        targetCivs.push_back(otherCiv);
    }

    if (targetCivs.empty()) {
        return;
    }

    std::vector<std::pair<logic::civilization::Civilization*, float>> targetCivsWithMotivation;
    for (auto* targetCiv : targetCivs) {
        const float motivation =
            MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, *targetCiv, 0.0f);
        if (motivation > 0.0f) {
            targetCivsWithMotivation.emplace_back(targetCiv, motivation);
        }
    }

    DeclareWarTargetAutomation::chooseDeclareWarTarget(civInfo, targetCivsWithMotivation);
}

void DiplomacyAutomation::offerPeaceTreaty(logic::civilization::Civilization& civInfo) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::trade::TradeEvaluation;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    if (!civInfo.isAtWar() || civInfo.cities.empty() || civInfo.diplomacy.empty() ||
        civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<logic::civilization::Civilization*> enemiesCiv;
    for (const auto& [id, dm] : civInfo.diplomacy) {
        (void)id;
        if (dm.diplomaticStatus != DiplomaticStatus::War) {
            continue;
        }
        auto* otherCiv = dm.getOtherCivOrNull();
        if (otherCiv == nullptr || otherCiv == &civInfo || otherCiv->isBarbarian ||
            otherCiv->cities.empty()) {
            continue;
        }
        const auto* theirDiplo = otherCiv->getDiplomacyManager(civInfo);
        const auto* ourDiplo = civInfo.getDiplomacyManager(*otherCiv);
        if (theirDiplo == nullptr || ourDiplo == nullptr) {
            continue;
        }
        if (theirDiplo->hasFlag(DiplomacyFlags::DeclaredWar) ||
            ourDiplo->hasFlag(DiplomacyFlags::DeclaredWar)) {
            continue;
        }
        if (ourDiplo->hasFlag(DiplomacyFlags::DeclinedPeace)) {
            continue;
        }
        // Do not allow AIs to offer peace to city-states allied with their enemies
        if (otherCiv->isCityState) {
            const auto* ally = otherCiv->getAllyCiv();
            if (ally != nullptr && civInfo.isAtWarWith(*ally)) {
                continue;
            }
        }
        // Ignore civs we already offered peace to this turn (e.g. via counteroffer)
        bool alreadyOfferedPeace = false;
        for (const auto& tradeRequest : otherCiv->tradeRequests) {
            if (tradeRequest.requestingCiv == civInfo.civID && tradeRequest.trade.isPeaceTreaty()) {
                alreadyOfferedPeace = true;
                break;
            }
        }
        if (alreadyOfferedPeace) {
            continue;
        }
        enemiesCiv.push_back(otherCiv);
    }

    for (auto* enemy : enemiesCiv) {
        if (MotivationToAttackAutomation::hasAtLeastMotivationToAttack(civInfo, *enemy, 10.0f) >=
            10.0f) {
            // We can still fight; refuse peace
            continue;
        }

        // Do not offer peace if we are about to take one of their cities
        bool aboutToTakeCity = false;
        for (const auto& cityPtr : enemy->cities) {
            if (cityPtr &&
                (static_cast<float>(cityPtr->health) / static_cast<float>(cityPtr->getMaxHealth())) <
                    0.5f) {
                aboutToTakeCity = true;
                break;
            }
        }
        if (aboutToTakeCity) {
            continue;
        }

        if (static_cast<float>(civInfo.getStatForRanking(RankingType::Force)) -
                0.8f * static_cast<float>(ThreatManager::getCombinedForceOfWarringCivs(civInfo)) >
            0.0f) {
            int enemyIndex = -1;
            const auto& allCivs = civInfo.gameInfo->civilizations;
            for (std::size_t i = 0; i < allCivs.size(); ++i) {
                if (allCivs[i].get() == enemy) {
                    enemyIndex = static_cast<int>(i);
                    break;
                }
            }
            const int randomSeed = enemyIndex +
                                   static_cast<int>(civInfo.getCivsAtWarWith().size()) +
                                   123 * civInfo.gameInfo->turns;
            if (gdx::Random(static_cast<std::int64_t>(randomSeed)).nextInt(100) > 80) {
                continue;
            }
        }

        // Propose peace treaty with optional gold compensation or reparation
        TradeLogic tradeLogic(civInfo, *enemy);
        TradeOffer tradeOffer(
            Constants::peaceTreaty, TradeOfferType::Treaty, civInfo.gameInfo->speed);

        tradeLogic.currentTrade.ourOffers.add(tradeOffer);
        tradeLogic.currentTrade.theirOffers.add(tradeOffer);

        if (enemy->isMajorCiv) {
            int moneyWeNeedToPay = -TradeEvaluation().evaluatePeaceCostForThem(civInfo, *enemy);

            if (civInfo.gold > 0 && moneyWeNeedToPay > 0) {
                if (moneyWeNeedToPay > civInfo.gold) {
                    moneyWeNeedToPay = civInfo.gold; // As much as possible
                }
                tradeLogic.currentTrade.ourOffers.add(TradeOffer(
                    "Gold", TradeOfferType::Gold, moneyWeNeedToPay, civInfo.gameInfo->speed));
            } else if (moneyWeNeedToPay < -100) {
                const int moneyTheyNeedToPay = std::min(std::abs(moneyWeNeedToPay), enemy->gold);
                if (moneyTheyNeedToPay > 0) {
                    tradeLogic.currentTrade.theirOffers.add(TradeOffer(
                        "Gold", TradeOfferType::Gold, moneyTheyNeedToPay, civInfo.gameInfo->speed));
                }
            }
        }

        enemy->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
    }
}

void DiplomacyAutomation::askForHelp(logic::civilization::Civilization& civInfo) {
    using logic::civilization::RankingType;
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::RelationshipLevel;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeRequest;

    if (!civInfo.isAtWar() || civInfo.cities.empty() || civInfo.diplomacy.empty() ||
        civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<logic::civilization::Civilization*> enemyCivs;
    for (auto* warCiv : civInfo.getCivsAtWarWith()) {
        if (warCiv != nullptr && warCiv->isMajorCiv) {
            enemyCivs.push_back(warCiv);
        }
    }
    std::stable_sort(enemyCivs.begin(),
                     enemyCivs.end(),
                     [](const auto* a, const auto* b) {
                         return a->getStatForRanking(RankingType::Force) >
                                b->getStatForRanking(RankingType::Force);
                     });

    for (auto* enemyCiv : enemyCivs) {
        std::vector<logic::civilization::Civilization*> potentialAllies;
        for (auto* neighbor : ThreatManager::getNeighboringCivilizations(*enemyCiv)) {
            if (neighbor == nullptr) {
                continue;
            }
            if (!civInfo.knows(*neighbor) || neighbor->isAtWarWith(*enemyCiv)) {
                continue;
            }
            const auto* ourToNeighbor = civInfo.getDiplomacyManager(*neighbor);
            const auto* neighborToUs = neighbor->getDiplomacyManager(civInfo);
            if (ourToNeighbor != nullptr && neighborToUs != nullptr &&
                ourToNeighbor->isRelationshipLevelGE(RelationshipLevel::Friend) &&
                !neighborToUs->hasFlag(DiplomacyFlags::DeclinedJoinWarOffer)) {
                potentialAllies.push_back(neighbor);
            }
        }

        std::stable_sort(potentialAllies.begin(),
                         potentialAllies.end(),
                         [](const auto* a, const auto* b) {
                             return a->getStatForRanking(RankingType::Force) >
                                    b->getStatForRanking(RankingType::Force);
                         });

        logic::civilization::Civilization* civToAsk = nullptr;
        for (auto* candidate : potentialAllies) {
            if (DeclareWarPlanEvaluator::evaluateJoinOurWarPlan(
                    civInfo, *enemyCiv, *candidate, std::nullopt) > 0.0f) {
                civToAsk = candidate;
                break;
            }
        }
        if (civToAsk == nullptr) {
            continue;
        }

        TradeLogic tradeLogic(civInfo, *civToAsk);
        tradeLogic.currentTrade.theirOffers.add(
            TradeOffer(enemyCiv->civID, TradeOfferType::WarDeclaration, civInfo.gameInfo->speed));
        civToAsk->tradeRequests.emplace_back(civInfo.civID, tradeLogic.currentTrade.reverse());
    }
}

bool DiplomacyAutomation::areWeOfferingTrade(const logic::civilization::Civilization& civInfo,
                                             const logic::civilization::Civilization& otherCiv,
                                             std::string_view offerName) {
    for (const auto& request : otherCiv.tradeRequests) {
        if (request.requestingCiv != civInfo.civID) {
            continue;
        }
        for (const auto& offer : request.trade.ourOffers) {
            if (offer.name == offerName) {
                return true;
            }
        }
        for (const auto& offer : request.trade.theirOffers) {
            if (offer.name == offerName) {
                return true;
            }
        }
    }
    return false;
}

void DiplomacyAutomation::checkMilitaryPresenceNearBorder(
    logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomaticStatus;

    std::unordered_set<map::tile::Tile*> nearbyTiles;
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        for (map::tile::Tile* cityTile : cityPtr->getTiles()) {
            if (cityTile == nullptr) {
                continue;
            }
            for (map::tile::Tile* nearTile : cityTile->getTilesInDistance(2)) {
                if (nearTile != nullptr && nearTile->getOwner() != &civInfo &&
                    nearTile->isVisible(civInfo)) {
                    nearbyTiles.insert(nearTile);
                }
            }
        }
    }

    // Only counts units currently visible to us
    models::Counter<const logic::civilization::Civilization*> nearbyUnitCountByCiv;
    models::Counter<const logic::civilization::Civilization*> nearbyForceByCiv;

    for (const map::tile::Tile* tile : nearbyTiles) {
        const auto& unit = tile->militaryUnit;
        if (!unit || unit->civ == nullptr) {
            continue;
        }
        if (!unit->civ->isMajorCiv || unit->civ == &civInfo || !unit->isVisibleTo(civInfo)) {
            continue;
        }
        nearbyUnitCountByCiv.add(unit->civ, 1);
        nearbyForceByCiv.add(unit->civ, unit->getForceEvaluation());
    }

    const auto decideWhetherToDenounce = [&](logic::civilization::Civilization& otherCiv) {
        // This ultimatum is only issued by AI to human players to avoid AI-to-AI abuse
        if (!otherCiv.isHuman()) {
            return;
        }
        auto* ourDiplomacy = civInfo.getDiplomacyManager(otherCiv);
        const auto* theirDiplomacy = otherCiv.getDiplomacyManager(civInfo);
        if (ourDiplomacy == nullptr || theirDiplomacy == nullptr) {
            return;
        }
        // Do not check violation if already at war
        if (ourDiplomacy->diplomaticStatus == DiplomaticStatus::War) {
            return;
        }
        // Ignore if they already promised not to attack us
        if (ourDiplomacy->hasFlag(DiplomacyFlags::AgreedToNotAttackUs)) {
            return;
        }
        // Do not doubt our allies or open-borders partners
        if (ourDiplomacy->hasFlag(DiplomacyFlags::DeclarationOfFriendship) ||
            ourDiplomacy->hasFlag(DiplomacyFlags::DefensivePact) ||
            theirDiplomacy->hasOpenBorders) {
            return;
        }
        // Ignore if they only have a few units near our borders (relevant in early game)
        if (nearbyUnitCountByCiv[&otherCiv] < MIN_UNITS_NEAR_BORDER_TO_ISSUE_DEMAND) {
            return;
        }
        const ThreatLevel threatAssessment = Automation::threatAssessment(civInfo, otherCiv);
        // Ignore if they are very weak, stay silent if they are overwhelmingly strong
        if (threatAssessment == ThreatLevel::VeryLow ||
            threatAssessment == ThreatLevel::VeryHigh) {
            return;
        }
        const int nearbyForce = nearbyForceByCiv[&otherCiv];
        // Ignore if most of their military is deployed elsewhere
        const float forceCutoff =
            static_cast<float>(nearbyForce) /
            (static_cast<float>(MIN_PERCENT_FORCE_VALUE_NEAR_BORDER_TO_ISSUE_DEMAND) / 100.0f);
        int totalForce = 0;
        for (const auto* unit : otherCiv.units.getCivUnits()) {
            if (unit != nullptr && unit->isMilitary()) {
                totalForce += unit->getForceEvaluation();
                if (static_cast<float>(totalForce) > forceCutoff) {
                    return;
                }
            }
        }
        // Issue the border-presence inquiry demand flag
        ourDiplomacy->setFlag(
            DiplomacyFlags::MilitaryPresenceNearBorderOrAttackedUsDespitePromise, 30, true);
    };

    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv != nullptr) {
            decideWhetherToDenounce(*otherCiv);
        }
    }
}

void DiplomacyAutomation::denounce(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomacyManager;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using models::ruleset::nation::PersonalityValue;

    // Whether to denounce is determined by rapid EMA opinion decline, current opinion,
    // concurrent denouncements, and leader denounceWillingness.
    const auto requiredOpinionChange = [](const DiplomacyManager& diplomacy,
                                          int numberOfActiveDenouncements) -> float {
        const auto& personality = diplomacy.getCivInfo().getPersonality();
        if (personality.denounceWillingness == 0.0f) {
            return -std::numeric_limits<float>::infinity(); // Never denounce
        }
        const float personalityModifier =
            1.0f / personality.scaledFocus(PersonalityValue::DenounceWillingness);
        const float opinionModifier =
            std::pow(DENOUNCE_REQUIRED_OPINION_CHANGE_BASE, diplomacy.opinionOfOtherCiv());
        const float multipleDenouncementsModifier =
            std::pow(CONCURRENT_DENOUNCEMENTS_REQUIRED_OPINION_CHANGE_BASE,
                     static_cast<float>(numberOfActiveDenouncements));
        return DENOUNCE_REQUIRED_OPINION_CHANGE_INITIAL * personalityModifier * opinionModifier *
               multipleDenouncementsModifier;
    };

    const utils::Tag logTag("DiplomacyAutomation");
    // Debugging: records every civ's opinion of every other civ
    utils::Log::debug(logTag, civInfo.civName);

    const auto debugRelationship = [&](const DiplomacyManager& diplomacy,
                                       int numberOfActiveDenouncements) {
        utils::Log::debug(
            logTag,
            "-> %s: %.1f (%.1f), %.1f / %.1f",
            diplomacy.otherCivName,
            [&]() { return diplomacy.opinionOfOtherCiv(); },
            [&]() { return diplomacy.smoothedOpinionOfOtherCiv(); },
            [&]() { return diplomacy.smoothedOpinionDelta(); },
            [&]() { return requiredOpinionChange(diplomacy, numberOfActiveDenouncements); });
    };

    std::vector<DiplomacyManager*> relationships;
    for (const auto* knownCiv : civInfo.getKnownCivs()) {
        if (knownCiv != nullptr && knownCiv->isMajorCiv) {
            if (auto* dm = civInfo.getDiplomacyManager(*knownCiv); dm != nullptr) {
                relationships.push_back(dm);
            }
        }
    }

    int numberOfActiveDenouncements = 0;
    for (const auto* dm : relationships) {
        if (dm->hasFlag(DiplomacyFlags::Denunciation)) {
            ++numberOfActiveDenouncements;
        }
    }

    std::vector<DiplomacyManager*> denounceableRelationships;
    for (auto* dm : relationships) {
        debugRelationship(*dm, numberOfActiveDenouncements);
        if (dm->diplomaticStatus != DiplomaticStatus::War &&
            !dm->hasFlag(DiplomacyFlags::DeclarationOfFriendship) &&
            !dm->hasFlag(DiplomacyFlags::Denunciation)) {
            denounceableRelationships.push_back(dm);
        }
    }

    for (auto* relationship : denounceableRelationships) {
        // Compare our current opinion with the EMA-smoothed opinion
        const float opinionChange = relationship->smoothedOpinionDelta();
        // Denounce if opinion dropped too quickly
        if (opinionChange <= requiredOpinionChange(*relationship, numberOfActiveDenouncements)) {
            relationship->denounce();
            ++numberOfActiveDenouncements;
        }
    }
}

} // namespace unciv::logic::automation::civilization
