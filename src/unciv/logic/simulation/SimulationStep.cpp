#include "unciv/logic/simulation/SimulationStep.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"

#include <cmath>

namespace unciv::logic::simulation {

SimulationStep::SimulationStep(const GameInfo& gameInfo, const std::vector<int>& statTurns)
    : turns(gameInfo.turns),
      victoryType(gameInfo.getCurrentPlayerCivilization().victoryManager.getVictoryTypeAchieved()),
      winner(std::nullopt),
      currentPlayer(gameInfo.currentPlayer) {
    for (const auto& civ : gameInfo.civilizations) {
        if (civ && !civ->isSpectator && civ->isMajorCiv) {
            civilizationNames_.push_back(civ->civID);
        }
    }

    for (const auto& civ : civilizationNames_) {
        for (int turn : statTurns) {
            turnStatsPop[civ][turn] = MutableInt(-1);
            turnStatsProd[civ][turn] = MutableInt(-1);
            turnStatsCities[civ][turn] = MutableInt(-1);
        }
        // End-of-game sentinel turn (-1).
        turnStatsPop[civ][-1] = MutableInt(-1);
        turnStatsProd[civ][-1] = MutableInt(-1);
        turnStatsCities[civ][-1] = MutableInt(-1);
    }
}

void SimulationStep::saveTurnStats(const GameInfo& gameInfo) {
    victoryType = gameInfo.getCurrentPlayerCivilization().victoryManager.getVictoryTypeAchieved();
    const int turn = victoryType.has_value() ? -1 : gameInfo.turns;

    for (const auto& civ : gameInfo.civilizations) {
        if (!civ || civ->isSpectator || !civ->isMajorCiv) {
            continue;
        }
        int popSum = 0;
        int prodSum = 0;
        for (const auto& city : civ->cities) {
            if (!city) continue;
            popSum += city->population.population;
            prodSum += static_cast<int>(std::lround(city->cityStats.currentCityStats.production));
        }
        const int cityCnt = static_cast<int>(civ->cities.size());

        turnStatsPop[civ->civID][turn].set(popSum);
        turnStatsProd[civ->civID][turn].set(prodSum);
        turnStatsCities[civ->civID][turn].set(cityCnt);
    }
}

void SimulationStep::update(const GameInfo& gameInfo) {
    turns = gameInfo.turns;
    victoryType = gameInfo.getCurrentPlayerCivilization().victoryManager.getVictoryTypeAchieved();
    currentPlayer = gameInfo.currentPlayer;
}

} // namespace unciv::logic::simulation
