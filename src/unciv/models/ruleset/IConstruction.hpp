#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

// Forward declarations within unciv::models::ruleset
class RejectionReason;
enum class RejectionReasonType;

/**
 * Reason indicating whether and why a construction can or cannot be purchased with a given [stats::Stat].
 *
 * Mirrors `com.unciv.models.ruleset.PurchaseReason`.
 */
enum class PurchaseReason {
    Allowed,
    Invalid,
    Unpurchasable,
    UniqueAllowed,
    Other,
    OtherAllowed,
    NotAllowed
};

inline constexpr std::size_t PURCHASE_REASON_COUNT = 7;

/** Companion utilities and lookup helpers for [PurchaseReason]. */
class PurchaseReasonUtil {
public:
    static const std::array<PurchaseReason, PURCHASE_REASON_COUNT>& entries();
    static const std::array<PurchaseReason, PURCHASE_REASON_COUNT>& values();

    /** Mirrors `PurchaseReason.purchasable`. */
    static bool purchasable(PurchaseReason reason);

    /** Canonical Kotlin enum constant name. */
    static const std::string& name(PurchaseReason reason);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static PurchaseReason valueOf(std::string_view reasonName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<PurchaseReason> safeValueOf(std::string_view reasonName);

    static bool isValid(std::string_view reasonName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(PurchaseReason reason);
    static PurchaseReason fromJson(const nlohmann::json& j);
};

bool isPurchaseReasonPurchasable(PurchaseReason reason);
const std::string& purchaseReasonName(PurchaseReason reason);
PurchaseReason purchaseReasonValueOf(std::string_view reasonName);
std::optional<PurchaseReason> purchaseReasonSafeValueOf(std::string_view reasonName);

std::ostream& operator<<(std::ostream& os, PurchaseReason reason);

void to_json(nlohmann::json& j, PurchaseReason reason);
void from_json(const nlohmann::json& j, PurchaseReason& reason);

/**
 * Classification of why a construction cannot be built in a city.
 *
 * Mirrors `com.unciv.models.ruleset.RejectionReasonType` 1:1.
 * Declaration order matches `RejectionReasonType.entries` in upstream Kotlin.
 */
enum class RejectionReasonType {
    AlreadyBuilt,
    Unbuildable,
    CanOnlyBePurchased,
    ShouldNotBeDisplayed,

    DisabledBySetting,
    HiddenWithoutVictory,

    MustBeOnTile,
    MustNotBeOnTile,
    MustBeNextToTile,
    MustNotBeNextToTile,
    MustOwnTile,
    WaterUnitsInCoastalCities,
    CanOnlyBeBuiltInSpecificCities,
    MaxNumberBuildable,

    UniqueToOtherNation,
    ReplacedByOurUnique,
    CannotBeBuilt,

    Obsoleted,
    RequiresTech,
    RequiresPolicy,
    MorePolicyBranches,

    RequiresNearbyResource,
    CannotBeBuiltWith,

    RequiresBuildingInThisCity,
    RequiresBuildingInAllCities,
    RequiresBuildingInSomeCities,
    RequiresBuildingInSomeCity,

    NoSuchImprovement,
    NoTileCanContainImprovement,

    WonderAlreadyBuilt,
    NationalWonderAlreadyBuilt,
    InternationalProjectAlreadyBuilt,
    WonderBeingBuiltElsewhere,
    CityStateWonder,
    PuppetWonder,
    WonderDisabledEra,

    ConsumesResources,

    PopulationRequirement,

    NoSettlerForOneCityPlayers,
    NoPlaceToPutUnit
};

inline constexpr std::size_t REJECTION_REASON_TYPE_COUNT = 40;

/** Static metadata describing a [RejectionReasonType] enumerator. */
struct RejectionReasonTypeMetadata {
    RejectionReasonType type;
    std::string name;
    bool shouldShow;
    std::string errorMessage;
};

/**
 * Detailed reason explaining why a construction cannot currently be built in a city.
 *
 * Mirrors `com.unciv.models.ruleset.RejectionReason` 1:1.
 */
class RejectionReason {
public:
    /** Polymorphic extra payload attached to specific rejection reasons (`RejectionReason.IExtraData`). */
    struct IExtraData {
        virtual ~IExtraData() = default;
    };

    /**
     * Extra data payload for `RejectionReasonType::RequiresBuildingInAllCities`.
     * Mirrors `RejectionReason.RequiresBuildingInAllCitiesExtraData`.
     */
    struct RequiresBuildingInAllCitiesExtraData final : public IExtraData {
        std::string required;
        std::vector<logic::city::City*> cities;

        RequiresBuildingInAllCitiesExtraData() = default;
        RequiresBuildingInAllCitiesExtraData(std::string requiredBuilding,
                                             std::vector<logic::city::City*> missingCities);

        bool operator==(const RequiresBuildingInAllCitiesExtraData& other) const {
            return required == other.required && cities == other.cities;
        }
        bool operator!=(const RequiresBuildingInAllCitiesExtraData& other) const {
            return !(*this == other);
        }
    };

    RejectionReasonType type;
    std::string errorMessage;
    bool shouldShow;
    std::shared_ptr<const IExtraData> extraData;

    explicit RejectionReason(RejectionReasonType reasonType);
    RejectionReason(RejectionReasonType reasonType, std::string message);
    RejectionReason(RejectionReasonType reasonType,
                    std::string message,
                    bool showInUi,
                    std::shared_ptr<const IExtraData> extra = nullptr);

    RejectionReason(const RejectionReason&) = default;
    RejectionReason& operator=(const RejectionReason&) = default;
    RejectionReason(RejectionReason&&) noexcept = default;
    RejectionReason& operator=(RejectionReason&&) noexcept = default;
    ~RejectionReason() = default;

    /** Mirrors `fun techPolicyEraWonderRequirements(): Boolean`. */
    bool techPolicyEraWonderRequirements() const;

    /** Mirrors `fun hasAReasonToBeRemovedFromQueue(): Boolean`. */
    bool hasAReasonToBeRemovedFromQueue() const;

    /** Mirrors `fun isImportantRejection(): Boolean`. */
    bool isImportantRejection() const;

    /** Mirrors `fun isConstructionRejection(): Boolean`. */
    bool isConstructionRejection() const;

    /** Mirrors `fun isNeverVisible(): Boolean`. */
    bool isNeverVisible() const;

    /**
     * Returns the 0-based index in [orderedImportantRejectionTypes] with the smallest index
     * having the highest precedence, or -1 if this reason is not in that list.
     * Mirrors `fun getRejectionPrecedence(): Int`.
     */
    int getRejectionPrecedence() const;

    bool operator==(const RejectionReason& other) const;
    bool operator!=(const RejectionReason& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static RejectionReason fromJson(const nlohmann::json& j);

    // Companion classification collections mirroring RejectionReason.Companion
    static const gdx::OrderedSet<RejectionReasonType>& techPolicyEraWonderRequirementsSet();
    static const gdx::OrderedSet<RejectionReasonType>& reasonsToDefinitivelyRemoveFromQueue();
    static const std::vector<RejectionReasonType>& orderedImportantRejectionTypes();
    static const std::vector<RejectionReasonType>& constructionRejectionReasonTypes();
    static const std::vector<RejectionReasonType>& neverVisibleTypes();
};

void to_json(nlohmann::json& j, const RejectionReason& reason);
void from_json(const nlohmann::json& j, RejectionReason& reason);

/** Companion utilities, lookup helpers, and instance factories for [RejectionReasonType]. */
class RejectionReasonTypeUtil {
public:
    static const std::array<RejectionReasonType, REJECTION_REASON_TYPE_COUNT>& entries();
    static const std::array<RejectionReasonType, REJECTION_REASON_TYPE_COUNT>& values();
    static const RejectionReasonTypeMetadata& metadata(RejectionReasonType type);

    static const std::string& name(RejectionReasonType type);
    static bool shouldShow(RejectionReasonType type);
    static const std::string& errorMessage(RejectionReasonType type);

    /** Lazily cached default [RejectionReason] singleton for [type] (`RejectionReasonType.defaultInstance`). */
    static const RejectionReason& defaultInstance(RejectionReasonType type);

    /** Mirrors `RejectionReasonType.toInstance()` returning the cached default instance. */
    static const RejectionReason& toInstance(RejectionReasonType type);

    /** Mirrors `RejectionReasonType.toInstance(errorMessage, shouldShow, extraData)`. */
    static RejectionReason toInstance(
        RejectionReasonType type,
        std::string customErrorMessage);

    static RejectionReason toInstance(
        RejectionReasonType type,
        std::string customErrorMessage,
        bool customShouldShow,
        std::shared_ptr<const RejectionReason::IExtraData> extraData = nullptr);

    static RejectionReason toInstance(
        RejectionReasonType type,
        std::optional<std::string> customErrorMessage,
        std::optional<bool> customShouldShow,
        std::shared_ptr<const RejectionReason::IExtraData> extraData = nullptr);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static RejectionReasonType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<RejectionReasonType> safeValueOf(std::string_view typeName);

    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(RejectionReasonType type);
    static RejectionReasonType fromJson(const nlohmann::json& j);
};

const std::string& rejectionReasonTypeName(RejectionReasonType type);
bool rejectionReasonShouldShow(RejectionReasonType type);
const std::string& rejectionReasonErrorMessage(RejectionReasonType type);
const RejectionReason& rejectionReasonDefaultInstance(RejectionReasonType type);
RejectionReasonType rejectionReasonTypeValueOf(std::string_view typeName);
std::optional<RejectionReasonType> rejectionReasonTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, RejectionReasonType type);

void to_json(nlohmann::json& j, RejectionReasonType type);
void from_json(const nlohmann::json& j, RejectionReasonType& type);

/**
 * Base interface for anything a city can produce (buildings, units, and perpetual conversions).
 *
 * Mirrors `com.unciv.models.ruleset.IConstruction : INamed` 1:1.
 * Inherits virtually from `stats::INamed` so `INonPerpetualConstruction` and concrete
 * ruleset objects share a single `name` field without diamond ambiguity.
 */
class IConstruction : public virtual stats::INamed {
public:
    /**
     * Optional runtime callbacks decoupling `IConstruction` / `INonPerpetualConstruction`
     * from higher-layer logic types (`City`, `CityConstructions`, `Civilization`, `GameInfo`,
     * `Speed`, `Era`) to keep header dependencies acyclic.
     */
    struct RuntimeHooks {
        /** Mirrors `cityConstructions.constructionQueue`. */
        std::function<std::vector<std::string>(const logic::city::CityConstructions&)>
            getConstructionQueue;

        /** Mirrors `cityConstructions.queueWithoutOneOf(constructionName)`. */
        std::function<std::vector<std::string>(const logic::city::CityConstructions&,
                                               const std::string& constructionName)>
            queueWithoutOneOf;

        /** Mirrors `city.state`. */
        std::function<unique::GameContext(const logic::city::City&)> getCityState;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const logic::city::City&, const std::string& filter)>
            cityMatchesInFilter;

        /** Mirrors `city.civ`. */
        std::function<const logic::civilization::Civilization*(const logic::city::City&)>
            getCityCiv;

        /** Mirrors `city.civ.gameInfo.speed.statCostModifiers[stat]!!`. */
        std::function<float(const logic::city::City&, stats::Stat)>
            getCitySpeedStatCostModifier;

        /** Mirrors `city.civ.getEra().baseUnitBuyCost`. */
        std::function<int(const logic::city::City&)> getCityEraBaseUnitBuyCost;

        /** Mirrors `gameInfo.speed.modifier`. */
        std::function<float(const logic::GameInfo&)> getGameInfoSpeedModifier;
    };

    IConstruction() = default;
    IConstruction(const IConstruction&) = default;
    IConstruction& operator=(const IConstruction&) = default;
    IConstruction(IConstruction&&) noexcept = default;
    IConstruction& operator=(IConstruction&&) noexcept = default;
    ~IConstruction() override = default;

    /** Mirrors `@Readonly fun isBuildable(cityConstructions: CityConstructions): Boolean`. */
    virtual bool isBuildable(const logic::city::CityConstructions& cityConstructions) const = 0;

    /**
     * Mirrors `@Readonly fun shouldBeDisplayed(cityConstructions: CityConstructions, queue: List<String> = cityConstructions.constructionQueue): Boolean`.
     * @param queue A snapshot of [cityConstructions]' queue taken once by a caller checking many constructions in a row.
     */
    virtual bool shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                                   const std::vector<std::string>& queue) const = 0;

    /** Convenience overload defaulting `queue` to `cityConstructions.constructionQueue`. */
    bool shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions) const;

    /**
     * Gets per-turn resource requirements (excludes immediate costs for stockpiled resources).
     * Uses [state] to determine which civ or city this is built for.
     * Mirrors `@Readonly fun getResourceRequirementsPerTurn(state: GameContext? = null): Counter<String>`.
     */
    virtual Counter<std::string> getResourceRequirementsPerTurn(
        const unique::GameContext* state = nullptr) const = 0;

    /** Reference convenience overload forwarding to pointer overload. */
    Counter<std::string> getResourceRequirementsPerTurn(const unique::GameContext& state) const {
        return getResourceRequirementsPerTurn(&state);
    }

    /** Mirrors `@Readonly fun requiredResources(state: GameContext = GameContext.EmptyState): Set<String>`. */
    virtual gdx::OrderedSet<std::string> requiredResources(
        const unique::GameContext& state = unique::GameContext::emptyState()) const = 0;

    /** Mirrors `@Readonly fun getStockpiledResourceRequirements(state: GameContext): Counter<String>`. */
    virtual Counter<std::string> getStockpiledResourceRequirements(
        const unique::GameContext& state) const = 0;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/**
 * Interface for finite constructions that have production/buy costs, rejection reasons,
 * and uniques (buildings, wonders, projects, and units).
 *
 * Mirrors `com.unciv.models.ruleset.INonPerpetualConstruction : IConstruction, INamed, IHasUniques` 1:1.
 */
class INonPerpetualConstruction : public virtual IConstruction,
                                  public virtual unique::IHasUniques {
public:
    /** Base production cost (`var cost: Int`, initialized to -1 by Building/BaseUnit). */
    int cost = -1;

    /** Hurry/gold rush buy cost percentage modifier (`val hurryCostModifier: Int`). */
    int hurryCostModifier = 0;

    /**
     * Legacy required technology name (`var requiredTech: String?`).
     * Future development favors `OnlyAvailable` uniques with `ConditionalTech`.
     */
    std::optional<std::string> requiredTech;

    INonPerpetualConstruction() = default;
    INonPerpetualConstruction(const INonPerpetualConstruction&) = default;
    INonPerpetualConstruction& operator=(const INonPerpetualConstruction& other);
    INonPerpetualConstruction(INonPerpetualConstruction&&) noexcept = default;
    INonPerpetualConstruction& operator=(INonPerpetualConstruction&& other) noexcept;
    ~INonPerpetualConstruction() override = default;

    virtual int getCost() const { return cost; }
    virtual void setCost(int newCost) { cost = newCost; }

    virtual int getHurryCostModifier() const { return hurryCostModifier; }
    virtual void setHurryCostModifier(int newModifier) { hurryCostModifier = newModifier; }

    virtual const std::optional<std::string>& getRequiredTech() const { return requiredTech; }
    virtual void setRequiredTech(std::optional<std::string> newTech) {
        requiredTech = std::move(newTech);
    }

    /** Mirrors `override fun legacyRequiredTechs(): Sequence<String>`. */
    std::vector<std::string> legacyRequiredTechs() const override;

    /** Mirrors `@Readonly fun getProductionCost(civInfo: Civilization, city: City?): Int`. */
    virtual int getProductionCost(const logic::civilization::Civilization& civInfo,
                                  const logic::city::City* city) const = 0;

    /** Mirrors `@Readonly fun getStatBuyCost(city: City, stat: Stat): Int?`. */
    virtual std::optional<int> getStatBuyCost(const logic::city::City& city,
                                              stats::Stat stat) const = 0;

    /**
     * Mirrors `@Readonly fun getRejectionReasons(cityConstructions: CityConstructions, ownQueue: List<String> = cityConstructions.constructionQueue): Sequence<RejectionReason>`.
     * @param ownQueue The part of [cityConstructions]' own queue that counts as already existing
     *                 when checking `UniqueType::MaxNumberBuildable`.
     */
    virtual std::vector<RejectionReason> getRejectionReasons(
        const logic::city::CityConstructions& cityConstructions,
        const std::vector<std::string>& ownQueue) const = 0;

    /** Convenience overload defaulting `ownQueue` to `cityConstructions.constructionQueue`. */
    std::vector<RejectionReason> getRejectionReasons(
        const logic::city::CityConstructions& cityConstructions) const;

    using IConstruction::isBuildable;

    /**
     * `isBuildable` with an explicit [ownQueue], see [getRejectionReasons].
     * Mirrors `@Readonly fun isBuildable(cityConstructions: CityConstructions, ownQueue: List<String>): Boolean`.
     */
    virtual bool isBuildable(const logic::city::CityConstructions& cityConstructions,
                             const std::vector<std::string>& ownQueue) const;

    /**
     * Only checks if this construction has the unique/permission to be bought with [stat],
     * not whether it is purchasable at all.
     * Mirrors `@Readonly fun canBePurchasedWithStat(city: City?, stat: Stat): Boolean`.
     */
    bool canBePurchasedWithStat(const logic::city::City* city, stats::Stat stat) const;

    /**
     * Only checks if this construction has the unique/permission to be bought with [stat],
     * not whether it is purchasable at all.
     * Mirrors `@Readonly fun canBePurchasedWithStatReasons(city: City?, stat: Stat): PurchaseReason`.
     */
    virtual PurchaseReason canBePurchasedWithStatReasons(const logic::city::City* city,
                                                         stats::Stat stat) const;

    /**
     * Checks if the construction should be purchasable, not whether it can be bought with a stat at all.
     * Mirrors `@Readonly fun isPurchasable(cityConstructions: CityConstructions): Boolean`.
     */
    virtual bool isPurchasable(const logic::city::CityConstructions& cityConstructions) const;

    /** Mirrors `@Readonly fun canBePurchasedWithAnyStat(city: City): Boolean`. */
    virtual bool canBePurchasedWithAnyStat(const logic::city::City& city) const;

    /**
     * Same as [getBaseGoldCost], but without game-specific modifiers.
     * Mirrors `@Readonly fun getCivilopediaGoldCost(): Int`.
     */
    virtual int getCivilopediaGoldCost() const;

    /**
     * Rush-buying gold cost formula prior to civ/city discounts.
     * Mirrors `@Readonly fun getBaseGoldCost(civInfo: Civilization, city: City?): Double`.
     */
    virtual double getBaseGoldCost(const logic::civilization::Civilization& civInfo,
                                   const logic::city::City* city) const;

    /** Mirrors `@Readonly fun getBaseBuyCost(city: City, stat: Stat): Float?`. */
    virtual std::optional<float> getBaseBuyCost(const logic::city::City& city,
                                                stats::Stat stat) const;

    /** Mirrors `@Readonly fun getCostForConstructionsIncreasingInPrice(baseCost, increaseCost, previouslyBought): Int`. */
    virtual int getCostForConstructionsIncreasingInPrice(int baseCost,
                                                         int increaseCost,
                                                         int previouslyBought) const;

    /**
     * Mirrors `@Readonly fun getMatchingUniquesNotConflicting(uniqueType: UniqueType, gameContext: GameContext): Sequence<Unique>`.
     */
    std::vector<const unique::Unique*> getMatchingUniquesNotConflicting(
        unique::UniqueType uniqueType,
        const unique::GameContext& gameContext) const;

    /** Mirrors `@Readonly override fun requiredResources(state: GameContext): Set<String>`. */
    gdx::OrderedSet<std::string> requiredResources(
        const unique::GameContext& state = unique::GameContext::emptyState()) const override;

    /** Mirrors `@Readonly override fun getStockpiledResourceRequirements(state: GameContext): Counter<String>`. */
    Counter<std::string> getStockpiledResourceRequirements(
        const unique::GameContext& state) const override;
};

} // namespace unciv::models::ruleset
