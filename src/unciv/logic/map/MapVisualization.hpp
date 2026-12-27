#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"

#include <functional>
#include <memory>
#include <type_traits>
#include <vector>

namespace unciv::logic::map {

/**
 * Helper class for making decisions about abstract information displayed on the world map
 * (or fair to use in AI) that has no direct influence on save state, rules, or gameplay.
 *
 * Mirrors com.unciv.logic.map.MapVisualization 1:1.
 */
class MapVisualization {
public:
    /**
     * Runtime callbacks decoupling MapVisualization from complete GameInfo, Civilization,
     * TileMap, and MapUnit definitions.
     */
    struct RuntimeHooks {
        /** Mirrors unit.civ. */
        std::function<const civilization::Civilization*(const mapunit::MapUnit& unit)> getUnitCiv;

        /** Mirrors unit.movementMemories.map { it.position }. */
        std::function<std::vector<HexCoord>(const mapunit::MapUnit& unit)>
            getUnitMovementMemoryPositions;

        /** Mirrors unit.getTile().position. */
        std::function<HexCoord(const mapunit::MapUnit& unit)> getUnitTilePosition;

        /** Mirrors unit.isVisibleTo(viewingCiv). */
        std::function<bool(const mapunit::MapUnit& unit,
                           const civilization::Civilization& viewingCiv)>
            isUnitVisibleTo;

        /** Mirrors gameInfo.tileMap[position] in viewingCiv.viewableTiles. */
        std::function<bool(const GameInfo& gameInfo,
                           const civilization::Civilization& viewingCiv,
                           const HexCoord& position)>
            isTileViewable;

        /** Optional override for civilization equality (defaults to pointer identity &a == &b). */
        std::function<bool(const civilization::Civilization& a,
                           const civilization::Civilization& b)>
            areCivilizationsEqual;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    const GameInfo* gameInfo = nullptr;
    const civilization::Civilization* viewingCiv = nullptr;

    MapVisualization(const GameInfo& gameInfoRef,
                     const civilization::Civilization& viewingCivRef) noexcept;
    MapVisualization(const GameInfo* gameInfoPtr,
                     const civilization::Civilization* viewingCivPtr) noexcept;

    MapVisualization(const MapVisualization&) noexcept = default;
    MapVisualization& operator=(const MapVisualization&) noexcept = default;
    MapVisualization(MapVisualization&&) noexcept = default;
    MapVisualization& operator=(MapVisualization&&) noexcept = default;
    ~MapVisualization() = default;

    /**
     * Returns whether a unit's past movements should be visible to the viewing civilization.
     * Past is always visible for own units; for foreign units it is visible if the unit is
     * visible and both its current tile and all previous movement memory tiles are visible.
     */
    bool isUnitPastVisible(const mapunit::MapUnit& unit) const;

    /**
     * Returns whether an attack by attacker from source to target should be visible.
     * Attacks by the viewing civ are always visible; foreign attacks are visible if either
     * the source tile or the target tile is currently viewable.
     */
    bool isAttackVisible(const civilization::Civilization& attacker,
                         const HexCoord& source,
                         const HexCoord& target) const;

    /** Complete-type template equivalent of isUnitPastVisible for direct callers. */
    template <typename GameInfoT, typename CivT, typename UnitT>
    static bool isUnitPastVisibleDirect(const GameInfoT& gi,
                                        const CivT& viewer,
                                        const UnitT& unit) {
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(unit.civ)>>) {
            if (unit.civ == std::addressof(viewer)) {
                return true;
            }
        } else {
            if (std::addressof(unit.civ) == std::addressof(viewer)) {
                return true;
            }
        }
        for (const auto& memory : unit.movementMemories) {
            if (!viewer.viewableTiles.contains(gi.tileMap[memory.position])) {
                return false;
            }
        }
        if (!viewer.viewableTiles.contains(gi.tileMap[unit.getTile().position])) {
            return false;
        }
        return unit.isVisibleTo(viewer);
    }

    /** Complete-type template equivalent of isAttackVisible for direct callers. */
    template <typename GameInfoT, typename CivT>
    static bool isAttackVisibleDirect(const GameInfoT& gi,
                                      const CivT& viewer,
                                      const CivT& attacker,
                                      const HexCoord& source,
                                      const HexCoord& target) {
        return std::addressof(attacker) == std::addressof(viewer) ||
               viewer.viewableTiles.contains(gi.tileMap[source]) ||
               viewer.viewableTiles.contains(gi.tileMap[target]);
    }
};

} // namespace unciv::logic::map
