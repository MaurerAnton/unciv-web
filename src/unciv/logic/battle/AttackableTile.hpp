#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/battle/ICombatant.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>

namespace unciv::logic::battle {

/**
 * Candidate attack tuple pairing an origin tile, target tile, remaining movement points
 * after moving to [tileToAttackFrom], and the optional target [ICombatant].
 *
 * Mirrors `com.unciv.logic.battle.AttackableTile` 1:1.
 */
struct AttackableTile {
    map::tile::Tile* tileToAttackFrom = nullptr;
    map::tile::Tile* tileToAttack = nullptr;
    float movementLeftAfterMovingToAttackTile = 0.0f;
    std::shared_ptr<ICombatant> combatant;

    AttackableTile() = default;

    AttackableTile(map::tile::Tile* tileToAttackFromPtr,
                   map::tile::Tile* tileToAttackPtr,
                   float movementLeft,
                   std::shared_ptr<ICombatant> combatantPtr = nullptr);

    AttackableTile(map::tile::Tile& tileToAttackFromRef,
                   map::tile::Tile& tileToAttackRef,
                   float movementLeft,
                   std::shared_ptr<ICombatant> combatantPtr = nullptr);

    AttackableTile(const AttackableTile&) = default;
    AttackableTile& operator=(const AttackableTile&) = default;
    AttackableTile(AttackableTile&&) noexcept = default;
    AttackableTile& operator=(AttackableTile&&) noexcept = default;
    ~AttackableTile() = default;

    map::tile::Tile& getTileToAttackFrom() const;
    map::tile::Tile& getTileToAttack() const;

    bool equals(const AttackableTile& other) const;
    bool operator==(const AttackableTile& other) const { return equals(other); }
    bool operator!=(const AttackableTile& other) const { return !equals(other); }

    std::int32_t hashCode() const noexcept;
    std::string toString() const;
};

std::ostream& operator<<(std::ostream& os, const AttackableTile& attackableTile);

} // namespace unciv::logic::battle

namespace std {

template <>
struct hash<unciv::logic::battle::AttackableTile> {
    std::size_t operator()(const unciv::logic::battle::AttackableTile& tile) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(tile.hashCode()));
    }
};

} // namespace std
