#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

// Forward declarations for the model types used by the `by*` companion factories.
namespace unciv::models::ruleset {
class Ruleset;
class INonPerpetualConstruction;
class Policy;
enum class BeliefType;
namespace nation {
class Nation;
} // namespace nation
namespace tile {
enum class ResourceType;
enum class TerrainType;
class TileImprovement;
} // namespace tile
namespace tech {
class Era;
} // namespace tech
namespace unit {
enum class UnitMovementType;
class UnitNameGroup;
} // namespace unit
} // namespace unciv::models::ruleset

namespace unciv::ui::screens::civilopediascreen {

/**
 * Civilopedia sub-category descriptor: a sort group plus an optional label.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaSubCategory` (a sealed interface
 * implemented by `SimpleSubCategory`, `EraSubCategory` and `BeliefSubCategory`) 1:1, including
 * every companion factory.
 *
 * The concrete per-model sub-category structs (`NationSubCategory`, `TerrainSubCategory`,
 * `PolicySubCategory`, ...) already live next to their models; these factories produce this
 * unified descriptor for the Civilopedia screen.
 */
struct CivilopediaSubCategory {
    int sortGroup = 0;
    std::optional<std::string> label;

    bool operator==(const CivilopediaSubCategory& other) const = default;
    bool operator!=(const CivilopediaSubCategory& other) const { return !(*this == other); }

    /** Mirrors `SimpleSubCategory(sortGroup, label)` with a mandatory label. */
    static CivilopediaSubCategory of(int sortGroupValue, std::string labelValue) {
        CivilopediaSubCategory result;
        result.sortGroup = sortGroupValue;
        result.label = std::move(labelValue);
        return result;
    }

    /** Mirrors `SimpleSubCategory(sortGroup, label)` where the label may be absent. */
    static CivilopediaSubCategory ofOptional(int sortGroupValue,
                                             std::optional<std::string> labelValue) {
        CivilopediaSubCategory result;
        result.sortGroup = sortGroupValue;
        result.label = std::move(labelValue);
        return result;
    }

    // --- Companion constants mirroring `CivilopediaSubCategory.Companion` ---

    /** `private val tutorials = SimpleSubCategory(-1, "Tutorials")`. */
    static CivilopediaSubCategory tutorials();
    /** `private val greatPeople = SimpleSubCategory(1000, "Great People")`. */
    static CivilopediaSubCategory greatPeople();
    /** `private val religious = SimpleSubCategory(1001, "Religious")`. */
    static CivilopediaSubCategory religious();
    /** `private val other = SimpleSubCategory(2000, "Other")`. */
    static CivilopediaSubCategory other();
    /** `private val civilizations = SimpleSubCategory(0, "Civilizations")`. */
    static CivilopediaSubCategory civilizations();
    /** `private val cityStates = SimpleSubCategory(1, "City-States")`. */
    static CivilopediaSubCategory cityStates();
    /** `val internationalProject = SimpleSubCategory(999, BuildingType.InternationalProject.text)`. */
    static const CivilopediaSubCategory& internationalProject();
    /** `private val normalImprovements = SimpleSubCategory(0, "Tile Improvements")`. */
    static CivilopediaSubCategory normalImprovements();
    /** `private val greatImprovements = SimpleSubCategory(1, "Great Improvement")`. */
    static CivilopediaSubCategory greatImprovements();
    /** `private val actionImprovements = SimpleSubCategory(2, "Action")`. */
    static CivilopediaSubCategory actionImprovements();

    // --- Companion factories (faithful ports of `CivilopediaSubCategory.by*`) ---

    /** Mirrors `fun byBeliefType(type: BeliefType): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byBeliefType(models::ruleset::BeliefType type);

    /** Mirrors `fun byConstructionEra(ruleset: Ruleset, construction: INonPerpetualConstruction)`. */
    static CivilopediaSubCategory byConstructionEra(
        const models::ruleset::Ruleset& ruleset,
        const models::ruleset::INonPerpetualConstruction& construction);

    /** Mirrors `fun byEra(era: Era?): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byEra(const models::ruleset::tech::Era* era);

    /** Mirrors `fun byImprovementType(improvement: TileImprovement)`. */
    static CivilopediaSubCategory byImprovementType(
        const models::ruleset::tile::TileImprovement& improvement);

    /** Mirrors `fun byNationType(nation: Nation): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byNationType(const models::ruleset::nation::Nation& nation);

    /** Mirrors `fun byPolicyBranch(ruleset: Ruleset, policy: Policy)`. */
    static CivilopediaSubCategory byPolicyBranch(const models::ruleset::Ruleset& ruleset,
                                                 const models::ruleset::Policy& policy);

    /** Mirrors `fun byResourceType(type: ResourceType): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byResourceType(models::ruleset::tile::ResourceType type);

    /** Mirrors `fun byTerrainType(type: TerrainType): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byTerrainType(models::ruleset::tile::TerrainType type);

    /** Mirrors `fun byTutorialCategory(category: String?): CivilopediaSubCategory`. */
    static CivilopediaSubCategory byTutorialCategory(const std::optional<std::string>& category);

    /** Mirrors `fun byUnitMovementType(unitMovementType: UnitMovementType?, isDomain: Boolean)`. */
    static CivilopediaSubCategory byUnitMovementType(
        std::optional<models::ruleset::unit::UnitMovementType> unitMovementType,
        bool isDomain);

    /** Mirrors `fun byUnitTypes(ruleset: Ruleset, unitTypes: Collection<String>)`. */
    static CivilopediaSubCategory byUnitTypes(const models::ruleset::Ruleset& ruleset,
                                              const std::vector<std::string>& unitTypes);

    /** Mirrors `fun forUnitNameGroup(ruleset: Ruleset, group: UnitNameGroup)`. */
    static CivilopediaSubCategory forUnitNameGroup(
        const models::ruleset::Ruleset& ruleset,
        const models::ruleset::unit::UnitNameGroup& group);
};

} // namespace unciv::ui::screens::civilopediascreen
