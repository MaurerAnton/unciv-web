#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"

#include <optional>

namespace unciv::logic::automation::civilization {

/**
 * Evaluates strategic war plans for declaring war on, preparing war against, or joining
 * an ally in a war against another civilization.
 *
 * Mirrors `com.unciv.logic.automation.civilization.DeclareWarPlanEvaluator` 1:1.
 */
class DeclareWarPlanEvaluator {
public:
    DeclareWarPlanEvaluator() = delete;

    /**
     * How much motivation [civInfo] has to conduct a team war with [teamCiv] against [target].
     * Favors fighting stronger civilizations together.
     *
     * @return Motivation of the plan; if > 0 then the war can be proposed/declared.
     */
    static float evaluateTeamWarPlan(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& target,
        const logic::civilization::Civilization& teamCiv,
        std::optional<float> givenMotivation = std::nullopt);

    /**
     * How much motivation [civInfo] has to join [civToJoin] in their ongoing war against [target].
     * Favors protecting allies.
     *
     * @return Motivation of the plan; if > 0 then the war can be declared.
     */
    static float evaluateJoinWarPlan(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& target,
        const logic::civilization::Civilization& civToJoin,
        std::optional<float> givenMotivation = std::nullopt);

    /**
     * How much motivation [civInfo] has for [civToJoin] to join [civInfo] in its war against [target].
     *
     * @return Motivation of the plan; if >= 0 then their war offer can be accepted.
     */
    static float evaluateJoinOurWarPlan(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& target,
        const logic::civilization::Civilization& civToJoin,
        std::optional<float> givenMotivation = std::nullopt);

    /**
     * How much motivation [civInfo] has to declare war against [target] this turn,
     * either via a prepared war or a surprise war.
     *
     * @return Motivation of the plan; if > 0 then the war can be declared.
     */
    static float evaluateDeclareWarPlan(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& target,
        std::optional<float> givenMotivation = std::nullopt);

    /**
     * How much motivation [civInfo] has to start preparing for a war against [target].
     *
     * @return Motivation of the plan; if > 0 then war preparation can begin.
     */
    static float evaluateStartPreparingWarPlan(
        const logic::civilization::Civilization& civInfo,
        const logic::civilization::Civilization& target,
        std::optional<float> givenMotivation = std::nullopt);
};

} // namespace unciv::logic::automation::civilization
