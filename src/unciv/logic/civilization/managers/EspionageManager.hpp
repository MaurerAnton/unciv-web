#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Manages a [Civilization]'s espionage agents, eras for which spies have been earned,
 * spy naming, spy vision tiles, stealable technology queries, and spy recall operations.
 *
 * Mirrors `com.unciv.logic.civilization.managers.EspionageManager : IsPartOfGameInfoSerialization` 1:1.
 */
class EspionageManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `EspionageManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `City`, `TechManager`) so header dependencies
     * remain strictly acyclic.
     *
     * Callbacks overlapping with lower-layer registries (`Spy::RuntimeHooks`,
     * `CityReligionManager::RuntimeHooks`, `CityExpansionManager::RuntimeHooks`,
     * `ExploredRegion::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `Building::RuntimeHooks`, `BaseUnit::RuntimeHooks`,
     * `GameContext::RuntimeHooks`) automatically fall back to those registries when left unset.
     */
    struct RuntimeHooks {
        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `&civ.nation`. */
        std::function<const models::ruleset::nation::Nation*(const Civilization&)> getCivNation;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const Civilization&, const map::tile::Tile&)> civHasExplored;

        /** Mirrors `civ.getMatchingUniques(uniqueType)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        // --- Civilization TechManager ---
        /** Mirrors `civ.tech.techsResearched`. */
        std::function<std::vector<std::string>(const Civilization&)> getCivTechsResearched;

        /** Mirrors `civ.tech.isResearched(techName)`. */
        std::function<bool(const Civilization&, std::string_view techName)> isCivTechResearched;

        /** Mirrors `civ.tech.canBeResearched(techName)`. */
        std::function<bool(const Civilization&, std::string_view techName)> canCivResearchTech;

        // --- GameInfo & City ---
        /** Mirrors `gameInfo.getCities()`. */
        std::function<std::vector<const city::City*>(const GameInfo&)> getGameInfoCities;

        /** Mirrors `&city.getCenterTile()`. */
        std::function<map::tile::Tile*(const city::City&)> getCityCenterTile;
    };

    // --- Serialized fields ---

    /**
     * All spies owned by this civilization (`var spyList = ArrayList<Spy>()`).
     * Stored as `std::shared_ptr<models::Spy>` to guarantee pointer stability for `Spy*`
     * handles across turns and safe snapshot iteration in [endTurn].
     */
    std::vector<std::shared_ptr<models::Spy>> spyList;

    /** Eras for which this civilization has already earned a spy (`val erasSpyEarnedFor = LinkedHashSet<String>()`). */
    gdx::OrderedSet<std::string> erasSpyEarnedFor;

    // --- Transient fields ---

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Part of the nextTurnAction of MoveSpies.
     * Stores whether the player has already clicked the dismissal button this turn.
     */
    bool dismissedShouldMoveSpies = false;

    // --- Lifecycle ---

    EspionageManager() = default;
    EspionageManager(const EspionageManager& other);
    EspionageManager& operator=(const EspionageManager& other);
    EspionageManager(EspionageManager&& other) noexcept = default;
    EspionageManager& operator=(EspionageManager&& other) noexcept = default;
    ~EspionageManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `fun clone(): EspionageManager`. Deep-clones spies without copying transients. */
    EspionageManager clone() const;

    /** Initializes transient `civInfo` on this manager and every spy in [spyList]. */
    void setTransients(Civilization& civInfoRef);
    void setTransients(Civilization* civInfoPtr);

    /** Advances all owned spies by one turn over a snapshot of [spyList]. */
    void endTurn();

    /** Picks an unused nation spy name deterministically, or falls back to `"Spy <N>"`. */
    std::string getSpyName() const;

    /** Creates a new spy with [getSpyName] and [getStartingSpyRank], binds transients, and adds it to [spyList]. */
    models::Spy& addSpy();

    /**
     * Returns all tiles within distance 1 of every city where one of our spies is set up.
     * Mirrors `@Readonly fun getTilesVisibleViaSpies(): Sequence<Tile>`.
     */
    std::vector<map::tile::Tile*> getTilesVisibleViaSpies() const;

    /**
     * Returns the set of technologies researched by [otherCiv] that our civilization has not yet
     * researched and can currently research.
     * Mirrors `@Readonly fun getTechsToSteal(otherCiv: Civilization): Set<String>`.
     */
    gdx::OrderedSet<std::string> getTechsToSteal(const Civilization& otherCiv) const;

    /** Mirrors `@Readonly fun getSpiesInCity(city: City): List<Spy>`. */
    std::vector<models::Spy*> getSpiesInCity(const city::City& city) const;

    /** Mirrors `@Readonly fun getStartingSpyRank(): Int`. */
    int getStartingSpyRank() const;

    /**
     * Returns a list of all cities with our set-up spies in them.
     * The list is stable across calls on the same turn.
     * Mirrors `@Readonly fun getCitiesWithOurSpies(): List<City>`.
     */
    std::vector<city::City*> getCitiesWithOurSpies() const;

    /** Mirrors `@Readonly fun getSpyAssignedToCity(city: City): Spy?`. */
    models::Spy* getSpyAssignedToCity(const city::City& city) const;

    /**
     * Determines whether the NextTurnAction MoveSpies should be shown or not.
     * @return `true` if there are idle spies and at least one explored city without an assigned spy.
     */
    bool shouldShowMoveSpies() const;

    /** Mirrors `@Readonly fun getIdleSpies(): List<Spy>`. */
    std::vector<models::Spy*> getIdleSpies() const;

    /**
     * Takes all spies away from their cities (moves them to the hideout).
     * Called when the civ is destroyed.
     */
    void removeAllSpies();

    /**
     * Recalls all spies stationed in any of [otherCiv]'s cities to the hideout.
     *
     * Called when [otherCiv] is destroyed via console `civ remove`.
     * Does not use `CityEspionageManager::removeAllPresentSpies`, so no notifications are sent.
     */
    void recallAllSpiesFrom(const Civilization& otherCiv);

    // --- Equality & JSON serialization ---

    bool equals(const EspionageManager& other) const;
    bool operator==(const EspionageManager& other) const { return equals(other); }
    bool operator!=(const EspionageManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static EspionageManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers `EspionageManager`-backed callbacks into `models::Spy::RuntimeHooks`
     * while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for EspionageManager.
void to_json(nlohmann::json& j, const EspionageManager& manager);
void from_json(const nlohmann::json& j, EspionageManager& manager);

} // namespace unciv::logic::civilization::managers
