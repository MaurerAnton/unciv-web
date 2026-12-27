#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

// Forward declaration for higher-layer view wrapper in its exact upstream namespace.
namespace unciv::view {
class ForeignCivView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * Evaluates a civilization's strategic motivation to declare war on or remain at war with
 * another civilization, weighing relative force, concurrent wars, defensive pacts, score,
 * production, city distance, diplomacy, wonders, allied conflicts, and attack paths.
 *
 * Mirrors `com.unciv.logic.automation.civilization.MotivationToAttackAutomation` 1:1.
 */
class MotivationToAttackAutomation {
public:
    MotivationToAttackAutomation() = delete;

    /**
     * Optional runtime callbacks allowing higher-layer `unciv::view::ForeignCivView` overloads
     * to unwrap views without introducing a circular dependency from `logic::automation` to `view`.
     */
    struct RuntimeHooks {
        /** Mirrors `targetCivView.getCiv()`. */
        std::function<const logic::civilization::Civilization*(const view::ForeignCivView&)>
            getForeignCivViewCiv;
    };

    /**
     * Returns the motivation of [civInfo] to attack [targetCiv], potentially short-circuiting
     * before expensive attack-path evaluation if the score so far is already strictly lower than
     * [atLeast]. Values below [atLeast] should therefore not be used for relative comparisons.
     *
     * Mirrors `MotivationToAttackAutomation.hasAtLeastMotivationToAttack`.
     */
    static float hasAtLeastMotivationToAttack(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& targetCiv,
        float atLeast);

    /** View overload forwarding via `RuntimeHooks::getForeignCivViewCiv`. */
    static float hasAtLeastMotivationToAttack(
        const logic::civilization::Civilization& civInfo,
        const view::ForeignCivView& targetCivView,
        float atLeast);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static float calculateCombatStrengthWithProtectors(
        const logic::civilization::Civilization& otherCiv,
        float baseForce,
        const logic::civilization::Civilization& civInfo);

    static float calculateSelfCombatStrength(
        const logic::civilization::Civilization& civInfo,
        float baseForce);

    static std::vector<std::pair<std::string, float>> getWonderBasedMotivations(
        const logic::civilization::Civilization& otherCiv);

    /** If they are at war with our allies, then we should join in. */
    static float getAlliedWarMotivation(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv);

    static float getRelationshipModifier(
        const logic::civilization::diplomacy::DiplomacyManager& diplomacyManager);

    static float getProductionRatioModifier(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv);

    static float getScoreRatioModifier(
        const logic::civilization::Civilization& otherCiv,
        const logic::civilization::Civilization& civInfo);

    static float getDefensivePactAlliesScore(
        const logic::civilization::Civilization& otherCiv,
        const logic::civilization::Civilization& civInfo,
        float baseForce,
        float ourCombatStrength);

    static float getCombatStrengthModifier(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& targetCiv,
        float ourCombatStrength,
        float theirCombatStrength);

    static bool hasNoUnitsThatCanAttackCityWithoutDying(
        const logic::civilization::Civilization& civInfo,
        logic::city::City& theirCity);

    /**
     * Checks the routes of attack against [otherCiv] using [targetCitiesWithOurCity].
     *
     * The more routes of attack and shorter the path, the higher the motivation returned.
     * Sea attack routes are less valuable.
     *
     * @return The motivation ranging from -50 / -30 to around +10.
     */
    static float getAttackPathsModifier(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& otherCiv,
        const std::vector<std::pair<logic::city::City*, logic::city::City*>>&
            targetCitiesWithOurCity);
};

} // namespace unciv::logic::automation::civilization
