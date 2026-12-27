#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <vector>

namespace unciv::logic::civilization::managers {

/**
 * Civilization-level improvement buildability checks delegating to `ImprovementBuildingProblem`.
 *
 * Mirrors `com.unciv.logic.civilization.managers.ImprovementFunctions` 1:1.
 */
class ImprovementFunctions {
public:
    ImprovementFunctions() = delete;

    /**
     * Generates all reasons that prevent building given [improvement].
     * If the returned list is empty, the improvement can be built immediately.
     *
     * Mirrors `@Readonly fun getImprovementBuildingProblems(improvement, gameContext, tile = null)`.
     */
    static std::vector<map::tile::ImprovementBuildingProblem> getImprovementBuildingProblems(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::unique::GameContext& gameContext,
        const map::tile::Tile* tile = nullptr);

    /** Convenience overload accepting a non-null [tile] reference. */
    static std::vector<map::tile::ImprovementBuildingProblem> getImprovementBuildingProblems(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::unique::GameContext& gameContext,
        const map::tile::Tile& tile);

    /**
     * Returns `true` if nothing prevents building [improvement] - stops at the first problem found.
     *
     * Mirrors `@Readonly fun canBuildImprovement(improvement, gameContext, tile = null)`.
     */
    static bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                                    const models::ruleset::unique::GameContext& gameContext,
                                    const map::tile::Tile* tile = nullptr);

    /** Convenience overload accepting a non-null [tile] reference. */
    static bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                                    const models::ruleset::unique::GameContext& gameContext,
                                    const map::tile::Tile& tile);
};

} // namespace unciv::logic::civilization::managers
