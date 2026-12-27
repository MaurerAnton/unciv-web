#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// Forward declaration for Era in its canonical package namespace.
namespace unciv::models::ruleset::tech {
class Era;
} // namespace unciv::models::ruleset::tech

namespace unciv::logic::battle {

/**
 * Combat role of a combatant during an engagement.
 *
 * Mirrors `com.unciv.logic.battle.CombatAction` 1:1.
 * Defined here (the foundational battle header) so `ICombatant`, `MapUnitCombatant`,
 * `CityCombatant`, `BattleDamage`, `Battle`, and `AirInterception` share a single acyclic
 * definition matching the forward declaration in `GameContext.hpp`.
 */
enum class CombatAction {
    Attack = 0,
    Defend = 1,
    Intercept = 2
};

inline constexpr std::size_t COMBAT_ACTION_COUNT = 3;

/** Companion utilities and JSON serialization helpers for [CombatAction]. */
class CombatActionUtil {
public:
    static const std::array<CombatAction, COMBAT_ACTION_COUNT>& entries();
    static const std::array<CombatAction, COMBAT_ACTION_COUNT>& values();
    static const std::string& name(CombatAction action);
    static int ordinal(CombatAction action);
    static CombatAction valueOf(std::string_view actionName);
    static std::optional<CombatAction> safeValueOf(std::string_view actionName);
    static bool isValid(std::string_view actionName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(CombatAction action);
    static CombatAction fromJson(const nlohmann::json& j);
};

const std::string& combatActionName(CombatAction action);
int combatActionOrdinal(CombatAction action);
CombatAction combatActionValueOf(std::string_view actionName);
std::optional<CombatAction> combatActionSafeValueOf(std::string_view actionName);
std::ostream& operator<<(std::ostream& os, CombatAction action);
void to_json(nlohmann::json& j, CombatAction action);
void from_json(const nlohmann::json& j, CombatAction& action);

/**
 * Shared runtime callbacks decoupling `unciv::logic::battle` core combatant and
 * attack-recording types from complete higher-layer definitions (`GameInfo`,
 * `Civilization`, `UnitManager`, `TechManager`) so header dependencies stay acyclic.
 *
 * Callbacks overlapping with lower-layer registries (`MapUnit::RuntimeHooks`,
 * `City::RuntimeHooks`, `Tile::RuntimeHooks`, `TileMap::RuntimeHooks`,
 * `GameContext::RuntimeHooks`, `Conditionals::RuntimeHooks`, `TechManager::RuntimeHooks`,
 * `EspionageManager::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`) automatically
 * fall back to those registries when left unset here.
 */
struct BattleRuntimeHooks {
    // --- GameInfo ---
    /** Mirrors `&gameInfo.ruleset`. */
    std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;
    /** Mirrors `gameInfo.turns`. */
    std::function<int(const GameInfo&)> getGameInfoTurns;
    /** Mirrors `gameInfo.civilizations`. */
    std::function<std::vector<civilization::Civilization*>(const GameInfo&)>
        getGameInfoCivilizations;

    // --- Civilization ---
    /** Mirrors `civ.civID`. */
    std::function<std::string(const civilization::Civilization&)> getCivId;
    /** Mirrors `civ.gameInfo`. */
    std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
    /** Mirrors `&civ.getEra()`. */
    std::function<const models::ruleset::tech::Era*(const civilization::Civilization&)> getCivEra;
    /** Mirrors `civ.tech.techsResearched.size`. */
    std::function<std::size_t(const civilization::Civilization&)> getCivTechsResearchedCount;
    /** Mirrors `tile in civ.viewableTiles`. */
    std::function<bool(const civilization::Civilization&, const map::tile::Tile&)>
        civViewableTilesContains;
    /** Mirrors `civ.units.getUnitById(unitId)`. */
    std::function<map::mapunit::MapUnit*(const civilization::Civilization&, int unitId)>
        getCivUnitById;
    /** Mirrors `civ.forEachMatchingUnique(uniqueType, gameContext, op)`. */
    std::function<void(
        const civilization::Civilization&,
        models::ruleset::unique::UniqueType,
        const models::ruleset::unique::GameContext&,
        const std::function<void(const models::ruleset::unique::Unique&)>&)>
        forEachCivMatchingUnique;
};

void setBattleRuntimeHooks(BattleRuntimeHooks hooks);
BattleRuntimeHooks getBattleRuntimeHooks();
void resetBattleRuntimeHooks();

/**
 * Common interface for units ([MapUnitCombatant]) and cities ([CityCombatant]) participating
 * in combat.
 *
 * Mirrors `com.unciv.logic.battle.ICombatant` 1:1.
 */
class ICombatant {
public:
    virtual ~ICombatant() = default;

    virtual std::string getName() const = 0;
    virtual int getHealth() const = 0;
    virtual int getMaxHealth() const = 0;
    virtual const models::ruleset::unit::UnitType& getUnitType() const = 0;
    virtual int getAttackingStrength(const ICombatant* defender = nullptr) const = 0;
    virtual int getDefendingStrength(const ICombatant* attacker = nullptr) const = 0;
    virtual void takeDamage(int damage) = 0;
    virtual bool isDefeated() const = 0;
    virtual civilization::Civilization& getCivInfo() const = 0;
    virtual map::tile::Tile& getTile() const = 0;
    virtual bool isVisibleTo(const civilization::Civilization& to) const = 0;
    virtual bool canAttack() const = 0;
    /** Implements `UniqueParameterType.CombatantFilter`. */
    virtual bool matchesFilter(std::string_view filter, bool multiFilter = true) const = 0;
    virtual models::UncivSound getAttackSound() const = 0;

    virtual bool isMelee() const;
    virtual bool isRanged() const;
    virtual bool isAirUnit() const;
    virtual bool isWaterUnit() const;
    virtual bool isLandUnit() const;
    virtual bool isCity() const;
    virtual bool isCivilian() const;

    virtual std::vector<const models::ruleset::unique::Unique*> getTriggeredUniques(
        models::ruleset::unique::UniqueType trigger,
        const models::ruleset::unique::GameContext& gameContext,
        const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter = {})
        const = 0;

    virtual std::string getNotificationDisplay(std::string_view leadingText = "") const;

    virtual std::string toString() const;
    virtual bool equals(const ICombatant& other) const;
    virtual std::size_t hashCode() const noexcept;

    /**
     * Registers battle combatant and [CombatAction] callbacks on `GameContext::RuntimeHooks`
     * and `Conditionals::RuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(BattleRuntimeHooks hooks);
    static BattleRuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

std::ostream& operator<<(std::ostream& os, const ICombatant& combatant);

} // namespace unciv::logic::battle
