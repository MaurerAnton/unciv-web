#include "unciv/logic/battle/AttackableTile.hpp"

#include "unciv/logic/map/tile/Tile.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::battle {

namespace {

std::int32_t javaFloatHashCode(float value) noexcept {
    if (std::isnan(value)) {
        return 0x7fc00000;
    }
    return static_cast<std::int32_t>(std::bit_cast<std::uint32_t>(value));
}

bool kotlinFloatEquals(float lhs, float rhs) noexcept {
    if (std::isnan(lhs) && std::isnan(rhs)) {
        return true;
    }
    return std::bit_cast<std::uint32_t>(lhs) == std::bit_cast<std::uint32_t>(rhs);
}

std::int32_t pointerHash32(const void* ptr) noexcept {
    if (ptr == nullptr) {
        return 0;
    }
    const auto u64 = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(ptr));
    return static_cast<std::int32_t>(u64 ^ (u64 >> 32U));
}

} // namespace

AttackableTile::AttackableTile(map::tile::Tile* tileToAttackFromPtr,
                               map::tile::Tile* tileToAttackPtr,
                               float movementLeft,
                               std::shared_ptr<ICombatant> combatantPtr)
    : tileToAttackFrom(tileToAttackFromPtr),
      tileToAttack(tileToAttackPtr),
      movementLeftAfterMovingToAttackTile(movementLeft),
      combatant(std::move(combatantPtr)) {}

AttackableTile::AttackableTile(map::tile::Tile& tileToAttackFromRef,
                               map::tile::Tile& tileToAttackRef,
                               float movementLeft,
                               std::shared_ptr<ICombatant> combatantPtr)
    : AttackableTile(&tileToAttackFromRef,
                     &tileToAttackRef,
                     movementLeft,
                     std::move(combatantPtr)) {}

map::tile::Tile& AttackableTile::getTileToAttackFrom() const {
    if (tileToAttackFrom == nullptr) {
        throw std::logic_error("AttackableTile::tileToAttackFrom is null");
    }
    return *tileToAttackFrom;
}

map::tile::Tile& AttackableTile::getTileToAttack() const {
    if (tileToAttack == nullptr) {
        throw std::logic_error("AttackableTile::tileToAttack is null");
    }
    return *tileToAttack;
}

bool AttackableTile::equals(const AttackableTile& other) const {
    if (tileToAttackFrom != other.tileToAttackFrom || tileToAttack != other.tileToAttack) {
        return false;
    }
    if (!kotlinFloatEquals(movementLeftAfterMovingToAttackTile,
                           other.movementLeftAfterMovingToAttackTile)) {
        return false;
    }
    if (combatant == other.combatant) {
        return true;
    }
    if (!combatant || !other.combatant) {
        return false;
    }
    return combatant->equals(*other.combatant);
}

std::int32_t AttackableTile::hashCode() const noexcept {
    std::uint32_t result = static_cast<std::uint32_t>(pointerHash32(tileToAttackFrom));
    result = result * 31U + static_cast<std::uint32_t>(pointerHash32(tileToAttack));
    result = result * 31U +
             static_cast<std::uint32_t>(javaFloatHashCode(movementLeftAfterMovingToAttackTile));
    const std::uint32_t combatantHash =
        combatant ? static_cast<std::uint32_t>(combatant->hashCode()) : 0U;
    result = result * 31U + combatantHash;
    return static_cast<std::int32_t>(result);
}

std::string AttackableTile::toString() const {
    std::ostringstream oss;
    oss << "AttackableTile(tileToAttackFrom=";
    if (tileToAttackFrom != nullptr) {
        oss << tileToAttackFrom->toString();
    } else {
        oss << "null";
    }
    oss << ", tileToAttack=";
    if (tileToAttack != nullptr) {
        oss << tileToAttack->toString();
    } else {
        oss << "null";
    }
    oss << ", movementLeftAfterMovingToAttackTile=" << movementLeftAfterMovingToAttackTile
        << ", combatant=";
    if (combatant != nullptr) {
        oss << combatant->toString();
    } else {
        oss << "null";
    }
    oss << ")";
    return oss.str();
}

std::ostream& operator<<(std::ostream& os, const AttackableTile& attackableTile) {
    return os << attackableTile.toString();
}

} // namespace unciv::logic::battle
