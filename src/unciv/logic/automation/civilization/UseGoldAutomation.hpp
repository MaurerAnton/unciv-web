#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <functional>
#include <utility>
#include <vector>

// Forward declaration for higher-layer view wrapper in its exact upstream namespace.
namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * AI treasury spending automation: upgrades units, marries or gifts gold to city-states,
 * rush-buys city constructions with favorable hurry cost modifiers, and purchases
 * high-value border tiles.
 *
 * Mirrors `com.unciv.logic.automation.civilization.UseGoldAutomation` 1:1.
 */
class UseGoldAutomation {
public:
    UseGoldAutomation() = delete;

    /**
     * Optional runtime callbacks decoupling `UseGoldAutomation` from sibling automation modules
     * (`UnitAutomation`, `MotivationToAttackAutomation`, `NextTurnAutomation`) and `unciv::view`.
     * Complete built-in native fallbacks are used for `tryUpgradeUnit` and `valueCityStateAlliance`
     * when left unset.
     */
    struct RuntimeHooks {
        /** Mirrors `UnitAutomation.tryUpgradeUnit(unit)`. */
        std::function<bool(map::mapunit::MapUnit&)> tryUpgradeUnit;

        /** Mirrors `MotivationToAttackAutomation.hasAtLeastMotivationToAttack(civ, targetCiv, minMotivation)`. */
        std::function<float(const logic::civilization::Civilization&,
                            const logic::civilization::Civilization&,
                            float)>
            hasAtLeastMotivationToAttack;

        /** Mirrors `NextTurnAutomation.valueCityStateAlliance(civ, cityState, includeQuests)`. */
        std::function<int(const logic::civilization::Civilization&,
                          const logic::civilization::Civilization&,
                          bool includeQuests)>
            valueCityStateAlliance;

        /** Mirrors `civView.getCiv()`. */
        std::function<logic::civilization::Civilization*(view::CivView&)> getCivViewCiv;
    };

    /** Allows AI to spend gold on unit upgrades, city-state influence/marriage, constructions, and tiles. */
    static void useGold(logic::civilization::Civilization& civ);

    /** View overload forwarding via `RuntimeHooks::getCivViewCiv`. */
    static void useGold(view::CivView& civView);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void useGoldForCityStates(logic::civilization::Civilization& civ);
    static void maybeBuyCityTiles(logic::civilization::Civilization& civInfo);

    static std::vector<std::pair<map::tile::Tile*, gdx::OrderedSet<logic::city::City*>>>
    getHighlyDesirableTilesToCityMap(const logic::civilization::Civilization& civInfo);

    static int getPotentialProductionBuyCost(const logic::civilization::Civilization& civ);
    static int getAverageTileBuyCost(const logic::civilization::Civilization& civ);
    static void tryGainInfluence(logic::civilization::Civilization& civInfo,
                                 logic::civilization::Civilization& cityState);

    static bool invokeTryUpgradeUnit(map::mapunit::MapUnit& unit);
    static float invokeHasAtLeastMotivationToAttack(
        const logic::civilization::Civilization& civ,
        const logic::civilization::Civilization& otherCiv,
        float minimumMotivation);
    static int invokeValueCityStateAlliance(const logic::civilization::Civilization& civ,
                                            const logic::civilization::Civilization& cityState,
                                            bool includeQuests);

    static bool tryUpgradeUnitDefault(map::mapunit::MapUnit& unit);
    static int valueCityStateAllianceDefault(const logic::civilization::Civilization& civ,
                                             const logic::civilization::Civilization& cityState,
                                             bool includeQuests);
};

} // namespace unciv::logic::automation::civilization
