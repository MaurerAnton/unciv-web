#include "unciv/logic/automation/civilization/AlertPopupAutomation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AlertPopupAutomation::RuntimeHooks& hooksSlot() {
    static AlertPopupAutomation::RuntimeHooks hooks;
    return hooks;
}

AlertPopupAutomation::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

std::vector<std::string> getAlertActionNames(const logic::civilization::PopupAlert& alert,
                                             logic::civilization::Civilization& civ) {
    const auto actions = alert.getActions(civ);
    std::vector<std::string> names;
    names.reserve(actions.size());
    for (const auto& [key, fn] : actions) {
        (void)fn;
        names.push_back(key);
    }
    return names;
}

} // namespace

// --- RuntimeHooks ---

void AlertPopupAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

AlertPopupAutomation::RuntimeHooks AlertPopupAutomation::getRuntimeHooks() {
    return currentHooks();
}

void AlertPopupAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

// --- Entry Points ---

void AlertPopupAutomation::respondToPopupAlerts(logic::civilization::Civilization& civ) {
    const auto alertsSnapshot = civ.popupAlerts;
    for (const auto& alert : alertsSnapshot) {
        respondToAlert(civ, alert);
    }
}

void AlertPopupAutomation::respondToPopupAlerts(view::CivView& civView) {
    const auto hooks = currentHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error(
            "AlertPopupAutomation::RuntimeHooks::getCivViewCiv is not registered");
    }
    auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error(
            "AlertPopupAutomation::RuntimeHooks::getCivViewCiv returned null");
    }
    respondToPopupAlerts(*civ);
}

// --- Alert Dispatch ---

void AlertPopupAutomation::respondToAlert(logic::civilization::Civilization& civ,
                                          const logic::civilization::PopupAlert& alert) {
    using logic::civilization::AlertType;
    using logic::civilization::AlertTypeUtil;
    using logic::civilization::diplomacy::Demand;

    switch (alert.type) {
        // Actionable alerts - AI picks an action
        case AlertType::CityConquered:
            respondToCityConquered(civ, alert);
            return;
        case AlertType::CityTraded:
            respondToCityTraded(civ, alert);
            return;
        case AlertType::DiplomaticMarriage:
            respondToDiplomaticMarriage(civ, alert);
            return;
        case AlertType::DeclarationOfFriendship:
            respondToDeclarationOfFriendship(civ, alert);
            return;
        case AlertType::Denounced:
            respondToDenounced(civ, alert);
            return;
        case AlertType::BulliedProtectedMinor:
        case AlertType::AttackedProtectedMinor:
        case AlertType::AttackedAllyMinor:
            respondToBulliedOrAttackedMinor(civ, alert);
            return;
        case AlertType::RecapturedCivilian:
            respondToRecapturedCivilian(civ, alert);
            return;
        case AlertType::GameHasBeenWon:
            respondToGameHasBeenWon(civ, alert);
            return;
        case AlertType::DemandToStopSettlingCitiesNear:
            respondToDemand(civ, alert, Demand::DoNotSettleNearUs);
            return;
        case AlertType::DemandToStopSpreadingReligion:
            respondToDemand(civ, alert, Demand::DoNotSpreadReligion);
            return;
        case AlertType::DemandToStopSpyingOnUs:
            respondToDemand(civ, alert, Demand::DontSpyOnUs);
            return;
        case AlertType::DemandToNotAttackUs:
            respondToDemand(civ, alert, Demand::DoNotAttackUs);
            return;

        // noActionRequired alerts - just dismiss
        case AlertType::Defeated:
        case AlertType::WonderBuilt:
        case AlertType::TechResearched:
        case AlertType::WarDeclaration:
        case AlertType::FirstContact:
        case AlertType::BorderConflict:
        case AlertType::TilesStolen:
        case AlertType::CitySettledNearOtherCivDespiteOurPromise:
        case AlertType::ReligionSpreadDespiteOurPromise:
        case AlertType::SpyingOnUsDespiteOurPromise:
        case AlertType::AttackedUsDespitePromise:
        case AlertType::AcceptingDemand:
        case AlertType::RejectingDemand:
        case AlertType::GoldenAge:
        case AlertType::StartIntro:
        case AlertType::Event:
            dismissAlert(civ, AlertTypeUtil::name(alert.type));
            return;
    }
}

void AlertPopupAutomation::respondToDemand(logic::civilization::Civilization& civ,
                                           const logic::civilization::PopupAlert& alert,
                                           logic::civilization::diplomacy::Demand demand) {
    if (civ.gameInfo == nullptr) {
        return;
    }
    const auto* demandingCiv = civ.gameInfo->getCivilizationOrNull(alert.value);
    if (demandingCiv == nullptr || demandingCiv->isDefeated()) {
        return;
    }
    const auto* diploManager = demandingCiv->getDiplomacyManager(civ);
    if (diploManager == nullptr) {
        return;
    }
    const bool shouldAccept =
        Automation::threatAssessment(civ, *demandingCiv) >= ThreatLevel::High ||
        diploManager->isRelationshipLevelGE(
            logic::civilization::diplomacy::RelationshipLevel::Ally);
    const auto& demandMeta = logic::civilization::diplomacy::DemandUtil::metadata(demand);
    const std::string& actionName =
        shouldAccept ? demandMeta.acceptDemandText : demandMeta.refuseDemandText;
    activateAlertAction(civ, logic::civilization::AlertTypeUtil::name(alert.type), actionName);
}

void AlertPopupAutomation::respondToDeclarationOfFriendship(
    logic::civilization::Civilization& civ,
    const logic::civilization::PopupAlert& alert) {
    if (civ.gameInfo == nullptr) {
        return;
    }
    const auto* requestingCiv = civ.gameInfo->getCivilizationOrNull(alert.value);
    if (requestingCiv == nullptr || requestingCiv->isDefeated()) {
        return;
    }

    const auto hooks = currentHooks();
    const bool wantsToSign =
        hooks.wantsToSignDeclarationOfFriendship
            ? hooks.wantsToSignDeclarationOfFriendship(civ, *requestingCiv)
            : wantsToSignDeclarationOfFriendshipDefault(civ, *requestingCiv);

    const bool shouldAccept =
        civ.diplomacyFunctions.canSignDeclarationOfFriendshipWith(*requestingCiv) && wantsToSign;

    const auto actionNames = getAlertActionNames(alert, civ);
    if (actionNames.empty()) {
        return;
    }
    const std::string& actionName = shouldAccept ? actionNames.front() : actionNames.back();
    activateAlertAction(civ, logic::civilization::AlertTypeUtil::name(alert.type), actionName);
}

void AlertPopupAutomation::respondToCityConquered(logic::civilization::Civilization& civ,
                                                  const logic::civilization::PopupAlert& alert) {
    // CityConquered only fires for human players - AI annexes/puppets directly in Battle
    dismissAlert(civ, logic::civilization::AlertTypeUtil::name(alert.type));
}

void AlertPopupAutomation::respondToCityTraded(logic::civilization::Civilization& civ,
                                               const logic::civilization::PopupAlert& alert) {
    // AI always keeps traded cities - "Keep it" is the passive action
    const auto actionNames = getAlertActionNames(alert, civ);
    if (actionNames.empty()) {
        return;
    }
    activateAlertAction(
        civ, logic::civilization::AlertTypeUtil::name(alert.type), actionNames.back());
}

void AlertPopupAutomation::respondToDiplomaticMarriage(
    logic::civilization::Civilization& civ,
    const logic::civilization::PopupAlert& alert) {
    // AI puppets or annexes - prefer annex if allowed, else puppet
    const auto actionNames = getAlertActionNames(alert, civ);
    if (actionNames.empty()) {
        return;
    }
    std::string chosenAction = actionNames.front();
    for (const auto& name : actionNames) {
        if (name == "Annex") {
            chosenAction = name;
            break;
        }
    }
    activateAlertAction(civ, logic::civilization::AlertTypeUtil::name(alert.type), chosenAction);
}

void AlertPopupAutomation::respondToDenounced(logic::civilization::Civilization& civ,
                                              const logic::civilization::PopupAlert& alert) {
    // AI doesn't declare war on denunciation - just acknowledge
    activateAlertAction(civ, logic::civilization::AlertTypeUtil::name(alert.type), "Very well.");
}

void AlertPopupAutomation::respondToBulliedOrAttackedMinor(
    logic::civilization::Civilization& civ,
    const logic::civilization::PopupAlert& alert) {
    // AI sides with the city-state without going to war - does not break protection pledge
    activateAlertAction(
        civ, logic::civilization::AlertTypeUtil::name(alert.type), "You'll pay for this!");
}

void AlertPopupAutomation::respondToRecapturedCivilian(
    logic::civilization::Civilization& civ,
    const logic::civilization::PopupAlert& alert) {
    // AI keeps the captured civilian
    activateAlertAction(civ, logic::civilization::AlertTypeUtil::name(alert.type), "No");
}

void AlertPopupAutomation::respondToGameHasBeenWon(logic::civilization::Civilization& civ,
                                                   const logic::civilization::PopupAlert& alert) {
    // AI just closes the popup
    const auto actionNames = getAlertActionNames(alert, civ);
    if (actionNames.empty()) {
        return;
    }
    activateAlertAction(
        civ, logic::civilization::AlertTypeUtil::name(alert.type), actionNames.back());
}

// --- Alert Activation & Dismissal (mirrors CivView.kt) ---

bool AlertPopupAutomation::activateAlertAction(logic::civilization::Civilization& civ,
                                               const std::string& alertName,
                                               const std::string& actionName) {
    auto it = std::find_if(
        civ.popupAlerts.begin(), civ.popupAlerts.end(),
        [&](const logic::civilization::PopupAlert& a) {
            return logic::civilization::AlertTypeUtil::name(a.type) == alertName;
        });
    if (it == civ.popupAlerts.end()) {
        return false;
    }

    const logic::civilization::PopupAlert targetAlert = *it;
    const auto actions = targetAlert.getActions(civ);
    const auto* actionFn = actions.getPtr(actionName);
    if (actionFn == nullptr || !(*actionFn)) {
        return false;
    }

    (*actionFn)();

    // Re-locate in case the action mutated popupAlerts, matching Kotlin ArrayList.remove(alert)
    auto removeIt = std::find(civ.popupAlerts.begin(), civ.popupAlerts.end(), targetAlert);
    if (removeIt != civ.popupAlerts.end()) {
        civ.popupAlerts.erase(removeIt);
    }
    return true;
}

bool AlertPopupAutomation::dismissAlert(logic::civilization::Civilization& civ,
                                        const std::string& alertName) {
    auto it = std::find_if(
        civ.popupAlerts.begin(), civ.popupAlerts.end(),
        [&](const logic::civilization::PopupAlert& a) {
            return logic::civilization::AlertTypeUtil::name(a.type) == alertName;
        });
    if (it == civ.popupAlerts.end()) {
        return false;
    }
    if (!logic::civilization::AlertTypeUtil::noActionRequired(it->type)) {
        return false;
    }
    civ.popupAlerts.erase(it);
    return true;
}

// --- Built-in Fallback for DiplomacyAutomation.wantsToSignDeclarationOfFrienship ---

bool AlertPopupAutomation::wantsToSignDeclarationOfFriendshipDefault(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& otherCiv) {
    using logic::civilization::diplomacy::DiplomacyFlags;
    using logic::civilization::diplomacy::DiplomaticModifiers;
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;

    const auto* diploManager = civInfo.getDiplomacyManager(otherCiv);
    if (diploManager == nullptr) {
        return false;
    }
    if (diploManager->hasFlag(DiplomacyFlags::DeclinedDeclarationOfFriendship)) {
        return false;
    }
    // Shortcut: if below Favorable, don't consider it
    if (diploManager->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
        return false;
    }

    int numOfFriends = 0;
    int majorWarsCount = 0;
    for (const auto& [civId, manager] : civInfo.diplomacy) {
        (void)civId;
        if (manager.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            ++numOfFriends;
        }
        if (const auto* other = manager.getOtherCivOrNull();
            other != nullptr && other->isMajorCiv &&
            manager.diplomaticStatus == DiplomaticStatus::War) {
            ++majorWarsCount;
        }
    }

    int otherCivNumberOfFriends = 0;
    for (const auto& [civId, manager] : otherCiv.diplomacy) {
        (void)civId;
        if (manager.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            ++otherCivNumberOfFriends;
        }
    }

    int knownCivs = 0;
    for (const auto* known : civInfo.getKnownCivs()) {
        if (known != nullptr && known->isMajorCiv && known->isAlive()) {
            ++knownCivs;
        }
    }

    int totalMajorCivs = 0;
    int deadCivs = 0;
    if (civInfo.gameInfo != nullptr) {
        for (const auto& civPtr : civInfo.gameInfo->civilizations) {
            if (civPtr != nullptr && civPtr->isMajorCiv) {
                ++totalMajorCivs;
                if (!civPtr->isAlive()) {
                    ++deadCivs;
                }
            }
        }
    }
    const int allCivs = totalMajorCivs - 1; // Don't include us
    const int allAliveCivs = allCivs - deadCivs;

    // Motivation should be constant as the number of civs changes
    float motivation = diploManager->opinionOfOtherCiv() - 40.0f;

    // Warmongerers don't make good allies
    if (diploManager->hasModifier(DiplomaticModifiers::WarMongerer)) {
        motivation += diploManager->getModifier(DiplomaticModifiers::WarMongerer) *
                      civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    }

    // If the other civ is stronger we are compelled to be nice; if too weak, friendship matters less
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

    // Try to ally with a fourth of the civs in play
    const float civsToAllyWith =
        0.25f * static_cast<float>(allAliveCivs) *
        civInfo.getPersonality().scaledFocus(PersonalityValue::Diplomacy);
    if (static_cast<float>(numOfFriends) < civsToAllyWith) {
        motivation += 10.0f - 10.0f * static_cast<float>(numOfFriends) / civsToAllyWith;
    } else {
        motivation -= 120.0f * (static_cast<float>(numOfFriends) - civsToAllyWith) /
                      (static_cast<float>(knownCivs) - civsToAllyWith);
    }

    // The more friends they have, the less we want to sign friendship (to promote teams)
    motivation -= static_cast<float>(otherCivNumberOfFriends * 10);

    // Goes from 0 to -50 as more civs die to prevent stalemating
    if (allCivs > 0) {
        motivation -= 50.0f * static_cast<float>(deadCivs) / static_cast<float>(allCivs);
    }

    // Become more desperate as we have more wars
    motivation += static_cast<float>(majorWarsCount * 10);

    // Wait to declare friendships until we know 75% of all alive civs
    const float civsToKnow = 0.75f * static_cast<float>(allAliveCivs);
    if (civsToKnow > 0.0f) {
        motivation -= std::max(
            (civsToKnow - static_cast<float>(knownCivs)) / civsToKnow * 30.0f, 0.0f);
    }

    // If they are the only non-friendly civ near us, they are the only target to expand into
    bool hasOtherUnfriendlyNeighbor = false;
    for (const auto* neighborCiv : ThreatManager::getNeighboringCivilizations(civInfo)) {
        if (neighborCiv == nullptr || !neighborCiv->isMajorCiv || neighborCiv == &otherCiv) {
            continue;
        }
        const auto* neighborDiplo = civInfo.getDiplomacyManager(*neighborCiv);
        if (neighborDiplo != nullptr &&
            neighborDiplo->isRelationshipLevelLT(RelationshipLevel::Favorable)) {
            hasOtherUnfriendlyNeighbor = true;
            break;
        }
    }
    if (!hasOtherUnfriendlyNeighbor) {
        motivation -= 20.0f;
    }

    const auto hooks = currentHooks();
    if (hooks.hasAtLeastMotivationToAttack) {
        motivation -= hooks.hasAtLeastMotivationToAttack(civInfo, otherCiv, motivation / 2.0f) *
                      2.0f;
    }

    return motivation > 0.0f;
}

} // namespace unciv::logic::automation::civilization
