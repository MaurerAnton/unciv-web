#pragma once

#include "unciv/ForwardDecls.hpp"

namespace unciv::logic::map::mapunit {

/**
 * Handles end-of-turn and start-of-turn processing for a single [MapUnit]:
 * worker improvement progress, fortification counters, healing, religious attrition,
 * citadel and terrain damage, movement memory, sleeping wake-up checks,
 * foreign-territory expulsion, and status-effect duration countdown.
 *
 * Mirrors `com.unciv.logic.map.mapunit.UnitTurnManager` 1:1.
 */
class UnitTurnManager {
public:
    MapUnit& unit;

    explicit UnitTurnManager(MapUnit& unitRef) noexcept : unit(unitRef) {}
    UnitTurnManager(const UnitTurnManager& other) noexcept : unit(other.unit) {}
    UnitTurnManager& operator=(const UnitTurnManager&) = delete;
    UnitTurnManager(UnitTurnManager&& other) noexcept : unit(other.unit) {}
    UnitTurnManager& operator=(UnitTurnManager&&) = delete;
    ~UnitTurnManager() = default;

    /** Runs end-of-turn processing for [unit]. */
    void endTurn();

    /** Runs start-of-turn processing for [unit]. */
    void startTurn();

private:
    void healUnit();
    void doCitadelDamage();
    void doTerrainDamage();
};

} // namespace unciv::logic::map::mapunit
