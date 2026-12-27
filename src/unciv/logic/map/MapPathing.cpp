#include "unciv/logic/map/MapPathing.hpp"

#include "unciv/logic/map/AStar.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& mapPathingHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapPathing::RuntimeHooks& mapPathingHooksSlot() {
    static MapPathing::RuntimeHooks hooks;
    return hooks;
}

MapPathing::RuntimeHooks currentMapPathingHooks() {
    std::lock_guard<std::mutex> lock(mapPathingHooksMutex());
    return mapPathingHooksSlot();
}

template <typename TileT>
const models::ruleset::Ruleset* tileGetRuleset(const TileT& tile) {
    if constexpr (requires { tile.ruleset; }) {
        using FieldT = std::remove_cvref_t<decltype(tile.ruleset)>;
        if constexpr (std::is_pointer_v<FieldT>) {
            return tile.ruleset;
        } else {
            return &tile.ruleset;
        }
    } else if constexpr (requires { tile.getRuleset(); }) {
        const auto& r = tile.getRuleset();
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(r)>>) {
            return r;
        } else {
            return &r;
        }
    } else {
        return nullptr;
    }
}

template <typename TileT>
bool tileIsWater(const TileT& tile) {
    if constexpr (requires { { tile.isWater() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater());
    } else if constexpr (requires { { tile.isWater } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater);
    } else if constexpr (requires { tile.getBaseTerrain(); }) {
        const auto& bt = tile.getBaseTerrain();
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(bt)>>) {
            return bt != nullptr && bt->type == models::ruleset::tile::TerrainType::Water;
        } else {
            return bt.type == models::ruleset::tile::TerrainType::Water;
        }
    } else {
        return false;
    }
}

template <typename TileT>
bool tileIsImpassible(const TileT& tile) {
    if constexpr (requires { { tile.isImpassible() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isImpassible());
    } else if constexpr (requires { { tile.isImpassable() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isImpassable());
    } else {
        return false;
    }
}

template <typename TileT>
bool tileHasRoadConnection(const TileT& tile,
                           const civilization::Civilization& civ,
                           bool mustBeUnpillaged,
                           const MapPathing::RuntimeHooks& hooks) {
    if (hooks.hasRoadConnection) {
        return hooks.hasRoadConnection(tile, civ, mustBeUnpillaged);
    }
    if constexpr (requires { { tile.hasRoadConnection(civ, mustBeUnpillaged) } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.hasRoadConnection(civ, mustBeUnpillaged));
    } else if constexpr (requires { tile.roadStatus; }) {
        if (!mustBeUnpillaged) {
            return tile.roadStatus == tile::RoadStatus::Road;
        }
        if constexpr (requires { tile.roadIsPillaged; }) {
            return tile.roadStatus == tile::RoadStatus::Road && !tile.roadIsPillaged;
        }
        return tile.roadStatus == tile::RoadStatus::Road;
    } else {
        return false;
    }
}

template <typename TileT>
bool tileHasRailroadConnection(const TileT& tile,
                               bool mustBeUnpillaged,
                               const MapPathing::RuntimeHooks& hooks) {
    if (hooks.hasRailroadConnection) {
        return hooks.hasRailroadConnection(tile, mustBeUnpillaged);
    }
    if constexpr (requires { { tile.hasRailroadConnection(mustBeUnpillaged) } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.hasRailroadConnection(mustBeUnpillaged));
    } else if constexpr (requires { tile.roadStatus; }) {
        if (!mustBeUnpillaged) {
            return tile.roadStatus == tile::RoadStatus::Railroad;
        }
        if constexpr (requires { tile.roadIsPillaged; }) {
            return tile.roadStatus == tile::RoadStatus::Railroad && !tile.roadIsPillaged;
        }
        return tile.roadStatus == tile::RoadStatus::Railroad;
    } else {
        return false;
    }
}

template <typename TileT>
bool tileIsExploredByCiv(const TileT& tile,
                         const civilization::Civilization& civ,
                         const MapPathing::RuntimeHooks& hooks) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    if constexpr (requires { { tile.isExplored(civ) } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isExplored(civ));
    } else {
        return true;
    }
}

template <typename TileT>
bool tileCanCivPassThrough(const TileT& tile,
                           const civilization::Civilization& civ,
                           const MapPathing::RuntimeHooks& hooks) {
    if (hooks.canCivPassThrough) {
        return hooks.canCivPassThrough(tile, civ);
    }
    if constexpr (requires { { tile.canCivPassThrough(civ) } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.canCivPassThrough(civ));
    } else {
        return true;
    }
}

template <typename TileT>
bool tileCanBuildImprovement(const TileT& tile,
                             const models::ruleset::tile::TileImprovement& improvement,
                             const models::ruleset::unique::GameContext& state,
                             const MapPathing::RuntimeHooks& hooks) {
    if (hooks.canBuildImprovement) {
        return hooks.canBuildImprovement(tile, improvement, state);
    }
    const auto resHooks = models::ruleset::tile::TileResource::getRuntimeHooks();
    if (resHooks.canTileBuildImprovement) {
        return resHooks.canTileBuildImprovement(tile, improvement, state);
    }
    if constexpr (requires {
                      { tile.improvementFunctions.canBuildImprovement(improvement, state) }
                          -> std::convertible_to<bool>;
                  }) {
        return static_cast<bool>(tile.improvementFunctions.canBuildImprovement(improvement, state));
    } else {
        return false;
    }
}

template <typename TileT>
int tileAerialDistance(const TileT& from, const TileT& to) {
    if constexpr (requires { { from.aerialDistanceTo(to) } -> std::convertible_to<int>; }) {
        return static_cast<int>(from.aerialDistanceTo(to));
    } else {
        const HexCoord& posA = from.position;
        const HexCoord& posB = to.position;
        const int xDelta = posA.x - posB.x;
        const int yDelta = posA.y - posB.y;
        const int distance =
            std::max({std::abs(xDelta), std::abs(yDelta), std::abs(xDelta - yDelta)});
        if constexpr (requires { from.tileMap; }) {
            const TileMap* mapPtr = nullptr;
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(from.tileMap)>>) {
                mapPtr = from.tileMap;
            } else {
                mapPtr = &from.tileMap;
            }
            if (mapPtr != nullptr && mapPtr->mapParameters.worldWrap &&
                distance > mapPtr->width / 2) {
                const HexCoord unwrappedB = mapPtr->getUnwrappedPosition(posB);
                const int xDeltaW = posA.x - unwrappedB.x;
                const int yDeltaW = posA.y - unwrappedB.y;
                const int wrappedDistance =
                    std::max({std::abs(xDeltaW), std::abs(yDeltaW), std::abs(xDeltaW - yDeltaW)});
                return std::min(distance, wrappedDistance);
            }
        }
        return distance;
    }
}

models::ruleset::unique::GameContext resolveCivState(const civilization::Civilization& civ,
                                                     const MapPathing::RuntimeHooks& hooks) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    return models::ruleset::unique::GameContext(
        const_cast<civilization::Civilization*>(&civ));
}

} // namespace

void MapPathing::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapPathingHooksMutex());
    mapPathingHooksSlot() = std::move(hooks);
}

MapPathing::RuntimeHooks MapPathing::getRuntimeHooks() {
    return currentMapPathingHooks();
}

void MapPathing::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapPathingHooksMutex());
    mapPathingHooksSlot() = RuntimeHooks{};
}

float MapPathing::roadPreferredMovementCost(const civilization::Civilization& civ,
                                            const tile::Tile& from,
                                            const tile::Tile& to) {
    (void)from;
    const RuntimeHooks hooks = currentMapPathingHooks();
    // hasRoadConnection accounts for civs that treat jungle/forest as roads.
    // Ignore road over river penalties.
    if (tileHasRoadConnection(to, civ, false, hooks) ||
        tileHasRailroadConnection(to, false, hooks)) {
        return 0.5f;
    }
    return 1.0f;
}

bool MapPathing::isValidRoadPathTile(const civilization::Civilization& civ,
                                     const tile::Tile& tile) {
    const RuntimeHooks hooks = currentMapPathingHooks();
    const models::ruleset::Ruleset* rulesetPtr = tileGetRuleset(tile);
    const models::ruleset::tile::TileImprovement* roadImprovement =
        rulesetPtr != nullptr ? rulesetPtr->roadImprovement() : nullptr;
    const models::ruleset::tile::TileImprovement* railRoadImprovement =
        rulesetPtr != nullptr ? rulesetPtr->railroadImprovement() : nullptr;

    if (tileIsWater(tile)) return false;
    if (tileIsImpassible(tile)) return false;
    if (!tileIsExploredByCiv(tile, civ, hooks)) return false;
    if (!tileCanCivPassThrough(tile, civ, hooks)) return false;

    if (tileHasRoadConnection(tile, civ, false, hooks) ||
        tileHasRailroadConnection(tile, false, hooks)) {
        return true;
    }

    const models::ruleset::unique::GameContext civState = resolveCivState(civ, hooks);
    if (roadImprovement != nullptr &&
        tileCanBuildImprovement(tile, *roadImprovement, civState, hooks)) {
        return true;
    }
    if (railRoadImprovement != nullptr &&
        tileCanBuildImprovement(tile, *railRoadImprovement, civState, hooks)) {
        return true;
    }
    return false;
}

std::optional<std::vector<tile::Tile*>> MapPathing::getRoadPath(
    const civilization::Civilization& civ,
    tile::Tile& startTile,
    tile::Tile& endTile) {
    return getConnection(
        civ,
        startTile,
        endTile,
        [](const civilization::Civilization& c, const tile::Tile& t) {
            return isValidRoadPathTile(c, t);
        },
        [](const civilization::Civilization& c, const tile::Tile& f, const tile::Tile& t) {
            return roadPreferredMovementCost(c, f, t);
        },
        [](const civilization::Civilization&, const tile::Tile&, const tile::Tile&) {
            return 0.0f;
        });
}

std::optional<std::vector<tile::Tile*>> MapPathing::getPath(
    const mapunit::MapUnit& unit,
    tile::Tile& startTile,
    tile::Tile& endTile,
    const std::function<bool(const mapunit::MapUnit&, const tile::Tile&)>& predicate,
    const std::function<float(const mapunit::MapUnit&, const tile::Tile&, const tile::Tile&)>& cost,
    const std::function<float(const mapunit::MapUnit&, const tile::Tile&, const tile::Tile&)>&
        heuristic) {
    AStar astar(
        &startTile,
        [&](tile::Tile* tile) -> bool {
            return tile != nullptr && (!predicate || predicate(unit, *tile));
        },
        [&](tile::Tile* from, tile::Tile* to) -> float {
            return (from != nullptr && to != nullptr && cost) ? cost(unit, *from, *to) : 1.0f;
        },
        [&](tile::Tile* from, tile::Tile* to) -> float {
            return (from != nullptr && to != nullptr && heuristic) ? heuristic(unit, *from, *to)
                                                                   : 0.0f;
        });

    while (true) {
        if (astar.hasEnded()) {
            // We failed to find a path
            unciv::utils::Log::debug("getPath failed at AStar search size " +
                                     std::to_string(astar.size()));
            return std::nullopt;
        }
        if (!astar.hasReachedTile(&endTile)) {
            astar.nextStep();
            continue;
        }
        // Found a path.
        std::vector<tile::Tile*> path = astar.getPathTo(&endTile);
        std::reverse(path.begin(), path.end());
        return path;
    }
}

float MapPathing::defaultConnectionCost(const civilization::Civilization&,
                                        const tile::Tile&,
                                        const tile::Tile&) noexcept {
    return 1.0f;
}

float MapPathing::defaultConnectionHeuristic(const civilization::Civilization&,
                                             const tile::Tile& from,
                                             const tile::Tile& to) {
    return static_cast<float>(tileAerialDistance(from, to));
}

std::optional<std::vector<tile::Tile*>> MapPathing::getConnection(
    const civilization::Civilization& civ,
    tile::Tile& startTile,
    tile::Tile& endTile,
    const std::function<bool(const civilization::Civilization&, const tile::Tile&)>& predicate,
    const std::function<float(const civilization::Civilization&,
                              const tile::Tile&,
                              const tile::Tile&)>& cost,
    const std::function<float(const civilization::Civilization&,
                              const tile::Tile&,
                              const tile::Tile&)>& heuristic) {
    AStar astar(
        &startTile,
        [&](tile::Tile* tile) -> bool {
            return tile != nullptr && (!predicate || predicate(civ, *tile));
        },
        [&](tile::Tile* from, tile::Tile* to) -> float {
            if (from == nullptr || to == nullptr) return 1.0f;
            return cost ? cost(civ, *from, *to) : defaultConnectionCost(civ, *from, *to);
        },
        [&](tile::Tile* from, tile::Tile* to) -> float {
            if (from == nullptr || to == nullptr) return 0.0f;
            return heuristic ? heuristic(civ, *from, *to)
                             : defaultConnectionHeuristic(civ, *from, *to);
        });

    while (true) {
        if (astar.hasEnded()) {
            // We failed to find a path
            unciv::utils::Log::debug("getConnection failed at AStar search size " +
                                     std::to_string(astar.size()));
            return std::nullopt;
        }
        if (!astar.hasReachedTile(&endTile)) {
            astar.nextStep();
            continue;
        }
        // Found a path.
        std::vector<tile::Tile*> path = astar.getPathTo(&endTile);
        std::reverse(path.begin(), path.end());
        return path;
    }
}

} // namespace unciv::logic::map
