#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnitCost.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unit {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byConstructionEra`.
 * Uses `(eraNumber, eraName)` for era-backed units, `(1000, "Great People")` for great people,
 * `(1001, "Religious")` for religious units, and `(2000, "Other")` for otherwise limited units.
 */
struct BaseUnitSubCategory {
    int sortGroup = 2000;
    std::string label = "Other";

    bool operator==(const BaseUnitSubCategory& other) const = default;
    bool operator!=(const BaseUnitSubCategory& other) const { return !(*this == other); }
};

/**
 * Basic ruleset definition of a unit loaded from `Units.json`, in contrast to `MapUnit`,
 * which is a specific unit instance placed on the map.
 *
 * Mirrors `com.unciv.models.ruleset.unit.BaseUnit : RulesetObject(), INonPerpetualConstruction` 1:1.
 */
class BaseUnit : public RulesetObject, public virtual INonPerpetualConstruction {
public:
    /** Sentinel invalid unit ID mirroring `Constants.NO_ID`. */
    static constexpr int NO_ID = -1;

    /**
     * Optional runtime callbacks decoupling `BaseUnit` from higher-layer logic and UI types
     * (`Ruleset`, `Civilization`, `City`, `CityConstructions`, `MapUnit`, `GameInfo`,
     * `Technology`, `Era`, `TileResource`, `BaseUnitDescriptions`, `ImageGetter`).
     *
     * Callbacks overlapping with `IConstruction::RuntimeHooks`, `IHasUniques::RuntimeHooks`,
     * `BaseUnitCost::RuntimeHooks`, `GameContext::RuntimeHooks`, or `Conditionals::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        // Ruleset lookups
        /** Mirrors `ruleset.unitTypes[unitTypeName]`. */
        std::function<const UnitType*(const Ruleset& ruleset, const std::string& unitTypeName)>
            getRulesetUnitType;

        /** Mirrors `ruleset.globalUniques.unitUniques`. */
        std::function<std::vector<std::string>(const Ruleset& ruleset)>
            getRulesetGlobalUnitUniques;

        /** Mirrors `ruleset.units[unitName]`. */
        std::function<const BaseUnit*(const Ruleset& ruleset, const std::string& unitName)>
            getRulesetUnit;

        /** Mirrors `ruleset.units.values` in insertion order. */
        std::function<std::vector<const BaseUnit*>(const Ruleset& ruleset)> getRulesetUnits;

        /** Mirrors `ruleset.unitPromotions[promotionName]`. */
        std::function<const Promotion*(const Ruleset& ruleset, const std::string& promotionName)>
            getRulesetPromotion;

        /** Mirrors `ruleset.unitPromotions.values` in insertion order. */
        std::function<std::vector<const Promotion*>(const Ruleset& ruleset)> getRulesetPromotions;

        /** Mirrors `ruleset.technologies[techName]`. */
        std::function<const tech::Technology*(const Ruleset& ruleset, const std::string& techName)>
            getRulesetTechnology;

        /** Mirrors `technology.matchesFilter(filter, state, multiFilter)`. */
        std::function<bool(const tech::Technology& tech,
                           std::string_view filter,
                           const unique::GameContext* state,
                           bool multiFilter)>
            technologyMatchesFilter;

        /** Mirrors `ruleset.eras.values.first()` returning `(eraNumber, eraName)`. */
        std::function<std::optional<std::pair<int, std::string>>(const Ruleset& ruleset)>
            getRulesetFirstEraInfo;

        /** Mirrors `ruleset.eras[eraName]` returning `(eraNumber, eraName)`. */
        std::function<std::optional<std::pair<int, std::string>>(const Ruleset& ruleset,
                                                                 const std::string& eraName)>
            getRulesetEraInfo;

        /**
         * Mirrors `ruleset.tileResources[resourceName]?.isStockpiled`:
         * returns `std::nullopt` if the resource does not exist, otherwise its `isStockpiled` flag.
         */
        std::function<std::optional<bool>(const Ruleset& ruleset, const std::string& resourceName)>
            getRulesetTileResourceIsStockpiled;

        // GameInfo queries
        /** Mirrors `gameInfo.gameParameters.nuclearWeaponsEnabled`. */
        std::function<bool(const logic::GameInfo& gameInfo)> isGameInfoNuclearWeaponsEnabled;

        /** Mirrors `civ.gameInfo.isUnavailableBySettingsCached(baseUnit)`. */
        std::function<bool(const logic::civilization::Civilization& civ, const BaseUnit& unit)>
            isUnavailableBySettingsCached;

        /** Mirrors `civ.gameInfo.gameParameters.godMode`. */
        std::function<bool(const logic::civilization::Civilization& civ)> isCivGodMode;

        /** Mirrors `&civ.gameInfo.ruleset`. */
        std::function<const Ruleset*(const logic::civilization::Civilization& civ)> getCivRuleset;

        // City / CityConstructions / Civilization queries
        /** Mirrors `cityConstructions.city`. */
        std::function<logic::city::City*(logic::city::CityConstructions& cityConstructions)>
            getCityConstructionsCityMutable;

        /** Mirrors `cityConstructions.city` (const view). */
        std::function<const logic::city::City*(const logic::city::CityConstructions&)>
            getCityConstructionsCity;

        /** Mirrors `city.cityConstructions` (const view). */
        std::function<const logic::city::CityConstructions*(const logic::city::City& city)>
            getCityConstructions;

        /** Mirrors `city.civ` (mutable). */
        std::function<logic::civilization::Civilization*(logic::city::City& city)>
            getCityCivMutable;

        /** Mirrors `city.civ` (const). */
        std::function<const logic::civilization::Civilization*(const logic::city::City& city)>
            getCityCiv;

        /** Mirrors `city.state`. */
        std::function<unique::GameContext(const logic::city::City& city)> getCityState;

        /** Mirrors `civ.state`. */
        std::function<unique::GameContext(const logic::civilization::Civilization& civ)>
            getCivState;

        /** Mirrors `city.isNaval()`. */
        std::function<bool(const logic::city::City& city)> isCityNaval;

        /** Mirrors `city.population.population`. */
        std::function<int(const logic::city::City& city)> getCityPopulation;

        /** Mirrors `city.cityConstructions.getWorkDone(constructionName)`. */
        std::function<int(const logic::city::City& city, const std::string& constructionName)>
            getCityWorkDone;

        /** Mirrors `city.getAvailableResourceAmount(resourceName)`. */
        std::function<int(const logic::city::City& city, const std::string& resourceName)>
            getCityAvailableResourceAmount;

        /** Mirrors `city.isPuppet`. */
        std::function<bool(const logic::city::City& city)> isCityPuppet;

        /** Mirrors `city.matchesFilter(filter)`. */
        std::function<bool(const logic::city::City& city, std::string_view filter)>
            cityMatchesFilter;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const logic::city::City& city, std::string_view filter)>
            cityMatchesInFilter;

        /** Mirrors `city.cityConstructions.containsBuildingOrEquivalent(buildingName)`. */
        std::function<bool(const logic::city::City& city, const std::string& buildingName)>
            cityContainsBuildingOrEquivalent;

        /** Mirrors `city.getMatchingUniques(uniqueType, state)` (for starting XP / promotions). */
        std::function<std::vector<const unique::Unique*>(
            const logic::city::City& city,
            unique::UniqueType uniqueType,
            const unique::GameContext& state)>
            getCityMatchingUniques;

        /** Mirrors `civ.tech.isResearched(techName)`. */
        std::function<bool(const logic::civilization::Civilization& civ,
                           const std::string& techName)>
            isCivTechResearched;

        /** Mirrors `civ.matchesFilter(filter, state)`. */
        std::function<bool(const logic::civilization::Civilization& civ,
                           std::string_view filter,
                           const unique::GameContext& state)>
            civMatchesFilter;

        /** Mirrors `civ.cache.uniqueUnits`. */
        std::function<std::vector<const BaseUnit*>(const logic::civilization::Civilization& civ)>
            getCivUniqueUnits;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const logic::civilization::Civilization& civ)> isCivCityState;

        /** Mirrors `civ.isOneCityChallenger()`. */
        std::function<bool(const logic::civilization::Civilization& civ)> isCivOneCityChallenger;

        /** Mirrors `civ.isBarbarian`. */
        std::function<bool(const logic::civilization::Civilization& civ)> isCivBarbarian;

        /** Mirrors `civ.civConstructions.countConstructedObjects(baseUnit, city, ownQueue)`. */
        std::function<int(const logic::civilization::Civilization& civ,
                          const BaseUnit& baseUnit,
                          const logic::city::City* city,
                          const std::vector<std::string>* ownQueue)>
            countConstructedObjects;

        /** Mirrors `civ.getCivResourcesByName()`. */
        std::function<gdx::OrderedMap<std::string, int>(
            const logic::civilization::Civilization& civ)>
            getCivResourcesByName;

        /** Mirrors `civ.getResourceAmount(resourceName)`. */
        std::function<int(const logic::civilization::Civilization& civ,
                          const std::string& resourceName)>
            getCivResourceAmount;

        /** Mirrors `civ.getMatchingUniques(uniqueType, state)`. */
        std::function<std::vector<const unique::Unique*>(
            const logic::civilization::Civilization& civ,
            unique::UniqueType uniqueType,
            const unique::GameContext& state)>
            getCivMatchingUniques;

        /** Mirrors `civ.getEquivalentBuilding(buildingName).name`. */
        std::function<std::string(const logic::civilization::Civilization& civ,
                                  const std::string& buildingName)>
            getCivEquivalentBuildingName;

        /** Mirrors `civ.cities` (as mutable `City*` for `RequiresBuildingInAllCitiesExtraData`). */
        std::function<std::vector<logic::city::City*>(const logic::civilization::Civilization& civ)>
            getCivCities;

        // MapUnit creation, placement, movement, and bonuses
        /** Mirrors `BaseUnit.newMapUnit(civInfo, unitId)`. */
        std::function<std::shared_ptr<logic::map::mapunit::MapUnit>(
            const BaseUnit& baseUnit,
            logic::civilization::Civilization& civInfo,
            std::optional<int> unitId)>
            createMapUnit;

        /** Mirrors `fakeUnit.movement.canMoveTo(city.getCenterTile())`. */
        std::function<bool(const logic::map::mapunit::MapUnit& fakeUnit,
                           const logic::city::City& city)>
            canMapUnitMoveToCityCenter;

        /** Optional direct override mirroring `BaseUnit.canUnitEnterTile(city)`. */
        std::function<bool(const BaseUnit& baseUnit, const logic::city::City& city)>
            canUnitEnterTile;

        /** Mirrors `civInfo.units.addUnit(baseUnit, city)`. */
        std::function<logic::map::mapunit::MapUnit*(const BaseUnit& baseUnit,
                                                    logic::civilization::Civilization& civInfo,
                                                    logic::city::City& city)>
            addUnitToCity;

        /** Mirrors `unit.hasUnique(uniqueType)`. */
        std::function<bool(const logic::map::mapunit::MapUnit& unit, unique::UniqueType uniqueType)>
            mapUnitHasUnique;

        /** Mirrors `unit.currentMovement = value`. */
        std::function<void(logic::map::mapunit::MapUnit& unit, float value)>
            setMapUnitCurrentMovement;

        /** Mirrors `unit.matchesFilter(filter)`. */
        std::function<bool(const logic::map::mapunit::MapUnit& unit, std::string_view filter)>
            mapUnitMatchesFilter;

        /** Mirrors `unit.type.name`. */
        std::function<std::string(const logic::map::mapunit::MapUnit& unit)> getMapUnitTypeName;

        /** Mirrors `unit.promotions.XP = xp`. */
        std::function<void(logic::map::mapunit::MapUnit& unit, int xp)> setMapUnitPromotionsXp;

        /** Mirrors `unit.promotions.addPromotion(promotionName, isFree)`. */
        std::function<void(logic::map::mapunit::MapUnit& unit,
                           const std::string& promotionName,
                           bool isFree)>
            addMapUnitPromotion;

        // Optional UI / Civilopedia overrides & helpers
        /** Optional override mirroring `BaseUnitDescriptions.getShortDescription`. */
        std::function<std::string(const BaseUnit& baseUnit,
                                  const std::function<bool(const unique::Unique&)>& excludeFilter)>
            getShortDescription;

        /** Optional override mirroring `BaseUnitDescriptions.getDescription`. */
        std::function<std::string(const BaseUnit& baseUnit, const logic::city::City& city)>
            getDescription;

        /** Optional override mirroring `BaseUnitDescriptions.getBaseUnitCivilopediaTextLines`. */
        std::function<std::vector<nlohmann::json>(const BaseUnit& baseUnit, const Ruleset& ruleset)>
            getCivilopediaTextLines;

        /** Optional override mirroring `CivilopediaSubCategory.byConstructionEra(ruleset, this)`. */
        std::function<BaseUnitSubCategory(const Ruleset& ruleset, const BaseUnit& baseUnit)>
            getSubCategory;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for automatic Civilopedia unique links. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;

        /** Mirrors `GUI.getSettings()` for Civilopedia pixel unit art lookup. */
        std::function<const metadata::GameSettings*()> getGameSettings;

        /** Mirrors `ImageGetter.imageExists(imageName)` for Civilopedia pixel unit art lookup. */
        std::function<bool(std::string_view imageName)> imageExists;
    };

    // Note: `cost` (default -1), `hurryCostModifier` (default 0), and `requiredTech`
    // (default std::nullopt) are inherited directly from `INonPerpetualConstruction`.

    int movement = 0;
    int strength = 0;
    int rangedStrength = 0;
    int religiousStrength = 0;
    int range = 2;
    int interceptRange = 0;
    std::string unitType;
    std::optional<std::string> requiredResource;

    std::string replacementTextForUniques;
    gdx::OrderedSet<std::string> promotions;
    std::optional<std::string> obsoleteTech;
    std::optional<std::string> upgradesTo;
    std::optional<std::string> replaces;
    std::optional<std::string> uniqueTo;
    std::optional<std::string> attackSound;

    /** Transient production/buy cost helper (`@Transient val costFunctions = BaseUnitCost(this)`). */
    BaseUnitCost costFunctions;

    BaseUnit();
    explicit BaseUnit(std::string nameValue);
    BaseUnit(const BaseUnit& other);
    BaseUnit& operator=(const BaseUnit& other);
    BaseUnit(BaseUnit&& other) noexcept;
    BaseUnit& operator=(BaseUnit&& other) noexcept;
    ~BaseUnit() override = default;

    /**
     * Lazily resolves `unitType` in `ruleset.unitTypes`, throwing if missing.
     * Mirrors `val type by lazy { ruleset.unitTypes[unitType] ?: throw Exception(...) }`.
     */
    const UnitType& type() const;
    const UnitType& getType() const { return type(); }

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Unit`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `@Readonly fun techsThatObsoleteThis(): Sequence<String>`. */
    std::vector<std::string> techsThatObsoleteThis() const;

    /** Mirrors `@Readonly fun techsAtWhichAutoUpgradeInProduction(): Sequence<String>`. */
    std::vector<std::string> techsAtWhichAutoUpgradeInProduction() const;

    /** Mirrors `@Readonly fun techsAtWhichNoLongerAvailable(): Sequence<String>`. */
    std::vector<std::string> techsAtWhichNoLongerAvailable() const;

    /** True iff `setRuleset(...)` has been called on this `BaseUnit`. */
    bool hasRuleset() const noexcept { return ruleset_ != nullptr; }

    /** Non-owning pointer to the bound `Ruleset`, or `nullptr` if uninitialized. */
    const Ruleset* getRulesetPtr() const noexcept { return ruleset_; }

    /** Bound `Ruleset` reference; throws `std::logic_error` if uninitialized. */
    const Ruleset& getRuleset() const;

    /**
     * Binds [ruleset] and compiles `rulesetUniqueObjects` and `rulesetUniqueMap` from
     * `uniques` + `ruleset.globalUniques.unitUniques` + `type.uniques`.
     * Mirrors `fun setRuleset(ruleset: Ruleset)`.
     */
    void setRuleset(const Ruleset& ruleset);

    /**
     * Standalone overload binding [ruleset] with an explicit resolved [resolvedUnitType]
     * and optional [globalUnitUniques] without requiring global lookup hooks.
     */
    void setRuleset(const Ruleset& ruleset,
                    const UnitType& resolvedUnitType,
                    const std::vector<std::string>& globalUnitUniques = {});

    /** Mirrors `@Transient var rulesetUniqueObjects: List<Unique>`. */
    const std::vector<unique::Unique>& rulesetUniqueObjects() const noexcept {
        return rulesetUniqueObjects_;
    }

    /** Mirrors `@Transient var rulesetUniqueMap: UniqueMap`. */
    const unique::UniqueMap& rulesetUniqueMap() const noexcept { return rulesetUniqueMap_; }

    /**
     * Returns `rulesetUniqueMap()` when `hasRuleset()` is true, otherwise `RulesetObject::uniqueMap()`.
     * Ensures polymorphic `IHasUniques` / `INonPerpetualConstruction` queries also see `UnitType`
     * and global unit uniques once `setRuleset` has been called.
     */
    const unique::UniqueMap& uniqueMap() const override;

    /** Returns this unit's own `UniqueMap` (excluding `UnitType` and global unit uniques). */
    const unique::UniqueMap& ownUniqueMap() const { return RulesetObject::uniqueMap(); }

    /** Clears both `IHasUniques` lazy caches and `BaseUnit` derived caches. */
    void invalidateUniqueCaches() const noexcept override;

    /** Clears transient derived caches (`type`, filter cache, force evaluation, movement flags). */
    void invalidateDerivedCaches() const noexcept;

    /**
     * Generates a short comma-separated description for Technology "Units enabled" and
     * GreatPersonPickerScreen.
     * Mirrors `fun getShortDescription(uniqueExclusionFilter: Unique.() -> Boolean = {false})`.
     */
    std::string getShortDescription(
        const std::function<bool(const unique::Unique&)>& uniqueExclusionFilter = nullptr) const;

    /**
     * Generates a multi-line description for CityScreen `addSelectedConstructionTable`.
     * Mirrors `@Readonly fun getDescription(city: City): String`.
     */
    std::string getDescription(const logic::city::City& city) const;

    /** Mirrors `override fun makeLink() = "Unit/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset): List<FormattedLine>`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byConstructionEra(ruleset, this)`. */
    BaseUnitSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `override fun isUnavailableBySettings(gameInfo: GameInfo)`. */
    bool isUnavailableBySettings(const logic::GameInfo& gameInfo) const override;

    /** Mirrors `IHasUniques::isPersonalityFilterable` so `PersonalityAiWeight` filters units. */
    bool isPersonalityFilterable() const override { return true; }

    /** Mirrors `IHasUniques::matchesPersonalityFilter` delegating to `matchesFilter`. */
    bool matchesPersonalityFilter(const std::string& filter,
                                  const unique::GameContext& gameContext) const override;

    /** Mirrors `@Readonly fun getUpgradeUnits(gameContext: GameContext = GameContext.EmptyState): Sequence<String>`. */
    std::vector<std::string> getUpgradeUnits(
        const unique::GameContext& gameContext = unique::GameContext::emptyState()) const;

    /** Mirrors `@Readonly fun getRulesetUpgradeUnits(gameContext: GameContext = GameContext.EmptyState): Sequence<BaseUnit>`. */
    std::vector<const BaseUnit*> getRulesetUpgradeUnits(
        const unique::GameContext& gameContext = unique::GameContext::emptyState()) const;

    /**
     * Creates a new `MapUnit` instance of this `BaseUnit` owned by [civInfo].
     * Mirrors `fun newMapUnit(civInfo: Civilization, unitId: Int? = null): MapUnit`.
     */
    std::shared_ptr<logic::map::mapunit::MapUnit> newMapUnit(
        logic::civilization::Civilization& civInfo,
        std::optional<int> unitId = std::nullopt) const;

    // Unique queries delegating to rulesetUniqueMap when ruleset is initialized
    bool hasUnique(unique::UniqueType uniqueType) const;
    bool hasUnique(unique::UniqueType uniqueType, const unique::GameContext& state) const;
    bool hasUnique(unique::UniqueType uniqueType, const unique::GameContext* state) const;

    bool hasTagUnique(std::string_view uniqueTag) const;
    bool hasTagUnique(std::string_view uniqueTag, const unique::GameContext& state) const;
    bool hasTagUnique(std::string_view uniqueTag, const unique::GameContext* state) const;

    /** Allows unique functions (`getMatchingUniques`, `hasUnique`) to see uniques from `UnitType`. */
    std::vector<const unique::Unique*> getMatchingUniques(
        unique::UniqueType uniqueType,
        const unique::GameContext& state = unique::GameContext::emptyState()) const;

    /** Allows unique functions (`getMatchingTagUniques`) to see uniques from `UnitType`. */
    std::vector<const unique::Unique*> getMatchingTagUniques(
        std::string_view uniqueTag,
        const unique::GameContext& state = unique::GameContext::emptyState()) const;

    /** Allows unique functions (`forEachMatchingUnique`) to see uniques from `UnitType`. */
    template <typename Filter, typename Op>
    void forEachMatchingUnique(unique::UniqueType uniqueType,
                               const unique::GameContext& gameContext,
                               Filter&& filter,
                               Op&& op) const {
        if (ruleset_ != nullptr) {
            rulesetUniqueMap_.forEachMatchingUnique(uniqueType, gameContext,
                                                    std::forward<Filter>(filter),
                                                    std::forward<Op>(op));
        } else {
            RulesetObject::forEachMatchingUnique(uniqueType, gameContext,
                                                 std::forward<Filter>(filter),
                                                 std::forward<Op>(op));
        }
    }

    /** Allows unique functions (`forEachMatchingUnique`) to see uniques from `UnitType`. */
    template <typename Op>
    void forEachMatchingUnique(unique::UniqueType uniqueType,
                               const unique::GameContext& gameContext,
                               Op&& op) const {
        if (ruleset_ != nullptr) {
            rulesetUniqueMap_.forEachMatchingUnique(uniqueType, gameContext, std::forward<Op>(op));
        } else {
            RulesetObject::forEachMatchingUnique(uniqueType, gameContext, std::forward<Op>(op));
        }
    }

    // Cost & purchasing overrides
    int getProductionCost(const logic::civilization::Civilization& civInfo,
                          const logic::city::City* city) const override;

    /** Mirrors `override fun canBePurchasedWithStat(city: City?, stat: Stat): Boolean`. */
    bool canBePurchasedWithStat(const logic::city::City* city, stats::Stat stat) const;

    /**
     * Polymorphic override invoked by `INonPerpetualConstruction::canBePurchasedWithStat` and
     * `canBePurchasedWithAnyStat` so unit-specific purchase rules apply through base interfaces too.
     */
    PurchaseReason canBePurchasedWithStatReasons(const logic::city::City* city,
                                                 stats::Stat stat) const override;

    std::optional<float> getBaseBuyCost(const logic::city::City& city,
                                        stats::Stat stat) const override;

    std::optional<int> getStatBuyCost(const logic::city::City& city,
                                      stats::Stat stat) const override;

    /** Mirrors `@Readonly fun getDisbandGold(civInfo: Civilization) = getBaseGoldCost(civInfo, null).toInt() / 20`. */
    int getDisbandGold(const logic::civilization::Civilization& civInfo) const;

    // Display & rejection reasons
    using IConstruction::shouldBeDisplayed;

    bool shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                           const std::vector<std::string>& queue) const override;

    using INonPerpetualConstruction::getRejectionReasons;

    std::vector<RejectionReason> getRejectionReasons(
        const logic::city::CityConstructions& cityConstructions,
        const std::vector<std::string>& ownQueue) const override;

    /**
     * @param ownQueue What counts as [city]'s own queue for `UniqueType::MaxNumberBuildable`;
     *                 `nullptr` means the city's current queue (or no queue if there is no [city]).
     * Mirrors `@Readonly fun getRejectionReasons(civ, city, additionalResources, ownQueue)`.
     */
    std::vector<RejectionReason> getRejectionReasons(
        const logic::civilization::Civilization& civ,
        const logic::city::City* city = nullptr,
        const Counter<std::string>& additionalResources = Counter<std::string>::zero(),
        const std::vector<std::string>* ownQueue = nullptr) const;

    /** Mirrors `@Readonly fun canUnitEnterTile(city: City): Boolean`. */
    bool canUnitEnterTile(const logic::city::City& city) const;

    using INonPerpetualConstruction::isBuildable;

    /** Mirrors `@Readonly fun isBuildable(civInfo: Civilization) = getRejectionReasons(civInfo).none()`. */
    bool isBuildable(const logic::civilization::Civilization& civInfo) const;

    /** Mirrors `override fun isBuildable(cityConstructions: CityConstructions): Boolean`. */
    bool isBuildable(const logic::city::CityConstructions& cityConstructions) const override;

    /**
     * Places a newly built or purchased unit in [cityConstructions]'s city, applies purchase
     * movement penalty (if applicable), and grants starting XP/promotions.
     * Mirrors `fun construct(cityConstructions: CityConstructions, boughtWith: Stat?): MapUnit?`.
     */
    logic::map::mapunit::MapUnit* construct(
        logic::city::CityConstructions& cityConstructions,
        std::optional<stats::Stat> boughtWith = std::nullopt) const;

    /**
     * Returns the name of the unit this tech upgrades this unit to,
     * or `std::nullopt` if there is no automatic upgrade at that tech.
     * Mirrors `@Readonly fun automaticallyUpgradedInProductionToUnitByTech(techName: String): String?`.
     */
    std::optional<std::string> automaticallyUpgradedInProductionToUnitByTech(
        std::string_view techName) const;

    /** Mirrors `fun addConstructionBonuses(unit: MapUnit, cityConstructions: CityConstructions)`. */
    void addConstructionBonuses(logic::map::mapunit::MapUnit& unit,
                                const logic::city::CityConstructions& cityConstructions) const;

    /** Mirrors `@Readonly fun getReplacedUnit(ruleset: Ruleset): BaseUnit`. */
    const BaseUnit& getReplacedUnit(const Ruleset& ruleset) const;

    /**
     * Implements `UniqueParameterType.BaseUnitFilter`.
     * Mirrors `@Readonly fun matchesFilter(filter: String, state: GameContext? = null, multiFilter: Boolean = true): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr,
                       bool multiFilter = true) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state,
                       bool multiFilter = true) const {
        return matchesFilter(filter, &state, multiFilter);
    }

    /** Mirrors `@Readonly fun matchesSingleFilter(filter: String, state: GameContext? = null): Boolean`. */
    bool matchesSingleFilter(std::string_view filter,
                             const unique::GameContext* state = nullptr) const;

    /**
     * Determines whether this is a City-founding unit - abstract, without any game context.
     * Mirrors `@Readonly fun isCityFounder()`.
     */
    bool isCityFounder() const;

    /** Mirrors `val isGreatPerson by lazy { getMatchingUniques(UniqueType.GreatPerson).any() }`. */
    bool isGreatPerson() const;

    /** Mirrors `@Readonly fun isGreatPersonOfType(type: String)`. */
    bool isGreatPersonOfType(std::string_view typeName) const;

    using IConstruction::getResourceRequirementsPerTurn;

    /**
     * Returns resource requirements from both uniques and `requiredResource` field.
     * Mirrors `override fun getResourceRequirementsPerTurn(state: GameContext?): Counter<String>`.
     */
    Counter<std::string> getResourceRequirementsPerTurn(
        const unique::GameContext* state = nullptr) const override;

    /** Mirrors `@Readonly fun isRanged() = rangedStrength > 0`. */
    bool isRanged() const noexcept { return rangedStrength > 0; }

    /** Mirrors `@Readonly fun isMelee() = !isRanged() && strength > 0`. */
    bool isMelee() const noexcept { return !isRanged() && strength > 0; }

    /** Mirrors `val isMilitary by lazy { isRanged() || isMelee() }`. */
    bool isMilitary() const noexcept { return isRanged() || isMelee(); }

    /** Mirrors `@Readonly fun isCivilian() = !isMilitary`. */
    bool isCivilian() const noexcept { return !isMilitary(); }

    /** Mirrors `val isLandUnit by lazy { type.isLandUnit() }`. */
    bool isLandUnit() const;

    /** Mirrors `val isWaterUnit by lazy { type.isWaterUnit() }`. */
    bool isWaterUnit() const;

    /** Mirrors `@Readonly fun isAirUnit() = type.isAirUnit()`. */
    bool isAirUnit() const;

    /** Mirrors `@Readonly fun isProbablySiegeUnit()`. */
    bool isProbablySiegeUnit() const;

    /** Mirrors `@Readonly fun getForceEvaluation(): Int`. */
    int getForceEvaluation() const;

    BaseUnit clone() const;

    bool equals(const BaseUnit& other) const;
    bool operator==(const BaseUnit& other) const { return equals(other); }
    bool operator!=(const BaseUnit& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static BaseUnit fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /**
     * Copy of `Building.notMetRejections` to handle inverted conditionals, plus
     * `ConditionalBuildingBuiltAmount` and `ConditionalBuildingBuiltAll`.
     */
    std::vector<RejectionReason> notMetRejections(const unique::Unique& unique,
                                                  const logic::civilization::Civilization& civ,
                                                  const logic::city::City* city,
                                                  bool built = false) const;

    /** Has a `MapUnit` implementation that does not ignore conditionals, which should usually be used. */
    bool isNuclearWeapon() const;

    /** Mirrors `private fun evaluateForce(): Int`. */
    int evaluateForce() const;

    const Ruleset* ruleset_ = nullptr;
    std::vector<unique::Unique> rulesetUniqueObjects_;
    unique::UniqueMap rulesetUniqueMap_;

    mutable const UnitType* typeCache_ = nullptr;
    mutable std::string cachedTypeName_;
    mutable const Ruleset* cachedTypeRuleset_ = nullptr;

    mutable std::unordered_map<std::string, bool> cachedMatchesFilterResult_;
    mutable std::optional<bool> isGreatPersonCache_;
    mutable std::optional<bool> isLandUnitCache_;
    mutable std::optional<bool> isWaterUnitCache_;
    mutable int cachedForceEvaluation_ = -1;
};

// nlohmann::json ADL serialization hooks for BaseUnit.
void to_json(nlohmann::json& j, const BaseUnit& unit);
void from_json(const nlohmann::json& j, BaseUnit& unit);

} // namespace unciv::models::ruleset::unit
