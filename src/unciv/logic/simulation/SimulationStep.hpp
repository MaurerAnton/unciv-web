#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/simulation/MutableInt.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::simulation {

/**
 * Captures the outcome and per-turn population, production, and city-count statistics
 * for a single headless AI simulation run.
 *
 * Mirrors `com.unciv.logic.simulation.SimulationStep` 1:1.
 */
class SimulationStep {
public:
    int turns = 0;
    std::optional<std::string> victoryType;
    std::optional<std::string> winner;
    std::string currentPlayer;

    /** Per-civilization, per-turn (or `-1` for end-of-game) statistics maps. */
    gdx::OrderedMap<std::string, gdx::OrderedMap<int, MutableInt>> turnStatsPop;
    gdx::OrderedMap<std::string, gdx::OrderedMap<int, MutableInt>> turnStatsProd;
    gdx::OrderedMap<std::string, gdx::OrderedMap<int, MutableInt>> turnStatsCities;

    explicit SimulationStep(const GameInfo& gameInfo, const std::vector<int>& statTurns = {});

    void saveTurnStats(const GameInfo& gameInfo);
    void update(const GameInfo& gameInfo);

private:
    std::vector<std::string> civilizationNames_;
};

} // namespace unciv::logic::simulation
