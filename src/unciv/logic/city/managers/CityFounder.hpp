#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::logic::city::managers {

/**
 * Handles founding new cities, city name generation/borrowing, starting buildings and
 * population, pantheon pressure initialization, proximity updates, diplomatic border alerts,
 * and `TriggerUponFoundingCity` unique activation.
 *
 * Mirrors `com.unciv.logic.city.managers.CityFounder` 1:1.
 */
class CityFounder {
public:
    /** Constants mirroring `CityFounder.NamingConstants`. */
    struct NamingConstants {
        /** Prefixes to add when every base name is taken, in order. */
        static const std::vector<std::string>& prefixes();

        /** Last-resort fallback city name when a ruleset defines no usable city names. */
        static constexpr const char* fallback = "City Without A Name";
    };

    CityFounder() = default;
    CityFounder(const CityFounder&) = default;
    CityFounder& operator=(const CityFounder&) = default;
    CityFounder(CityFounder&&) noexcept = default;
    CityFounder& operator=(CityFounder&&) noexcept = default;
    ~CityFounder() = default;

    /**
     * Founds a new city owned by [civInfo] at [cityLocation], optionally founded by [unit].
     * Registers the created city on [civInfo] via `City::RuntimeHooks::addCivCity` and returns
     * the shared pointer to the newly founded [City].
     *
     * Mirrors `fun foundCity(civInfo: Civilization, cityLocation: HexCoord, unit: MapUnit? = null): City`.
     */
    std::shared_ptr<City> foundCity(civilization::Civilization& civInfo,
                                    const map::HexCoord& cityLocation,
                                    map::mapunit::MapUnit* unit = nullptr);

private:
    /**
     * Generates and returns a new city name for [foundingCiv], taking used names across
     * [aliveCivs] into consideration, supporting `UniqueType::BorrowsCityNames` and prefix
     * repetition up to 10 levels. Returns `std::nullopt` if all options are exhausted.
     */
    std::optional<std::string> generateNewCityName(
        const civilization::Civilization& foundingCiv,
        const std::vector<const civilization::Civilization*>& aliveCivs) const;

    /** Borrows a city name from another major civilization (in-game first, then ruleset-wide). */
    std::optional<std::string> borrowCityName(
        const civilization::Civilization& foundingCiv,
        const std::vector<const civilization::Civilization*>& aliveCivs,
        const std::unordered_set<std::string>& usedCityNames) const;

    /** Adds capital indicator (if first city), era settler buildings, and free civ buildings. */
    void addStartingBuildings(City& city,
                              civilization::Civilization& civInfo,
                              const std::string& startingEra);

    /** Sets `DiplomacyFlags.SettledCitiesNearUs` on aware major civs with cities within 6 tiles. */
    void triggerCitiesSettledNearOtherCiv(City& city);
};

} // namespace unciv::logic::city::managers
