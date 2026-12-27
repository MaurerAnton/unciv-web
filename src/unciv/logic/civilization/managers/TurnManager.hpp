#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Additional forward declarations not yet listed in ForwardDecls.hpp.
namespace unciv::logic::civilization {
class CivConstructions;

namespace transients {
class CivInfoStatsForNextTurn;
class CivInfoTransientCache;
} // namespace transients
} // namespace unciv::logic::civilization

namespace unciv::ui::screens::worldscreen::status {
class NextTurnProgress;
} // namespace unciv::ui::screens::worldscreen::status

namespace unciv::logic::civilization::managers {

/**
 * Orchestrates start-of-turn, end-of-turn, flag countdown, revolt spawning,
 * victory detection, and AI turn automation for a [Civilization].
 *
 * Mirrors `com.unciv.logic.civilization.managers.TurnManager` 1:1.
 */
class TurnManager {
public:
    /**
     * Optional runtime callbacks decoupling `TurnManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `DiplomacyManager`, `CityStateFunctions`,
     * `QuestManager`, `BarbarianManager`, `NextTurnAutomation`, `GameView`, `MayaCalendar`,
     * `NextTurnProgress`, `UncivGame`, `Timers`) so header dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`City::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `TechManager::RuntimeHooks`, `PolicyManager::RuntimeHooks`,
     * `ReligionManager::RuntimeHooks`, `GoldenAgeManager::RuntimeHooks`,
     * `GreatPersonManager::RuntimeHooks`, `EspionageManager::RuntimeHooks`,
     * `VictoryManager::RuntimeHooks`, `UnitManager::RuntimeHooks`,
     * `CivConstructions::RuntimeHooks`, `CivInfoStatsForNextTurn::RuntimeHooks`,
     * `CivInfoTransientCache::RuntimeHooks`, `PopupAlert::RuntimeHooks`,
     * `Unique::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `GameContext::RuntimeHooks`) when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling, Global Settings, Progress Bar, Maya & Automation ---
        /** Mirrors `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;

        /** Mirrors `&UncivGame.Current.settings`. */
        std::function<const models::metadata::GameSettings*()> getGameSettings;

        /** Mirrors `progressBar.increment()`. */
        std::function<void(ui::screens::worldscreen::status::NextTurnProgress& progressBar)>
            incrementProgressBar;

        /** Mirrors `NextTurnAutomation.automateGoldToSciencePercentage(GameView(gameInfo, civ).civView)`. */
        std::function<void(Civilization&)> automateGoldToSciencePercentage;

        /** Mirrors `NextTurnAutomation.applyPromotions(gameView.getMapUnitView(unit))`. */
        std::function<void(Civilization&, map::mapunit::MapUnit&)> applyUnitPromotions;

        /** Mirrors `NextTurnAutomation.automateCityBombardment(GameView(gameInfo, civ).civView)`. */
        std::function<void(Civilization&)> automateCityBombardment;

        /** Mirrors `NextTurnAutomation.automateCivMoves(civInfo)`. */
        std::function<void(Civilization&)> automateCivMoves;

        /** Mirrors `MayaCalendar.startTurnForMaya(civInfo)`. */
        std::function<void(Civilization&)> startTurnForMaya;

        /** Mirrors `civInfo.lastTurnProcessedWithVersion = UncivGame.VERSION`. */
        std::function<void(Civilization&)> setCivLastTurnProcessedWithCurrentVersion;

        // --- GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Mirrors `&gameInfo.gameParameters`. */
        std::function<const models::metadata::GameParameters*(const GameInfo&)>
            getGameInfoParameters;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<map::TileMap*(GameInfo&)> getGameInfoTileMap;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `gameInfo.isEspionageEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoEspionageEnabled;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.getCivilization(civName)`. */
        std::function<Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;

        /** Mirrors `gameInfo.getBarbarianCivilization()` (may throw if no barbarian civ exists). */
        std::function<Civilization*(GameInfo&)> getGameInfoBarbarianCivilization;

        /** Mirrors `gameInfo.barbarians.updateEncampments()`. */
        std::function<void(GameInfo&)> updateBarbarianEncampments;

        /** Mirrors `gameInfo.diplomaticVictoryVotesCast.clear(); gameInfo.diplomaticVictoryVotesProcessed = false`. */
        std::function<void(GameInfo&)> resetDiplomaticVotes;

        /** Mirrors `gameInfo.processDiplomaticVictory()`. */
        std::function<void(GameInfo&)> processDiplomaticVictory;

        /** Mirrors `gameInfo.victoryData != null`. */
        std::function<bool(const GameInfo&)> hasGameInfoVictoryData;

        /** Mirrors `gameInfo.victoryData = VictoryData(winningCiv, victoryType, victoryTurn)`. */
        std::function<void(GameInfo&, Civilization& winningCiv, const std::string& victoryType, int turn)>
            setGameInfoVictoryData;

        // --- Civilization identity & flags ---
        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization&)> getCivName;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.playerType`. */
        std::function<PlayerType(const Civilization&)> getCivPlayerType;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization&)> isCivCityState;

        /** Mirrors `civ.isBarbarian`. */
        std::function<bool(const Civilization&)> isCivBarbarian;

        /** Mirrors `civ.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civ.isDefeated()`. */
        std::function<bool(const Civilization&)> isCivDefeated;

        /** Mirrors `civ.isLongCountActive()`. */
        std::function<bool(const Civilization&)> isCivLongCountActive;

        /** Mirrors `civ.hasMovedAutomatedUnits = value`. */
        std::function<void(Civilization&, bool value)> setCivHasMovedAutomatedUnits;

        /** Mirrors `civ.attacksSinceTurnStart.clear()`. */
        std::function<void(Civilization&)> clearCivAttacksSinceTurnStart;

        /** Mirrors `civ.resetMilitaryMightCache()`. */
        std::function<void(Civilization&)> resetCivMilitaryMightCache;

        // --- Civilization managers & transients ---
        /** Mirrors `&civ.tech`. */
        std::function<TechManager*(Civilization&)> getCivTechManager;

        /** Mirrors `&civ.policies`. */
        std::function<PolicyManager*(Civilization&)> getCivPolicyManager;

        /** Mirrors `&civ.civConstructions`. */
        std::function<CivConstructions*(Civilization&)> getCivConstructions;

        /** Mirrors `&civ.religionManager`. */
        std::function<ReligionManager*(Civilization&)> getCivReligionManager;

        /** Mirrors `&civ.goldenAges`. */
        std::function<GoldenAgeManager*(Civilization&)> getCivGoldenAgeManager;

        /** Mirrors `&civ.greatPeople`. */
        std::function<GreatPersonManager*(Civilization&)> getCivGreatPersonManager;

        /** Mirrors `&civ.espionageManager`. */
        std::function<EspionageManager*(Civilization&)> getCivEspionageManager;

        /** Mirrors `&civ.victoryManager`. */
        std::function<VictoryManager*(Civilization&)> getCivVictoryManager;

        /** Mirrors `&civ.units`. */
        std::function<UnitManager*(Civilization&)> getCivUnitManager;

        /** Mirrors `&civ.cache`. */
        std::function<transients::CivInfoTransientCache*(Civilization&)> getCivCache;

        /** Mirrors `&civ.stats`. */
        std::function<transients::CivInfoStatsForNextTurn*(Civilization&)> getCivStats;

        /** Mirrors `&civ.temporaryUniques`. */
        std::function<std::vector<models::ruleset::unique::TemporaryUnique>*(Civilization&)>
            getCivTemporaryUniques;

        /** Mirrors `civ.questManager.endTurn()`. */
        std::function<void(Civilization&)> endTurnQuestManager;

        // --- Civilization cities, units, resources, gold, contests & stats ---
        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Mirrors `civ.allyCiv`. */
        std::function<const Civilization*(const Civilization&)> getCivAllyCiv;

        /** Mirrors `civ.getCivResourceSupply()`. */
        std::function<models::ruleset::tile::ResourceSupplyList(const Civilization&)>
            getCivResourceSupply;

        /** Mirrors `civ.gainStockpiledResource(resource, amount)`. */
        std::function<void(Civilization&,
                           const models::ruleset::tile::TileResource&,
                           int amount)>
            civGainStockpiledResource;

        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(Civilization&)> updateCivStatsForNextTurn;

        /** Optional fallback mirroring `civ.stats.statsForNextTurn` when `getCivStats` is unset. */
        std::function<models::stats::Stats(const Civilization&)> getCivStatsForNextTurn;

        /** Mirrors `civ.gold`. */
        std::function<int(const Civilization&)> getCivGold;

        /** Mirrors `civ.addGold(amount)`. */
        std::function<void(Civilization&, int amount)> addCivGold;

        /** Mirrors `civ.getHappiness()`. */
        std::function<int(const Civilization&)> getCivHappiness;

        /** Mirrors `civ.totalCultureForContests += amount`. */
        std::function<void(Civilization&, int delta)> addCivTotalCultureForContests;

        /** Mirrors `civ.totalFaithForContests += amount`. */
        std::function<void(Civilization&, int delta)> addCivTotalFaithForContests;

        // --- Civilization flags, City-States & diplomacy ---
        /** Mirrors `&civ.flagsCountdown` (mutable map for countdown loop & flag updates). */
        std::function<gdx::OrderedMap<std::string, int>*(Civilization&)> getCivFlagsCountdown;

        /** Optional fallback mirroring `civ.addFlag(flag, count)`. */
        std::function<void(Civilization&, const std::string& flag, int count)> addCivFlag;

        /** Optional fallback mirroring `civ.removeFlag(flag)`. */
        std::function<void(Civilization&, const std::string& flag)> removeCivFlag;

        /** Optional fallback mirroring `civ.hasFlag(flag)`. */
        std::function<bool(const Civilization&, const std::string& flag)> hasCivFlag;

        /** Mirrors `givingCityState.cityStateFunctions.giveGreatPersonToPatron(patronCiv)`. */
        std::function<void(Civilization& givingCityState, Civilization& patronCiv)>
            giveGreatPersonToPatron;

        /** Mirrors `civ.cityStateFunctions.turnsForGreatPersonFromCityState()`. */
        std::function<int(const Civilization&)> getTurnsForGreatPersonFromCityState;

        /** Mirrors `civ.cityStateFunctions.holdElections()`. */
        std::function<void(Civilization&)> cityStateHoldElections;

        /** Mirrors `civ.getTurnsBetweenDiplomaticVotes()`. */
        std::function<int(const Civilization&)> getTurnsBetweenDiplomaticVotes;

        /** Mirrors `civ.diplomacy.values.toList().forEach { it.nextTurn() }`. */
        std::function<void(Civilization&)> diplomacyNextTurnForAll;

        // --- Civilization uniques, notifications, trade requests & popup alerts ---
        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

        /** Mirrors `civ.forEachTriggeredUnique(trigger, state, ignoreCities, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            bool ignoreCities,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivTriggeredUnique;

        /** Mirrors `&civ.tradeRequests` (mutable vector of pending trade requests). */
        std::function<std::vector<trade::TradeRequest>*(Civilization&)> getCivTradeRequests;

        /** Mirrors `&civ.notifications` (mutable vector of current-turn notifications). */
        std::function<std::vector<Notification>*(Civilization&)> getCivNotifications;

        /**
         * Mirrors end-of-turn notification log archival:
         * copies `civ.notifications` into a `NotificationsLog(currentTurn)`, trims
         * `civ.notificationsLog` while `size >= maxTurns`, appends if non-empty,
         * clears `civ.notifications`, and sets `civ.notificationCountAtStartTurn = null`.
         */
        std::function<void(Civilization&, int currentTurn, int maxTurns)>
            archiveCivNotificationsForEndTurn;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        /** Mirrors `civ.popupAlerts.add(alert)`. */
        std::function<void(Civilization&, const PopupAlert& alert)> addCivPopupAlert;
    };

    /** Non-owning pointer to the owning [Civilization] (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    // --- Lifecycle ---

    TurnManager() = default;
    explicit TurnManager(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit TurnManager(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    TurnManager(const TurnManager&) = default;
    TurnManager& operator=(const TurnManager&) = default;
    TurnManager(TurnManager&&) noexcept = default;
    TurnManager& operator=(TurnManager&&) noexcept = default;
    ~TurnManager() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    // --- Turn lifecycle methods ---

    /** Mirrors `fun startTurn(progressBar: NextTurnProgress? = null)`. */
    void startTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar = nullptr);

    /** Mirrors `fun endTurn(progressBar: NextTurnProgress? = null)`. */
    void endTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar = nullptr);

    /** Mirrors `fun updateWinningCiv()`. */
    void updateWinningCiv();

    /** Mirrors `fun automateTurn()`. */
    void automateTurn();

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void startTurnFlags();
    void handleDiplomaticVictoryFlags();
    void updateRevolts();
    void doRevoltSpawn();
    static int rateTileForRevoltSpawn(const map::tile::Tile& tile);
    int getTurnsBeforeRevolt() const;
};

} // namespace unciv::logic::civilization::managers
