#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tile {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byResourceType`.
 */
struct TileResourceSubCategory {
    int sortGroup = 2;
    std::string label = "Bonus resource";

    bool operator==(const TileResourceSubCategory& other) const = default;
    bool operator!=(const TileResourceSubCategory& other) const { return !(*this == other); }
};

/**
 * Tile resource definition loaded from `TileResources.json` (Bonus, Strategic, and Luxury).
 *
 * Mirrors `com.unciv.models.ruleset.tile.TileResource : RulesetStatsObject(), GameResource` 1:1.
 */
class TileResource : public RulesetStatsObject, public stats::GameResource {
public:
    /**
     * Strategic resource deposit sizing by resource richness setting.
     * Mirrors `TileResource.DepositAmount` (`defaultAmount` mirrors Kotlin `var default: Int = 2`
     * and serializes under JSON key `"default"`).
     */
    struct DepositAmount {
        int sparse = 1;
        int defaultAmount = 2;
        int abundant = 3;

        DepositAmount() = default;
        DepositAmount(int sparseVal, int defaultVal, int abundantVal)
            : sparse(sparseVal), defaultAmount(defaultVal), abundant(abundantVal) {}

        bool operator==(const DepositAmount& other) const = default;
        bool operator!=(const DepositAmount& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        void loadFromJson(const nlohmann::json& j);
        static DepositAmount fromJson(const nlohmann::json& j);
    };

    /**
     * Optional runtime callbacks decoupling `TileResource` from complete higher-layer
     * definitions (`Ruleset`, `Civilization`, `Tile`, `ResourceDescriptions`).
     *
     * Callbacks overlapping with `Conditionals::RuntimeHooks` or `Terrain::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Returns all tile improvements in `ruleset.tileImprovements.values` in insertion order. */
        std::function<std::vector<const TileImprovement*>(const Ruleset&)>
            getRulesetTileImprovements;

        /** Mirrors `civ.gameInfo.ruleset.tileImprovements[improvementName]`. */
        std::function<const TileImprovement*(const logic::civilization::Civilization&,
                                             std::string_view improvementName)>
            getCivRulesetTileImprovement;

        /** Mirrors `tile.improvementFunctions.canBuildImprovement(improvement, gameContext)`. */
        std::function<bool(const logic::map::tile::Tile&,
                           const TileImprovement&,
                           const unique::GameContext&)>
            canTileBuildImprovement;

        /** Mirrors `ResourceDescriptions.getCivilopediaTextLines(this, ruleset)`. */
        std::function<std::vector<nlohmann::json>(const TileResource&, const Ruleset&)>
            getCivilopediaTextLines;

        /** Mirrors `tile.lastTerrain.name`. */
        std::function<std::string(const logic::map::tile::Tile&)> getTileLastTerrainName;

        /** Mirrors `tile.allTerrains`. */
        std::function<std::vector<const Terrain*>(const logic::map::tile::Tile&)>
            getTileAllTerrains;

        /** Mirrors `tile.tileMap.continentsSortedBySize`. */
        std::function<std::vector<int>(const logic::map::tile::Tile&)>
            getTileMapContinentsSortedBySize;

        /** Mirrors `tile.getContinent()`. */
        std::function<int(const logic::map::tile::Tile&)> getTileContinent;

        /** Mirrors `tile.temperature`. */
        std::function<std::optional<double>(const logic::map::tile::Tile&)> getTileTemperature;

        /** Mirrors `tile.humidity`. */
        std::function<std::optional<double>(const logic::map::tile::Tile&)> getTileHumidity;
    };

    ResourceType resourceType = ResourceType::Bonus;
    std::vector<std::string> terrainsCanBeFoundOn;

    /**
     * Stats that this resource adds to a tile when a correct improvement has been constructed.
     * The `Stats` component of this resource on the other hand is always in effect.
     */
    std::optional<stats::Stats> improvementStats;

    /**
     * Name of the Technology needed to see and use this resource.
     * Note: Unciv cannot treat `UniqueType::OnlyAvailable` with tech-based conditionals
     * as equivalent for purposes such as description and map generation.
     */
    std::optional<std::string> revealedBy;

    /** Legacy "which improvement will unlock this resource". */
    std::optional<std::string> improvement;

    /** Defines which improvements will "unlock" this resource. */
    std::vector<std::string> improvedBy;

    DepositAmount majorDepositAmount;
    DepositAmount minorDepositAmount;

    TileResource() = default;
    explicit TileResource(std::string nameValue);
    TileResource(const TileResource&) = default;
    TileResource& operator=(const TileResource&) = default;
    TileResource(TileResource&&) noexcept = default;
    TileResource& operator=(TileResource&&) noexcept = default;
    ~TileResource() override = default;

    // INamed / GameResource overrides
    const std::string& getName() const override { return name; }
    stats::GameResource::Kind getKind() const override {
        return stats::GameResource::Kind::TileResource;
    }

    /** Lazily cached `hasUnique(UniqueType.CityResource, GameContext.IgnoreConditionals)`. */
    bool isCityWide() const;

    /** Lazily cached `hasUnique(UniqueType.Stockpiled, GameContext.IgnoreConditionals)`. */
    bool isStockpiled() const;

    /** Clears base unique caches along with `isCityWide`, `isStockpiled`, and `allImprovements` caches. */
    void invalidateUniqueCaches() const noexcept override;

    /**
     * Collects which improvements "unlock" this resource, caches and returns the set.
     * The cache is cleared after ruleset load and combine, via `setTransients`.
     * Throws `std::logic_error` if `setTransients(ruleset)` has not been called.
     */
    const gdx::OrderedSet<std::string>& getImprovements() const;

    /**
     * Clears the cache for `getImprovements` and saves the Ruleset the cache update will need.
     * Does not evaluate the cache immediately so tests can manipulate uniques after ruleset load.
     * Mirrors `fun setTransients(ruleset: Ruleset)`.
     */
    void setTransients(const Ruleset& ruleset);
    void setTransients(const Ruleset* ruleset);

    const Ruleset* getRuleset() const noexcept { return ruleset_; }

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Resource`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Resource/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byResourceType(resourceType)`. */
    TileResourceSubCategory getSubCategory() const;
    TileResourceSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byResourceType(type)`. */
    static TileResourceSubCategory byResourceType(ResourceType type);

    /** Mirrors `fun isImprovedBy(improvementName: String): Boolean`. */
    bool isImprovedBy(std::string_view improvementName) const;

    /** Mirrors `fun isImprovedBy(improvement: TileImprovement): Boolean`. */
    bool isImprovedBy(const TileImprovement& imp) const;

    /**
     * Returns of all the potential improvements in `getImprovements()`, the first this civ can
     * actually build on `tile`, if any.
     * Mirrors `fun getImprovingImprovement(tile: Tile, gameContext: GameContext): TileImprovement?`.
     */
    const TileImprovement* getImprovingImprovement(const logic::map::tile::Tile& tile,
                                                   const unique::GameContext& gameContext) const;

    /** Mirrors `fun matchesFilter(filter: String, state: GameContext? = null): Boolean`. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state) const;

    /** Mirrors `fun matchesSingleFilter(filter: String): Boolean`. */
    bool matchesSingleFilter(std::string_view filter) const;

    /** Mirrors `fun generatesNaturallyOn(tile: Tile): Boolean`. */
    bool generatesNaturallyOn(const logic::map::tile::Tile& tile) const;

    TileResource clone() const;

    using stats::NamedStats::equals;
    using stats::GameResource::equals;
    bool equals(const TileResource& other) const;
    bool operator==(const TileResource& other) const { return equals(other); }
    bool operator!=(const TileResource& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static TileResource fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct LazyCache {
        mutable std::optional<bool> isCityWide;
        mutable std::optional<bool> isStockpiled;
        mutable std::optional<gdx::OrderedSet<std::string>> allImprovements;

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
            isCityWide.reset();
            isStockpiled.reset();
            allImprovements.reset();
        }
    };

    LazyCache cache_;
    const Ruleset* ruleset_ = nullptr;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const TileResource::DepositAmount& amount);
void from_json(const nlohmann::json& j, TileResource::DepositAmount& amount);
void to_json(nlohmann::json& j, const TileResource& resource);
void from_json(const nlohmann::json& j, TileResource& resource);

} // namespace unciv::models::ruleset::tile
