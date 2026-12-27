#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city {

/**
 * City constructions manager handling built buildings, in-progress production points,
 * thread-safe construction queue snapshots, purchasing, rush-buying, wonder refunds,
 * and `UniqueType::CreatesOneImprovement` tile markers.
 *
 * Mirrors `com.unciv.logic.city.CityConstructions : IsPartOfGameInfoSerialization` 1:1.
 */
class CityConstructions {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Maximum number of entries allowed in the city construction queue. */
    static constexpr int queueMaxSize = 10;

    /** Thrown by [getConstruction] when a construction name matches no building, unit, or perpetual item. */
    class NotBuildingOrUnitException : public std::runtime_error {
    public:
        explicit NotBuildingOrUnitException(const std::string& message)
            : std::runtime_error(message) {}
    };

    /** Structured view of the `FormattedLine` produced by [getProductionMarkup]. */
    struct ProductionMarkupLine {
        std::string text;
        std::string link;

        bool isEmpty() const noexcept { return text.empty() && link.empty(); }
        nlohmann::json toJson() const;

        bool operator==(const ProductionMarkupLine& other) const = default;
        bool operator!=(const ProductionMarkupLine& other) const = default;
    };

    // --- Non-Serialized Properties ---

    /** Transient back-pointer to the owning [City] (`@Transient lateinit var city: City`). */
    City* city = nullptr;

    /** Aggregated unique map of all currently built buildings in this city. */
    models::ruleset::unique::UniqueMap builtBuildingUniqueMap;

    // --- Serialized Fields ---

    gdx::OrderedSet<std::string> builtBuildings;
    gdx::OrderedMap<std::string, int> inProgressConstructions;
    bool currentConstructionIsUserSet = false;
    int productionOverflow = 0;

    /**
     * Maps cities by id to the set of buildings they received (by nation equivalent name).
     * Source: `UniqueType::GainFreeBuildings`.
     */
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> freeBuildingsProvidedFromThisCity;

    // --- Lifecycle ---

    CityConstructions();
    CityConstructions(const CityConstructions& other);
    CityConstructions& operator=(const CityConstructions& other);
    CityConstructions(CityConstructions&& other) noexcept;
    CityConstructions& operator=(CityConstructions&& other) noexcept;
    ~CityConstructions() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    // --- Queue snapshot & synchronized editing ---

    /** Returns an immutable snapshot of the construction queue (thread-safe single read). */
    std::shared_ptr<const std::vector<std::string>> getConstructionQueueSnapshot() const;

    /** Returns a copy of the current construction queue. */
    std::vector<std::string> getConstructionQueue() const;

    /** Replaces the entire construction queue atomically (intended for deserialization and tests). */
    void setConstructionQueue(std::vector<std::string> queue);

    /** Returns the top queue entry receiving production points, or `""` if empty. */
    std::string currentConstructionName() const;

    /** Replaces the top queue entry (or appends if empty) atomically. */
    void setCurrentConstruction(const std::string& value);

    /**
     * Applies [edit] to a fresh copy of the construction queue and swaps it in atomically.
     * Mirrors `@Synchronized fun editQueue(edit: MutableList<String>.() -> Unit)`.
     */
    void editQueue(const std::function<void(std::vector<std::string>&)>& edit);

    // --- Pure / readonly queries ---

    /** Deep-clones all serialized fields (transients are left uninitialized). */
    CityConstructions clone() const;

    /** All ruleset buildings currently buildable in this city. */
    std::vector<const models::ruleset::Building*> getBuildableBuildings() const;

    /** All ruleset units currently constructable in this city. */
    std::vector<const models::ruleset::unit::BaseUnit*> getConstructableUnits() const;

    /** Returns [StatTreeNode] of [models::stats::Stats] provided by all built buildings in city. */
    StatTreeNode getStats() const;

    /** Returns maintenance cost of all built non-free buildings after modifiers. */
    float getMaintenanceCosts() const;

    /**
     * Builds a Civilopedia-linkable `FormattedLine` JSON entry for the current construction.
     * Mirrors `@Readonly fun getProductionMarkup(ruleset: Ruleset): FormattedLine`.
     */
    nlohmann::json getProductionMarkup(const models::ruleset::Ruleset& ruleset) const;

    /** Strongly typed variant of [getProductionMarkup]. */
    ProductionMarkupLine getProductionMarkupLine(const models::ruleset::Ruleset& ruleset) const;

    /** Resolves the current construction object (returns `PerpetualConstruction::Idle` when empty). */
    const models::ruleset::IConstruction& getCurrentConstruction() const;

    /** Returns true if [buildingName] is currently built in this city. */
    bool isBuilt(const std::string& buildingName) const;

    /** Returns true if [constructionName] is the top queue entry receiving production points. */
    bool isBeingConstructed(std::string_view constructionName) const;

    /** Returns true if [constructionName] is queued but not the top queue entry. */
    bool isEnqueuedForLater(std::string_view constructionName) const;

    /** Returns true if [constructionName] is anywhere in the construction queue. */
    bool isBeingConstructedOrEnqueued(std::string_view constructionName) const;

    /** Returns true if the construction queue has reached [queueMaxSize]. */
    bool isQueueFull() const;

    /** Queue snapshot without its first occurrence of [constructionName]. */
    std::vector<std::string> queueWithoutOneOf(const std::string& constructionName) const;

    /** Same on an explicit [queue] snapshot taken once by the caller. */
    std::vector<std::string> queueWithoutOneOf(const std::vector<std::string>& queue,
                                               const std::string& constructionName) const;

    /** Returns true if currently constructing a World Wonder (`BuildingType::Wonder`). */
    bool isBuildingWonder() const;

    /** Returns true if current construction is non-perpetual and lacks `CannotBeHurried`. */
    bool canBeHurried() const;

    /** Returns true if [constructionQueueIndex] is the first queue occurrence of [name]. */
    bool isFirstConstructionOfItsKind(int constructionQueueIndex, const std::string& name) const;
    bool isFirstConstructionOfItsKind(const std::vector<std::string>& queue,
                                      int constructionQueueIndex,
                                      const std::string& name) const;

    /** Resolves [constructionName] to a ruleset Building, BaseUnit, or PerpetualConstruction. */
    const models::ruleset::IConstruction& getConstruction(
        const std::string& constructionName) const;

    /** Returns snapshot list of all currently built ruleset [Building] objects. */
    std::vector<const models::ruleset::Building*> getBuiltBuildings() const;

    /** Checks if city contains [buildingNameOrUnique], a unique replacement of it, or a building with that tag unique. */
    bool containsBuildingOrEquivalent(const std::string& buildingNameOrUnique) const;

    /** Returns stored production work for [constructionName] (or global contributions for International Projects). */
    int getWorkDone(const std::string& constructionName) const;

    /** Returns remaining production required for [constructionName]. */
    int getRemainingWork(const std::string& constructionName,
                         bool useStoredProduction = true) const;

    /** Returns turns remaining to finish [constructionName]. */
    int turnsToConstruction(const std::string& constructionName,
                            bool useStoredProduction = true) const;

    /** Returns effective city production if [constructionName] were the active construction. */
    int productionForConstruction(const std::string& constructionName) const;

    /** Returns the cheapest regular building related to [stat] that is buildable or queued, or `nullptr`. */
    const models::ruleset::Building* cheapestStatBuilding(models::stats::Stat stat) const;

    // --- State-changing functions ---

    /** Resolves `builtBuildings` names into ruleset objects and builds `builtBuildingUniqueMap`. */
    void setTransients();

    /** Adds [productionToAdd] hammers to current construction, international project, or overflow. */
    void addProductionPoints(int productionToAdd);

    /** Validates queue and completes current construction if stored production is sufficient. */
    void constructIfEnough();

    /** End-of-turn production accumulation and construction-start triggers. */
    void endTurn(const models::stats::Stats& cityStats);

    /** Removes unbuildable/resource-lacking entries from the queue and cleans orphaned markers. */
    void validateConstructionQueue();

    /** Refunds obsolete wonders, transfers obsolete unit progress to upgrades, and prunes invalid work. */
    void validateInProgressConstructions();

    /**
     * Completes [construction], placing unit/building, applying saved promotions,
     * clearing progress, dispatching notifications/alerts.
     * @return false if a constructed unit could not be placed.
     */
    bool completeConstruction(const models::ruleset::INonPerpetualConstruction& construction);

    /** Adds building by name (throws if missing from ruleset). */
    void addBuilding(const std::string& buildingName);

    /**
     * Adds [building] to this city, scaling health, updating uniques, placing `CreatesOneImprovement`,
     * triggering uniques, applying Korean science boost, reassigning population, and granting free buildings.
     */
    void addBuilding(const models::ruleset::Building& building, bool tryAddFreeBuildings = true);

    /** Triggers one-time and `TriggerUponConstructingBuilding*` uniques for [building]. */
    void triggerNewBuildingUniques(const models::ruleset::Building& building);

    /** Removes a built building by name if present in the ruleset. */
    void removeBuilding(const std::string& buildingName);

    /** Removes [building] from this city, removing any `CreatesOneImprovement` improvement and updating uniques. */
    void removeBuilding(const models::ruleset::Building& building);

    /** Purchases a construction by name using [stat] (default Gold). */
    bool purchaseConstruction(const std::string& constructionName,
                              int queuePosition,
                              bool autoChooseNextConstruction,
                              models::stats::Stat stat = models::stats::Stat::Gold,
                              map::tile::Tile* tile = nullptr);

    /** Purchases [construction] using [stat] (default Gold). */
    bool purchaseConstruction(const models::ruleset::INonPerpetualConstruction& construction,
                              int queuePosition,
                              bool autoChooseNextConstruction,
                              models::stats::Stat stat = models::stats::Stat::Gold,
                              map::tile::Tile* tile = nullptr);

    /** Authoritative check whether [construction] can currently be bought with [stat] at [constructionBuyCost]. */
    bool isConstructionPurchaseAllowed(
        const models::ruleset::INonPerpetualConstruction& construction,
        models::stats::Stat stat,
        int constructionBuyCost) const;

    /** Returns true if purchase is otherwise allowed except for unit placement being blocked. */
    bool isConstructionPurchaseBlockedByUnit(
        const models::ruleset::INonPerpetualConstruction& construction) const;

    /** Invokes production automation when appropriate and auto-marks `CreatesOneImprovement` tiles. */
    void chooseNextConstruction();

    /** Returns true if this city may mark [tile] to create [improvement]. */
    bool canPlaceCreateOneImprovementOn(const models::ruleset::tile::TileImprovement& improvement,
                                        const map::tile::Tile& tile) const;

    /**
     * Marks [tile] for `UniqueType::CreatesOneImprovement`.
     * Throws `std::logic_error` if [tile] does not belong to this city.
     */
    bool tryPlaceCreateOneImprovementMarker(
        const models::ruleset::tile::TileImprovement& improvement,
        map::tile::Tile& tile);

    /** Checks if [construction] can be appended/inserted into the queue. */
    bool canAddToQueue(const models::ruleset::IConstruction& construction) const;
    bool canAddToQueue(const models::ruleset::IConstruction& construction,
                       const std::vector<std::string>& queue) const;

    /** Returns true if the queue is empty or top entry is `PerpetualConstruction::Idle`. */
    bool isQueueEmptyOrIdle() const;

    /** Adds [construction] to the end or top of the queue with full validation and improvement marking. */
    void addToQueue(const models::ruleset::IConstruction& construction,
                    bool addToTop = false,
                    map::tile::Tile* tile = nullptr);

    /** Adds construction named [constructionName] to the end of the queue. */
    void addToQueue(const std::string& constructionName, map::tile::Tile* tile = nullptr);

    /** Removes one entry at [constructionQueueIndex], handling Idle fallback and improvement unmarking. */
    void removeFromQueue(int constructionQueueIndex, bool automatic);

    /** Removes every queue entry matching [constructionName]. */
    void removeAllByName(const std::string& constructionName);

    /** Empties the entire queue and triggers [chooseNextConstruction]. */
    void removeAll();

    /** Moves entry at [constructionQueueIndex] to index 0. */
    void moveEntryToTop(int constructionQueueIndex);

    /** Moves entry at [constructionQueueIndex] to the end (or just before a trailing perpetual entry). */
    void moveEntryToEnd(int constructionQueueIndex);

    /** Swaps entry at [constructionQueueIndex] one slot earlier and returns its new index. */
    int raisePriority(int constructionQueueIndex);

    /** Swaps entry at [constructionQueueIndex] one slot later and returns its new index. */
    int lowerPriority(int constructionQueueIndex);

    /** Removes one queued building creating [improvement] without touching tile markers. */
    void removeCreateOneImprovementConstruction(const std::string& improvement);

    /** Finds the tile currently marked for creating [improvementName], or `nullptr`. */
    map::tile::Tile* getTileForImprovement(const std::string& improvementName) const;

    // --- JSON serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static CityConstructions fromJson(const nlohmann::json& j);

    bool operator==(const CityConstructions& other) const;
    bool operator!=(const CityConstructions& other) const { return !(*this == other); }

private:
    std::vector<std::string> validatedCopyOf(const std::vector<std::string>& queueSnapshot);
    void validateCreatesOneImprovementMarkers();
    void removeImprovementForBuilding(const models::ruleset::Building& building);
    void constructionBegun(const models::ruleset::IConstruction& construction);
    void updateUniques(bool onLoadGame = false);
    void removeCurrentConstruction();
    bool isLastConstructionPerpetual() const;
    void markTileForCreatesOneImprovement(const models::ruleset::IConstruction& construction,
                                          map::tile::Tile* tile);
    void applyCreateOneImprovement(const models::ruleset::Building& building,
                                   bool removeOnly = false);

    mutable std::recursive_mutex queueMutex_;
    std::shared_ptr<const std::vector<std::string>> constructionQueue_;

    mutable std::mutex buildingObjectsMutex_;
    std::vector<const models::ruleset::Building*> builtBuildingObjects_;

    mutable std::mutex filterCacheMutex_;
    mutable std::unordered_map<std::string, bool> containedBuildingFiltersCache_;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const CityConstructions& constructions);
void from_json(const nlohmann::json& j, CityConstructions& constructions);

} // namespace unciv::logic::city
