#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

// Additional forward declarations not yet listed in ForwardDecls.hpp.
namespace unciv::logic::battle {
enum class CombatAction;
} // namespace unciv::logic::battle

namespace unciv::logic::map::mapgenerator::mapregions {
class Region;
} // namespace unciv::logic::map::mapgenerator::mapregions

namespace unciv::models::ruleset::unique {

/**
 * Contextual game state passed when evaluating Unique conditionals, multipliers,
 * triggers, and deterministic state-based randomness.
 *
 * Mirrors com.unciv.models.ruleset.unique.GameContext 1:1.
 * Uses non-owning pointers to forward-declared logic layer entities and supports
 * lazy caching of relevantUnit, relevantTile, relevantCity, and relevantCiv.
 */
class GameContext {
public:
    /**
     * Named-parameter aggregate mirroring Kotlin's primary constructor defaults
     * for ergonomic designated-initializer construction, e.g.:
     * `GameContext(GameContext::Params{.civInfo = civ, .tile = tile})`.
     */
    struct Params {
        logic::civilization::Civilization* civInfo = nullptr;
        logic::city::City* city = nullptr;
        logic::map::mapunit::MapUnit* unit = nullptr;
        logic::map::tile::Tile* tile = nullptr;

        logic::battle::ICombatant* ourCombatant = nullptr;
        logic::battle::ICombatant* theirCombatant = nullptr;
        logic::map::tile::Tile* attackedTile = nullptr;
        std::optional<logic::battle::CombatAction> combatAction = std::nullopt;

        logic::civilization::Civilization* otherCiv = nullptr;

        logic::map::mapgenerator::mapregions::Region* region = nullptr;
        logic::GameInfo* gameInfo = nullptr;

        bool ignoreConditionals = false;
        /** When true and gameInfo is null, deduces gameInfo from non-null context entities. */
        bool deduceGameInfo = true;
    };

    /**
     * Optional runtime callbacks populated by the logic layer so GameContext can
     * resolve forward-declared pointers without introducing circular header includes.
     */
    struct RuntimeHooks {
        // Entity relationship traversal
        std::function<logic::GameInfo*(const logic::civilization::Civilization*)> getCivGameInfo;
        std::function<logic::civilization::Civilization*(const logic::city::City*)> getCityCiv;
        std::function<logic::map::tile::Tile*(const logic::city::City*)> getCityCenterTileOrNull;
        std::function<logic::civilization::Civilization*(const logic::map::mapunit::MapUnit*)>
            getUnitCiv;
        std::function<bool(const logic::map::mapunit::MapUnit*)> unitHasTile;
        std::function<logic::map::tile::Tile*(const logic::map::mapunit::MapUnit*)> getUnitTile;
        std::function<logic::city::City*(const logic::map::tile::Tile*)> getTileCity;
        std::function<logic::GameInfo*(const logic::map::tile::Tile*)> getTileMapGameInfo;

        // Combatant inspection
        std::function<logic::civilization::Civilization*(const logic::battle::ICombatant*)>
            getCombatantCivInfo;
        std::function<logic::map::tile::Tile*(const logic::battle::ICombatant*)> getCombatantTile;
        std::function<logic::city::City*(const logic::battle::ICombatant*)> asCityCombatantCity;
        std::function<logic::map::mapunit::MapUnit*(const logic::battle::ICombatant*)>
            asMapUnitCombatantUnit;
        std::function<std::string(const logic::battle::ICombatant*)> getCombatantName;

        // Resource & stat reserve queries
        std::function<int(const logic::city::City*, const std::string&)>
            getCityAvailableResourceAmount;
        std::function<int(const logic::civilization::Civilization*, const std::string&)>
            getCivResourceAmount;
        std::function<int(const logic::city::City*, stats::Stat)> getCityStatReserve;
        std::function<int(const logic::civilization::Civilization*, stats::Stat)> getCivStatReserve;

        // Hashing fields for stateBasedRandom / hashCode()
        std::function<std::optional<std::int32_t>(const logic::GameInfo*)> getGameInfoTurns;
        std::function<std::optional<std::string>(const logic::GameInfo*)> getGameInfoGameId;
        std::function<std::optional<std::int64_t>(const logic::GameInfo*)> getGameInfoMapSeed;
        std::function<std::optional<std::string>(const logic::civilization::Civilization*)>
            getCivId;
        std::function<std::optional<std::string>(const logic::city::City*)> getCityId;
        std::function<std::optional<std::int32_t>(const logic::map::tile::Tile*)>
            getTilePositionHash;
        std::function<std::string(const logic::map::mapunit::MapUnit*)> getUnitName;
        std::function<float(const logic::map::mapunit::MapUnit*)> getUnitCurrentMovement;
        std::function<std::string(logic::battle::CombatAction)> getCombatActionName;
        std::function<std::optional<gdx::Rectangle>(
            const logic::map::mapgenerator::mapregions::Region*)>
            getRegionRect;
    };

    // Primary data-class properties mirroring GameContext.kt
    logic::civilization::Civilization* civInfo = nullptr;
    logic::city::City* city = nullptr;
    logic::map::mapunit::MapUnit* unit = nullptr;
    logic::map::tile::Tile* tile = nullptr;

    logic::battle::ICombatant* ourCombatant = nullptr;
    logic::battle::ICombatant* theirCombatant = nullptr;
    logic::map::tile::Tile* attackedTile = nullptr;
    std::optional<logic::battle::CombatAction> combatAction = std::nullopt;

    logic::civilization::Civilization* otherCiv = nullptr;

    logic::map::mapgenerator::mapregions::Region* region = nullptr;
    // tile and region do not deduce gameInfo because that field is not set during MapGeneration,
    // and querying if it is initialized is non-trivial.
    logic::GameInfo* gameInfo = nullptr;

    bool ignoreConditionals = false;

    // Constructors mirroring GameContext.kt
    GameContext() = default;

    explicit GameContext(const Params& params);

    /** Full positional constructor mirroring Kotlin's primary constructor parameter order. */
    GameContext(logic::civilization::Civilization* civInfo,
                logic::city::City* city,
                logic::map::mapunit::MapUnit* unit,
                logic::map::tile::Tile* tile,
                logic::battle::ICombatant* ourCombatant,
                logic::battle::ICombatant* theirCombatant,
                logic::map::tile::Tile* attackedTile,
                std::optional<logic::battle::CombatAction> combatAction,
                logic::civilization::Civilization* otherCiv,
                logic::map::mapgenerator::mapregions::Region* region,
                logic::GameInfo* gameInfo,
                bool ignoreConditionals,
                bool deduceGameInfo = true);

    /** Mirrors constructor(city: City). */
    explicit GameContext(logic::city::City* city);
    explicit GameContext(logic::city::City& city);

    /** Mirrors constructor(unit: MapUnit). */
    explicit GameContext(logic::map::mapunit::MapUnit* unit);
    explicit GameContext(logic::map::mapunit::MapUnit& unit);

    /** Mirrors constructor(civ: Civilization, civ2: Civilization? = null). */
    explicit GameContext(logic::civilization::Civilization* civ,
                         logic::civilization::Civilization* civ2 = nullptr);
    explicit GameContext(logic::civilization::Civilization& civ,
                         logic::civilization::Civilization* civ2 = nullptr);

    /**
     * Mirrors constructor(ourCombatant: ICombatant, theirCombatant: ICombatant? = null,
     *                     attackedTile: Tile? = null, combatAction: CombatAction? = null).
     */
    explicit GameContext(
        logic::battle::ICombatant* ourCombatant,
        logic::battle::ICombatant* theirCombatant = nullptr,
        logic::map::tile::Tile* attackedTile = nullptr,
        std::optional<logic::battle::CombatAction> combatAction = std::nullopt);
    explicit GameContext(
        logic::battle::ICombatant& ourCombatant,
        logic::battle::ICombatant* theirCombatant = nullptr,
        logic::map::tile::Tile* attackedTile = nullptr,
        std::optional<logic::battle::CombatAction> combatAction = std::nullopt);

    GameContext(const GameContext&) = default;
    GameContext& operator=(const GameContext&) = default;
    GameContext(GameContext&&) noexcept = default;
    GameContext& operator=(GameContext&&) noexcept = default;
    ~GameContext() = default;

    // Lazy cached derived properties mirroring `by lazy` in GameContext.kt
    logic::map::mapunit::MapUnit* relevantUnit() const;
    logic::map::tile::Tile* relevantTile() const;
    logic::city::City* relevantCity() const;
    logic::civilization::Civilization* relevantCiv() const;

    /** Clears lazily cached derived pointers (relevantUnit/Tile/City/Civ). */
    void invalidateCache() const noexcept;

    /** Returns a copy of this GameContext with freshly cleared derived caches. */
    GameContext copy() const;

    /** Mirrors GameContext.stateBasedRandom(caller: String, seed: Int = 31). */
    gdx::Random stateBasedRandom(std::string_view caller, std::int32_t seed = 31) const;

    /** Mirrors GameContext.getResourceAmount(resourceName: String). */
    int getResourceAmount(const std::string& resourceName) const;

    /** Mirrors GameContext.getStatAmount(stat: Stat). */
    int getStatAmount(stats::Stat stat) const;

    /**
     * Used ONLY for stateBasedRandom in Conditionals.conditionalApplies to prevent
     * save scumming on UniqueType.ConditionalChance.
     */
    std::int32_t hashCode() const;

    /** Structural equality matching Kotlin data class GameContext.equals(). */
    bool operator==(const GameContext& other) const noexcept;
    bool operator!=(const GameContext& other) const noexcept { return !(*this == other); }

    // Companion object constants mirroring GameContext.kt
    static const GameContext IgnoreConditionals;
    static const GameContext EmptyState;
    /**
     * When caching uniques, we need to cache them unmultiplied, and apply multiplication
     * only on retrieval from cache. This state lets the multiplication function know that
     * it is always 1:1.
     */
    static const GameContext IgnoreMultiplicationForCaching;

    // Static-init-safe accessors for companion constants
    static const GameContext& ignoreConditionalsContext();
    static const GameContext& emptyState();
    static const GameContext& ignoreMultiplicationForCaching();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Deterministic Java/Kotlin-compatible UTF-16 String.hashCode() helper. */
    static std::int32_t javaStringHashCode(std::string_view text) noexcept;

private:
    static GameContext makeIgnoreConditionals() noexcept;
    void initFromCity(logic::city::City* cityPtr);
    void initFromUnit(logic::map::mapunit::MapUnit* unitPtr);
    void initFromCiv(logic::civilization::Civilization* civPtr,
                     logic::civilization::Civilization* civ2Ptr);
    void initFromCombatant(logic::battle::ICombatant* ourCombatantPtr,
                           logic::battle::ICombatant* theirCombatantPtr,
                           logic::map::tile::Tile* attackedTilePtr,
                           std::optional<logic::battle::CombatAction> combatActionVal);
    void deduceGameInfoIfNull();

    mutable std::optional<logic::map::mapunit::MapUnit*> relevantUnitCache_;
    mutable std::optional<logic::map::tile::Tile*> relevantTileCache_;
    mutable std::optional<logic::city::City*> relevantCityCache_;
    mutable std::optional<logic::civilization::Civilization*> relevantCivCache_;
};

} // namespace unciv::models::ruleset::unique

namespace std {
template <>
struct hash<unciv::models::ruleset::unique::GameContext> {
    std::size_t operator()(const unciv::models::ruleset::unique::GameContext& ctx) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(ctx.hashCode()));
    }
};
} // namespace std
