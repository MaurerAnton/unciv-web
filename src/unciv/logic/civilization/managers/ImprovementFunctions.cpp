#include "unciv/logic/civilization/managers/ImprovementFunctions.hpp"

#include "unciv/logic/map/tile/Tile.hpp"

namespace unciv::logic::civilization::managers {

std::vector<map::tile::ImprovementBuildingProblem>
ImprovementFunctions::getImprovementBuildingProblems(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const map::tile::Tile* tile) {
    std::vector<map::tile::ImprovementBuildingProblem> problems;
    for (const map::tile::ImprovementBuildingProblem problem :
         map::tile::ImprovementBuildingProblemUtil::entries()) {
        if (map::tile::ImprovementBuildingProblemUtil::isRelevant(
                problem, improvement, gameContext, tile)) {
            problems.push_back(problem);
        }
    }
    return problems;
}

std::vector<map::tile::ImprovementBuildingProblem>
ImprovementFunctions::getImprovementBuildingProblems(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const map::tile::Tile& tile) {
    return getImprovementBuildingProblems(improvement, gameContext, &tile);
}

bool ImprovementFunctions::canBuildImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const map::tile::Tile* tile) {
    for (const map::tile::ImprovementBuildingProblem problem :
         map::tile::ImprovementBuildingProblemUtil::entries()) {
        if (map::tile::ImprovementBuildingProblemUtil::isRelevant(
                problem, improvement, gameContext, tile)) {
            return false;
        }
    }
    return true;
}

bool ImprovementFunctions::canBuildImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const map::tile::Tile& tile) {
    return canBuildImprovement(improvement, gameContext, &tile);
}

} // namespace unciv::logic::civilization::managers
