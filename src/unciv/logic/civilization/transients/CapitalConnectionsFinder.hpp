#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::civilization::transients {

/** Alias to the canonical `CapitalConnectionMedium` enum defined in `City.hpp`. */
using CapitalConnectionMedium = city::CapitalConnectionMedium;

/**
 * Discovers all cities connected to a [Civilization]'s capital via roads, railroads,
 * and owned harbors (including foreign cities reachable through open borders or
 * non-hostile City-States), tracking which transport mediums reached each city.
 *
 * Mirrors `com.unciv.logic.civilization.transients.CapitalConnectionsFinder` 1:1.
 */
class CapitalConnectionsFinder {
public:
    /**
     * Nested alias mirroring `CapitalConnectionsFinder.CapitalConnectionMedium` 1:1.
     * Enumerators: `Unknown`, `Start`, `Road`, `Railroad`, `Harbor`,
     * `HarborFromRoad`, `HarborFromRailroad`.
     */
    using CapitalConnectionMedium = city::CapitalConnectionMedium;

    /** Set of connection mediums reaching a city (mirrors `EnumSet<CapitalConnectionMedium>`). */
    using MediumSet = gdx::OrderedSet<CapitalConnectionMedium>;

    /** Map from reached [city::City] pointer to the mediums reaching it. */
    using ConnectionMap = gdx::OrderedMap<city::City*, MediumSet>;

    static constexpr std::size_t CAPITAL_CONNECTION_MEDIUM_COUNT =
        city::CAPITAL_CONNECTION_MEDIUM_COUNT;

    /** Snapshot of diplomacy properties needed by `canEnterBordersOf`. */
    struct DiplomacyBorderInfo {
        diplomacy::DiplomaticStatus diplomaticStatus = diplomacy::DiplomaticStatus::Peace;
        bool hasOpenBorders = false;
    };

    /**
     * Optional runtime callbacks decoupling `CapitalConnectionsFinder` from complete
     * higher-layer definitions (`Civilization`, `GameInfo`, `DiplomacyManager`, `Timers`)
     * so header dependencies remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `TechManager::RuntimeHooks`, `ReligionManager::RuntimeHooks`,
     * `GreatPersonManager::RuntimeHooks`, `VictoryManager::RuntimeHooks`,
     * `PopupAlert::RuntimeHooks`, `Unique::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `GameContext::RuntimeHooks`)
     * when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling ---
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        // --- GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.getCities()`. */
        std::function<std::vector<city::City*>(const GameInfo&)> getGameInfoCities;

        // --- Civilization ---
        /** Mirrors `civ.getCapital()`. */
        std::function<city::City*(const Civilization&)> getCivCapital;

        /** Mirrors `civ.tech.isResearched(techName)`. */
        std::function<bool(const Civilization&, std::string_view techName)> isCivTechResearched;

        /** Mirrors `civ.isBarbarian`. */
        std::function<bool(const Civilization&)> isCivBarbarian;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization&)> isCivCityState;

        // --- Diplomacy ---
        /**
         * Mirrors `civ.getDiplomacyManager(otherCiv)`: returns `std::nullopt` if [otherCiv]
         * has not been encountered yet, otherwise its diplomatic status and open-borders flag.
         */
        std::function<std::optional<DiplomacyBorderInfo>(const Civilization& civ,
                                                         const Civilization& otherCiv)>
            getDiplomacyBorderInfo;

        /** Optional granular fallback mirroring `civ.getDiplomacyManager(otherCiv) != null`. */
        std::function<bool(const Civilization& civ, const Civilization& otherCiv)> civKnowsCiv;

        /** Optional granular fallback mirroring `civ.getDiplomacyManager(otherCiv)!!.diplomaticStatus`. */
        std::function<diplomacy::DiplomaticStatus(const Civilization& civ,
                                                  const Civilization& otherCiv)>
            getDiplomaticStatus;

        /** Optional granular fallback mirroring `civ.getDiplomacyManager(otherCiv)!!.hasOpenBorders`. */
        std::function<bool(const Civilization& civ, const Civilization& otherCiv)> hasOpenBorders;
    };

    // --- Enum companion helpers mirroring Kotlin `CapitalConnectionMedium` properties ---

    static const std::array<CapitalConnectionMedium, CAPITAL_CONNECTION_MEDIUM_COUNT>&
    mediumEntries();

    /** Mirrors `CapitalConnectionMedium.roadType`. */
    static map::tile::RoadStatus roadType(CapitalConnectionMedium medium) noexcept {
        return city::capitalConnectionMediumRoadType(medium);
    }

    /** Mirrors `CapitalConnectionMedium.checkRailroad`. */
    static bool checkRailroad(CapitalConnectionMedium medium) noexcept {
        return city::capitalConnectionMediumCheckRailroad(medium);
    }

    /** Canonical enum constant name (`CapitalConnectionMedium.name`). */
    static const std::string& mediumName(CapitalConnectionMedium medium) {
        return city::capitalConnectionMediumName(medium);
    }

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static CapitalConnectionMedium mediumValueOf(std::string_view name);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<CapitalConnectionMedium> mediumSafeValueOf(std::string_view name);

    // --- Lifecycle ---

    explicit CapitalConnectionsFinder(Civilization& civInfo);
    explicit CapitalConnectionsFinder(Civilization* civInfo);
    CapitalConnectionsFinder(const CapitalConnectionsFinder&) = default;
    CapitalConnectionsFinder& operator=(const CapitalConnectionsFinder&) = default;
    CapitalConnectionsFinder(CapitalConnectionsFinder&&) noexcept = default;
    CapitalConnectionsFinder& operator=(CapitalConnectionsFinder&&) noexcept = default;
    ~CapitalConnectionsFinder() = default;

    /**
     * Runs breadth-first searches starting from `civInfo.getCapital()` across harbors,
     * railroads, and roads to compute all cities connected to the capital and the mediums
     * by which each city was reached.
     *
     * Mirrors `fun find(): Map<City, EnumSet<CapitalConnectionMedium>>`.
     */
    ConnectionMap find();

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initialize();

    void checkRoad(city::City& cityToConnectFrom);
    void checkRailroad(city::City& cityToConnectFrom);
    void checkHarbor(city::City& cityToConnectFrom);

    static bool containsHarbor(const city::City& city);

    void check(city::City& cityToConnectFrom,
               CapitalConnectionMedium transportType,
               std::optional<CapitalConnectionMedium> overridingTransportType,
               const std::function<bool(const map::tile::Tile&)>& tileFilter,
               const std::function<bool(const city::City&)>& cityFilter);

    void addCityIfFirstEncountered(city::City* reachedCity);

    bool wasPreviouslyReached(
        const city::City& city,
        CapitalConnectionMedium transportType,
        std::optional<CapitalConnectionMedium> overridingTransportType) const;

    void addMedium(city::City* city, CapitalConnectionMedium transportType);

    bool canEnterBordersOf(const Civilization& otherCiv) const;

    Civilization* civInfo_ = nullptr;
    std::vector<city::City*> citiesToCheck_;
    ConnectionMap citiesReachedToMediums_;
    std::vector<city::City*> newCitiesToCheck_;

    /** All cities we want to know about, including our own. */
    std::vector<city::City*> openBordersCivCities_;

    const models::ruleset::Ruleset* ruleset_ = nullptr;
    bool roadIsResearched_ = false;
    bool railroadIsResearched_ = false;
};

} // namespace unciv::logic::civilization::transients
