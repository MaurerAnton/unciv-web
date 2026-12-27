#pragma once

#include <concepts>
#include <type_traits>
#include <vector>

namespace unciv::logic::map::tile {

/**
 * Minimal tile graph contract required by generic map algorithms (e.g. `unciv::logic::map::BFS`).
 * Implemented by both `Tile` and its perspective-filtered view `TileView`.
 *
 * Mirrors `interface TileInterface<T : TileInterface<T>>` in
 * `com.unciv.logic.map.tile.TileInterface` 1:1.
 *
 * Uses CRTP so `class Tile : public TileInterface<Tile>` yields `std::vector<Tile*>`
 * from `getNeighbors()` without copying tiles or requiring `T` to be complete at
 * class declaration time.
 */
template <typename T>
class TileInterface {
public:
    using TileType = std::remove_pointer_t<T>;
    using NeighborPointer = std::conditional_t<std::is_pointer_v<T>, T, T*>;

    TileInterface() = default;
    TileInterface(const TileInterface&) = default;
    TileInterface& operator=(const TileInterface&) = default;
    TileInterface(TileInterface&&) noexcept = default;
    TileInterface& operator=(TileInterface&&) noexcept = default;
    virtual ~TileInterface() = default;

    /**
     * Returns all immediate neighboring tiles reachable in one step.
     * Mirrors `@Readonly fun getNeighbors(): Sequence<T>`.
     */
    virtual std::vector<NeighborPointer> getNeighbors() const = 0;
};

/**
 * C++20 concept mirroring Kotlin's recursive bound `T : TileInterface<T>`.
 */
template <typename T>
concept IsTileInterface =
    std::derived_from<std::remove_cv_t<T>, TileInterface<std::remove_cv_t<T>>>;

} // namespace unciv::logic::map::tile
