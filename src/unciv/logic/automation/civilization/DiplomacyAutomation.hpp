#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"

#include <functional>
#include <string_view>

// Forward declaration for higher-layer view wrapper in its exact upstream namespace.
namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * Diplomatic AI automation for major civilizations: declarations of friendship, embassies,
 * open borders, research agreements, defensive pacts, war declarations, peace treaties,
 * calls for war aid, border-presence ultimatums, and EMA-opinion-based denunciations.
 *
 * Mirrors `com.unciv.logic.automation.civilization.DiplomacyAutomation` 1:1.
 */
class DiplomacyAutomation {
public:
    DiplomacyAutomation() = delete;

    /** Denounce if the AI's opinion of the other civ drops by this amount or more. */
    static constexpr float DENOUNCE_REQUIRED_OPINION_CHANGE_INITIAL = -65.0f;

    /** Adjusts the willingness to denounce friends and enemies. */
    static constexpr float DENOUNCE_REQUIRED_OPINION_CHANGE_BASE = 1.005f;

    /** Makes the AI less willing to denounce multiple civs at the same time. */
    static constexpr float CONCURRENT_DENOUNCEMENTS_REQUIRED_OPINION_CHANGE_BASE = 1.1f;

    /**
     * Optional runtime callbacks allowing higher-layer `unciv::view::CivView` overloads
     * to unwrap views without introducing a circular dependency from `logic::automation` to `view`.
     */
    struct RuntimeHooks {
        /** Mirrors `civView.getCiv()` for mutable operations. */
        std::function<logic::civilization::Civilization*(view::CivView&)> getCivViewCiv;

        /** Mirrors `civView.getCiv()` for read-only evaluations. */
        std::function<const logic::civilization::Civilization*(const view::CivView&)>
            getCivViewCivConst;
    };

    static void offerDeclarationOfFriendship(logic::civilization::Civilization& civInfo);
    static void offerDeclarationOfFriendship(view::CivView& civView);

    /**
     * Evaluates whether [civInfo] wants to sign a Declaration of Friendship with [otherCiv].
     * Preserves upstream method spelling `wantsToSignDeclarationOfFrienship`.
     */
    static bool wantsToSignDeclarationOfFrienship(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv);
    static bool wantsToSignDeclarationOfFrienship(
        const view::CivView& civView,
        const logic::civilization::Civilization& otherCiv);

    /** Clean spelling alias forwarding to [wantsToSignDeclarationOfFrienship]. */
    static bool wantsToSignDeclarationOfFriendship(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv) {
        return wantsToSignDeclarationOfFrienship(civInfo, otherCiv);
    }
    static bool wantsToSignDeclarationOfFriendship(
        const view::CivView& civView,
        const logic::civilization::Civilization& otherCiv) {
        return wantsToSignDeclarationOfFrienship(civView, otherCiv);
    }

    /** Try establishing an embassy in other civs' capitals. */
    static void offerToEstablishEmbassy(logic::civilization::Civilization& civInfo);
    static void offerToEstablishEmbassy(view::CivView& civView);

    static void offerOpenBorders(logic::civilization::Civilization& civInfo);
    static void offerOpenBorders(view::CivView& civView);

    /** Test if [otherCiv] wants to accept [civInfo]'s embassy in their capital. */
    static bool wantsToAcceptEmbassy(const logic::civilization::Civilization& civInfo,
                                     const logic::civilization::Civilization& otherCiv);
    static bool wantsToAcceptEmbassy(const view::CivView& civView,
                                     const logic::civilization::Civilization& otherCiv);

    static bool wantsToOpenBorders(const logic::civilization::Civilization& civInfo,
                                   const logic::civilization::Civilization& otherCiv);
    static bool wantsToOpenBorders(const view::CivView& civView,
                                   const logic::civilization::Civilization& otherCiv);

    static void offerResearchAgreement(logic::civilization::Civilization& civInfo);
    static void offerResearchAgreement(view::CivView& civView);

    static void offerDefensivePact(logic::civilization::Civilization& civInfo);
    static void offerDefensivePact(view::CivView& civView);

    static bool wantsToSignDefensivePact(const logic::civilization::Civilization& civInfo,
                                         const logic::civilization::Civilization& otherCiv);
    static bool wantsToSignDefensivePact(const view::CivView& civView,
                                         const logic::civilization::Civilization& otherCiv);

    static void declareWar(logic::civilization::Civilization& civInfo);
    static void declareWar(view::CivView& civView);

    static void offerPeaceTreaty(logic::civilization::Civilization& civInfo);
    static void offerPeaceTreaty(view::CivView& civView);

    static void askForHelp(logic::civilization::Civilization& civInfo);
    static void askForHelp(view::CivView& civView);

    /**
     * Checks if any civ has positioned large portions of its troops along our borders,
     * usually indicating an imminent attack.
     */
    static void checkMilitaryPresenceNearBorder(logic::civilization::Civilization& civInfo);
    static void checkMilitaryPresenceNearBorder(view::CivView& civView);

    /** Check if [civInfo] has become frustrated with other civs; if so, denounce them. */
    static void denounce(logic::civilization::Civilization& civInfo);
    static void denounce(view::CivView& civView);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr int MIN_UNITS_NEAR_BORDER_TO_ISSUE_DEMAND = 8;
    static constexpr int MIN_PERCENT_FORCE_VALUE_NEAR_BORDER_TO_ISSUE_DEMAND = 50; // minimum 1

    static bool areWeOfferingTrade(const logic::civilization::Civilization& civInfo,
                                   const logic::civilization::Civilization& otherCiv,
                                   std::string_view offerName);
};

} // namespace unciv::logic::automation::civilization
