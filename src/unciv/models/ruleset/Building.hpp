#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/utils/EnumLookup.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.internationalProject`
 * and `CivilopediaSubCategory.byConstructionEra`.
 */
struct BuildingSubCategory {
    int sortGroup = 0;
    std::string label;

    bool operator==(const BuildingSubCategory& other) const = default;
    bool operator!=(const BuildingSubCategory& other) const { return !(*this == other); }
};

/**
 * Building, World Wonder, National Wonder, or International Project definition loaded from `Buildings.json`.
 *
 * Mirrors `com.unciv.models.ruleset.Building : RulesetStatsObject(), INonPerpetualConstruction` 1:1.
 */
class Building : public RulesetStatsObject, public virtual INonPerpetualConstruction {
public:
    /**
     * Indicates whether this is a regular building, a (world) wonder, a national wonder,
     * or an international project.
     *
     * Mirrors `Building.BuildingType(val text: String)` 1:1.
     */
    enum class BuildingType {
        Building,
        // Buildable once per game
        Wonder,
        // Buildable once per nation; acts like wonders for most cases
        NationalWonder,
        // Buildable once per game, can be contributed to by all nations
        InternationalProject
    };

    static constexpr std::size_t BUILDING_TYPE_COUNT = 4;

    /**
     * Snapshot of tile resource/improvement facts needed by `requiredNearbyImprovedResources`
     * checks in `Building::getRejectionReasons`.
     */
    struct TileNearbyResourceInfo {
        std::string resourceName;
        tile::ResourceType resourceType = tile::ResourceType::Bonus;
        bool hasUnpillagedImprovement = false;
        bool resourceImprovedByImprovement = false;
        bool isCityCenter = false;
        bool isGreatImprovement = false;
        const logic::civilization::Civilization* owner = nullptr;
    };

    /**
     * Optional runtime callbacks decoupling `Building` from higher-layer logic and UI types
     * (`GameInfo`, `Ruleset`, `Civilization`, `City`, `CityConstructions`, `Tile`,
     * `Technology`, `TileImprovement`, `InternationalProject`, `BuildingDescriptions`)
     * to keep header dependencies acyclic.
     *
     * Callbacks overlapping with `IConstruction::RuntimeHooks`, `IHasUniques::RuntimeHooks`,
     * `GameContext::RuntimeHooks`, `Conditionals::RuntimeHooks`, or `Unique::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        // Profiling
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        // GameInfo, Difficulty, Speed, InternationalProject
        std::function<const metadata::GameParameters*(const logic::GameInfo&)> getGameInfoParameters;
        std::function<bool(const logic::GameInfo&, const std::string& buildingName)>
            isWonderObsoleteInStartingEra;
        std::function<bool(const logic::GameInfo&, const INonPerpetualConstruction&)>
            isUnavailableBySettingsCached;
        std::function<std::optional<int>(const logic::GameInfo&, const std::string& projectName)>
            getInternationalProjectCost;
        std::function<bool(const logic::GameInfo&, const std::string& projectName)>
            isInternationalProjectCompletedAndClaimed;
        std::function<float(const logic::GameInfo&)> getGameInfoSpeedProductionCostModifier;
        std::function<float(const logic::GameInfo&)> getGameInfoAiWonderCostModifier;
        std::function<float(const logic::GameInfo&)> getGameInfoAiBuildingCostModifier;
        std::function<std::vector<const logic::city::City*>(const logic::GameInfo&)>
            getGameInfoCities;
        std::function<bool(const logic::GameInfo&, const std::string& resourceName)>
            gameInfoSpaceResourcesContains;

        // Civilization
        std::function<const logic::GameInfo*(const logic::civilization::Civilization&)>
            getCivGameInfo;
        std::function<unique::GameContext(const logic::civilization::Civilization&)> getCivState;
        std::function<int(const logic::civilization::Civilization&, const std::string& itemName)>
            getCivBuiltItemsWithIncreasingCost;
        std::function<int(const logic::civilization::Civilization&, const std::string& itemName)>
            getCivBoughtItemsWithIncreasingPrice;
        std::function<int(const logic::civilization::Civilization&,
                          const Building&,
                          const logic::city::City&,
                          const std::vector<std::string>& queue)>
            countCivConstructedObjects;
        std::function<std::vector<logic::city::City*>(const logic::civilization::Civilization&)>
            getCivCities;
        std::function<bool(const logic::civilization::Civilization&)> isCivCityState;
        std::function<bool(const logic::civilization::Civilization&)> isCivHuman;
        std::function<float(const logic::civilization::Civilization&)>
            getCivDifficultyBuildingCostModifier;
        std::function<bool(const logic::civilization::Civilization&,
                           std::string_view filter,
                           const unique::GameContext& state)>
            civMatchesFilter;
        std::function<bool(const logic::civilization::Civilization&,
                           const std::string& buildingName)>
            civHasUniqueBuildingReplacing;
        std::function<bool(const logic::civilization::Civilization&, std::string_view techName)>
            civIsTechResearched;
        std::function<bool(const logic::civilization::Civilization&, unique::UniqueType)>
            civHasUnique;
        std::function<std::vector<const unique::Unique*>(
            const logic::civilization::Civilization&,
            unique::UniqueType,
            const unique::GameContext&)>
            getCivMatchingUniques;
        std::function<std::string(const logic::civilization::Civilization&,
                                  const std::string& buildingName)>
            getCivEquivalentBuildingName;
        std::function<const tile::TileImprovement*(const logic::civilization::Civilization&,
                                                   const tile::TileImprovement&)>
            getCivEquivalentTileImprovement;
        std::function<void(logic::civilization::Civilization&,
                           const std::string& partName,
                           int amount)>
            addCivSpaceshipPart;
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::city::City&,
                           const Building&)>
            civHasFreeBuilding;

        // City & CityConstructions
        std::function<logic::city::City*(const logic::city::CityConstructions&)>
            getCityConstructionsCity;
        std::function<bool(const logic::city::CityConstructions&, const std::string& buildingName)>
            cityConstructionsIsBuilt;
        std::function<bool(const logic::city::CityConstructions&, const std::string& buildingName)>
            cityConstructionsContainsBuildingOrEquivalent;
        std::function<int(const logic::city::CityConstructions&,
                          const std::string& constructionName)>
            cityConstructionsGetWorkDone;
        std::function<void(logic::city::CityConstructions&, const Building&)>
            cityConstructionsAddBuilding;

        std::function<unique::GameContext(const logic::city::City&)> getCityState;
        std::function<logic::civilization::Civilization*(const logic::city::City&)> getCityCiv;
        std::function<std::vector<const unique::Unique*>(
            const logic::city::City&,
            unique::UniqueType,
            const unique::GameContext&)>
            getCityMatchingUniques;
        std::function<bool(const logic::city::City&, std::string_view filter)> cityMatchesFilter;
        std::function<int(const logic::city::City&)> getCityPopulation;
        std::function<const logic::map::tile::Tile*(const logic::city::City&)> getCityCenterTile;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::city::City&)>
            getCityTiles;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::city::City&)>
            getCityWorkableTiles;
        std::function<bool(const logic::city::City&)> isCityPuppet;
        std::function<bool(const logic::city::City&, const std::string& buildingName)> cityIsBuilt;
        std::function<bool(const logic::city::City&, const std::string& buildingName)>
            cityIsBeingConstructedOrEnqueued;
        std::function<bool(const logic::city::City&, const std::string& buildingName)>
            cityContainsBuildingOrEquivalent;
        std::function<int(const logic::city::City&, const std::string& resourceName)>
            getCityAvailableResourceAmount;
        std::function<std::string(const logic::city::City&)> getCityName;
        std::function<const Ruleset*(const logic::city::City&)> getCityRuleset;

        // Tile
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view terrainFilter,
                           const logic::civilization::Civilization*)>
            tileMatchesTerrainFilter;
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view filter,
                           const logic::civilization::Civilization*)>
            tileMatchesFilter;
        std::function<bool(const logic::map::tile::Tile&,
                           std::string_view filter,
                           const logic::civilization::Civilization*)>
            tileIsAdjacentTo;
        std::function<std::vector<const logic::map::tile::Tile*>(const logic::map::tile::Tile&,
                                                                 int distance)>
            getTilesInDistance;
        std::function<const logic::civilization::Civilization*(const logic::map::tile::Tile&)>
            getTileOwner;
        std::function<bool(const logic::map::tile::Tile&,
                           const tile::TileImprovement&,
                           const unique::GameContext&)>
            tileCanBuildImprovement;
        std::function<std::optional<TileNearbyResourceInfo>(const logic::map::tile::Tile&)>
            getTileNearbyResourceInfo;

        // Ruleset / Technology / Era / Descriptions
        std::function<const tile::TileImprovement*(const Ruleset&,
                                                   const std::string& improvementName)>
            getRulesetTileImprovement;
        std::function<bool(const tech::Technology&, std::string_view filter, bool multiFilter)>
            technologyMatchesFilter;
        std::function<std::optional<std::pair<int, std::string>>(const Ruleset&,
                                                                 const std::string& techName)>
            getTechEraSubCategory;
        std::function<std::optional<std::pair<int, std::string>>(const Ruleset&)>
            getFirstEraSubCategory;
        std::function<const Building*(const Ruleset&, const std::string& buildingName)>
            getRulesetBuilding;
        std::function<std::vector<const Building*>(const Ruleset&)> getRulesetBuildings;
        std::function<std::optional<bool>(const Ruleset&, const std::string& resourceName)>
            isRulesetResourceStockpiled;
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;

        // Optional BuildingDescriptions overrides (native fallback is implemented in Building.cpp)
        std::function<std::string(const Building&,
                                  bool multiline,
                                  const std::function<bool(const unique::Unique&)>& filter)>
            getShortDescription;
        std::function<std::string(const Building&,
                                  const logic::city::City&,
                                  bool showAdditionalInfo)>
            getDescription;
        std::function<std::vector<nlohmann::json>(const Building&, const Ruleset&)>
            getBuildingCivilopediaTextLines;
    };

    // Public data fields mirroring Building.kt (requiredTech, cost, hurryCostModifier live on
    // INonPerpetualConstruction; name & stats live on RulesetStatsObject / NamedStats).

    int maintenance = 0;
    Counter<std::string> specialistSlots;
    Counter<std::string> greatPersonPoints;

    std::optional<std::string> requiredBuilding;

    /** A strategic resource that will be consumed by this building (`var requiredResource: String? = null`). */
    std::optional<std::string> requiredResource;

    /** This Building can only be built if one of these resources is nearby - it must be improved! */
    std::optional<std::vector<std::string>> requiredNearbyImprovedResources;

    double cityStrength = 0.0;
    int cityHealth = 0;
    std::optional<std::string> replaces;
    std::optional<std::string> uniqueTo;
    std::optional<std::string> buildingType;

    std::string quote;
    std::string replacementTextForUniques;

    /** Owning ruleset pointer (`lateinit var ruleset: Ruleset`). Null until initialized. */
    const Ruleset* ruleset = nullptr;

    Building() = default;
    explicit Building(std::string nameValue);
    Building(const Building& other);
    Building& operator=(const Building& other);
    Building(Building&& other) noexcept;
    Building& operator=(Building&& other) noexcept;
    ~Building() override = default;

    /** Mirrors `@Readonly fun newSpecialists(): Counter<String> = specialistSlots`. */
    const Counter<std::string>& newSpecialists() const noexcept { return specialistSlots; }
    Counter<std::string>& newSpecialists() noexcept { return specialistSlots; }

    // Accessors for private/legacy JSON fields (`percentStatBonus`, `isWonder`, `isNationalWonder`)
    const std::optional<stats::Stats>& getPercentStatBonus() const noexcept {
        return percentStatBonus_;
    }
    void setPercentStatBonus(std::optional<stats::Stats> bonus) {
        percentStatBonus_ = std::move(bonus);
    }

    bool isLegacyWonder() const noexcept { return isWonder_; }
    void setLegacyWonder(bool value) noexcept {
        isWonder_ = value;
        invalidateTypeCache();
    }

    bool isLegacyNationalWonder() const noexcept { return isNationalWonder_; }
    void setLegacyNationalWonder(bool value) noexcept {
        isNationalWonder_ = value;
        invalidateTypeCache();
    }

    bool isRulesetInitialized() const noexcept { return ruleset != nullptr; }
    void setRuleset(const Ruleset* ownerRuleset) noexcept;

    /**
     * [buildingType] if it names a [BuildingType] (matched by `BuildingType::text`),
     * else derived from legacy `isWonder` / `isNationalWonder`.
     * Mirrors `val type: BuildingType by lazy`.
     */
    BuildingType type() const;

    /** Alias for `type()`. */
    BuildingType getType() const { return type(); }

    void invalidateTypeCache() const noexcept;
    void invalidateMatchesFilterCache() const noexcept;
    void invalidateUniqueCaches() const noexcept override;
    void invalidateCaches() const noexcept;

    // IHasUniques / IRulesetObject overrides
    unique::UniqueTarget getUniqueTarget() const override;
    std::string makeLink() const override;

    bool isPersonalityFilterable() const override { return true; }
    bool matchesPersonalityFilter(const std::string& filter,
                                  const unique::GameContext& gameContext) const override;

    /**
     * Mirrors `fun getShortDescription(multiline: Boolean = false, uniqueInclusionFilter: ((Unique) -> Boolean)? = null)`.
     */
    std::string getShortDescription(
        bool multiline = false,
        const std::function<bool(const unique::Unique&)>& uniqueInclusionFilter = nullptr) const;

    /** Mirrors `@Readonly fun getDescription(city: City, showAdditionalInfo: Boolean)`. */
    std::string getDescription(const logic::city::City& city, bool showAdditionalInfo) const;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /**
     * Mirrors `override fun getSubCategory(ruleset: Ruleset)`:
     * `internationalProject` for InternationalProject, else `byConstructionEra(ruleset, this)`.
     */
    BuildingSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `override fun isUnavailableBySettings(gameInfo: GameInfo): Boolean`. */
    bool isUnavailableBySettings(const logic::GameInfo& gameInfo) const override;

    /** Mirrors `@Readonly fun getStats(city: City): Stats`. */
    stats::Stats getStats(const logic::city::City& city) const;

    /** Mirrors `@Readonly fun getStatPercentageBonuses(city: City?): Stats`. */
    stats::Stats getStatPercentageBonuses(const logic::city::City* city) const;
    stats::Stats getStatPercentageBonuses(const logic::city::City& city) const {
        return getStatPercentageBonuses(&city);
    }

    // INonPerpetualConstruction / IConstruction overrides
    int getProductionCost(const logic::civilization::Civilization& civInfo,
                          const logic::city::City* city) const override;

    /**
     * Mirrors `override fun canBePurchasedWithStat(city: City?, stat: Stat): Boolean`.
     * Note: `INonPerpetualConstruction::canBePurchasedWithStat` is non-virtual in `IConstruction.hpp`
     * and dispatches through virtual `canBePurchasedWithStatReasons`; both are implemented in lockstep.
     */
    virtual bool canBePurchasedWithStat(const logic::city::City* city, stats::Stat stat) const;

    PurchaseReason canBePurchasedWithStatReasons(const logic::city::City* city,
                                                 stats::Stat stat) const override;

    bool canBePurchasedWithAnyStat(const logic::city::City& city) const override;

    std::optional<float> getBaseBuyCost(const logic::city::City& city,
                                        stats::Stat stat) const override;

    std::optional<int> getStatBuyCost(const logic::city::City& city,
                                      stats::Stat stat) const override;

    using IConstruction::shouldBeDisplayed;
    bool shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                           const std::vector<std::string>& queue) const override;

    using INonPerpetualConstruction::getRejectionReasons;
    std::vector<RejectionReason> getRejectionReasons(
        const logic::city::CityConstructions& cityConstructions,
        const std::vector<std::string>& ownQueue) const override;

    using INonPerpetualConstruction::isBuildable;
    bool isBuildable(const logic::city::CityConstructions& cityConstructions) const override;

    /** Mirrors `fun construct(cityConstructions: CityConstructions)`. */
    void construct(logic::city::CityConstructions& cityConstructions) const;

    /**
     * Implements `UniqueParameterType.BuildingFilter`.
     * Mirrors `@Readonly fun matchesFilter(filter: String, state: GameContext? = null): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr) const;
    bool matchesFilter(std::string_view filter, const unique::GameContext& state) const {
        return matchesFilter(filter, &state);
    }

    /** Mirrors `@Readonly fun isStatRelated(stat: Stat, city: City? = null): Boolean`. */
    bool isStatRelated(stats::Stat stat, const logic::city::City* city = nullptr) const;
    bool isStatRelated(stats::Stat stat, const logic::city::City& city) const {
        return isStatRelated(stat, &city);
    }

    /** Mirrors `@Readonly fun hasCreateOneImprovementUnique() = improvementToCreate != null`. */
    bool hasCreateOneImprovementUnique() const;

    /** Returns the cached improvement name from `UniqueType::CreatesOneImprovement`, if any. */
    const std::optional<std::string>& getImprovementToCreateName() const;

    /**
     * Mirrors `@Readonly fun getImprovementToCreate(ruleset: Ruleset, civInfo: Civilization): TileImprovement?`.
     */
    const tile::TileImprovement* getImprovementToCreate(
        const Ruleset& ruleset,
        const logic::civilization::Civilization& civInfo) const;

    /** Mirrors `@Readonly fun isSellable() = type == BuildingType.Building && !hasUnique(UniqueType.Unsellable)`. */
    bool isSellable() const;

    using IConstruction::getResourceRequirementsPerTurn;
    Counter<std::string> getResourceRequirementsPerTurn(
        const unique::GameContext* state = nullptr) const override;

    // BuildingType enum utilities (mirrors `BuildingType.Companion : EnumLookup<BuildingType>(entries, { it.text })`)
    static const std::array<BuildingType, BUILDING_TYPE_COUNT>& buildingTypeEntries();
    static const std::string& buildingTypeText(BuildingType value);
    static const std::string& buildingTypeName(BuildingType value);
    static int buildingTypeOrdinal(BuildingType value);
    static const utils::EnumLookup<BuildingType>& buildingTypeLookup();
    static BuildingType buildingTypeValueOf(std::string_view textOrName);
    static std::optional<BuildingType> buildingTypeSafeValueOf(std::string_view text);
    static bool isValidBuildingType(std::string_view text);
    static const gdx::OrderedSet<std::string>& buildingTypeNames();

    Building clone() const;

    using RulesetStatsObject::equals;
    bool equals(const Building& other) const;
    bool operator==(const Building& other) const { return equals(other); }
    bool operator!=(const Building& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Building fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool isHiddenByStartingEra(const logic::GameInfo& gameInfo) const;

    std::optional<float> getSpecificBuyCost(const logic::city::City& city,
                                            stats::Stat stat) const;

    std::vector<RejectionReason> notMetRejections(
        const unique::Unique& unique,
        const logic::city::CityConstructions& cityConstructions,
        bool built = false) const;

    bool matchesSingleFilter(std::string_view filter) const;

    const tile::TileImprovement* getImprovementToCreate(const Ruleset& ruleset) const;

    std::optional<stats::Stats> percentStatBonus_;
    bool isWonder_ = false;
    bool isNationalWonder_ = false;

    mutable std::optional<BuildingType> typeCache_;
    mutable std::optional<std::string> cachedTypeBuildingType_;
    mutable bool cachedTypeIsWonder_ = false;
    mutable bool cachedTypeIsNationalWonder_ = false;

    mutable std::unordered_map<std::string, bool> cachedMatchesFilterResult_;

    mutable bool improvementToCreateCached_ = false;
    mutable std::optional<std::string> improvementToCreateCache_;
};

std::ostream& operator<<(std::ostream& os, Building::BuildingType type);
void to_json(nlohmann::json& j, Building::BuildingType type);
void from_json(const nlohmann::json& j, Building::BuildingType& type);

void to_json(nlohmann::json& j, const Building& building);
void from_json(const nlohmann::json& j, Building& building);

} // namespace unciv::models::ruleset
