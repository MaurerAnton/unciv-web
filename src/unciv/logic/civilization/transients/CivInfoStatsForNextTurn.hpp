#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

// Additional forward declaration mirroring com.unciv.logic.civilization.diplomacy.RelationshipLevel
// (default underlying type `int`: 0=Unforgivable, 1=Enemy, 2=Afraid, 3=Competitor, 4=Neutral,
//  5=Favorable, 6=Friend, 7=Ally), matching RouteNode.hpp, PathingMap.hpp, and TradeEvaluation.hpp.
namespace unciv::logic::civilization::diplomacy {
enum class RelationshipLevel;
} // namespace unciv::logic::civilization::diplomacy

namespace unciv::logic::civilization::transients {

/**
 * Computes and caches per-turn empire-wide [models::stats::Stats], happiness breakdown,
 * unit maintenance, transportation upkeep, and unit supply for a [Civilization].
 *
 * Mirrors `com.unciv.logic.civilization.transients.CivInfoStatsForNextTurn` 1:1.
 * All fields are transient and excluded from save-file serialization.
 */
class CivInfoStatsForNextTurn {
public:
    /**
     * Optional runtime callbacks decoupling `CivInfoStatsForNextTurn` from complete
     * higher-layer definitions (`Civilization`, `GameInfo`, `DiplomacyManager`, `Timers`)
     * so header dependencies remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `TechManager::RuntimeHooks`, `PolicyManager::RuntimeHooks`,
     * `ReligionManager::RuntimeHooks`, `TradeEvaluation::RuntimeHooks`,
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

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `&gameInfo.getDifficulty()`. */
        std::function<const models::ruleset::nation::Difficulty*(const GameInfo&)>
            getGameInfoDifficulty;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<const map::TileMap*(const GameInfo&)> getGameInfoTileMap;

        // --- Civilization identity & flags ---
        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const Civilization&)> isCivHuman;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization&)> isCivCityState;

        /** Mirrors `civ.playerType`. */
        std::function<PlayerType(const Civilization&)> getCivPlayerType;

        /** Mirrors `&civ.getDifficulty()`. */
        std::function<const models::ruleset::nation::Difficulty*(const Civilization&)>
            getCivDifficulty;

        // --- Civilization entities & managers ---
        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.units.getCivUnits()`. */
        std::function<std::vector<map::mapunit::MapUnit*>(const Civilization&)> getCivUnits;

        /** Mirrors `civ.units.getCivUnitsSize()`. */
        std::function<int(const Civilization&)> getCivUnitsSize;

        /** Mirrors `civ.neutralRoads`. */
        std::function<std::vector<map::HexCoord>(const Civilization&)> getCivNeutralRoads;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Mirrors `civ.allyCiv`. */
        std::function<const Civilization*(const Civilization&)> getCivAllyCiv;

        /** Mirrors `civ.gold`. */
        std::function<int(const Civilization&)> getCivGold;

        /** Mirrors `civ.getHappiness()`. */
        std::function<int(const Civilization&)> getCivHappiness;

        /** Mirrors `civ.stats.statsForNextTurn` (used when reading allied City-States' stats). */
        std::function<models::stats::Stats(const Civilization&)> getCivStatsForNextTurn;

        /** Mirrors `civ.getStatReserve(stat)`. */
        std::function<int(const Civilization&, models::stats::Stat)> getCivStatReserve;

        /** Mirrors `civ.getCivResourceSupply()` (`summarizedCivResourceSupply`). */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivResourceSupply;

        /** Mirrors `civ.detailedCivResources`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivDetailedResources;

        /** Mirrors `civ.tech.isResearched(techName)`. */
        std::function<bool(const Civilization&, std::string_view techName)> isCivTechResearched;

        /** Mirrors `&civ.religionManager`. */
        std::function<const managers::ReligionManager*(const Civilization&)> getCivReligionManager;

        /** Mirrors `&civ.policies`. */
        std::function<const managers::PolicyManager*(const Civilization&)> getCivPolicyManager;

        /** Optional fallback mirroring `civ.policies.getAdoptedPolicies()`. */
        std::function<gdx::OrderedSet<std::string>(const Civilization&)> getCivAdoptedPolicies;

        /** Mirrors `civ.naturalWonders.size`. */
        std::function<int(const Civilization&)> getCivNaturalWondersCount;

        // --- Civilization uniques ---
        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

        /** Mirrors `civ.getMatchingUniques(uniqueType, state)`. */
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

        // --- Diplomacy ---
        /** Mirrors `otherCiv.getDiplomacyManager(civ)!!.relationshipIgnoreAfraid()`. */
        std::function<diplomacy::RelationshipLevel(const Civilization& otherCiv,
                                                   const Civilization& civ)>
            diploRelationshipIgnoreAfraid;

        /** Mirrors `civ.diplomacy.values.sumOf { it.goldPerTurn() }`. */
        std::function<int(const Civilization&)> getCivTotalTradeGoldPerTurn;
    };

    // --- Transient public fields ---

    /** Non-owning pointer to the owning [Civilization] (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /** Happiness for next turn (`@Transient var happiness = 0`). */
    int happiness = 0;

    /** Aggregated yields for next turn (`@Transient var statsForNextTurn = Stats()`). */
    models::stats::Stats statsForNextTurn;

    // --- Lifecycle ---

    CivInfoStatsForNextTurn() = default;
    explicit CivInfoStatsForNextTurn(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit CivInfoStatsForNextTurn(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    CivInfoStatsForNextTurn(const CivInfoStatsForNextTurn&) = default;
    CivInfoStatsForNextTurn& operator=(const CivInfoStatsForNextTurn&) = default;
    CivInfoStatsForNextTurn(CivInfoStatsForNextTurn&&) noexcept = default;
    CivInfoStatsForNextTurn& operator=(CivInfoStatsForNextTurn&&) noexcept = default;
    ~CivInfoStatsForNextTurn() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    // --- Unit supply queries ---

    /**
     * Total unit supply: `BaseSupply + NumCities*modifier + Population*modifier`,
     * scaled by AI supply modifier for AI major civilizations.
     */
    int getUnitSupply() const;

    int getBaseUnitSupply() const;
    int getUnitSupplyFromCities() const;
    int getUnitSupplyFromPop() const;
    int getUnitSupplyDeficit() const;

    /** Per each supply missing, a player gets -10% production. Capped at -70%. */
    float getUnitSupplyProductionPenalty() const;

    // --- Empire stat and happiness breakdowns ---

    /** Mirrors `@Readonly fun getStatMapForNextTurn(): StatMap`. */
    models::stats::StatMap getStatMapForNextTurn() const;

    /** Mirrors `@Readonly fun getHappinessBreakdown(): HashMap<String, Float>`. */
    gdx::OrderedMap<std::string, float> getHappinessBreakdown() const;

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    int getUnitMaintenance() const;
    models::stats::Stats getTransportationUpkeep() const;
    models::stats::StatMap getGlobalStatsFromUniques() const;
};

} // namespace unciv::logic::civilization::transients
