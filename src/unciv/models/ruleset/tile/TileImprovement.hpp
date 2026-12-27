#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tile {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byImprovementType`.
 */
struct TileImprovementSubCategory {
    int sortGroup = 0;
    std::string label = "Tile Improvements";

    bool operator==(const TileImprovementSubCategory& other) const = default;
    bool operator!=(const TileImprovementSubCategory& other) const { return !(*this == other); }
};

/**
 * Tile improvement definition loaded from `TileImprovements.json` (Farms, Mines, Roads,
 * Great Person improvements, and worker removal/repair actions).
 *
 * Mirrors `com.unciv.models.ruleset.tile.TileImprovement : RulesetStatsObject()` 1:1.
 */
class TileImprovement : public RulesetStatsObject {
public:
    /**
     * Optional runtime callbacks decoupling `TileImprovement` from complete higher-layer
     * definitions (`Ruleset`, `Civilization`, `MapUnit`, `BaseUnit`, `GameInfo`,
     * `ImprovementDescriptions`).
     *
     * Callbacks overlapping with `Terrain::RuntimeHooks`, `IConstruction::RuntimeHooks`,
     * or `Conditionals::RuntimeHooks` automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `unit.getMatchingUniques(uniqueType, state, checkCivInfoUniques)`. */
        std::function<std::vector<const unique::Unique*>(
            const logic::map::mapunit::MapUnit&,
            unique::UniqueType,
            const unique::GameContext&,
            bool checkCivInfoUniques)>
            getUnitMatchingUniques;

        /** Mirrors `civInfo.gameInfo.speed.improvementBuildLengthModifier`. */
        std::function<float(const logic::civilization::Civilization&)>
            getCivImprovementBuildLengthModifier;

        /** Mirrors `ImprovementDescriptions.getDescription(this, ruleset)`. */
        std::function<std::string(const TileImprovement&, const Ruleset&)> getDescription;

        /** Mirrors `ImprovementDescriptions.getShortDescription(this)`. */
        std::function<std::string(const TileImprovement&)> getShortDescription;

        /** Mirrors `ImprovementDescriptions.getCivilopediaTextLines(this, ruleset)`. */
        std::function<std::vector<nlohmann::json>(const TileImprovement&, const Ruleset&)>
            getCivilopediaTextLines;

        /** Returns all tile resources in `ruleset.tileResources.values` in insertion order. */
        std::function<std::vector<const TileResource*>(const Ruleset&)> getRulesetTileResources;

        /** Mirrors `ruleset.terrains[terrainName]`. */
        std::function<const Terrain*(const Ruleset&, std::string_view terrainName)>
            getRulesetTerrain;

        /** Mirrors `ruleset.tileImprovements[improvementName]`. */
        std::function<const TileImprovement*(const Ruleset&, std::string_view improvementName)>
            getRulesetTileImprovement;

        /** Returns all base units in `ruleset.units.values` in insertion order. */
        std::function<std::vector<const unit::BaseUnit*>(const Ruleset&)> getRulesetUnits;

        /** Mirrors `baseUnit.getMatchingUniques(uniqueType, state)`. */
        std::function<std::vector<const unique::Unique*>(
            const unit::BaseUnit&,
            unique::UniqueType,
            const unique::GameContext&)>
            getBaseUnitMatchingUniques;

        /** Mirrors `baseUnit.hasUnique(uniqueType)`. */
        std::function<bool(const unit::BaseUnit&, unique::UniqueType)> baseUnitHasUnique;

        /** Mirrors `gameInfo.speed.modifier`. */
        std::function<float(const logic::GameInfo&)> getGameInfoSpeedModifier;
    };

    std::optional<std::string> replaces;
    std::vector<std::string> terrainsCanBeBuiltOn;
    std::optional<std::string> techRequired;
    std::optional<std::string> uniqueTo;
    std::optional<char> shortcutKey;
    /** Base turn cost. A cost of 0 means created instead of buildable; -1 means unbuildable by workers. */
    int turnsToBuild = -1;

    TileImprovement() = default;
    explicit TileImprovement(std::string nameValue);
    TileImprovement(const TileImprovement&) = default;
    TileImprovement& operator=(const TileImprovement&) = default;
    TileImprovement(TileImprovement&&) noexcept = default;
    TileImprovement& operator=(TileImprovement&&) noexcept = default;
    ~TileImprovement() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Improvement`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun legacyRequiredTechs()`. */
    std::vector<std::string> legacyRequiredTechs() const override;

    /** Mirrors `fun getTurnsToBuild(civInfo: Civilization, unit: MapUnit): Int`. */
    int getTurnsToBuild(const logic::civilization::Civilization& civInfo,
                        const logic::map::mapunit::MapUnit& unit) const;

    /** Mirrors `fun getDescription(ruleset: Ruleset): String`. */
    std::string getDescription(const Ruleset& ruleset) const;

    /** Mirrors upstream `fun getShortDecription()` (spelling preserved 1:1). */
    std::string getShortDecription() const;

    /** Clean spelling alias forwarding to `getShortDecription()`. */
    std::string getShortDescription() const { return getShortDecription(); }

    /** Mirrors `fun isGreatImprovement() = hasUnique(UniqueType.GreatImprovement)`. */
    bool isGreatImprovement() const;

    /** Mirrors `fun isRoad() = RoadStatus.entries.any { it != RoadStatus.None && it.name == this.name }`. */
    bool isRoad() const;

    /** Lazily cached `hasUnique(UniqueType.ImprovementMaintenance, GameContext.IgnoreConditionals)`. */
    bool hasMaintenanceUnique() const;

    /** Lazily cached `hasUnique(UniqueType.ImprovementAllMaintenance, GameContext.IgnoreConditionals)`. */
    bool hasAllMaintenanceUnique() const;

    /** Mirrors `val hasAnyMaintenanceUnique: Boolean get() = hasMaintenanceUnique || hasAllMaintenanceUnique`. */
    bool hasAnyMaintenanceUnique() const;

    /** Clears base unique caches along with maintenance unique caches. */
    void invalidateUniqueCaches() const noexcept override;

    /** Mirrors `fun isAncientRuinsEquivalent(state: GameContext? = GameContext.IgnoreConditionals)`. */
    bool isAncientRuinsEquivalent() const;
    bool isAncientRuinsEquivalent(const unique::GameContext& state) const;
    bool isAncientRuinsEquivalent(const unique::GameContext* state) const;

    /** Mirrors `fun isBarbarianCampEquivalent(state: GameContext? = GameContext.IgnoreConditionals)`. */
    bool isBarbarianCampEquivalent() const;
    bool isBarbarianCampEquivalent(const unique::GameContext& state) const;
    bool isBarbarianCampEquivalent(const unique::GameContext* state) const;

    /** Mirrors `fun canBeBuiltOn(terrain: String): Boolean = terrain in terrainsCanBeBuiltOn`. */
    bool canBeBuiltOn(std::string_view terrain) const;

    /** Mirrors `fun canBeBuiltOn(terrain: Terrain): Boolean = terrainsCanBeBuiltOn.any { terrain.matchesFilter(it) }`. */
    bool canBeBuiltOn(const Terrain& terrain) const;

    /**
     * Checks whether this improvement is allowed on a terrain feature without removing it.
     * Mirrors `fun isAllowedOnFeature(terrain: Terrain): Boolean`.
     */
    bool isAllowedOnFeature(const Terrain& terrain) const;

    /**
     * Implements `UniqueParameterType.ImprovementFilter`.
     * Mirrors `fun matchesFilter(filter: String, tileState: GameContext? = null, multiFilter: Boolean = true): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* tileState = nullptr,
                       bool multiFilter = true) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& tileState,
                       bool multiFilter = true) const;

    /** Mirrors `private fun matchesSingleFilter(filter: String): Boolean`. */
    bool matchesSingleFilter(std::string_view filter) const;

    /** Mirrors `override fun makeLink() = "Improvement/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset): List<FormattedLine>`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byImprovementType(this)`. */
    TileImprovementSubCategory getSubCategory() const;
    TileImprovementSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byImprovementType(improvement)`. */
    static TileImprovementSubCategory byImprovementType(const TileImprovement& improvement);

    /** Mirrors `fun getConstructorUnits(ruleset: Ruleset): List<BaseUnit>`. */
    std::vector<const unit::BaseUnit*> getConstructorUnits(const Ruleset& ruleset) const;

    /** Mirrors `fun getStockpiledResourceRequirements(gameContext: GameContext): Counter<String>`. */
    Counter<std::string> getStockpiledResourceRequirements(
        const unique::GameContext& gameContext) const;

    /** Mirrors `fun getCreatingUnits(ruleset: Ruleset): List<BaseUnit>`. */
    std::vector<const unit::BaseUnit*> getCreatingUnits(const Ruleset& ruleset) const;

    TileImprovement clone() const;

    using stats::NamedStats::equals;
    bool equals(const TileImprovement& other) const;
    bool operator==(const TileImprovement& other) const { return equals(other); }
    bool operator!=(const TileImprovement& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static TileImprovement fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct LazyCache {
        mutable std::optional<bool> hasMaintenanceUnique;
        mutable std::optional<bool> hasAllMaintenanceUnique;

        LazyCache() = default;
        LazyCache(const LazyCache&) noexcept {}
        LazyCache& operator=(const LazyCache&) noexcept {
            clear();
            return *this;
        }
        LazyCache(LazyCache&& other) noexcept { other.clear(); }
        LazyCache& operator=(LazyCache&& other) noexcept {
            clear();
            other.clear();
            return *this;
        }

        void clear() const noexcept {
            hasMaintenanceUnique.reset();
            hasAllMaintenanceUnique.reset();
        }
    };

    LazyCache cache_;
};

// nlohmann::json ADL serialization hooks for TileImprovement.
void to_json(nlohmann::json& j, const TileImprovement& improvement);
void from_json(const nlohmann::json& j, TileImprovement& improvement);

} // namespace unciv::models::ruleset::tile
