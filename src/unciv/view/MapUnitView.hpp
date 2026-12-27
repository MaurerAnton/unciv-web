#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"

#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::view {

class AttackableTileView;
class CivView;
class ForeignCivView;
class GameView;
class TileView;

/**
 * An action a unit has, see [MapUnitView::getActions] and [MapUnitView::tryInvokeUnitAction].
 *
 * Mirrors `com.unciv.view.UnitActionView` 1:1.
 */
struct UnitActionView {
    models::UnitActionType type = models::UnitActionType::Skip;
    /** Tells apart several actions of the same [type] (target unit, improvement, unique...), `std::nullopt` if the type has at most one. */
    std::optional<std::string> id;
    /** `false` if the unit has this action, but can't perform it right now (no movement left, etc.). */
    bool available = false;
    std::string title;
    bool isCurrentAction = false;
    /** If set, the player should be asked before invoking this action. */
    std::optional<models::UnitActionConfirmation> confirmation;
    /** Modder-set priority of this action, if any - the UI can use it to order actions. */
    std::optional<float> priority;

    UnitActionView() = default;
    UnitActionView(models::UnitActionType typeVal,
                   std::optional<std::string> idVal,
                   bool availableVal,
                   std::string titleVal,
                   bool isCurrentActionVal,
                   std::optional<models::UnitActionConfirmation> confirmationVal,
                   std::optional<float> priorityVal)
        : type(typeVal),
          id(std::move(idVal)),
          available(availableVal),
          title(std::move(titleVal)),
          isCurrentAction(isCurrentActionVal),
          confirmation(std::move(confirmationVal)),
          priority(priorityVal) {}

    bool operator==(const UnitActionView& other) const = default;
    bool operator!=(const UnitActionView& other) const = default;

    nlohmann::json toJson() const;
    static UnitActionView fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const UnitActionView& action);
void from_json(const nlohmann::json& j, UnitActionView& action);

/**
 * View of a [logic::map::mapunit::MapUnit] from the perspective of [viewer] via [gameView].
 *
 * Mirrors `com.unciv.view.MapUnitView` 1:1.
 */
class MapUnitView : public ForeignMapUnitView {
public:
    /**
     * Runtime callbacks decoupling `MapUnitView` from sibling view classes
     * (`GameView`, `TileView`, `AttackableTileView`, `CivView`) so headers remain acyclic
     * and compile standalone across parallel translation batches.
     */
    struct RuntimeHooks {
        /** Mirrors `gameView.getCivView(civ)`. */
        std::function<CivView(
            GameView* gameView,
            logic::civilization::Civilization& civ,
            logic::civilization::Civilization* viewer,
            bool spectatorMode)>
            getCivView;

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

        /** Mirrors `tileView.unwrap()`. */
        std::function<logic::map::tile::Tile*(const TileView& tileView)> unwrapTileView;

        /** Mirrors `tileView.position()`. */
        std::function<logic::map::HexCoord(const TileView& tileView)> getTileViewPosition;

        /** Mirrors `tileView.improvementInProgress`. */
        std::function<std::optional<std::string>(const TileView& tileView)>
            getTileViewImprovementInProgress;

        /** Mirrors `tileView.getRuleset()`. */
        std::function<const models::ruleset::Ruleset*(const TileView& tileView)> getTileViewRuleset;

        /** Mirrors `AttackableTileView(attackableTile, viewer, spectatorMode, gameView)`. */
        std::function<std::shared_ptr<AttackableTileView>(
            const logic::battle::AttackableTile& attackableTile,
            logic::civilization::Civilization* viewer,
            bool spectatorMode,
            GameView* gameView)>
            createAttackableTileView;

        /** Mirrors `attackableTileView.unwrap()`. */
        std::function<const logic::battle::AttackableTile*(
            const AttackableTileView& attackableTileView)>
            unwrapAttackableTileView;

        /** Mirrors `gameView.getTurn()`. */
        std::function<int(GameView* gameView)> getGameViewTurn;
    };

    MapUnitView(logic::map::mapunit::MapUnit& unit,
                logic::civilization::Civilization& viewer,
                bool spectatorMode = false,
                GameView* gameView = nullptr);

    MapUnitView(logic::map::mapunit::MapUnit* unit,
                logic::civilization::Civilization* viewer,
                bool spectatorMode = false,
                GameView* gameView = nullptr);

    MapUnitView(const MapUnitView&) = default;
    MapUnitView& operator=(const MapUnitView&) = default;
    MapUnitView(MapUnitView&&) noexcept = default;
    MapUnitView& operator=(MapUnitView&&) noexcept = default;
    ~MapUnitView() override = default;

    // --- Properties & promotions ---

    bool due() const;
    bool isDue() const { return due(); }

    int xp() const;
    int getXp() const { return xp(); }

    bool isDestroyed() const;
    int xpForNextPromotion() const;
    bool canBePromoted() const;
    const gdx::OrderedSet<std::string>& getPromotionNames() const;

    /** The unit's promotions as objects, in JSON order. */
    std::vector<const models::ruleset::unit::Promotion*> getPromotions() const;

    /** Upgrades of this unit worth showing (normal ones, not ruins-only). */
    std::vector<logic::map::mapunit::PossibleUpgrade> getPossibleUpgrades() const;

    /** `true` if a regular upgrade to [baseUnit] could be performed right now. */
    bool canUpgradeTo(const models::ruleset::unit::BaseUnit& baseUnit) const;

    /**
     * Performs a regular upgrade to [baseUnit] if [canUpgradeTo] allows it.
     * @return whether an upgrade was performed.
     */
    bool tryUpgradeTo(const models::ruleset::unit::BaseUnit& baseUnit);

    std::vector<logic::map::mapunit::AvailablePromotion> getAvailablePromotions() const;
    int numberOfPromotions() const;
    bool canIntercept() const;
    bool canAffordPromotions(int count) const;

    /**
     * `true` if this unit stands in a non-puppet city of its own civ,
     * so its promotions can be saved as the city's default.
     */
    bool canSaveDefaultPromotions() const;

    // --- Navigation ---

    /** Mirrors `@Readonly override fun civ(): CivView = gameView.getCivView(unit.civ)`. */
    CivView civ() const;
    ForeignCivView foreignCiv() const override;

    std::optional<MapUnitView> getOtherEscortUnit() const;
    std::string getMovementString() const;
    std::shared_ptr<TileView> getMovementDestination() const;

    const std::optional<std::string>& action() const;
    const std::optional<std::string>& getAction() const { return action(); }

    bool isEscorting() const;
    bool isAutomated() const;

    /** Whether this unit can build [improvement] on [tile] (by default, the tile it stands on). */
    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                             const TileView* tile = nullptr) const;
    bool canBuildImprovement(const models::ruleset::tile::TileImprovement& improvement,
                             const TileView& tile) const;

    /** Turns needed to repair the pillaged improvement on the tile this unit stands on (0 if nothing is pillaged). */
    int getRepairTurns() const;
    int getTurnsToBuild(const models::ruleset::tile::TileImprovement& improvement) const;
    models::Counter<std::string> getStockpiledResourceRequirements(
        const models::ruleset::tile::TileImprovement& improvement) const;

    /** `true` if [unit] was removed from its tile (captured, killed) since being selected. */
    bool hasDisappeared() const;

    // --- Movement & pathfinding queries ---

    /**
     * @throws logic::map::mapunit::movement::UnitMovement::UnreachableDestinationException
     *         if no tile can be reached this turn towards [targetTileView].
     */
    std::shared_ptr<TileView> getTileToMoveToThisTurn(const TileView& targetTileView) const;

    /**
     * Tiles this unit can reach this turn, with the total movement needed to get there.
     * @param startingTile If given, compute reach from this tile instead of the unit's current tile.
     * @param movementBudget If given, use this total movement instead of the unit's current movement.
     */
    gdx::OrderedMap<std::shared_ptr<TileView>, float> getDistanceToTiles(
        const TileView* startingTile = nullptr,
        std::optional<float> movementBudget = std::nullopt) const;

    std::vector<std::shared_ptr<TileView>> getPathToTile(const TileView& tileView) const;
    std::optional<std::vector<std::shared_ptr<TileView>>> getRoadPath(
        const TileView& tileView) const;
    bool canPassThrough(const TileView& tileView) const;
    bool canReach(const TileView& tileView) const;
    std::vector<std::shared_ptr<TileView>> getShortestPath(const TileView& tileView) const;
    bool canSwapTo(const TileView& tileView) const;
    bool canMoveTo(const TileView& tileView) const;
    int getDamageFromTerrain(const TileView& tileView) const;
    bool isUnknownTileWeShouldAssumeToBePassable(const TileView& tileView) const;

    /** `true` if [tileView] holds something this unit could attack. */
    bool containsAttackableEnemy(const TileView& tileView) const;

    int maxAttacksPerTurn() const;
    bool cannotMove() const;
    std::vector<std::shared_ptr<TileView>> getReachableTilesInCurrentTurn() const;

    /** Defensive bonus of [tile] as seen by this unit - unit-specific improvement uniques are accounted for. */
    float getDefensiveBonusOn(const TileView& tile, bool includeImprovementBonus = true) const;

    int getVisibilityRange() const;
    std::vector<std::shared_ptr<TileView>> getViewableTiles() const;

    /** Health points this unit would receive if healing on [tile]. */
    int healingAmountForTile(const TileView& tile, bool noTerrainDamage = false) const;

    std::vector<std::shared_ptr<TileView>> getUnitSwappableTiles() const;
    std::vector<std::shared_ptr<TileView>> getValidRoadConnectionTiles() const;
    std::vector<std::shared_ptr<TileView>> getTilesInAttackRange() const;

    /**
     * @param stayOnTile If `true`, only attacks from the tile this unit is standing on are considered.
     * @param startingTile If given, compute reachable tiles from this tile instead of the unit's current tile.
     * @param movementBudget If given, use this total movement instead of the unit's current movement.
     * @param tileRadius If given, only consider enemies within this many tiles of the unit's current tile.
     */
    std::vector<std::shared_ptr<AttackableTileView>> getAttackableEnemies(
        bool stayOnTile = false,
        const TileView* startingTile = nullptr,
        std::optional<float> movementBudget = std::nullopt,
        std::optional<int> tileRadius = std::nullopt) const;

    /** The tile this unit is automatically connecting a road to, or `nullptr` if it has none. */
    std::shared_ptr<TileView> getAutomatedRoadConnectionDestination() const;

    /** Cheaper than [canReach], as it's cached. */
    bool canReachInCurrentTurn(const TileView& tileView) const;

    // --- Actions ---

    /** Swaps places with the unit on [tileView] - check [canSwapTo] first. */
    bool trySwapMoveToTile(const TileView& tileView, bool keepEscorting = false);

    /** Clears the improvement queue of the tile this unit stands on. */
    bool tryStopWorkingOnImprovement();

    /** Starts working on [improvement] on the tile this unit stands on, and queues [queuedImprovement] after it if given. */
    bool tryStartWorkingOnImprovement(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::tile::TileImprovement* queuedImprovement = nullptr);

    bool trySetInstanceName(const std::optional<std::string>& name);
    bool tryAddPromotion(const std::string& promotionName);

    /** Remembers this unit's promotions as the default for new units of its type built in the city it stands in. */
    bool trySaveDefaultPromotions();

    /** Notifies the owning civ about this unit - activating the notification shows the unit on the map. */
    bool tryAddNotification(const std::string& text,
                            logic::civilization::NotificationCategory category,
                            std::vector<std::string> notificationIcons = {});

    template <typename... IconArgs>
        requires (sizeof...(IconArgs) >= 1 &&
                  (std::convertible_to<IconArgs, std::string> && ...))
    bool tryAddNotification(const std::string& text,
                            logic::civilization::NotificationCategory category,
                            IconArgs&&... notificationIcons) {
        std::vector<std::string> icons;
        icons.reserve(sizeof...(IconArgs));
        (icons.emplace_back(std::forward<IconArgs>(notificationIcons)), ...);
        return tryAddNotification(text, category, std::move(icons));
    }

    /** Ends any automation, including the destination of an automated road connection. */
    bool tryStopAutomation();

    /** Starts an automated road connection from this unit's tile to [tileView]. */
    bool tryStartRoadConnection(const TileView& tileView);

    bool tryDisband();
    bool tryResetAction();
    bool tryHeadTowards(const TileView& tileView);

    /** Performs the unit's pending action (moving, automation, etc.) if it has one. */
    bool tryDoAction();

    bool trySetMoveToAction(const TileView& tileView);

    /** Moves [unit] to [attackableTileView], handles siege setup, and returns `true` if an attack is still possible. */
    bool tryMovePreparingAttack(const AttackableTileView& attackableTileView,
                                bool tryHealPillage = false);

    /** Meant to be called only after all prerequisite checks (e.g. [tryMovePreparingAttack]) have been done. */
    logic::battle::Battle::DamageDealt attackOrNuke(
        const AttackableTileView& attackableTileView);

    bool mayUseNuke(const TileView& targetTileView) const;
    bool tryNuke(const TileView& targetTileView);
    bool tryAirSweep(const TileView& targetTileView);

    /**
     * `true` if [tryInvokeUnitAction] would currently find an enabled action of type [unitActionType].
     * @param tile Check as if the unit were performing the action on this tile (defaults to the unit's current tile).
     */
    bool canInvokeUnitAction(models::UnitActionType unitActionType,
                             const TileView* tile = nullptr) const;
    bool canInvokeUnitAction(models::UnitActionType unitActionType, const TileView& tile) const;

    /** The actions this unit has, enabled or not (see [UnitActionView::available]). */
    std::vector<UnitActionView> getActions() const;

    /**
     * Invokes the first enabled action of type [unitActionType], and matching [id] if given.
     * @return whether an action was invoked.
     */
    bool tryInvokeUnitAction(models::UnitActionType unitActionType,
                             const std::optional<std::string>& id = std::nullopt);

    bool canPillage(const TileView& tile) const;

    /**
     * Invokes the first enabled `UnitActionType::TriggerUnique` action whose unique is of [uniqueType].
     * @return whether an action was invoked.
     */
    bool tryInvokeTriggerUniqueAction(models::ruleset::unique::UniqueType uniqueType);

    /** `true` if this unit's civ may spread its religion with this unit at all. */
    bool maySpreadReligion() const;

    /** `true` if the unit action [unique] has usages left, see `UnitActionModifiers::canUse`. */
    bool canUseUnitActionUnique(const models::ruleset::unique::Unique& unique) const;

    /** Triggers [unique] on this unit's tile, and applies its action side effects (movement cost, consuming unit, etc.). */
    bool tryActivateUnitActionUnique(const models::ruleset::unique::Unique& unique);

    bool tryFortifyIfCan();
    bool tryMoveToTile(const TileView& tileView);

    /** @return whether [due] was set. */
    bool setDue(bool value);

    models::Counter<std::string> getAirSweepAttackModifiers() const;

    // --- Convenience helpers matching Kotlin extensions (also available as free functions) ---

    gdx::Random stateBasedRandom(std::string_view caller, int seed = 31) const;
    bool isActionUntilHealed() const;
    bool isSleeping() const;
    bool isSleepingUntilHealed() const;
    bool isFortifyingUntilHealed() const;
    bool isMoving() const;
    bool isExploring() const;
    bool isAutomatingRoadConnection() const;
    bool isPreparingParadrop() const;
    bool isPreparingAirSweep() const;
    std::optional<std::vector<std::shared_ptr<TileView>>> getFutureAutomatedRoadConnectionTiles()
        const;
    std::optional<std::string> getImprovementInProgress() const;
    bool canBuildCurrentImprovement() const;
    std::optional<int> getAirUnitMovementRange() const;
    bool isNuclearWeapon() const;
    int getNukeBlastRadius() const;

    // --- Runtime hook management ---

    /**
     * Registers `MapUnitView` unwrapping callbacks into `ThreatManager` and `NextTurnAutomation`
     * runtime hooks (and calls `CivView::registerRuntimeHooks()`) while preserving any hooks
     * already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// Helpers built on top of the view API, rather than being part of it.
// Mirrors the top-level Kotlin extension functions in MapUnitView.kt 1:1.

/**
 * Like `GameContext::stateBasedRandom`, but seeded only from what [unitView] exposes:
 * owner, unit type, tile, remaining movement and the current turn.
 */
gdx::Random stateBasedRandom(const MapUnitView& unitView, std::string_view caller, int seed = 31);

bool isActionUntilHealed(const MapUnitView& unitView);
bool isSleeping(const MapUnitView& unitView);
bool isSleepingUntilHealed(const MapUnitView& unitView);
bool isFortifyingUntilHealed(const MapUnitView& unitView);
bool isMoving(const MapUnitView& unitView);
bool isExploring(const MapUnitView& unitView);
bool isAutomatingRoadConnection(const MapUnitView& unitView);
bool isPreparingParadrop(const MapUnitView& unitView);
bool isPreparingAirSweep(const MapUnitView& unitView);

/** `std::nullopt` if the unit isn't currently pathing a road; otherwise the tiles still to come on that path. */
std::optional<std::vector<std::shared_ptr<TileView>>> getFutureAutomatedRoadConnectionTiles(
    const MapUnitView& unitView);

std::optional<std::string> getImprovementInProgress(const MapUnitView& unitView);
bool canBuildCurrentImprovement(const MapUnitView& unitView);

/** How many tiles away this unit can relocate to or reach in one move, or `std::nullopt` if it isn't an air unit. */
std::optional<int> getAirUnitMovementRange(const MapUnitView& unitView);

bool isNuclearWeapon(const MapUnitView& unitView);
int getNukeBlastRadius(const MapUnitView& unitView);

} // namespace unciv::view

namespace std {

template <>
struct hash<unciv::view::MapUnitView> {
    std::size_t operator()(const unciv::view::MapUnitView& view) const noexcept {
        return view.hashCode();
    }
};

} // namespace std
