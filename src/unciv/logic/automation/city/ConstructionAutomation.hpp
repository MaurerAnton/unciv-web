#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::logic::automation::city {

/**
 * Evaluates and chooses the next construction (building, wonder, spaceship part, worker,
 * work boat, military unit, or perpetual conversion) for a city.
 *
 * Mirrors `com.unciv.logic.automation.city.ConstructionAutomation` 1:1.
 */
class ConstructionAutomation {
public:
    /**
     * Optional runtime callbacks decoupling `ConstructionAutomation` from higher-layer UI
     * (`CityScreen`) and sibling automation modules (`WorkerAutomation`, `NextTurnAutomation`),
     * while providing complete built-in native fallbacks for all logic helpers.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.screen is CityScreen`. */
        std::function<bool(const ui::screens::basescreen::BaseScreen*)> isCityScreenOpen;

        /** Mirrors `WorkerAutomation.hasWorkableSeaResource(tile, civ)`. */
        std::function<bool(const map::tile::Tile&, const logic::civilization::Civilization&)>
            hasWorkableSeaResource;

        /** Mirrors `WorkerAutomation.isNotBonusResourceOrWorkable(tile, civ)`. */
        std::function<bool(const map::tile::Tile&, const logic::civilization::Civilization&)>
            isNotBonusResourceOrWorkable;

        /** Mirrors `NextTurnAutomation.getForeignCityNearCapital(capital, foreignCiv)?.city`. */
        std::function<logic::city::City*(const logic::city::City* capital,
                                         const logic::civilization::Civilization& foreignCiv)>
            getForeignCityNearCapital;
    };

    logic::city::CityConstructions& cityConstructions;

    explicit ConstructionAutomation(logic::city::CityConstructions& cityConstructionsRef);

    /**
     * Selects and assigns the best construction for `cityConstructions` if the city is currently
     * on a `PerpetualConstruction`, emitting a production notification when appropriate.
     *
     * Mirrors `fun chooseNextConstruction()`.
     */
    void chooseNextConstruction();

    /**
     * Registers `ConstructionAutomation` into `City::RuntimeHooks::chooseNextConstructionForAI`
     * while preserving any other callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct ConstructionChoice {
        const models::ruleset::IConstruction* choice = nullptr;
        float choiceModifier = 0.0f;
        int remainingWork = 0;
        int production = 0;
    };

    bool shouldAvoidConstruction(const models::ruleset::IConstruction& construction) const;

    std::vector<const models::ruleset::Building*> getBuildings() const;
    std::vector<const models::ruleset::Building*> getNonWonders() const;
    std::vector<const models::ruleset::unit::BaseUnit*> getUnits() const;

    bool isBuildingBuildableCached(const models::ruleset::Building& building);
    bool isUnitBuildableCached(const models::ruleset::unit::BaseUnit& unit);

    std::vector<const models::ruleset::Building*> filterBuildableBuildings(
        const std::vector<const models::ruleset::Building*>& candidates);
    std::vector<const models::ruleset::unit::BaseUnit*> filterBuildableUnits(
        const std::vector<const models::ruleset::unit::BaseUnit*>& candidates);

    void addChoice(std::vector<ConstructionChoice>& choices,
                   const models::ruleset::IConstruction& choice,
                   float choiceModifier);

    void addMilitaryUnitChoice();
    void addWorkBoatChoice();
    void addWorkerChoice();
    void addSpaceshipPartChoice();
    void addBuildingChoices();

    float getValueOfBuilding(const models::ruleset::Building& building,
                             const models::stats::Stats& cityBaseline);
    float getOnetimeUniqueBonuses(const models::ruleset::Building& building) const;
    float getVictoryBuildingValue(const models::ruleset::Building& building) const;
    float getMilitaryBuildingValue(const models::ruleset::Building& building) const;
    float applyBuildingStats(const models::ruleset::Building& building,
                             const models::stats::Stats& cityBaseline);

    // Not readonly-safe: temporarily alters tile ownership on cloned city and reverts via RAII
    models::stats::Stats computeCityBaseline();
    models::stats::Stats getStatDifferenceFromBuilding(const std::string& buildingName,
                                                       const models::stats::Stats& cityBaseline);

    models::stats::Stats getBuildingStatsFromUniques(
        const models::ruleset::Building& building,
        const models::stats::Stats& buildingStats) const;

    static bool isCityScreenCurrentlyOpen();
    static bool hasWorkableSeaResourceDefault(const map::tile::Tile& tile,
                                              const logic::civilization::Civilization& civ);
    static bool isNotBonusResourceOrWorkableDefault(const map::tile::Tile& tile,
                                                    const logic::civilization::Civilization& civ);
    static logic::city::City* getForeignCityNearCapitalDefault(
        const logic::city::City* capital,
        const logic::civilization::Civilization& foreignCiv);

    logic::city::City& city_;
    logic::civilization::Civilization& civInfo_;

    std::vector<ConstructionChoice> relativeCostEffectiveness_;
    models::ruleset::unique::GameContext cityState_;
    logic::city::CityStats& cityStats_;

    const models::ruleset::nation::Personality& personality_;
    std::vector<std::string> constructionsToAvoid_;

    std::unordered_map<std::string, bool> buildableBuildings_;
    std::unordered_map<std::string, bool> buildableUnits_;

    std::vector<map::mapunit::MapUnit*> civUnits_;
    int militaryUnits_ = 0;
    float workers_ = 0.0f;
    int cities_ = 0;
    bool allTechsAreResearched_ = false;
    bool isAtWar_ = false;
    std::vector<std::string> buildingsForVictory_;
    const gdx::OrderedSet<std::string>& spaceshipParts_;
    double averageProduction_ = 0.0;
    bool cityIsOverAverageProduction_ = false;
};

} // namespace unciv::logic::automation::city
