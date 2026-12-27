#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/GameBasedView.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace unciv::view {

class AttackableTileView;
class GameView;
class TileView;

/**
 * View of a [logic::battle::ICombatant] from the perspective of [viewer] via [gameView].
 * Obtain one via [ForeignMapUnitView::asCombatant] or [ForeignCityView::asCombatant] - which
 * return the richer [MapUnitCombatantView]/[CityCombatantView] subclasses when the underlying
 * view carries enough information to also dispatch battle actions (movement, nuke, air sweep,
 * bombard).
 *
 * Mirrors `com.unciv.view.CombatantView` (`sealed class CombatantView : GameBasedView<ICombatant>`) 1:1.
 */
class CombatantView : public GameBasedView<logic::battle::ICombatant> {
public:
    CombatantView(const CombatantView&) = default;
    CombatantView& operator=(const CombatantView&) = default;
    CombatantView(CombatantView&&) noexcept = default;
    CombatantView& operator=(CombatantView&&) noexcept = default;
    ~CombatantView() override = default;

    /** Exposed unwrap helpers for sibling views (`AttackableTileView`, `CityCombatantView`). */
    logic::battle::ICombatant& unwrap();
    const logic::battle::ICombatant& unwrap() const;
    std::shared_ptr<logic::battle::ICombatant> unwrapShared() const noexcept {
        return ownedCombatant_;
    }

    /** Mirrors `@Readonly fun getCivInfo(): ForeignCivView = gameView.getForeignCivView(combatant.getCivInfo())`. */
    ForeignCivView getCivInfo() const;

    /** Mirrors `@Readonly fun getTile(): TileView = gameView.getTile(combatant.getTile())`. */
    TileView& getTile() const;

    // Named to avoid clashing with the JVM getter of the `name` property some view classes already expose
    std::string getCombatantName() const;
    int getHealth() const;
    int getMaxHealth() const;
    const models::ruleset::unit::UnitType& getUnitType() const;

    int getAttackingStrength(const CombatantView* defender = nullptr) const;
    int getAttackingStrength(const CombatantView& defender) const;

    int getDefendingStrength(const CombatantView* attacker = nullptr) const;
    int getDefendingStrength(const CombatantView& attacker) const;

    bool isDefeated() const;
    bool canAttack() const;
    models::UncivSound getAttackSound() const;

    bool isRanged() const;
    bool isCity() const;

    // Battle math - identical for unit and city combatants
    models::Counter<std::string> getAttackModifiers(const CombatantView& defender,
                                                    const TileView& tileToAttackFrom) const;
    models::Counter<std::string> getDefenceModifiers(const CombatantView& attacker,
                                                     const TileView& tileToAttackFrom) const;

    /** Attacking strength including modifiers - as opposed to [getAttackingStrength], which is the base strength. */
    float getFinalAttackingStrength(const CombatantView& defender,
                                    const TileView& tileToAttackFrom) const;

    /** Defending strength including modifiers - as opposed to [getDefendingStrength], which is the base strength. */
    float getFinalDefendingStrength(const CombatantView& attacker,
                                    const TileView& tileToAttackFrom) const;

    /**
     * @param tileToAttackFrom Defaults to the defender's tile.
     * @param randomnessFactor Between 0f (min damage) and 1f (max damage).
     *        Defaults to a turn and location-based random, to avoid save scumming.
     */
    int calculateDamageToDefender(const CombatantView& defender,
                                  const TileView& tileToAttackFrom,
                                  std::optional<float> randomnessFactor = std::nullopt) const;
    int calculateDamageToDefender(const CombatantView& defender,
                                  std::optional<float> randomnessFactor = std::nullopt) const;

    /**
     * @param tileToAttackFrom Defaults to the defender's tile.
     * @param randomnessFactor Between 0f (min damage) and 1f (max damage).
     *        Defaults to a turn and location-based random, to avoid save scumming.
     */
    int calculateDamageToAttacker(const CombatantView& defender,
                                  const TileView& tileToAttackFrom,
                                  std::optional<float> randomnessFactor = std::nullopt) const;
    int calculateDamageToAttacker(const CombatantView& defender,
                                  std::optional<float> randomnessFactor = std::nullopt) const;

    /**
     * Registers `ForeignMapUnitView::RuntimeHooks::createMapUnitCombatantView` and
     * `ForeignCityView::RuntimeHooks::createCityCombatantView` while preserving any
     * callbacks already installed.
     */
    static void registerRuntimeHooks();

protected:
    CombatantView(std::shared_ptr<logic::battle::ICombatant> combatant,
                  logic::civilization::Civilization& viewer,
                  bool spectatorMode,
                  GameView& gameView);

    CombatantView(std::shared_ptr<logic::battle::ICombatant> combatant,
                  logic::civilization::Civilization* viewer,
                  bool spectatorMode,
                  GameView* gameView);

    logic::battle::ICombatant& requireCombatant() const;

    std::shared_ptr<logic::battle::ICombatant> ownedCombatant_;
};

/**
 * A [CombatantView] of a unit - carries the [ForeignMapUnitView] it was built from.
 * Use [ForeignMapUnitView::tryGetMapUnitView] on [getUnitView] to dispatch battle actions
 * (movement, attack, nuke, air sweep) - only possible for our own units.
 *
 * Mirrors `com.unciv.view.MapUnitCombatantView` 1:1.
 */
class MapUnitCombatantView : public CombatantView {
public:
    MapUnitCombatantView(ForeignMapUnitView unitView,
                         logic::map::mapunit::MapUnit& unit,
                         logic::civilization::Civilization& viewer,
                         bool spectatorMode,
                         GameView& gameView);

    MapUnitCombatantView(ForeignMapUnitView unitView,
                         logic::map::mapunit::MapUnit& unit,
                         logic::civilization::Civilization& viewer,
                         GameView& gameView);

    MapUnitCombatantView(ForeignMapUnitView unitView,
                         logic::map::mapunit::MapUnit& unit,
                         logic::civilization::Civilization* viewer,
                         bool spectatorMode,
                         GameView* gameView);

    MapUnitCombatantView(const MapUnitCombatantView&) = default;
    MapUnitCombatantView& operator=(const MapUnitCombatantView&) = default;
    MapUnitCombatantView(MapUnitCombatantView&&) noexcept = default;
    MapUnitCombatantView& operator=(MapUnitCombatantView&&) noexcept = default;
    ~MapUnitCombatantView() override = default;

    const ForeignMapUnitView& getUnitView() const noexcept { return unitView_; }
    ForeignMapUnitView& getUnitView() noexcept { return unitView_; }

    bool hasUnique(models::ruleset::unique::UniqueType uniqueType) const;

    /**
     * `(max, min)` bonus damage dealt to [defender] from an additional
     * [models::ruleset::unique::UniqueType::ExtraRangedAttack] - `(0, 0)` if not applicable.
     */
    std::pair<int, int> getExtraRangedAttackBonusDamage(const CombatantView& defender,
                                                        const TileView& tileToAttackFrom) const;

private:
    ForeignMapUnitView unitView_;
    logic::map::mapunit::MapUnit* unit_ = nullptr;
};

/**
 * A [CombatantView] of a city - carries the full [ForeignCityView], so battle actions
 * (bombard) can be dispatched directly.
 *
 * Mirrors `com.unciv.view.CityCombatantView` 1:1.
 */
class CityCombatantView : public CombatantView {
public:
    CityCombatantView(ForeignCityView cityView,
                      logic::city::City& city,
                      logic::civilization::Civilization& viewer,
                      bool spectatorMode,
                      GameView& gameView);

    CityCombatantView(ForeignCityView cityView,
                      logic::city::City& city,
                      logic::civilization::Civilization& viewer,
                      GameView& gameView);

    CityCombatantView(ForeignCityView cityView,
                      logic::city::City& city,
                      logic::civilization::Civilization* viewer,
                      bool spectatorMode,
                      GameView* gameView);

    CityCombatantView(const CityCombatantView&) = default;
    CityCombatantView& operator=(const CityCombatantView&) = default;
    CityCombatantView(CityCombatantView&&) noexcept = default;
    CityCombatantView& operator=(CityCombatantView&&) noexcept = default;
    ~CityCombatantView() override = default;

    const ForeignCityView& getCityView() const noexcept { return cityView_; }
    ForeignCityView& getCityView() noexcept { return cityView_; }

    /**
     * Builds the [AttackableTileView] this city bombard needs
     * (no movement, so no tileToAttackFrom calculation required).
     */
    AttackableTileView buildBombardAttackableTile(const TileView& toTile,
                                                  const CombatantView& defender) const;

private:
    ForeignCityView cityView_;
    logic::city::City* city_ = nullptr;
};

} // namespace unciv::view
