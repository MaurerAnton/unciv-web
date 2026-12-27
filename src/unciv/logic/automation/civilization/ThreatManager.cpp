#include "unciv/logic/automation/civilization/ThreatManager.hpp"

#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ThreatManager::RuntimeHooks& hooksSlot() {
    static ThreatManager::RuntimeHooks hooks;
    return hooks;
}

ThreatManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

const logic::civilization::Civilization& requireCivView(const view::CivView& civView) {
    const auto hooks = currentHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error("ThreatManager::RuntimeHooks::getCivViewCiv is not registered");
    }
    const auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error("ThreatManager::RuntimeHooks::getCivViewCiv returned null");
    }
    return *civ;
}

map::tile::Tile& requireTileView(const view::TileView& tileView) {
    const auto hooks = currentHooks();
    if (!hooks.getTileViewTile) {
        throw std::logic_error("ThreatManager::RuntimeHooks::getTileViewTile is not registered");
    }
    auto* tile = hooks.getTileViewTile(tileView);
    if (tile == nullptr) {
        throw std::logic_error("ThreatManager::RuntimeHooks::getTileViewTile returned null");
    }
    return *tile;
}

const map::mapunit::MapUnit& requireMapUnitView(const view::MapUnitView& unitView) {
    const auto hooks = currentHooks();
    if (!hooks.getMapUnitViewUnit) {
        throw std::logic_error(
            "ThreatManager::RuntimeHooks::getMapUnitViewUnit is not registered");
    }
    const auto* unit = hooks.getMapUnitViewUnit(unitView);
    if (unit == nullptr) {
        throw std::logic_error("ThreatManager::RuntimeHooks::getMapUnitViewUnit returned null");
    }
    return *unit;
}

bool isUnitVisibleToCiv(const map::mapunit::MapUnit& unit,
                        const logic::civilization::Civilization& civ) {
    return utils::DebugUtils::VISIBLE_MAP || unit.isVisibleTo(civ);
}

} // namespace

// --- RuntimeHooks ---

void ThreatManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

ThreatManager::RuntimeHooks ThreatManager::getRuntimeHooks() {
    return currentHooks();
}

void ThreatManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

// --- Core Algorithms ---

int ThreatManager::getDistanceToClosestEnemyUnit(const logic::civilization::Civilization& civ,
                                                 AutomationCache& cache,
                                                 map::tile::Tile& tile,
                                                 int maxDist,
                                                 bool takeLargerValues) {
    auto cacheIt = cache.distanceToClosestEnemyTiles.find(&tile);
    AutomationCache::ClosestEnemyTileData* tileData =
        (cacheIt != cache.distanceToClosestEnemyTiles.end()) ? &cacheIt->second : nullptr;

    // Needs to be a high value, but not INT_MAX so callers can still add to it (e.g. sorting)
    const int notFoundDistance = takeLargerValues ? 500000 : maxDist;
    int minDistanceToSearch = 1;

    // Look if we can return the cache or if we can reduce our search
    if (tileData != nullptr) {
        auto& tilesWithEnemies = tileData->tilesWithEnemies;
        // Check tiles where we previously found an enemy; if still present it must be the closest
        while (!tilesWithEnemies.empty()) {
            const auto enemyTile = tilesWithEnemies.front();
            if (enemyTile.first != nullptr &&
                doesTileHaveMilitaryEnemy(civ, *enemyTile.first)) {
                return takeLargerValues ? enemyTile.second
                                        : std::min(enemyTile.second, maxDist);
            }
            // This tile is no longer valid
            tilesWithEnemies.erase(tilesWithEnemies.begin());
        }

        if (tileData->distanceSearched > maxDist) {
            // We have already searched past the range we want to search and found no enemies
            return takeLargerValues ? notFoundDistance : maxDist;
        }

        // Only search the tiles that we haven't searched yet
        minDistanceToSearch = std::max(tileData->distanceSearched + 1, 1);
    }

    if (tileData != nullptr && !tileData->tilesWithEnemies.empty()) {
        throw std::logic_error(
            "There must be no elements in tile.data.tilesWithEnemies at this point");
    }

    std::vector<std::pair<map::tile::Tile*, int>> tilesWithEnemyAtDistance;
    // Search for nearby enemies and store the results
    for (int i = minDistanceToSearch; i <= maxDist; ++i) {
        for (map::tile::Tile* searchTile : tile.getTilesAtDistance(i)) {
            if (searchTile == nullptr || !searchTile->isExplored(civ)) {
                continue;
            }
            if (doesTileHaveMilitaryEnemy(civ, *searchTile)) {
                tilesWithEnemyAtDistance.emplace_back(searchTile, i);
            }
        }
        if (!tilesWithEnemyAtDistance.empty()) {
            cache.distanceToClosestEnemyTiles.insert_or_assign(
                &tile, AutomationCache::ClosestEnemyTileData(
                           i, std::move(tilesWithEnemyAtDistance)));
            return i;
        }
    }

    cache.distanceToClosestEnemyTiles.insert_or_assign(
        &tile, AutomationCache::ClosestEnemyTileData(maxDist, {}));
    return notFoundDistance;
}

int ThreatManager::getDistanceToClosestEnemyUnit(const view::CivView& civView,
                                                 AutomationCache& cache,
                                                 const view::TileView& tileView,
                                                 int maxDist,
                                                 bool takeLargerValues) {
    return getDistanceToClosestEnemyUnit(
        requireCivView(civView), cache, requireTileView(tileView), maxDist, takeLargerValues);
}

std::vector<map::tile::Tile*> ThreatManager::getTilesWithEnemyUnitsInDistance(
    const logic::civilization::Civilization& civ,
    AutomationCache& cache,
    map::tile::Tile& tile,
    int maxDist) {
    auto cacheIt = cache.distanceToClosestEnemyTiles.find(&tile);
    AutomationCache::ClosestEnemyTileData* tileData =
        (cacheIt != cache.distanceToClosestEnemyTiles.end()) ? &cacheIt->second : nullptr;

    // The list of tiles that we will return
    std::vector<map::tile::Tile*> tilesWithEnemies;
    // Backing list when not yet present in cache.distanceToClosestEnemyTiles
    std::vector<std::pair<map::tile::Tile*, int>> newlyDiscoveredTiles;
    auto& tileDataTilesWithEnemies =
        (tileData != nullptr) ? tileData->tilesWithEnemies : newlyDiscoveredTiles;

    if (tileData != nullptr) {
        // Add all tiles that we have previously found within range
        for (auto iter = tileDataTilesWithEnemies.begin();
             iter != tileDataTilesWithEnemies.end();) {
            // Check if the next tile is out of our search range; if so stop here
            if (iter->second > maxDist) {
                return tilesWithEnemies;
            }
            // Check if the threat on the tile is still present
            if (iter->first != nullptr && doesTileHaveMilitaryEnemy(civ, *iter->first)) {
                tilesWithEnemies.push_back(iter->first);
                ++iter;
            } else {
                iter = tileDataTilesWithEnemies.erase(iter);
            }
        }
    }

    // We don't need to search for anything more if we have previously searched past maxDist
    if (tileData != nullptr && maxDist <= tileData->distanceSearched) {
        return tilesWithEnemies;
    }

    // Search all tiles that haven't been searched yet up until maxDist
    const int minDistanceToSearch =
        (tileData != nullptr ? std::max(tileData->distanceSearched, 0) : 0) + 1;

    for (int i = minDistanceToSearch; i <= maxDist; ++i) {
        for (map::tile::Tile* searchTile : tile.getTilesAtDistance(i)) {
            if (searchTile == nullptr || !searchTile->isExplored(civ)) {
                continue;
            }
            if (doesTileHaveMilitaryEnemy(civ, *searchTile)) {
                tilesWithEnemies.push_back(searchTile);
                tileDataTilesWithEnemies.emplace_back(searchTile, i);
            }
        }
    }

    if (tileData != nullptr) {
        tileData->distanceSearched = std::max(tileData->distanceSearched, maxDist);
    } else {
        // Cache our results for later
        cache.distanceToClosestEnemyTiles.emplace(
            &tile, AutomationCache::ClosestEnemyTileData(
                       maxDist, std::move(newlyDiscoveredTiles)));
    }
    return tilesWithEnemies;
}

std::vector<map::tile::Tile*> ThreatManager::getTilesWithEnemyUnitsInDistance(
    const view::CivView& civView,
    AutomationCache& cache,
    const view::TileView& tileView,
    int maxDist) {
    return getTilesWithEnemyUnitsInDistance(
        requireCivView(civView), cache, requireTileView(tileView), maxDist);
}

std::vector<map::mapunit::MapUnit*> ThreatManager::getEnemyUnitsOnTiles(
    const logic::civilization::Civilization& civ,
    const std::vector<map::tile::Tile*>& tilesWithEnemyUnitsInDistance) {
    std::vector<map::mapunit::MapUnit*> result;
    for (const map::tile::Tile* enemyTile : tilesWithEnemyUnitsInDistance) {
        if (enemyTile == nullptr) {
            continue;
        }
        for (map::mapunit::MapUnit* unit : enemyTile->getUnits()) {
            if (unit == nullptr || !isUnitVisibleToCiv(*unit, civ)) {
                continue;
            }
            if (unit->isMilitary() && unit->civ != nullptr && civ.isAtWarWith(*unit->civ)) {
                result.push_back(unit);
            }
        }
    }
    return result;
}

std::unordered_set<map::tile::Tile*> ThreatManager::getDangerousTiles(
    AutomationCache& cache,
    const map::mapunit::MapUnit& unit,
    int distance) {
    std::unordered_set<map::tile::Tile*> dangerousTiles;
    if (unit.civ == nullptr || unit.currentTile == nullptr) {
        return dangerousTiles;
    }

    const auto& civ = *unit.civ;
    auto& unitTile = *unit.currentTile;
    const auto tilesWithEnemyUnits =
        getTilesWithEnemyUnitsInDistance(civ, cache, unitTile, distance);
    const auto nearbyEnemyUnits = getEnemyUnitsOnTiles(civ, tilesWithEnemyUnits);

    for (const map::mapunit::MapUnit* enemyUnit : nearbyEnemyUnits) {
        if (enemyUnit == nullptr || enemyUnit->currentTile == nullptr) {
            continue;
        }
        for (map::tile::Tile* tileInRange :
             enemyUnit->currentTile->getTilesInDistance(enemyUnit->getRange())) {
            if (tileInRange != nullptr && tileInRange->isExplored(civ)) {
                dangerousTiles.insert(tileInRange);
            }
        }
    }

    for (const map::tile::Tile* enemyTile : tilesWithEnemyUnits) {
        if (enemyTile == nullptr || !enemyTile->isCityCenter()) {
            continue;
        }
        const auto* enemyCity = enemyTile->getCity();
        if (enemyCity == nullptr || enemyCity->civ == nullptr ||
            !enemyCity->civ->isAtWarWith(civ)) {
            continue;
        }
        for (map::tile::Tile* tileInBombardRange :
             enemyTile->getTilesInDistance(enemyCity->getBombardRange())) {
            if (tileInBombardRange != nullptr && tileInBombardRange->isExplored(civ)) {
                dangerousTiles.insert(tileInBombardRange);
            }
        }
    }

    for (map::tile::Tile* nearbyTile : unitTile.getTilesInDistance(distance)) {
        if (nearbyTile != nullptr && nearbyTile->isExplored(civ) &&
            unit.getDamageFromTerrain(*nearbyTile) > 0) {
            dangerousTiles.insert(nearbyTile);
        }
    }

    return dangerousTiles;
}

std::unordered_set<map::tile::Tile*> ThreatManager::getDangerousTiles(
    AutomationCache& cache,
    const view::MapUnitView& unitView,
    int distance) {
    return getDangerousTiles(cache, requireMapUnitView(unitView), distance);
}

bool ThreatManager::doesTileHaveMilitaryEnemy(const logic::civilization::Civilization& civ,
                                              const map::tile::Tile& tile) {
    if (!tile.isExplored(civ)) {
        return false;
    }
    if (tile.isCityCenter() && tile.getCity() != nullptr && tile.getCity()->civ != nullptr &&
        tile.getCity()->civ->isAtWarWith(civ)) {
        return true;
    }
    if (!tile.isVisible(civ)) {
        return false;
    }
    for (const map::mapunit::MapUnit* unit : tile.getUnits()) {
        if (unit == nullptr || !isUnitVisibleToCiv(*unit, civ)) {
            continue;
        }
        if (unit->isMilitary() && unit->civ != nullptr && unit->civ->isAtWarWith(civ)) {
            return true;
        }
    }
    return false;
}

bool ThreatManager::doesTileHaveMilitaryEnemy(const view::CivView& civView,
                                              const view::TileView& tileView) {
    return doesTileHaveMilitaryEnemy(requireCivView(civView), requireTileView(tileView));
}

std::vector<std::pair<logic::city::City*, logic::city::City*>>
ThreatManager::getNeighboringCitiesOfOtherCivs(const logic::civilization::Civilization& civ) {
    std::vector<std::pair<logic::city::City*, logic::city::City*>> result;
    for (const auto& ourCityPtr : civ.cities) {
        if (ourCityPtr == nullptr) {
            continue;
        }
        for (logic::city::City* neighbor : ourCityPtr->getNeighboringCities()) {
            if (neighbor != nullptr && neighbor->civ != &civ) {
                result.emplace_back(ourCityPtr.get(), neighbor);
            }
        }
    }
    return result;
}

std::vector<std::pair<logic::city::City*, logic::city::City*>>
ThreatManager::getNeighboringCitiesOfOtherCivs(const view::CivView& civView) {
    return getNeighboringCitiesOfOtherCivs(requireCivView(civView));
}

gdx::OrderedSet<logic::civilization::Civilization*> ThreatManager::getNeighboringCivilizations(
    const logic::civilization::Civilization& civ) {
    gdx::OrderedSet<logic::civilization::Civilization*> result;
    for (const auto& ourCityPtr : civ.cities) {
        if (ourCityPtr == nullptr) {
            continue;
        }
        for (logic::city::City* neighbor : ourCityPtr->getNeighboringCities()) {
            if (neighbor != nullptr && neighbor->civ != nullptr && neighbor->civ != &civ &&
                civ.knows(*neighbor->civ)) {
                result.insert(neighbor->civ);
            }
        }
    }
    return result;
}

gdx::OrderedSet<logic::civilization::Civilization*> ThreatManager::getNeighboringCivilizations(
    const view::CivView& civView) {
    return getNeighboringCivilizations(requireCivView(civView));
}

int ThreatManager::getCombinedForceOfWarringCivs(const logic::civilization::Civilization& civ) {
    int totalForce = 0;
    for (const logic::civilization::Civilization* otherCiv : civ.getCivsAtWarWith()) {
        if (otherCiv != nullptr) {
            totalForce += otherCiv->getStatForRanking(logic::civilization::RankingType::Force);
        }
    }
    return totalForce;
}

int ThreatManager::getCombinedForceOfWarringCivs(const view::CivView& civView) {
    return getCombinedForceOfWarringCivs(requireCivView(civView));
}

} // namespace unciv::logic::automation::civilization
