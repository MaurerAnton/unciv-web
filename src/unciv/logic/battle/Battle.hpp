#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Exact-namespace forward declarations for types not yet complete in this header.
namespace unciv::models::ruleset::nation {
class Difficulty;
} // namespace unciv::models::ruleset::nation

namespace unciv::logic::civilization::diplomacy {
class CityStateFunctions;
} // namespace unciv::logic::civilization::diplomacy

namespace unciv::logic::civilization::managers::quests {
class QuestManager;
} // namespace unciv::logic::civilization::managers::quests

namespace unciv::logic::battle {

/**
 * Core combat execution engine handling unit movement into attack range, melee and ranged
 * attacks, extra ranged attacks, melee withdrawal, damage application, plunder, notifications,
 * XP and Great General point generation, city capture/destruction, and defeat handling.
 *
 * Damage calculations follow Civ V wiki and https://steamcommunity.com/sharedfiles/filedetails/?id=170194443.
 *
 * Mirrors `com.unciv.logic.battle.Battle` 1:1.
 */
class Battle {
public:
    Battle() = delete;

    /**
     * Holder for battle result - actual damage dealt.
     *
     * Mirrors `Battle.DamageDealt` 1:1.
     */
    struct DamageDealt {
        /** Damage done by attacker to defender. */
        int attackerDealt = 0;
        /** Damage done by defender to attacker. */
        int defenderDealt = 0;

        constexpr DamageDealt() noexcept = default;
        constexpr DamageDealt(int attackerDealtVal, int defenderDealtVal) noexcept
            : attackerDealt(attackerDealtVal), defenderDealt(defenderDealtVal) {}

        constexpr DamageDealt operator+(const DamageDealt& other) const noexcept {
            return DamageDealt(attackerDealt + other.attackerDealt,
                               defenderDealt + other.defenderDealt);
        }

        constexpr DamageDealt& operator+=(const DamageDealt& other) noexcept {
            attackerDealt += other.attackerDealt;
            defenderDealt += other.defenderDealt;
            return *this;
        }

        constexpr bool operator==(const DamageDealt& other) const noexcept = default;
        constexpr bool operator!=(const DamageDealt& other) const noexcept = default;

        std::string toString() const;

        static const DamageDealt None;
        static constexpr DamageDealt none() noexcept { return DamageDealt(0, 0); }
    };

    /**
     * Delegating combatant wrapper for [models::ruleset::unique::UniqueType::ExtraRangedAttack]
     * (defined below after `Battle` is complete for strict cross-platform C++20 compliance).
     *
     * Mirrors `Battle.FakeUnitForExtraRangedAttack` 1:1.
     */
    class FakeUnitForExtraRangedAttack;

    /**
     * Central runtime callbacks decoupling the `unciv::logic::battle` engine
     * (`Battle`, `BattleDamage`, `BattleUnitCapture`, `AirInterception`, `Nuke`,
     * `TargetHelper`, `GreatGeneralImplementation`) from incomplete higher-layer
     * definitions (`Civilization`, `GameInfo`, `BarbarianManager`, `UncivGame`,
     * `NextTurnAutomation`, `GameView`, `Timers`).
     *
     * Overlapping callbacks automatically fall back to lower-layer hook registries
     * (`BattleRuntimeHooks`, `City::RuntimeHooks`, `DiplomacyManager::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Tile::RuntimeHooks`, `UnitMovement::RuntimeHooks`,
     * `UnitManager::RuntimeHooks`, `TechManager::RuntimeHooks`, `QuestManager::RuntimeHooks`,
     * `GreatPersonManager::RuntimeHooks`, `PopupAlert::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `GameContext::RuntimeHooks`, `BaseUnit::RuntimeHooks`) when left unset here.
     */
    struct RuntimeHooks {
        // --- Profiling, Global Settings, AutoPlay & Automation ---
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
        std::function<const models::metadata::GameSettings*()> getGameSettings;
        std::function<void(const std::string& tutorialTask)> addCompletedTutorialTask;
        /**
         * Mirrors `UncivGame.Current.worldScreen?.autoPlay?.isAutoPlayingAndFullAutoPlayAI()`.
         * Returning `std::nullopt` indicates no active worldScreen (`null == false` -> `false`).
         */
        std::function<std::optional<bool>()> isAutoPlayingAndFullAutoPlayAI;
        /** Mirrors `NextTurnAutomation.valueCityStateAlliance(gameView.civView, gameView.getForeignCivView(foundingCiv))`. */
        std::function<int(const civilization::Civilization& civInfo,
                          const civilization::Civilization& foundingCiv)>
            valueCityStateAlliance;

        // --- GameInfo ---
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
        std::function<int(const GameInfo&)> getGameInfoTurns;
        std::function<const models::ruleset::nation::Difficulty*(const GameInfo&)>
            getGameInfoDifficulty;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoCivilizations;
        std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
            getGameInfoAliveCityStates;
        /** Mirrors `gameInfo.barbarians.campAttacked(position)`. */
        std::function<void(GameInfo& gameInfo, const map::HexCoord& position)>
            barbarianCampAttacked;

        // --- Civilization read queries ---
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<std::string(const civilization::Civilization&)> getCivId;
        std::function<std::string(const civilization::Civilization&)> getCivName;
        std::function<civilization::PlayerType(const civilization::Civilization&)> getCivPlayerType;
        std::function<bool(const civilization::Civilization&)> isCivHuman;
        std::function<bool(const civilization::Civilization&)> isCivCurrentPlayer;
        std::function<bool(const civilization::Civilization&)> isCivMajor;
        std::function<bool(const civilization::Civilization&)> isCivCityState;
        std::function<bool(const civilization::Civilization&)> isCivBarbarian;
        std::function<bool(const civilization::Civilization&)> isCivAlive;
        std::function<bool(const civilization::Civilization&)> isCivDefeated;
        std::function<bool(const civilization::Civilization&)> isCivOneCityChallenger;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            civKnowsCiv;
        std::function<bool(const civilization::Civilization&, const map::tile::Tile&)>
            civViewableTilesContains;
        std::function<std::vector<map::mapunit::MapUnit*>(const civilization::Civilization&)>
            getCivUnits;
        std::function<civilization::managers::UnitManager*(civilization::Civilization&)>
            getCivUnitManager;
        std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
        std::function<city::City*(const civilization::Civilization&)> getCivCapital;
        std::function<gdx::OrderedMap<std::string, int>(const civilization::Civilization&)>
            getCivResourcesByName;
        std::function<int(const civilization::Civilization&)> getCivGold;
        std::function<int(const civilization::Civilization&)> getCivHappiness;
        std::function<bool(const civilization::Civilization&)> civTechUnitsCanEmbark;
        std::function<bool(const civilization::Civilization&)> civTechRoadsConnectAcrossRivers;
        std::function<const civilization::managers::TechManager*(const civilization::Civilization&)>
            getCivTechManager;
        std::function<civilization::diplomacy::DiplomacyManager*(
            const civilization::Civilization& civ, const civilization::Civilization& otherCiv)>
            getCivDiplomacyManager;
        std::function<civilization::diplomacy::CityStateFunctions*(civilization::Civilization&)>
            getCivCityStateFunctions;
        std::function<civilization::managers::quests::QuestManager*(civilization::Civilization&)>
            getCivQuestManager;
        std::function<civilization::managers::GreatPersonManager*(civilization::Civilization&)>
            getCivGreatPersonManager;
        std::function<bool(const civilization::Civilization&,
                           models::ruleset::unique::UniqueType)>
            civHasUnique;
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivTriggeredUniques;

        // --- Civilization mutations & side effects ---
        std::function<void(civilization::Civilization&, int amount)> addCivGold;
        std::function<void(civilization::Civilization&, models::stats::Stat, int amount)>
            addCivStat;
        std::function<void(civilization::Civilization&,
                           const models::stats::GameResource&,
                           int amount)>
            addCivGameResource;
        /** Fallback for `civ.greatPeople.greatGeneralPointsCounter[unitName] += amount`. */
        std::function<void(civilization::Civilization&, const std::string& unitName, int amount)>
            addCivGreatGeneralPoints;
        /** Mirrors `civ.attacksSinceTurnStart.add(HistoricalAttackMemory(unitName, source, target))`. */
        std::function<void(civilization::Civilization&,
                           const std::optional<std::string>& unitName,
                           const map::HexCoord& source,
                           const map::HexCoord& target)>
            addCivHistoricalAttackMemory;
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
            civilization::NotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;
        /** Mirrors removing the first notification on [civ] whose `text == exactText`. */
        std::function<void(civilization::Civilization&, std::string_view exactText)>
            removeCivNotificationByText;
        std::function<void(civilization::Civilization&, const civilization::PopupAlert& alert)>
            addCivPopupAlert;
        std::function<map::mapunit::MapUnit*(civilization::Civilization&,
                                             const map::HexCoord& position,
                                             const std::string& unitName)>
            placeUnitNearTileByName;
        std::function<map::mapunit::MapUnit*(civilization::Civilization&,
                                             const map::HexCoord& position,
                                             const models::ruleset::unit::BaseUnit& baseUnit,
                                             std::optional<int> unitId)>
            placeUnitNearTileByBaseUnit;
        std::function<void(civilization::Civilization&,
                           const std::optional<map::HexCoord>& notificationLocation)>
            destroyCiv;
        /** Direct fallback for `cityState.cityStateFunctions.threateningBarbarianKilledBy(killer)`. */
        std::function<void(civilization::Civilization& cityState,
                           civilization::Civilization& killer)>
            cityStateThreateningBarbarianKilledBy;
        /** Direct fallback for `cityState.cityStateFunctions.cityStateDestroyed(attacker)`. */
        std::function<void(civilization::Civilization& cityState,
                           civilization::Civilization& attacker)>
            cityStateDestroyed;
        /** Direct fallback for `cityState.questManager.militaryUnitKilledBy(killer, killed)`. */
        std::function<void(civilization::Civilization& cityState,
                           civilization::Civilization& killer,
                           const civilization::Civilization& killed)>
            questManagerMilitaryUnitKilledBy;
    };

    // --- Public battle entry points ---

    /**
     * Moves [attacker] to [attackableTile], handles siege setup then attacks if still possible
     * (by calling [attack] or `Nuke::NUKE`). Does not play the attack sound.
     */
    static void moveAndAttack(const MapUnitCombatant& attacker,
                              const AttackableTile& attackableTile);

    /**
     * Moves [attacker] to [attackableTile], handles siege setup (and optional retroactive healing
     * pillage along the path) and returns true if an attack is still possible.
     */
    static bool movePreparingAttack(const MapUnitCombatant& attacker,
                                    const AttackableTile& attackableTile,
                                    bool tryHealPillage = false);

    /**
     * Executes either a nuclear attack or normal attack after all prerequisite checks have passed.
     */
    static DamageDealt attackOrNuke(ICombatant& attacker, const AttackableTile& attackableTile);

    /** Executes full combat resolution between [attacker] and [defender]. */
    static DamageDealt attack(ICombatant& attacker, ICombatant& defender);

    /**
     * Returns the primary combatant occupying [tile] (city center, else military unit, else
     * civilian unit), or `nullptr` if none.
     */
    static std::shared_ptr<ICombatant> getMapCombatantOfTile(const map::tile::Tile& tile);

    /** Destroys [attackedCiv] if defeated, triggering city-state destruction and defeat popup. */
    static void destroyIfDefeated(
        civilization::Civilization& attackedCiv,
        civilization::Civilization& attacker,
        std::optional<map::HexCoord> notificationLocation = std::nullopt);

    // --- Package-internal entry points (used by BattleUnitCapture, AirInterception, Nuke, BattleDamage) ---

    /** Mirrors `internal fun triggerDefeatUniques`. */
    static void triggerDefeatUniques(const MapUnitCombatant& ourUnit,
                                     const ICombatant& enemy,
                                     map::tile::Tile& attackedTile);

    /** Mirrors `internal fun takeDamage`. */
    static DamageDealt takeDamage(ICombatant& attacker, ICombatant& defender);

    /** Mirrors `internal fun postBattleNotifications`. */
    static void postBattleNotifications(
        const ICombatant& attacker,
        const ICombatant& defender,
        const map::tile::Tile& attackedTile,
        const map::tile::Tile* attackerTile = nullptr,
        const std::optional<DamageDealt>& damageDealt = std::nullopt);

    /** Mirrors `internal fun addXp`. */
    static void addXp(const ICombatant& thisCombatant,
                      int amount,
                      const ICombatant& otherCombatant);

    /**
     * Returns one [FakeUnitForExtraRangedAttack] per `UniqueType::ExtraRangedAttack` on [attacker].
     * Mirrors `internal fun getExtraRangedAttackFakeUnits`.
     */
    static std::vector<FakeUnitForExtraRangedAttack> getExtraRangedAttackFakeUnits(
        const MapUnitCombatant& attacker);

    // --- Runtime hook management ---

    /**
     * Registers battle-layer callbacks (`ICombatant`, `BattleUnitCapture`, `City::battleDestroyIfDefeated`,
     * `DiplomacyManager::getCityDefendingStrength`) into lower-layer registries while preserving
     * any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void triggerPostKillingUniques(const ICombatant& defender,
                                          const ICombatant& attacker,
                                          map::tile::Tile& attackedTile);

    static void handleCityDefeated(ICombatant& defender, const ICombatant& attacker);

    static void triggerCombatUniques(const ICombatant& attacker,
                                     const ICombatant& defender,
                                     map::tile::Tile& attackedTile);

    static void triggerVictoryUniques(const MapUnitCombatant& ourUnit,
                                      const MapUnitCombatant& enemy,
                                      map::tile::Tile& attackedTile);

    static void triggerDamageUniquesForUnit(const MapUnitCombatant& triggeringUnit,
                                            const MapUnitCombatant& enemy,
                                            map::tile::Tile& attackedTile,
                                            CombatAction combatAction);

    static void tryEarnFromKilling(const ICombatant& civUnit,
                                   const MapUnitCombatant& defeatedUnit);

    static std::vector<const models::ruleset::unique::Unique*> getKillUnitPlunderUniques(
        const ICombatant& civUnit,
        const MapUnitCombatant& defeatedUnit);

    static void triggerLosingHPUniques(
        const ICombatant& attacker,
        const models::ruleset::unique::GameContext& attackerContext,
        int attackerDamageDealt,
        const ICombatant& defender,
        const models::ruleset::unique::GameContext& defenderContext,
        int defenderDamageDealt);

    static void plunderFromDamage(const ICombatant& plunderingUnit,
                                  const ICombatant& plunderedUnit,
                                  int damageDealt);

    static void tryHealAfterKilling(const ICombatant& attacker);

    static void postBattleMoveToAttackedTile(const ICombatant& attacker,
                                             const ICombatant& defender,
                                             map::tile::Tile& attackedTile);

    static void postBattleAddXp(const ICombatant& attacker, const ICombatant& defender);

    static void reduceAttackerMovementPointsAndAttacks(const ICombatant& attacker,
                                                       const ICombatant& defender,
                                                       map::tile::Tile& attackedTile);

    static void conquerCity(city::City& city, const MapUnitCombatant& attacker);

    static void automateCityConquer(civilization::Civilization& civInfo, city::City& city);

    static bool hasWithdrawnFromMelee(const ICombatant& attacker,
                                      const ICombatant& defender,
                                      map::tile::Tile& attackedTile);

    static bool doWithdrawFromMeleeAbility(const MapUnitCombatant& attacker,
                                           const MapUnitCombatant& defender);

    static void doDestroyImprovementsAbility(const MapUnitCombatant& attacker,
                                             map::tile::Tile& attackedTile,
                                             const ICombatant& defender);

    static DamageDealt tryExtraRangedAttack(const ICombatant& attacker,
                                            ICombatant& defender,
                                            map::tile::Tile& attackedTile);
};

/**
 * Delegating combatant wrapper mirroring Kotlin's
 * `internal class FakeUnitForExtraRangedAttack(val mapUnitCombatant: MapUnitCombatant,
 * val baseRangedStrength: Int) : ICombatant by mapUnitCombatant`.
 *
 * Delegates all [ICombatant] methods to [mapUnitCombatant] except [isRanged] (always true)
 * and [getAttackingStrength] (uses [baseRangedStrength] plus `StrengthAmount` uniques).
 */
class Battle::FakeUnitForExtraRangedAttack : public ICombatant {
public:
    MapUnitCombatant mapUnitCombatant;
    int baseRangedStrength = 0;

    FakeUnitForExtraRangedAttack(MapUnitCombatant combatant, int baseRangedStrengthVal)
        : mapUnitCombatant(std::move(combatant)), baseRangedStrength(baseRangedStrengthVal) {}

    FakeUnitForExtraRangedAttack(const FakeUnitForExtraRangedAttack&) = default;
    FakeUnitForExtraRangedAttack& operator=(const FakeUnitForExtraRangedAttack&) = default;
    FakeUnitForExtraRangedAttack(FakeUnitForExtraRangedAttack&&) noexcept = default;
    FakeUnitForExtraRangedAttack& operator=(FakeUnitForExtraRangedAttack&&) noexcept = default;
    ~FakeUnitForExtraRangedAttack() override = default;

    std::string getName() const override { return mapUnitCombatant.getName(); }
    int getHealth() const override { return mapUnitCombatant.getHealth(); }
    int getMaxHealth() const override { return mapUnitCombatant.getMaxHealth(); }
    const models::ruleset::unit::UnitType& getUnitType() const override {
        return mapUnitCombatant.getUnitType();
    }
    int getAttackingStrength(const ICombatant* defender = nullptr) const override;
    int getDefendingStrength(const ICombatant* attacker = nullptr) const override {
        return mapUnitCombatant.getDefendingStrength(attacker);
    }
    void takeDamage(int damage) override { mapUnitCombatant.takeDamage(damage); }
    bool isDefeated() const override { return mapUnitCombatant.isDefeated(); }
    civilization::Civilization& getCivInfo() const override {
        return mapUnitCombatant.getCivInfo();
    }
    map::tile::Tile& getTile() const override { return mapUnitCombatant.getTile(); }
    bool isVisibleTo(const civilization::Civilization& to) const override {
        return mapUnitCombatant.isVisibleTo(to);
    }
    bool canAttack() const override { return mapUnitCombatant.canAttack(); }
    bool matchesFilter(std::string_view filter, bool multiFilter = true) const override {
        return mapUnitCombatant.matchesFilter(filter, multiFilter);
    }
    models::UncivSound getAttackSound() const override {
        return mapUnitCombatant.getAttackSound();
    }

    bool isMelee() const override { return !isRanged(); }
    bool isRanged() const override { return true; }
    bool isAirUnit() const override { return mapUnitCombatant.isAirUnit(); }
    bool isWaterUnit() const override { return mapUnitCombatant.isWaterUnit(); }
    bool isLandUnit() const override { return mapUnitCombatant.isLandUnit(); }
    bool isCity() const override { return mapUnitCombatant.isCity(); }
    bool isCivilian() const override { return mapUnitCombatant.isCivilian(); }

    std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const override {
        return mapUnitCombatant.getTriggeredUniques(trigger, gameContext, triggerFilter);
    }

    std::string getNotificationDisplay(std::string_view leadingText = "") const override {
        return mapUnitCombatant.getNotificationDisplay(leadingText);
    }
    std::string toString() const override { return mapUnitCombatant.toString(); }
    bool equals(const ICombatant& other) const override { return mapUnitCombatant.equals(other); }
    std::size_t hashCode() const noexcept override { return mapUnitCombatant.hashCode(); }
};

std::ostream& operator<<(std::ostream& os, const Battle::DamageDealt& damageDealt);

} // namespace unciv::logic::battle
