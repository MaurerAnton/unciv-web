#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"

#include <functional>
#include <optional>
#include <string>

// Forward declarations for higher-layer view wrappers in their exact upstream namespace.
namespace unciv::view {
class CivView;
class ForeignCivView;
class MapUnitView;
} // namespace unciv::view

namespace unciv::logic::automation::civilization {

/**
 * Top-level per-turn AI civilization automation coordinator: handles popup alerts,
 * incoming trade requests, diplomacy, faith spending, luxury exchange, demands, policy adoption,
 * spaceship resource management, tech selection, city bombardment, treasury spending,
 * city-state protection and bullying, unit promotion/movement/conquest/escort, belief choice,
 * espionage, city production, settler training, and diplomatic victory voting.
 *
 * Mirrors `com.unciv.logic.automation.civilization.NextTurnAutomation` 1:1.
 */
class NextTurnAutomation {
public:
    NextTurnAutomation() = delete;

    /**
     * Nearest foreign city and its aerial hex distance from a reference capital.
     *
     * Mirrors `NextTurnAutomation.CityDistance` 1:1.
     */
    struct CityDistance {
        logic::city::City* city = nullptr;
        int aerialDistance = 0;

        CityDistance() = default;
        CityDistance(logic::city::City* cityPtr, int distance) noexcept
            : city(cityPtr), aerialDistance(distance) {}

        bool operator==(const CityDistance& other) const noexcept = default;
        bool operator!=(const CityDistance& other) const noexcept = default;
    };

    /**
     * Optional runtime callbacks decoupling `NextTurnAutomation` from `UnitAutomation`
     * (per-unit movement and optional custom bombardment override) and higher-layer
     * `unciv::view::*` wrappers without circular header dependencies.
     *
     * When `tryBombardEnemy` is unset, a complete built-in 1:1 implementation matching
     * `UnitAutomation.tryBombardEnemy` is used automatically.
     */
    struct RuntimeHooks {
        /** Mirrors `UnitAutomation.automateUnitMoves(unitView, cache)`. */
        std::function<void(map::mapunit::MapUnit& unit, AutomationCache& cache)> automateUnitMoves;

        /** Optional override mirroring `UnitAutomation.tryBombardEnemy(cityView)`. */
        std::function<bool(logic::city::City& city)> tryBombardEnemy;

        /** Mirrors `civView.getCiv()` for mutable operations. */
        std::function<logic::civilization::Civilization*(view::CivView&)> getCivViewCiv;

        /** Mirrors `civView.getCiv()` for read-only queries. */
        std::function<const logic::civilization::Civilization*(const view::CivView&)>
            getCivViewCivConst;

        /** Mirrors `foreignCivView.getCiv()`. */
        std::function<const logic::civilization::Civilization*(const view::ForeignCivView&)>
            getForeignCivViewCiv;

        /** Mirrors `unitView.unwrap()` for mutable operations. */
        std::function<map::mapunit::MapUnit*(view::MapUnitView&)> getMapUnitViewUnit;

        /** Mirrors `unitView.unwrap()` for read-only queries. */
        std::function<const map::mapunit::MapUnit*(const view::MapUnitView&)>
            getMapUnitViewUnitConst;
    };

    /**
     * Top-level AI turn task list.
     *
     * @param civInfo             The civilization whose turn is being automated.
     * @param tradeAndChangeState Set false for forced automation such as skip-turn.
     */
    static void automateCivMoves(logic::civilization::Civilization& civInfo,
                                 bool tradeAndChangeState = true);

    static void automateGoldToSciencePercentage(logic::civilization::Civilization& civInfo);
    static void automateGoldToSciencePercentage(view::CivView& civView);

    static int valueCityStateAlliance(const logic::civilization::Civilization& civInfo,
                                      const logic::civilization::Civilization& cityState,
                                      bool includeQuests = false);
    static int valueCityStateAlliance(const view::CivView& civView,
                                      const view::ForeignCivView& cityStateView,
                                      bool includeQuests = false);

    static void chooseGreatPerson(logic::civilization::Civilization& civInfo);
    static void chooseGreatPerson(view::CivView& civView);

    static void applyPromotions(map::mapunit::MapUnit& unit);
    static void applyPromotions(view::MapUnitView& unitView);

    static void automateSettlerEscorting(logic::civilization::Civilization& civInfo);
    static void automateSettlerEscorting(view::CivView& civView);

    /** Returns the priority of [unit]; a lower value means higher movement priority. */
    static int getUnitPriority(const map::mapunit::MapUnit& unit,
                               bool isAtWar,
                               AutomationCache& cache);
    static int getUnitPriority(const view::MapUnitView& unitView,
                               bool isAtWar,
                               AutomationCache& cache);

    static void automateCityBombardment(logic::civilization::Civilization& civInfo);
    static void automateCityBombardment(view::CivView& civView);

    static void automateCities(logic::civilization::Civilization& civInfo);
    static void automateCities(view::CivView& civView);

    static std::optional<CityDistance> getForeignCityNearCapital(
        const logic::city::City* capital,
        const logic::civilization::Civilization& foreignCiv);

    /**
     * Wires `NextTurnAutomation` and sibling strategic civilization AI evaluators
     * (`MotivationToAttackAutomation`, `DeclareWarPlanEvaluator`, `DiplomacyAutomation`)
     * into `TurnManager`, `Multiplayer`, `TradeEvaluation`, `AlertPopupAutomation`,
     * `UseGoldAutomation`, `Battle`, `DiplomacyManager`, and `ConstructionAutomation`
     * runtime hooks while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void protectCityStates(logic::civilization::Civilization& civInfo);
    static void bullyCityStates(logic::civilization::Civilization& civInfo);
    static void chooseTechToResearch(logic::civilization::Civilization& civInfo);
    static void adoptPolicy(logic::civilization::Civilization& civInfo);

    /**
     * If we are able to build a spaceship but have already spent our resources, try disbanding
     * a unit and selling a building to make room.
     */
    static void freeUpSpaceResources(logic::civilization::Civilization& civInfo);
    static void sellBuildingForResource(logic::civilization::Civilization& civInfo,
                                        const std::string& resource);

    static void automateUnits(logic::civilization::Civilization& civInfo, AutomationCache& cache);

    /** False once an earlier action in this pass has captured or destroyed [unit]. */
    static bool isStillOurUnit(const map::mapunit::MapUnit& unit,
                               const logic::civilization::Civilization& civInfo) noexcept;

    /** All units continue afterward to regular automation, so unmoved units still move. */
    static void automateCityConquer(logic::civilization::Civilization& civInfo,
                                    logic::city::City& city,
                                    AutomationCache& cache);

    static bool shouldAnnexCity(const logic::civilization::Civilization& civInfo,
                                const logic::city::City& city);

    static void trainSettler(logic::civilization::Civilization& civInfo);
    static void tryVoteForDiplomaticVictory(logic::civilization::Civilization& civInfo);
    static void issueRequests(logic::civilization::Civilization& civInfo);
    static void onDemandViolation(logic::civilization::diplomacy::Demand demand,
                                  logic::civilization::Civilization& civInfo,
                                  logic::civilization::Civilization& offendingCiv);

    static void invokeAutomateUnitMoves(map::mapunit::MapUnit& unit, AutomationCache& cache);
    static bool invokeTryBombardEnemy(logic::city::City& city);
    static bool tryBombardEnemyDefault(logic::city::City& city);
};

} // namespace unciv::logic::automation::civilization
