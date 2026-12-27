#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"

#include <functional>
#include <string>

// Forward declaration for higher-layer view wrapper in its exact upstream namespace.
namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * AI automation for popup alerts: decides which response action to activate or dismiss
 * for every [logic::civilization::AlertType].
 *
 * Mirrors `com.unciv.logic.automation.civilization.AlertPopupAutomation` 1:1.
 */
class AlertPopupAutomation {
public:
    AlertPopupAutomation() = delete;

    /**
     * Optional runtime callbacks allowing sibling automation modules (`DiplomacyAutomation`,
     * `MotivationToAttackAutomation`) and higher-layer `unciv::view::CivView` wrappers to hook in
     * without circular dependencies. Built-in native fallbacks handle all core diplomacy logic.
     */
    struct RuntimeHooks {
        /** Mirrors `DiplomacyAutomation.wantsToSignDeclarationOfFrienship(civView, requestingCiv)`. */
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::civilization::Civilization&)>
            wantsToSignDeclarationOfFriendship;

        /** Mirrors `MotivationToAttackAutomation.hasAtLeastMotivationToAttack(civ, otherCiv, minMotivation)`. */
        std::function<float(const logic::civilization::Civilization&,
                            const logic::civilization::Civilization&,
                            float)>
            hasAtLeastMotivationToAttack;

        /** Mirrors `civView.getCiv()`. */
        std::function<logic::civilization::Civilization*(view::CivView&)> getCivViewCiv;
    };

    /** Responds to all pending popup alerts for [civ], activating or dismissing each one. */
    static void respondToPopupAlerts(logic::civilization::Civilization& civ);

    /** View overload forwarding via `RuntimeHooks::getCivViewCiv`. */
    static void respondToPopupAlerts(view::CivView& civView);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void respondToAlert(logic::civilization::Civilization& civ,
                               const logic::civilization::PopupAlert& alert);

    static void respondToDemand(logic::civilization::Civilization& civ,
                                const logic::civilization::PopupAlert& alert,
                                logic::civilization::diplomacy::Demand demand);

    static void respondToDeclarationOfFriendship(logic::civilization::Civilization& civ,
                                                 const logic::civilization::PopupAlert& alert);

    static void respondToCityConquered(logic::civilization::Civilization& civ,
                                       const logic::civilization::PopupAlert& alert);

    static void respondToCityTraded(logic::civilization::Civilization& civ,
                                    const logic::civilization::PopupAlert& alert);

    static void respondToDiplomaticMarriage(logic::civilization::Civilization& civ,
                                            const logic::civilization::PopupAlert& alert);

    static void respondToDenounced(logic::civilization::Civilization& civ,
                                   const logic::civilization::PopupAlert& alert);

    static void respondToBulliedOrAttackedMinor(logic::civilization::Civilization& civ,
                                                const logic::civilization::PopupAlert& alert);

    static void respondToRecapturedCivilian(logic::civilization::Civilization& civ,
                                            const logic::civilization::PopupAlert& alert);

    static void respondToGameHasBeenWon(logic::civilization::Civilization& civ,
                                        const logic::civilization::PopupAlert& alert);

    static bool activateAlertAction(logic::civilization::Civilization& civ,
                                    const std::string& alertName,
                                    const std::string& actionName);

    static bool dismissAlert(logic::civilization::Civilization& civ,
                             const std::string& alertName);

    static bool wantsToSignDeclarationOfFriendshipDefault(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv);
};

} // namespace unciv::logic::automation::civilization
