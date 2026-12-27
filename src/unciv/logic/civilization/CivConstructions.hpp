#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * Tracks civilization-wide construction counters (increasing-price purchases and
 * increasing-cost builds), persisted free buildings granted by nation-wide uniques,
 * and empire-wide constructed object counts.
 *
 * Mirrors `com.unciv.logic.civilization.CivConstructions : IsPartOfGameInfoSerialization` 1:1.
 */
class CivConstructions {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `CivConstructions` from complete `Civilization`,
     * `GameInfo`, `City`, `CityConstructions`, and `UnitManager` definitions so header
     * dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`, `BaseUnit::RuntimeHooks`,
     * `IConstruction::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, and `Milestone::RuntimeHooks` when unset here.
     */
    struct RuntimeHooks {
        // --- Civilization & GameInfo ---
        /** Mirrors `civInfo.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&civInfo.gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const Civilization&)> getCivRuleset;

        /** Mirrors `civInfo.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civInfo.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civInfo.units.getCivUnits()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;

        /** Mirrors `civInfo.getMatchingUniques(uniqueType, gameContext)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;

        /** Mirrors `civInfo.getEquivalentBuilding(buildingName)`. */
        std::function<const models::ruleset::Building*(const Civilization&,
                                                       const std::string& buildingName)>
            getCivEquivalentBuildingByName;

        /** Mirrors `civInfo.getEquivalentBuilding(building)`. */
        std::function<const models::ruleset::Building*(const Civilization&,
                                                       const models::ruleset::Building& building)>
            getCivEquivalentBuilding;

        /** Mirrors `&civInfo.victoryManager`. */
        std::function<const managers::VictoryManager*(const Civilization&)> getCivVictoryManager;

        /** Optional direct override mirroring `civInfo.victoryManager.currentsSpaceshipParts[name]`. */
        std::function<int(const Civilization&, const std::string& constructionName)>
            getCivSpaceshipPartCount;

        // --- City & CityConstructions ---
        /** Mirrors `city.id`. */
        std::function<std::string(const city::City&)> getCityId;

        /** Mirrors `city.civ`. */
        std::function<Civilization*(const city::City&)> getCityCiv;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const city::City&)> getCityState;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const city::City&, std::string_view filter)> cityMatchesInFilter;

        /** Mirrors `city.getLocalMatchingUniques(uniqueType, gameContext)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const city::City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCityLocalMatchingUniques;

        /** Mirrors `&city.cityConstructions` (const view). */
        std::function<const city::CityConstructions*(const city::City&)> getCityConstructions;

        /** Mirrors `city.cityConstructions.constructionQueue`. */
        std::function<std::vector<std::string>(const city::City&)> getCityConstructionQueue;

        /** Mirrors `city.cityConstructions.freeBuildingsProvidedFromThisCity[cityId]`. */
        std::function<gdx::OrderedSet<std::string>(const city::City& providerCity,
                                                   const std::string& targetCityId)>
            getCityFreeBuildingsProvidedFromThisCity;

        /** Mirrors `city.cityConstructions.freeBuildingsProvidedFromThisCity.addToMapOfSets(cityId, buildingName)`. */
        std::function<void(city::City& providerCity,
                           const std::string& targetCityId,
                           const std::string& buildingName)>
            addFreeBuildingProvidedFromCity;

        /** Mirrors `city.cityConstructions.cheapestStatBuilding(stat)`. */
        std::function<const models::ruleset::Building*(const city::City&, models::stats::Stat)>
            getCityCheapestStatBuilding;

        /** Mirrors `city.cityConstructions.containsBuildingOrEquivalent(buildingName)`. */
        std::function<bool(const city::City&, const std::string& buildingName)>
            cityContainsBuildingOrEquivalent;

        /** Mirrors `building.isBuildable(city.cityConstructions)`. */
        std::function<bool(const city::City&, const models::ruleset::Building&)>
            isBuildingBuildableInCity;

        /** Mirrors `city.cityConstructions.completeConstruction(building)`. */
        std::function<bool(city::City&, const models::ruleset::Building&)> completeCityConstruction;
    };

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /** Maps construction names to the amount of times bought. */
    models::Counter<std::string> boughtItemsWithIncreasingPrice;

    /** Maps construction names to the amount of times built. */
    models::Counter<std::string> builtItemsWithIncreasingCost;

    CivConstructions() = default;
    CivConstructions(const CivConstructions&) = default;
    CivConstructions& operator=(const CivConstructions&) = default;
    CivConstructions(CivConstructions&&) noexcept = default;
    CivConstructions& operator=(CivConstructions&&) noexcept = default;
    ~CivConstructions() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `fun clone(): CivConstructions`. */
    CivConstructions clone() const;

    /** Mirrors `fun setTransients(civInfo: Civilization)`. */
    void setTransients(Civilization& civ);
    void setTransients(Civilization* civ) noexcept { civInfo = civ; }

    /** Mirrors `fun startTurn()`. */
    void startTurn();

    /** Mirrors `fun tryAddFreeBuildings()`. */
    void tryAddFreeBuildings();

    /** Gets a set of all building names the [city] has for free, from nationwide sources or buildings in other cities. */
    gdx::OrderedSet<std::string> getFreeBuildingNames(const city::City& city) const;

    /** Tests whether the [city] has [building] for free, from nationwide sources or buildings in other cities. */
    bool hasFreeBuilding(const city::City& city, const models::ruleset::Building& building) const;

    /** Grants up to [amount] cities (including previously granted) the cheapest buildable [stat] building for free. */
    void addFreeStatBuildings(models::stats::Stat stat, int amount);

    /** Grants up to [amount] cities (including previously granted) the civ-equivalent of [building] for free. */
    void addFreeBuildings(const models::ruleset::Building& building, int amount);

    /** Applies `UniqueType::GainFreeBuildings` and `UniqueType::GainBuildingWhereBuildable` across all cities. */
    void addFreeBuildings();

    /**
     * Calculates a civ-wide total for [objectToCount].
     *
     * Counts:
     * - "Spaceship part" units added to "spaceship" in capital
     * - Built buildings or those in a construction queue
     * - Units on the map, and every copy in a construction queue (each queued copy becomes a unit)
     *
     * @param checkedCity The city the count is made for, if any.
     * @param checkedCityQueue If given, this is taken as [checkedCity]'s queue instead of its current one.
     */
    int countConstructedObjects(const models::ruleset::INonPerpetualConstruction& objectToCount,
                                const city::City* checkedCity = nullptr,
                                const std::vector<std::string>* checkedCityQueue = nullptr) const;

    // Read-only accessors to persisted private maps for inspection/testing
    const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>& getFreeBuildings()
        const noexcept {
        return freeBuildings_;
    }
    const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>&
    getFreeStatBuildingsProvided() const noexcept {
        return freeStatBuildingsProvided_;
    }
    const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>&
    getFreeSpecificBuildingsProvided() const noexcept {
        return freeSpecificBuildingsProvided_;
    }

    bool operator==(const CivConstructions& other) const {
        return boughtItemsWithIncreasingPrice == other.boughtItemsWithIncreasingPrice &&
               builtItemsWithIncreasingCost == other.builtItemsWithIncreasingCost &&
               freeBuildings_ == other.freeBuildings_ &&
               freeStatBuildingsProvided_ == other.freeStatBuildingsProvided_ &&
               freeSpecificBuildingsProvided_ == other.freeSpecificBuildingsProvided_;
    }
    bool operator!=(const CivConstructions& other) const { return !(*this == other); }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static CivConstructions fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Enumerates free building names for [cityId], stopping early if [visitor] returns true. */
    void forEachFreeBuildingName(
        const std::string& cityId,
        const std::function<bool(const std::string&)>& visitor) const;

    /** Tests whether a city by [cityId] has a building named [buildingName] for free. */
    bool hasFreeBuildingByName(const std::string& cityId, std::string_view buildingName) const;

    /** Records civ-equivalent [building] as free for [cityId] in [freeBuildings_]. */
    void addFreeBuilding(const std::string& cityId, const std::string& building);

    void addFreeStatsBuildings();
    void addFreeSpecificBuildings();

    /**
     * Maps cities by id to a set of all free buildings by name they contain.
     * The building name is the Nation-specific equivalent if available.
     * Sources: `UniqueType::FreeStatBuildings` and `UniqueType::FreeSpecificBuildings`.
     * Persisted and never cleared or elements removed (per civ and game).
     */
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> freeBuildings_;

    /**
     * Maps stat names to a set of cities by id that have received a building of that stat.
     * Source: `UniqueType::FreeStatBuildings`.
     * Persisted and never cleared or elements removed (per civ and game).
     */
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> freeStatBuildingsProvided_;

    /**
     * Maps buildings by name to a set of cities by id that have received that building.
     * The building name is the Nation-specific equivalent if available.
     * Source: `UniqueType::FreeSpecificBuildings`.
     * Persisted and never cleared or elements removed (per civ and game).
     */
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> freeSpecificBuildingsProvided_;
};

void to_json(nlohmann::json& j, const CivConstructions& constructions);
void from_json(const nlohmann::json& j, CivConstructions& constructions);

} // namespace unciv::logic::civilization
