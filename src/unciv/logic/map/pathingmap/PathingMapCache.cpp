#include "unciv/logic/map/pathingmap/PathingMapCache.hpp"

#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::pathingmap {

namespace {

// Formats an integer matching Java Formatter("%+-4d", value) under Locale.US:
// always prefixed with '+' or '-', left-justified to a minimum width of 4 characters.
std::string formatSignedLeftPadded4(int value) {
    const std::int64_t wide = static_cast<std::int64_t>(value);
    std::string text;
    text.reserve(8);
    text.push_back(wide < 0 ? '-' : '+');
    text += std::to_string(wide < 0 ? -wide : wide);
    if (text.size() < 4U) {
        text.append(4U - text.size(), ' ');
    }
    return text;
}

// Formats a tile cell matching Java Formatter("%2d/%1.1f%s", turns, moveUsed, tag) under Locale.US.
std::string formatTurnMoveCell(std::int32_t turns, float moveUsed, char tag) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setw(2) << turns << '/' << std::fixed << std::setprecision(1) << moveUsed << tag;
    return oss.str();
}

} // namespace

// --- ParentTileAndTotalMovement ---

std::string ParentTileAndTotalMovement::toString() const {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << "ParentTileAndTotalMovement(tile="
        << (tile != nullptr ? tile->toString() : std::string("null"))
        << ", parentTile="
        << (parentTile != nullptr ? parentTile->toString() : std::string("null"))
        << ", totalMovement=" << totalMovement << ')';
    return oss.str();
}

std::ostream& operator<<(std::ostream& os, const ParentTileAndTotalMovement& entry) {
    return os << entry.toString();
}

// --- PathsToTilesWithinTurn ---

bool PathsToTilesWithinTurn::containsKey(const tile::Tile* tile) const {
    return contains(const_cast<tile::Tile*>(tile));
}

std::vector<tile::Tile*> PathsToTilesWithinTurn::getPathToTile(tile::Tile* tile) const {
    if (tile == nullptr || !contains(tile)) {
        const std::string tileDesc = tile != nullptr ? tile->toString() : std::string("null");
        utils::Log::debug("PathsToTilesWithinTurn#getPathToTile does not contain " + tileDesc +
                          ": " + toString());
        throw std::runtime_error("Can't reach " + tileDesc);
    }
    std::vector<tile::Tile*> reversePathList;
    tile::Tile* currentTile = tile;
    while (true) {
        const ParentTileAndTotalMovement* entry = getPtr(currentTile);
        if (entry == nullptr) {
            throw std::runtime_error("Can't reach " + tile->toString());
        }
        if (entry->parentTile == currentTile || entry->parentTile == nullptr) {
            break;
        }
        reversePathList.push_back(currentTile);
        currentTile = entry->parentTile;
    }
    std::reverse(reversePathList.begin(), reversePathList.end());
    return reversePathList;
}

std::string PathsToTilesWithinTurn::toString() const {
    std::string out = "{";
    bool first = true;
    for (const auto& [tilePtr, entry] : *this) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += tilePtr != nullptr ? tilePtr->toString() : std::string("null");
        out += '=';
        out += entry.toString();
    }
    out += '}';
    return out;
}

std::ostream& operator<<(std::ostream& os, const PathsToTilesWithinTurn& paths) {
    return os << paths.toString();
}

// --- PathingMapCacheKey ---

std::string PathingMapCacheKey::toString() const {
    return startingPoint.toString() + "/" + moveRemaining.toString() + "/" + fullMove.toString();
}

std::ostream& operator<<(std::ostream& os, const PathingMapCacheKey& key) {
    return os << key.toString();
}

// --- RouteNodeArray ---

RouteNodeArray::RouteNodeArray(std::size_t count)
    : data_(count > 0U ? std::make_unique<std::atomic<std::int64_t>[]>(count) : nullptr),
      size_(count) {
    fill(0);
}

void RouteNodeArray::fill(std::int64_t value) noexcept {
    for (std::size_t i = 0; i < size_; ++i) {
        data_[i].store(value, std::memory_order_release);
    }
}

// --- PathingMapCache ---

PathingMapCache::PathingMapCache(PathingMapCacheKey keyVal,
                                 utils::BitSet nodesNeedingNeighborsVal,
                                 utils::BitSet addedNeighborNodesVal,
                                 std::shared_ptr<RouteNodeArray> routeNodesVal)
    : key(keyVal),
      nodesNeedingNeighbors(std::move(nodesNeedingNeighborsVal)),
      addedNeighborNodes(std::move(addedNeighborNodesVal)),
      routeNodes(std::move(routeNodesVal)),
      tilesSameTurn() {}

PathingMapCache::PathingMapCache(PathingMapCacheKey keyVal, const TileMap& tileMap)
    : PathingMapCache(
          keyVal,
          utils::BitSet(static_cast<int>(tileMap.tileList.size())),
          utils::BitSet(static_cast<int>(tileMap.tileList.size())),
          std::make_shared<RouteNodeArray>(tileMap.tileList.size())) {}

PathingMapCache::MoveLockGuard PathingMapCache::acquireMoveLocks(const PathingMapCache& other) {
    std::unique_lock<std::mutex> tilesLock(other.tilesSameTurnMutex, std::defer_lock);
    std::unique_lock<std::mutex> bitsLock(other.bitsetsMutex, std::defer_lock);
    std::lock(tilesLock, bitsLock);
    return MoveLockGuard{std::move(tilesLock), std::move(bitsLock)};
}

PathingMapCache::PathingMapCache(PathingMapCache&& other, MoveLockGuard /*locks*/) noexcept
    : key(other.key),
      nodesNeedingNeighbors(std::move(other.nodesNeedingNeighbors)),
      addedNeighborNodes(std::move(other.addedNeighborNodes)),
      routeNodes(std::move(other.routeNodes)),
      tilesSameTurn(std::move(other.tilesSameTurn)) {}

PathingMapCache::PathingMapCache(PathingMapCache&& other) noexcept
    : PathingMapCache(std::move(other), acquireMoveLocks(other)) {}

bool PathingMapCache::hasNodesNeedingNeighbors() const {
    std::lock_guard<std::mutex> lock(bitsetsMutex);
    return !nodesNeedingNeighbors.isEmpty();
}

void PathingMapCache::snapshotBitsets(utils::BitSet& outNodesNeedingNeighbors,
                                      utils::BitSet& outAddedNeighborNodes) const {
    std::lock_guard<std::mutex> lock(bitsetsMutex);
    outNodesNeedingNeighbors = nodesNeedingNeighbors;
    outAddedNeighborNodes = addedNeighborNodes;
}

PathingMapCache PathingMapCache::forkForPathfinding() const {
    std::lock_guard<std::mutex> lock(bitsetsMutex);
    utils::BitSet nodesNeedingNeighborsCopy = nodesNeedingNeighbors;
    utils::BitSet addedNeighborNodesCopy = addedNeighborNodes;
    return PathingMapCache(
        key, std::move(nodesNeedingNeighborsCopy), std::move(addedNeighborNodesCopy), routeNodes);
}

void PathingMapCache::mergePathfindingFork(PathingMapCache& update) {
    if (key != update.key || routeNodes.get() != update.routeNodes.get()) {
        throw std::invalid_argument("Failed requirement: fork key or routeNodes mismatch.");
    }
    // Merge the pathfinder's tilesChecked and tilesToCheck back into the shared PathingMapCache
    // under bitsetsMutex for both thread safety and atomicity.
    std::lock_guard<std::mutex> lock(bitsetsMutex);
    // For each tile that had its neighbors queued by this thread, move it to addedNeighborNodes.
    addedNeighborNodes.orWith(update.addedNeighborNodes);
    nodesNeedingNeighbors.andNot(update.addedNeighborNodes);

    // For tiles that were queued but not yet calculated, add them to nodesNeedingNeighbors.
    // When a tile incurs taking damage, a later tile can replace its data with a less
    // damaging route, which can queue a tile a second time. Skip over tiles already calculated.
    update.nodesNeedingNeighbors.andNot(update.addedNeighborNodes);
    nodesNeedingNeighbors.orWith(update.nodesNeedingNeighbors);
}

void PathingMapCache::clear() {
    {
        std::lock_guard<std::mutex> lock(tilesSameTurnMutex);
        tilesSameTurn.clear();
    }
    {
        std::lock_guard<std::mutex> lock(bitsetsMutex);
        nodesNeedingNeighbors.clear();
        addedNeighborNodes.clear();
        if (routeNodes) {
            routeNodes->fill(0);
        }
    }
}

std::string PathingMapCache::toDebugString(const TileMap& tileMap,
                                           const tile::Tile* destination) const {
    std::vector<const tile::Tile*> routeTiles;
    const std::size_t routeSize = routeNodes ? routeNodes->size() : 0U;
    const std::size_t tileCount = std::min(tileMap.tileList.size(), routeSize);
    for (std::size_t idx = 0; idx < tileCount; ++idx) {
        if (RouteNode(routeNodes->load(idx)).initialized()) {
            if (const tile::Tile* tilePtr = tileMap.tileList[idx].get()) {
                routeTiles.push_back(tilePtr);
            }
        }
    }
    if (routeTiles.empty()) {
        return "{}";
    }

    // First determine which rows and columns need printing.
    const int height = -tileMap.bottomY * 2;
    const int width = static_cast<int>(tileMap.tileMatrix.size());
    utils::BitSet xs(std::max(0, width));
    utils::BitSet ys(std::max(0, height));
    for (const tile::Tile* tilePtr : routeTiles) {
        xs.set(tilePtr->position.x - tileMap.leftX);
        // Invert the ys to easily iterate from positive to negative.
        ys.set(height - tilePtr->position.y + tileMap.bottomY);
    }

    std::string out = "\n";
    // Format the column headers.
    out += "       ";
    xs.forEachSetBit([&](int xIndex) {
        const int x = xIndex + tileMap.leftX;
        out += ' ';
        out += formatSignedLeftPadded4(x);
        out += "  ";
    });
    out += '\n';

    // For each row.
    ys.forEachSetBit([&](int yIndex) {
        // Print row header.
        const int y = -yIndex + height + tileMap.bottomY;
        out += "  ";
        out += formatSignedLeftPadded4(y);
        out += ' ';
        // Display each cell for the row.
        xs.forEachSetBit([&](int xIndex) {
            const int x = xIndex + tileMap.leftX;
            const tile::Tile* tile = tileMap.getOrNull(x, y);
            appendDebugFormattedNode(out, tile, destination);
        });
        out += '\n';
    });

    return out;
}

void PathingMapCache::appendDebugFormattedNode(std::string& out,
                                               const tile::Tile* tile,
                                               const tile::Tile* destination) const {
    if (tile == nullptr) { // out of map bounds
        out += "       ";
        return;
    }
    const std::size_t idx = static_cast<std::size_t>(tile->zeroBasedIndex);
    const RouteNode node(
        (routeNodes && idx < routeNodes->size()) ? routeNodes->load(idx) : std::int64_t{0});
    if (!node.initialized()) { // pathing has not explored this tile yet
        out += "  /    ";
        return;
    }

    char tag = ' ';
    if (node.turns() == 0 && node.moveUsedThisTurn() == FixedPointMovement::FPM_ZERO) {
        tag = 'S';
    } else if (tile == destination) {
        tag = 'D';
    } else if (!node.canStopOn()) {
        tag = '*';
    }

    if (node.turns() == std::numeric_limits<std::int32_t>::max()) { // cannot move to this tile
        out += " -/---";
        out += tag;
    } else { // we've found a minimum path to this tile
        out += formatTurnMoveCell(node.turns(), node.moveUsedThisTurn().toFloat(), tag);
    }
}

std::string PathingMapCache::toString() const {
    int needingCount = 0;
    int addedCount = 0;
    {
        std::lock_guard<std::mutex> lock(bitsetsMutex);
        needingCount = nodesNeedingNeighbors.cardinality();
        addedCount = addedNeighborNodes.cardinality();
    }
    std::size_t sameTurnSize = 0U;
    {
        std::lock_guard<std::mutex> lock(tilesSameTurnMutex);
        sameTurnSize = tilesSameTurn.size();
    }
    const std::size_t routeNodesSize = routeNodes ? routeNodes->size() : 0U;
    return "PathingMapCache[key=" + key.toString() +
           " nodesNeedingNeighbors=" + std::to_string(needingCount) +
           " addedNeighborNodes=" + std::to_string(addedCount) +
           " routeNodes=" + std::to_string(routeNodesSize) +
           " tilesSameTurn=" + std::to_string(sameTurnSize) + "]";
}

std::ostream& operator<<(std::ostream& os, const PathingMapCache& cache) {
    return os << cache.toString();
}

} // namespace unciv::logic::map::pathingmap
