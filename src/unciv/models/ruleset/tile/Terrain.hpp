#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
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
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tile {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byTerrainType`.
 */
struct TerrainSubCategory {
    int sortGroup = 0;
    std::string label = "Land";

    bool operator==(const TerrainSubCategory& other) const = default;
    bool operator!=(const TerrainSubCategory& other) const { return !(*this == other); }
};

/**
 * Terrain definition loaded from `Terrains.json` (base land/water terrains, terrain features,
 * and Natural Wonders).
 *
 * Mirrors `com.unciv.models.ruleset.tile.Terrain : RulesetStatsObject()` 1:1.
 */
class Terrain : public RulesetStatsObject {
public:
    /**
     * Optional runtime callbacks decoupling `Terrain` from complete higher-layer definitions
     * (`Ruleset`, `Building`, `BaseUnit`, `Belief`, `FormattedLine`).
     */
    struct RuntimeHooks {
        /** Returns all terrains in `ruleset.terrains.values` in insertion order. */
        std::function<std::vector<const Terrain*>(const Ruleset&)> getRulesetTerrains;

        /** Mirrors `ruleset.terrains[terrainName]`. */
        std::function<const Terrain*(const Ruleset&, std::string_view terrainName)>
            getRulesetTerrain;

        /** Returns all tile improvements in `ruleset.tileImprovements.values` in insertion order. */
        std::function<std::vector<const TileImprovement*>(const Ruleset&)>
            getRulesetTileImprovements;

        /** Returns all tile resources in `ruleset.tileResources.values` in insertion order. */
        std::function<std::vector<const TileResource*>(const Ruleset&)> getRulesetTileResources;

        /** Mirrors `ruleset.buildings.values.asSequence() + ruleset.units.values.asSequence()`. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset&)>
            getRulesetBuildingsAndUnits;

        /** Mirrors `Belief.getCivilopediaTextMatching(name, ruleset, withSeeAlso)`. */
        std::function<std::vector<nlohmann::json>(std::string_view name,
                                                  const Ruleset& ruleset,
                                                  bool withSeeAlso)>
            getBeliefCivilopediaTextMatching;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;
    };

    /** Classification (`Land`, `Water`, `TerrainFeature`, `NaturalWonder`). */
    TerrainType type = TerrainType::Land;

    /** For terrain features - indicates the stats of this terrain override those of all previous layers. */
    bool overrideStats = false;

    /** If true, nothing can be built here - not even resource improvements. */
    bool unbuildable = false;

    /** For terrain features: names of terrains this feature can occur on. */
    std::vector<std::string> occursOn;

    /**
     * Used by Natural Wonders: the baseTerrain on top of which the Natural Wonder is placed.
     * Omitting it means the Natural Wonder is placed on whatever baseTerrain the Tile already had
     * (limited by `occursOn`).
     */
    std::optional<std::string> turnsInto;

    /** Natural Wonder weight: probability to be picked. */
    int weight = 10;

    /** RGB color of base terrain (`[r, g, b]` in 0..255). */
    std::optional<std::vector<int>> RGB;

    int movementCost = 1;
    float defenceBonus = 0.0f;
    bool impassable = false;

    /** Transient per-turn damage computed by `setTransients()` (`@Transient var damagePerTurn = 0`). */
    int damagePerTurn = 0;

    Terrain() = default;
    explicit Terrain(std::string nameValue);
    Terrain(const Terrain&) = default;
    Terrain& operator=(const Terrain&) = default;
    Terrain(Terrain&&) noexcept = default;
    Terrain& operator=(Terrain&&) noexcept = default;
    ~Terrain() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Terrain`. */
    unique::UniqueTarget getUniqueTarget() const override;

    // Lazily cached terrain classification queries mirroring `by lazy` properties in Terrain.kt.
    bool isRough() const;
    bool isMountain() const;
    bool isHill() const;
    bool isFreshwater() const;
    bool isCoast() const;
    bool isOcean() const;
    bool isVegetation() const;
    bool isIce() const;

    /** Clears base unique caches along with all lazy classification and filter caches. */
    void invalidateUniqueCaches() const noexcept override;

    /**
     * Tests base terrains, features and natural wonders whether they should be treated as Land/Water.
     * Currently only used for Civilopedia display, as other code can test the tile itself.
     * Mirrors `fun displayAs(asType: TerrainType, ruleset: Ruleset): Boolean`.
     */
    bool displayAs(TerrainType asType, const Ruleset& ruleset) const;

    /**
     * Gets a new `gdx::Color` instance from the `RGB` property (or `Color::GOLD` when unset);
     * mutation (e.g. via `Color::lerp`) is allowed.
     */
    gdx::Color getColor() const;

    const std::optional<std::vector<int>>& getRGB() const { return RGB; }
    void setRGB(std::optional<std::vector<int>> rgbValue) { RGB = std::move(rgbValue); }

    /** Mirrors `override fun makeLink() = "Terrain/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset): List<FormattedLine>`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byTerrainType(type)`. */
    TerrainSubCategory getSubCategory() const;
    TerrainSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byTerrainType(type)`. */
    static TerrainSubCategory byTerrainType(TerrainType terrainType);

    /**
     * Evaluates terrain filter matching (with internal caching of pure `matchesSingleFilter` results).
     * Mirrors `fun matchesFilter(filter: String, state: GameContext? = null, multiFilter: Boolean = true): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr,
                       bool multiFilter = true) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state,
                       bool multiFilter = true) const;

    /**
     * Implements `UniqueParameterType.TerrainFilter`.
     * Mirrors `fun matchesSingleFilter(filter: String): Boolean`.
     */
    bool matchesSingleFilter(std::string_view filter) const;

    /** Mirrors `fun setTransients()`. */
    void setTransients();

    Terrain clone() const;

    using stats::NamedStats::equals;
    bool equals(const Terrain& other) const;
    bool operator==(const Terrain& other) const { return equals(other); }
    bool operator!=(const Terrain& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Terrain fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct LazyCache {
        mutable std::optional<bool> isRough;
        mutable std::optional<bool> isMountain;
        mutable std::optional<bool> isHill;
        mutable std::optional<bool> isFreshwater;
        mutable std::optional<bool> isCoast;
        mutable std::optional<bool> isOcean;
        mutable std::optional<bool> isVegetation;
        mutable std::optional<bool> isIce;
        mutable std::optional<std::unordered_map<std::string, bool>> cachedMatchesFilterResult;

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
            isRough.reset();
            isMountain.reset();
            isHill.reset();
            isFreshwater.reset();
            isCoast.reset();
            isOcean.reset();
            isVegetation.reset();
            isIce.reset();
            cachedMatchesFilterResult.reset();
        }
    };

    bool cachedMatchesSingleFilter(std::string_view filter) const;

    LazyCache cache_;
};

// nlohmann::json ADL serialization hooks for Terrain.
void to_json(nlohmann::json& j, const Terrain& terrain);
void from_json(const nlohmann::json& j, Terrain& terrain);

} // namespace unciv::models::ruleset::tile
