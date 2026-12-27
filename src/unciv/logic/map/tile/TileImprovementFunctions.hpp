#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::tile {

/**
 * Reason why a [models::ruleset::tile::TileImprovement] cannot be built by a given civilization.
 * Each entry knows how to detect whether it applies; see [ImprovementBuildingProblemUtil::isRelevant].
 *
 * Mirrors `com.unciv.logic.map.tile.ImprovementBuildingProblem` 1:1.
 * Declaration order matches upstream `ImprovementBuildingProblem.entries`.
 */
enum class ImprovementBuildingProblem {
    Replaced = 0,
    WrongCiv = 1,
    MissingTech = 2,
    Unbuildable = 3,
    ConditionallyUnbuildable = 4,
    /** Currently never reported - [OutsideBorders] covers it. */
    NotJustOutsideBorders = 5,
    OutsideBorders = 6,
    UnmetConditional = 7,
    Obsolete = 8,
    MissingResources = 9,
    /** Catch-all for tile-level checks in [TileImprovementFunctions::canImprovementBeBuiltHere]. */
    Other = 10
};

inline constexpr std::size_t IMPROVEMENT_BUILDING_PROBLEM_COUNT = 11;

/** Static metadata describing an [ImprovementBuildingProblem] enumerator. */
struct ImprovementBuildingProblemMetadata {
    ImprovementBuildingProblem problem;
    /** Canonical Kotlin enum constant name (e.g. `"MissingTech"`, `"OutsideBorders"`). */
    std::string name;
    /** `true` if this cannot change in the future of this game. */
    bool permanent;
    /** `true` if the ImprovementPicker should report this problem. */
    bool reportable;
};

/**
 * Companion utilities, property accessors, relevance checks, and JSON serialization helpers
 * mirroring `com.unciv.logic.map.tile.ImprovementBuildingProblem` 1:1.
 */
class ImprovementBuildingProblemUtil {
public:
    /** All entries in canonical declaration order (`ImprovementBuildingProblem.entries`). */
    static const std::array<ImprovementBuildingProblem, IMPROVEMENT_BUILDING_PROBLEM_COUNT>&
    entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<ImprovementBuildingProblem, IMPROVEMENT_BUILDING_PROBLEM_COUNT>&
    values();

    /** Returns static metadata for [problem]. */
    static const ImprovementBuildingProblemMetadata& metadata(ImprovementBuildingProblem problem);

    /** Canonical English enum constant name. */
    static const std::string& name(ImprovementBuildingProblem problem);

    /** Zero-based declaration ordinal matching Kotlin's `Enum.ordinal`. */
    static int ordinal(ImprovementBuildingProblem problem);

    /** Mirrors `ImprovementBuildingProblem.permanent`. */
    static bool permanent(ImprovementBuildingProblem problem);
    static bool isPermanent(ImprovementBuildingProblem problem) { return permanent(problem); }

    /** Mirrors `ImprovementBuildingProblem.reportable`. */
    static bool reportable(ImprovementBuildingProblem problem);
    static bool isReportable(ImprovementBuildingProblem problem) { return reportable(problem); }

    /**
     * Evaluates whether [problem] prevents building [improvement] in [gameContext], on [tile] if given.
     * Without a civ in [gameContext], only [ImprovementBuildingProblem::WrongCiv] applies.
     * Mirrors `@Readonly abstract fun isRelevant(improvement, gameContext, tile = null): Boolean`.
     */
    static bool isRelevant(ImprovementBuildingProblem problem,
                           const models::ruleset::tile::TileImprovement& improvement,
                           const models::ruleset::unique::GameContext& gameContext,
                           const Tile* tile = nullptr);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static ImprovementBuildingProblem valueOf(std::string_view problemName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<ImprovementBuildingProblem> safeValueOf(std::string_view problemName);

    /** Returns `true` iff [problemName] matches a canonical [ImprovementBuildingProblem] name. */
    static bool isValid(std::string_view problemName);

    /** Ordered set of all canonical [ImprovementBuildingProblem] names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(ImprovementBuildingProblem problem);
    static ImprovementBuildingProblem fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::map::tile` for ergonomic ADL access.
const ImprovementBuildingProblemMetadata& improvementBuildingProblemMetadata(
    ImprovementBuildingProblem problem);
const std::string& improvementBuildingProblemName(ImprovementBuildingProblem problem);
bool improvementBuildingProblemIsPermanent(ImprovementBuildingProblem problem);
bool improvementBuildingProblemIsReportable(ImprovementBuildingProblem problem);
bool improvementBuildingProblemIsRelevant(
    ImprovementBuildingProblem problem,
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const Tile* tile = nullptr);
ImprovementBuildingProblem improvementBuildingProblemValueOf(std::string_view problemName);
std::optional<ImprovementBuildingProblem> improvementBuildingProblemSafeValueOf(
    std::string_view problemName);

std::ostream& operator<<(std::ostream& os, ImprovementBuildingProblem problem);

// nlohmann::json ADL serialization hooks for ImprovementBuildingProblem.
void to_json(nlohmann::json& j, ImprovementBuildingProblem problem);
void from_json(const nlohmann::json& j, ImprovementBuildingProblem& problem);

/**
 * Tile-scoped improvement buildability evaluation, placement, removal, unique activation,
 * and `CreatesOneImprovement` marker management.
 *
 * Mirrors `com.unciv.logic.map.tile.TileImprovementFunctions` 1:1.
 */
class TileImprovementFunctions {
public:
    Tile& tile;

    explicit TileImprovementFunctions(Tile& tileRef) noexcept : tile(tileRef) {}
    TileImprovementFunctions(const TileImprovementFunctions& other) noexcept : tile(other.tile) {}
    TileImprovementFunctions& operator=(const TileImprovementFunctions&) = delete;
    TileImprovementFunctions(TileImprovementFunctions&& other) noexcept : tile(other.tile) {}
    TileImprovementFunctions& operator=(TileImprovementFunctions&&) = delete;
    ~TileImprovementFunctions() = default;

    /**
     * Returns `true` if [improvement] can be built on [tile] in [gameContext].
     * Mirrors `@Readonly fun canBuildImprovement(improvement, gameContext): Boolean`.
     */
    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                             const models::ruleset::unique::GameContext& gameContext) const;

    /**
     * Generates all reasons that prevent building [improvement] on [tile] in [gameContext].
     * If the returned vector is empty, the improvement can be built immediately.
     * Mirrors `@Readonly fun getImprovementBuildingProblems(improvement, gameContext)`.
     */
    std::vector<ImprovementBuildingProblem> getImprovementBuildingProblems(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::unique::GameContext& gameContext) const;

    /**
     * Checks tile-level buildability of [improvement] without checking civ-level tech requirements.
     * Doubles as a validation check for the map editor and [TileNormalizer].
     * Mirrors `@Readonly internal fun canImprovementBeBuiltHere(...)`.
     */
    bool canImprovementBeBuiltHere(
        const models::ruleset::tile::TileImprovement& improvement,
        bool resourceIsVisible,
        const std::vector<const models::ruleset::tile::TileImprovement*>* knownFeatureRemovals =
            nullptr,
        const std::optional<models::ruleset::unique::GameContext>& gameContext = std::nullopt,
        bool isNormalizeCheck = false) const;

    /** Convenience overload defaulting `resourceIsVisible = tile.resource.has_value()`. */
    bool canImprovementBeBuiltHere(
        const models::ruleset::tile::TileImprovement& improvement) const;

    /** Convenience overload defaulting `resourceIsVisible = tile.resource.has_value()` with explicit [gameContext]. */
    bool canImprovementBeBuiltHere(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::unique::GameContext& gameContext,
        bool isNormalizeCheck = false) const;

    /**
     * Helper for the "build mines on non-hill resources" branch of [canImprovementBeBuiltHere]:
     * verifies not to allow land improvements on water and vice versa.
     * Mirrors `@Readonly @VisibleForTesting fun extendedDomainCheck(improvement)`.
     */
    bool extendedDomainCheck(const models::ruleset::tile::TileImprovement& improvement) const;

    /**
     * Sets or applies an improvement by name (looked up in `tile.ruleset->tileImprovements`).
     * Pass `civToActivateBroaderEffects = nullptr` when simulating improvement effects.
     */
    void setImprovement(
        std::string_view improvementName,
        civilization::Civilization* civToActivateBroaderEffects = nullptr,
        mapunit::MapUnit* unit = nullptr);

    /**
     * Sets or clears the tile's improvement, handling removals, roads, repairs,
     * feature removal (`RemovesFeaturesIfBuilt`), visibility updates, triggered uniques,
     * and city stat/population updates.
     */
    void setImprovement(
        const models::ruleset::tile::TileImprovement* improvement,
        civilization::Civilization* civToActivateBroaderEffects = nullptr,
        mapunit::MapUnit* unit = nullptr);

    void setImprovement(
        const models::ruleset::tile::TileImprovement& improvement,
        civilization::Civilization* civToActivateBroaderEffects = nullptr,
        mapunit::MapUnit* unit = nullptr);

    void setImprovement(
        std::nullptr_t,
        civilization::Civilization* civToActivateBroaderEffects = nullptr,
        mapunit::MapUnit* unit = nullptr);

    /**
     * Marks [tile] as the target tile for a building with a `UniqueType::CreatesOneImprovement` unique.
     * Mirrors `fun markForCreatesOneImprovement(improvement: String)`.
     */
    void markForCreatesOneImprovement(const std::string& improvement);

    /**
     * Un-marks [tile] as a target tile for a building with a `UniqueType::CreatesOneImprovement` unique.
     * @param removeConstruction Whether to also remove the matching queued building from the owning city.
     * Mirrors `fun removeCreatesOneImprovementMarker(removeConstruction: Boolean = true)`.
     */
    void removeCreatesOneImprovementMarker(bool removeConstruction = true);

private:
    bool canBeBuiltOnUnbuildableTerrain(
        const models::ruleset::tile::TileImprovement& improvement,
        bool resourceIsVisible,
        const std::vector<const models::ruleset::tile::TileImprovement*>* knownFeatureRemovals,
        const models::ruleset::unique::GameContext& gameContext) const;

    void triggerImprovementUniques(const models::ruleset::tile::TileImprovement& improvement,
                                   civilization::Civilization& civ,
                                   mapunit::MapUnit* unit = nullptr);

    void activateRemovalImprovement(std::string_view improvementName,
                                    civilization::Civilization* civToActivateBroaderEffects);

    void tryProvideProductionToClosestCity(const std::string& removedTerrainFeature,
                                           civilization::Civilization& civ);
};

} // namespace unciv::logic::map::tile
