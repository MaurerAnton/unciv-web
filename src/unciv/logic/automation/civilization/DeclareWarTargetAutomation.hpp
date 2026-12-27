#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"

#include <functional>
#include <utility>
#include <vector>

// Forward declaration for higher-layer view wrapper in its exact upstream namespace.
namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * Selects a war target civilization and executes the safest feasible war plan
 * (team war, joining an ally's ongoing war, direct war declaration, or silent war preparation).
 *
 * Mirrors `com.unciv.logic.automation.civilization.DeclareWarTargetAutomation` 1:1.
 */
class DeclareWarTargetAutomation {
public:
    DeclareWarTargetAutomation() = delete;

    /**
     * Optional runtime callbacks allowing higher-layer `unciv::view::CivView` overloads
     * to unwrap views without introducing a circular dependency from `logic::automation` to `view`.
     */
    struct RuntimeHooks {
        /** Mirrors `civView.getCiv()`. */
        std::function<logic::civilization::Civilization*(view::CivView&)> getCivViewCiv;
    };

    /**
     * Chooses a target civilization along with a plan of attack.
     * Does not guarantee an immediate war declaration or that war will ultimately be declared.
     *
     * Mirrors `DeclareWarTargetAutomation.chooseDeclareWarTarget`.
     */
    static void chooseDeclareWarTarget(
        logic::civilization::Civilization& civInfo,
        const std::vector<std::pair<logic::civilization::Civilization*, float>>&
            civAttackMotivations);

    /** View overload forwarding via `RuntimeHooks::getCivViewCiv`. */
    static void chooseDeclareWarTarget(
        view::CivView& civView,
        const std::vector<std::pair<logic::civilization::Civilization*, float>>&
            civAttackMotivations);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Determines a war plan against [target] and executes it if able. */
    static bool tryDeclareWarWithPlan(logic::civilization::Civilization& civInfo,
                                      logic::civilization::Civilization& target,
                                      float motivation);

    /** Invites a new ally to join a joint war against [target]. */
    static bool tryTeamWar(logic::civilization::Civilization& civInfo,
                           logic::civilization::Civilization& target,
                           float motivation);

    /** Joins an existing war on the side of an ally already fighting [target]. */
    static bool tryJoinWar(logic::civilization::Civilization& civInfo,
                           logic::civilization::Civilization& target,
                           float motivation);

    /** Declares war directly against [target] if motivation suffices. */
    static bool declareWar(logic::civilization::Civilization& civInfo,
                           logic::civilization::Civilization& target,
                           float motivation);

    /** Silently marks [target] for planned future invasion via negative `WaryOf`. */
    static bool prepareWar(logic::civilization::Civilization& civInfo,
                           logic::civilization::Civilization& target,
                           float motivation);
};

} // namespace unciv::logic::automation::civilization
