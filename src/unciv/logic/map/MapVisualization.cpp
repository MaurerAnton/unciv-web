#include "unciv/logic/map/MapVisualization.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& mapVisHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapVisualization::RuntimeHooks& mapVisHooksSlot() {
    static MapVisualization::RuntimeHooks hooks;
    return hooks;
}

MapVisualization::RuntimeHooks currentMapVisHooks() {
    std::lock_guard<std::mutex> lock(mapVisHooksMutex());
    return mapVisHooksSlot();
}

bool areCivsEqual(const MapVisualization::RuntimeHooks& hooks,
                  const civilization::Civilization& a,
                  const civilization::Civilization& b) {
    if (hooks.areCivilizationsEqual) {
        return hooks.areCivilizationsEqual(a, b);
    }
    return std::addressof(a) == std::addressof(b);
}

} // namespace

void MapVisualization::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapVisHooksMutex());
    mapVisHooksSlot() = std::move(hooks);
}

MapVisualization::RuntimeHooks MapVisualization::getRuntimeHooks() {
    return currentMapVisHooks();
}

void MapVisualization::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapVisHooksMutex());
    mapVisHooksSlot() = RuntimeHooks{};
}

MapVisualization::MapVisualization(const GameInfo& gameInfoRef,
                                   const civilization::Civilization& viewingCivRef) noexcept
    : gameInfo(std::addressof(gameInfoRef)),
      viewingCiv(std::addressof(viewingCivRef)) {}

MapVisualization::MapVisualization(const GameInfo* gameInfoPtr,
                                   const civilization::Civilization* viewingCivPtr) noexcept
    : gameInfo(gameInfoPtr), viewingCiv(viewingCivPtr) {}

bool MapVisualization::isUnitPastVisible(const mapunit::MapUnit& unit) const {
    if (gameInfo == nullptr || viewingCiv == nullptr) {
        throw std::runtime_error(
            "MapVisualization::isUnitPastVisible requires non-null gameInfo and viewingCiv");
    }

    const RuntimeHooks hooks = currentMapVisHooks();
    if (!hooks.getUnitCiv || !hooks.getUnitMovementMemoryPositions || !hooks.getUnitTilePosition ||
        !hooks.isUnitVisibleTo || !hooks.isTileViewable) {
        throw std::runtime_error(
            "MapVisualization::isUnitPastVisible requires MapVisualization::RuntimeHooks to be registered");
    }

    // Past should always be visible for own units.
    const civilization::Civilization* unitCiv = hooks.getUnitCiv(unit);
    if (unitCiv != nullptr && areCivsEqual(hooks, *unitCiv, *viewingCiv)) {
        return true;
    }

    // Past should be visible for foreign units if the unit is visible and both
    // its current tile and all previous movement memory tiles are visible.
    const std::vector<HexCoord> memoryPositions = hooks.getUnitMovementMemoryPositions(unit);
    for (const HexCoord& pos : memoryPositions) {
        if (!hooks.isTileViewable(*gameInfo, *viewingCiv, pos)) {
            return false;
        }
    }

    const HexCoord currentTilePos = hooks.getUnitTilePosition(unit);
    if (!hooks.isTileViewable(*gameInfo, *viewingCiv, currentTilePos)) {
        return false;
    }

    return hooks.isUnitVisibleTo(unit, *viewingCiv);
}

bool MapVisualization::isAttackVisible(const civilization::Civilization& attacker,
                                       const HexCoord& source,
                                       const HexCoord& target) const {
    if (gameInfo == nullptr || viewingCiv == nullptr) {
        throw std::runtime_error(
            "MapVisualization::isAttackVisible requires non-null gameInfo and viewingCiv");
    }

    const RuntimeHooks hooks = currentMapVisHooks();
    // Attacks by the player civ should always be visible.
    if (areCivsEqual(hooks, attacker, *viewingCiv)) {
        return true;
    }

    if (!hooks.isTileViewable) {
        throw std::runtime_error(
            "MapVisualization::isAttackVisible requires RuntimeHooks::isTileViewable to be registered");
    }

    // Attacks by foreign civs should be visible if either the source tile or
    // the targeted tile is visible (e.g. bombers coming out of the Fog of War).
    return hooks.isTileViewable(*gameInfo, *viewingCiv, source) ||
           hooks.isTileViewable(*gameInfo, *viewingCiv, target);
}

} // namespace unciv::logic::map
