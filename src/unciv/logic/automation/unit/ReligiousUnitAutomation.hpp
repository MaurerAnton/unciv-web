#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <optional>
#include <string>
#include <unordered_set>

namespace unciv::logic::automation::unit {

/**
 * Automates religious units: missionaries, inquisitors, and Great Prophets
 * (founding and enhancing religions).
 *
 * Mirrors `com.unciv.logic.automation.unit.ReligiousUnitAutomation` 1:1.
 */
class ReligiousUnitAutomation {
public:
    ReligiousUnitAutomation() = delete;

    /**
     * Optional runtime callbacks decoupling `ReligiousUnitAutomation` from `Automation`
     * and `UnitAutomation`. Both hooks have built-in fallbacks mirroring upstream 1:1 when unset.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `Automation.threatAssessment(assessor, assessed)` returning the `ThreatLevel`
         * ordinal (`0=VeryLow, 1=Low, 2=Medium, 3=High, 4=VeryHigh`).
         */
        std::function<int(const unciv::logic::civilization::Civilization& assessor,
                          const unciv::logic::civilization::Civilization& assessed)>
            threatAssessment;

        /** Mirrors `UnitAutomation.tryEnterOwnClosestCity(unit)`. */
        std::function<bool(map::mapunit::MapUnit& unit)> tryEnterOwnClosestCity;
    };

    /**
     * Automates a missionary [unit]. Tiles in [dangerousTiles] are never chosen as a destination.
     */
    static void automateMissionary(map::mapunit::MapUnit& unit,
                                   const std::unordered_set<map::tile::Tile*>& dangerousTiles);

    /**
     * Automates an inquisitor [unit]. Tiles in [dangerousTiles] are never chosen as a destination.
     */
    static void automateInquisitor(map::mapunit::MapUnit& unit,
                                   const std::unordered_set<map::tile::Tile*>& dangerousTiles);

    /** Moves a religion-founding unit to a non-holy city and invokes `FoundReligion`. */
    static void foundReligion(map::mapunit::MapUnit& unit);

    /** Moves a religion-enhancing unit to an own city center and invokes `EnhanceReligion`. */
    static void enhanceReligion(map::mapunit::MapUnit& unit);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /**
     * Estimate of `CityReligionManager::isProtectedByInquisitor` using only explored tiles
     * and visible units available to [viewer].
     */
    static bool isProbablyProtectedByInquisitor(
        const unciv::logic::city::City& city,
        const unciv::logic::civilization::Civilization& viewer,
        const std::optional<std::string>& fromReligion);

    static unciv::logic::city::City* determineBestInquisitorCityToConvert(const map::mapunit::MapUnit& unit);
};

} // namespace unciv::logic::automation::unit
