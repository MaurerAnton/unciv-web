#pragma once

#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include <limits>

namespace unciv::logic::civilization::diplomacy {

/**
 * Per-turn update processor for [DiplomacyManager]: advances active trade durations,
 * cancels untenable resource trades, refreshes open borders, decays/accumulates diplomatic
 * modifiers, ticks diplomacy flags (Research Agreements, Defensive Pacts, gifted military
 * units, demand promises, protected-minor memories), updates city-state influence and
 * afraid notifications, and updates EMA smoothed opinion.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DiplomacyTurnManager` 1:1.
 */
class DiplomacyTurnManager {
public:
    /**
     * Uses Quick speed as baseline for turn-based adjustment of diplomatic modifiers.
     * Values set in [nextTurnDiplomaticModifiers] apply 1:1 to Quick speed.
     */
    static constexpr float SPEED_ADJUSTMENT_NORMALIZATION_FACTOR = 0.67f;

    /** Executes all per-turn diplomacy updates on [diplomacyManager]. Mirrors `DiplomacyManager.nextTurn()`. */
    static void nextTurn(DiplomacyManager& diplomacyManager);

private:
    static void removeUntenableTrades(DiplomacyManager& dm);
    static void remakePeaceTreaty(DiplomacyManager& dm, int durationLeft);
    static void nextTurnCityStateInfluence(DiplomacyManager& dm);
    static float getCityStateInfluenceRecovery(const DiplomacyManager& dm);
    static void nextTurnFlags(DiplomacyManager& dm);
    static void scienceFromResearchAgreement(DiplomacyManager& dm);
    static void nextTurnTrades(DiplomacyManager& dm);
    static void nextTurnDiplomaticModifiers(DiplomacyManager& dm);

    /** @param amount Always positive; moves [modifier] toward zero by a speed-adjusted step. */
    static void revertToZero(DiplomacyManager& dm, DiplomaticModifiers modifier, float amount);

    /**
     * @param amount Should always be positive.
     * @param maxAmount Modifier value will not increase beyond this value.
     */
    static void accumulateToAtMost(DiplomacyManager& dm,
                                   DiplomaticModifiers modifier,
                                   float amount,
                                   float maxAmount = std::numeric_limits<float>::max());
};

} // namespace unciv::logic::civilization::diplomacy
