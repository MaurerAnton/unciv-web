#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::view {

class ForeignCivView;
class GameView;
class MapUnitCombatantView;
class MapUnitView;
class TileView;

/**
 * Should contain information that should be knowable to us about foreign units.
 * Superclass of [MapUnitView].
 *
 * Mirrors `com.unciv.view.ForeignMapUnitView` (`OwnedView<MapUnit>` hierarchy) 1:1.
 */
class ForeignMapUnitView {
public:
    /**
     * Runtime callbacks decoupling `ForeignMapUnitView` from sibling view classes
     * (`GameView`, `TileView`, `MapUnitCombatantView`, `ForeignCivView`, `MapUnitView`)
     * so headers stay acyclic and compile standalone across parallel translation batches.
     */
    struct RuntimeHooks {
        /** Mirrors `gameView.getForeignCivView(civ)`. */
        std::function<ForeignCivView(
            GameView* gameView,
            logic::civilization::Civilization& civ,
            logic::civilization::Civilization* viewer,
            bool spectatorMode)>
            getForeignCivView;

        /** Mirrors `gameView.getMapUnitView(unit)`. */
        std::function<MapUnitView(
            GameView* gameView,
            logic::map::mapunit::MapUnit& unit,
            logic::civilization::Civilization* viewer,
            bool spectatorMode)>
            getMapUnitView;

        /** Mirrors `gameView.tileMapView.getTile(tile)`. */
        std::function<std::shared_ptr<TileView>(
            GameView* gameView,
            logic::map::tile::Tile& tile,
            logic::civilization::Civilization* viewer,
            bool spectatorMode)>
            getTileView;

        /** Mirrors `MapUnitCombatantView(foreignUnitView, unit, viewer, spectatorMode, gameView)`. */
        std::function<std::shared_ptr<MapUnitCombatantView>(
            const ForeignMapUnitView& unitView,
            logic::map::mapunit::MapUnit& unit,
            logic::civilization::Civilization* viewer,
            bool spectatorMode,
            GameView* gameView)>
            createMapUnitCombatantView;
    };

    ForeignMapUnitView(logic::map::mapunit::MapUnit& unit,
                       logic::civilization::Civilization& viewer,
                       bool spectatorMode = false,
                       GameView* gameView = nullptr);

    ForeignMapUnitView(logic::map::mapunit::MapUnit* unit,
                       logic::civilization::Civilization* viewer,
                       bool spectatorMode = false,
                       GameView* gameView = nullptr);

    ForeignMapUnitView(const ForeignMapUnitView&) = default;
    ForeignMapUnitView& operator=(const ForeignMapUnitView&) = default;
    ForeignMapUnitView(ForeignMapUnitView&&) noexcept = default;
    ForeignMapUnitView& operator=(ForeignMapUnitView&&) noexcept = default;
    virtual ~ForeignMapUnitView() = default;

    // --- View / GameBasedView / OwnedView base contract ---

    /** Mirrors `View.spectatorMode`. */
    bool spectatorMode() const noexcept { return spectatorMode_; }
    bool isSpectatorMode() const noexcept { return spectatorMode_; }

    /** Mirrors `GameBasedView.gameView`. */
    GameView* gameView() const noexcept { return gameView_; }
    GameView* getGameView() const noexcept { return gameView_; }

    /** Mirrors `GameBasedView.viewer`. */
    logic::civilization::Civilization* viewer() const noexcept { return viewer_; }

    /** Mirrors `internal override fun owner(): Civilization = unit.civ`. */
    virtual logic::civilization::Civilization& owner();
    virtual const logic::civilization::Civilization& owner() const;

    /** Mirrors `OwnedView.isOwnedByViewer(): Boolean = owner() === viewer`. */
    bool isOwnedByViewer() const noexcept;

    /** Mirrors `View.unwrap()` for sibling views and automation adapters. */
    logic::map::mapunit::MapUnit& unwrap();
    const logic::map::mapunit::MapUnit& unwrap() const;
    logic::map::mapunit::MapUnit* unwrapPtr() noexcept { return unit_; }
    const logic::map::mapunit::MapUnit* unwrapPtr() const noexcept { return unit_; }

    /** Mirrors `View.equals` / `View.hashCode` (compares wrapped pointer identity). */
    bool equals(const ForeignMapUnitView& other) const noexcept { return unit_ == other.unit_; }
    bool operator==(const ForeignMapUnitView& other) const noexcept { return equals(other); }
    bool operator!=(const ForeignMapUnitView& other) const noexcept { return !equals(other); }
    std::size_t hashCode() const noexcept;

    // --- Properties ---

    const std::string& name() const;
    const std::string& getName() const { return name(); }

    const std::string& civName() const;
    const std::string& getCivName() const { return civName(); }

    int unitHealth() const;
    int getUnitHealth() const { return unitHealth(); }

    int religiousStrengthLost() const;
    int getReligiousStrengthLost() const { return religiousStrengthLost(); }

    const std::optional<std::string>& religion() const;
    const std::optional<std::string>& getReligion() const { return religion(); }

    int id() const;
    int getId() const { return id(); }

    const std::optional<std::string>& instanceName() const;
    const std::optional<std::string>& getInstanceName() const { return instanceName(); }

    float currentMovement() const;
    float getCurrentMovement() const { return currentMovement(); }

    int attacksThisTurn() const;
    int getAttacksThisTurn() const { return attacksThisTurn(); }

    // --- Navigation ---

    /** Temporary accessor retained until full UI view migration completes. */
    logic::map::mapunit::MapUnit& getUnit();
    const logic::map::mapunit::MapUnit& getUnit() const;

    /**
     * Mirrors `@Readonly open fun civ(): ForeignCivView = gameView.getForeignCivView(unit.civ)`.
     * `MapUnitView` overrides [foreignCiv] and exposes covariant `CivView civ() const`.
     */
    virtual ForeignCivView foreignCiv() const;
    ForeignCivView civ() const;

    /** The civ that originally owned this unit, or `std::nullopt` if never captured. */
    std::optional<ForeignCivView> getOriginalOwningCiv() const;

    /** Get from a foreign view to an inner [MapUnitView], if [unit] belongs to [viewer] or spectator. */
    std::optional<MapUnitView> tryGetMapUnitView() const;

    std::shared_ptr<TileView> getTile() const;

    /** Wraps [unit] as a [MapUnitCombatantView] for battle purposes. */
    std::shared_ptr<MapUnitCombatantView> asCombatant() const;

    // --- Data retrieval ---

    bool canAttack() const;
    bool isEmbarked() const;
    std::string displayName() const;
    bool isTransportTypeOf(const ForeignMapUnitView& other) const;
    const models::ruleset::unit::BaseUnit& getBaseUnit() const;
    int getRange() const;
    int getMaxMovement() const;
    int getInterceptionRange() const;

    const gdx::OrderedMap<std::string, logic::map::mapunit::MapUnit::UnitStatus>& getStatusMap()
        const;
    const std::vector<logic::map::mapunit::MapUnit::UnitMovementMemory>& getMovementMemories()
        const;
    logic::map::mapunit::UnitMovementMemoryType getMostRecentMoveType() const;

    /** @param ignoreConditionals If `true`, matches uniques whether or not conditionals currently apply. */
    bool hasUnique(models::ruleset::unique::UniqueType uniqueType,
                   bool ignoreConditionals = false) const;

    /** @param ignoreConditionals If `true`, matches uniques whether or not conditionals currently apply. */
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType,
        bool ignoreConditionals = false) const;

    bool hasReachedMaxXPFromBarbarians() const;

    // --- Rendering (icons/flags) - visible regardless of whether [unit] is ours ---

    bool isIdle() const;
    bool isFortified() const;
    bool isGuarding() const;

    // --- Convenience helpers matching Kotlin extensions (also available as free functions) ---

    std::string shortDisplayName() const;
    bool isAirUnit() const;
    bool isCivilian() const;
    bool isMilitary() const;
    bool hasMovement() const;

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    logic::map::mapunit::MapUnit& requireUnit() const;
    logic::civilization::Civilization& requireUnitCiv() const;
    logic::civilization::Civilization& requireViewer() const;

    logic::map::mapunit::MapUnit* unit_ = nullptr;
    logic::civilization::Civilization* viewer_ = nullptr;
    bool spectatorMode_ = false;
    GameView* gameView_ = nullptr;
};

// Helpers built on top of the view API, rather than being part of it.
// Mirrors the top-level Kotlin extension functions in ForeignMapUnitView.kt 1:1.

std::string shortDisplayName(const ForeignMapUnitView& unitView);
bool isAirUnit(const ForeignMapUnitView& unitView);
bool isCivilian(const ForeignMapUnitView& unitView);
bool isMilitary(const ForeignMapUnitView& unitView);
bool hasMovement(const ForeignMapUnitView& unitView);

} // namespace unciv::view

namespace std {

template <>
struct hash<unciv::view::ForeignMapUnitView> {
    std::size_t operator()(const unciv::view::ForeignMapUnitView& view) const noexcept {
        return view.hashCode();
    }
};

} // namespace std
