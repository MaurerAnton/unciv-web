#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/GameBasedView.hpp"

#include <cstddef>
#include <memory>

namespace unciv::view {

class CombatantView;
class GameView;
class TileView;

/**
 * View of a [logic::battle::AttackableTile] from the perspective of [viewer] via [gameView].
 *
 * Mirrors `com.unciv.view.AttackableTileView` 1:1.
 */
class AttackableTileView : public GameBasedView<logic::battle::AttackableTile> {
public:
    AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                       logic::civilization::Civilization& viewer,
                       bool spectatorMode,
                       GameView& gameView);

    AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                       logic::civilization::Civilization& viewer,
                       GameView& gameView);

    AttackableTileView(const logic::battle::AttackableTile& attackableTile,
                       logic::civilization::Civilization* viewer,
                       bool spectatorMode,
                       GameView* gameView);

    AttackableTileView(logic::battle::AttackableTile&& attackableTile,
                       logic::civilization::Civilization* viewer,
                       bool spectatorMode,
                       GameView* gameView);

    AttackableTileView(const AttackableTileView&) = default;
    AttackableTileView& operator=(const AttackableTileView&) = default;
    AttackableTileView(AttackableTileView&&) noexcept = default;
    AttackableTileView& operator=(AttackableTileView&&) noexcept = default;
    ~AttackableTileView() override = default;

    /** Value-aware equality matching Kotlin `AttackableTile` data-class semantics. */
    bool equals(const AttackableTileView& other) const noexcept;
    bool operator==(const AttackableTileView& other) const noexcept { return equals(other); }
    bool operator!=(const AttackableTileView& other) const noexcept { return !equals(other); }
    std::size_t hashCode() const noexcept override;

    /** Exposes the underlying [logic::battle::AttackableTile] to sibling view adapters. */
    logic::battle::AttackableTile& unwrap();
    const logic::battle::AttackableTile& unwrap() const;
    const logic::battle::AttackableTile* unwrapPtr() const noexcept { return wrapped_; }

    /** Mirrors `@Readonly fun getTileToAttackFrom(): TileView = gameView.getTile(attackableTile.tileToAttackFrom)`. */
    TileView& getTileToAttackFrom() const;

    /** Mirrors `@Readonly fun getTileToAttack(): TileView = gameView.getTile(attackableTile.tileToAttack)`. */
    TileView& getTileToAttack() const;

    /** Mirrors `@Readonly fun getMovementLeftAfterMovingToAttackTile(): Float`. */
    float getMovementLeftAfterMovingToAttackTile() const noexcept;

    /**
     * Mirrors `@Readonly fun getCombatant(): CombatantView?`:
     * wraps [MapUnitCombatant] via `gameView.getForeignMapUnitView(unit).asCombatant()`
     * and [CityCombatant] via `gameView.getForeignCityView(city).asCombatant()`.
     */
    std::shared_ptr<CombatantView> getCombatant() const;

    /**
     * Registers `AttackableTileView` factory/unwrapping callbacks into `MapUnitView::RuntimeHooks`
     * and `CityView::RuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();

private:
    const logic::battle::AttackableTile& requireAttackableTile() const;

    std::shared_ptr<logic::battle::AttackableTile> ownedAttackableTile_;
};

} // namespace unciv::view

namespace std {

template <>
struct hash<unciv::view::AttackableTileView> {
    std::size_t operator()(const unciv::view::AttackableTileView& view) const noexcept {
        return view.hashCode();
    }
};

} // namespace std
