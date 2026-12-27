#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"

#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MinorCivPlacer.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/RegionStartFinder.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/StartNormalizer.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

constexpr std::string_view kConstFreshWater = "Fresh water";

std::mutex& mapRegionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapRegions::RuntimeHooks& mapRegionsHooksSlot() {
    static MapRegions::RuntimeHooks hooks;
    return hooks;
}

MapRegions::RuntimeHooks currentMapRegionsHooks() {
    std::lock_guard<std::mutex> lock(mapRegionsHooksMutex());
    return mapRegionsHooksSlot();
}

void ensureMapRegionsRuntimeHooksRegistered() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { MapRegions::registerRuntimeHooks(); });
}

std::string resolveCivId(const civilization::Civilization& civ) {
    const auto hooks = currentMapRegionsHooks();
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto minorHooks = MinorCivPlacer::getRuntimeHooks();
    if (minorHooks.getCivId) {
        return minorHooks.getCivId(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.getCivId) {
        return tileMapHooks.getCivId(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    throw std::runtime_error(
        "MapRegions requires RuntimeHooks::getCivId (or MinorCivPlacer/Tile/TileMap/GameContext hook) to be registered");
}

std::string resolveCivName(const civilization::Civilization& civ) {
    const auto hooks = currentMapRegionsHooks();
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    const auto minorHooks = MinorCivPlacer::getRuntimeHooks();
    if (minorHooks.getCivName) {
        return minorHooks.getCivName(civ);
    }
    return resolveCivId(civ);
}

models::ruleset::unique::GameContext resolveCivState(const civilization::Civilization& civ) {
    const auto hooks = currentMapRegionsHooks();
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto minorHooks = MinorCivPlacer::getRuntimeHooks();
    if (minorHooks.getCivState) {
        return minorHooks.getCivState(civ);
    }
    return models::ruleset::unique::GameContext(const_cast<civilization::Civilization*>(&civ));
}

models::ruleset::unique::GameContext resolveCivGameContextForStartBias(
    const civilization::Civilization& civ) {
    const auto hooks = currentMapRegionsHooks();
    if (hooks.getCivGameContextForStartBias) {
        return hooks.getCivGameContextForStartBias(civ);
    }
    const auto minorHooks = MinorCivPlacer::getRuntimeHooks();
    if (minorHooks.getCivGameContextForStartBias) {
        return minorHooks.getCivGameContextForStartBias(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        if (GameInfo* gi = ctxHooks.getCivGameInfo(&civ)) {
            models::ruleset::unique::GameContext::Params params{};
            params.gameInfo = gi;
            return models::ruleset::unique::GameContext(params);
        }
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        if (GameInfo* gi = tileHooks.getCivGameInfo(civ)) {
            models::ruleset::unique::GameContext::Params params{};
            params.gameInfo = gi;
            return models::ruleset::unique::GameContext(params);
        }
    }
    return models::ruleset::unique::GameContext::ignoreConditionalsContext();
}

int parseIntParam(std::string_view param) {
    const auto parsed = gdx::str::toIntOrNull(param);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Expected integer unique parameter, got: " + std::string(param));
    }
    return *parsed;
}

void removeRegionFromList(std::vector<Region*>& list, const Region* target) {
    const auto it = std::find(list.begin(), list.end(), target);
    if (it != list.end()) {
        list.erase(it);
    }
}

template <typename Pred>
Region* pickCoastalCandidate(const std::vector<Region*>& unpickedRegions, Pred&& pred) {
    Region* best = nullptr;
    int bestCoastalCount = 0;
    for (Region* region : unpickedRegions) {
        if (region == nullptr || !pred(*region)) {
            continue;
        }
        const int coastalCount = region->terrainCounts.getOrDefault("Coastal", 0);
        if (best == nullptr || coastalCount > bestCoastalCount) {
            best = region;
            bestCoastalCount = coastalCount;
        }
    }
    return best;
}

} // namespace

// --- TileDataMap ---

TileDataMap::TileDataMap(int sizeVal) {
    if (sizeVal < 0) {
        throw std::invalid_argument("TileDataMap size must be non-negative");
    }
    data_.resize(static_cast<std::size_t>(sizeVal));
}

MapGenTileData* TileDataMap::get(const tile::Tile& tile) {
    if (tile.zeroBasedIndex < 0 ||
        static_cast<std::size_t>(tile.zeroBasedIndex) >= data_.size()) {
        throw std::out_of_range("TileDataMap index out of range");
    }
    auto& slot = data_[static_cast<std::size_t>(tile.zeroBasedIndex)];
    return slot.has_value() ? &(*slot) : nullptr;
}

const MapGenTileData* TileDataMap::get(const tile::Tile& tile) const {
    if (tile.zeroBasedIndex < 0 ||
        static_cast<std::size_t>(tile.zeroBasedIndex) >= data_.size()) {
        throw std::out_of_range("TileDataMap index out of range");
    }
    const auto& slot = data_[static_cast<std::size_t>(tile.zeroBasedIndex)];
    return slot.has_value() ? &(*slot) : nullptr;
}

MapGenTileData* TileDataMap::get(const tile::Tile* tile) {
    if (tile == nullptr) {
        throw std::invalid_argument("TileDataMap::get called with null Tile");
    }
    return get(*tile);
}

const MapGenTileData* TileDataMap::get(const tile::Tile* tile) const {
    if (tile == nullptr) {
        throw std::invalid_argument("TileDataMap::get called with null Tile");
    }
    return get(*tile);
}

void TileDataMap::set(const tile::Tile& tile, MapGenTileData value) {
    if (tile.zeroBasedIndex < 0 ||
        static_cast<std::size_t>(tile.zeroBasedIndex) >= data_.size()) {
        throw std::out_of_range("TileDataMap index out of range");
    }
    data_[static_cast<std::size_t>(tile.zeroBasedIndex)] = std::move(value);
}

void TileDataMap::set(const tile::Tile* tile, MapGenTileData value) {
    if (tile == nullptr) {
        throw std::invalid_argument("TileDataMap::set called with null Tile");
    }
    set(*tile, std::move(value));
}

void TileDataMap::placeImpact(ImpactType type, const tile::Tile& tile, int radius) {
    // Epicenter
    MapGenTileData* centerData = get(tile);
    if (centerData == nullptr) {
        throw std::runtime_error("TileDataMap::placeImpact called for tile without MapGenTileData");
    }
    centerData->impacts[type] = 99;
    if (radius <= 0) {
        return;
    }

    for (int ring = 1; ring <= radius; ++ring) {
        const int ringValue = radius - ring + 1;
        tile.forEachTileAtDistance(ring, [&](tile::Tile& outerTile) {
            MapGenTileData* outerData = get(outerTile);
            if (outerData == nullptr) {
                throw std::runtime_error(
                    "TileDataMap::placeImpact encountered tile without MapGenTileData");
            }
            const auto it = outerData->impacts.find(type);
            if (it != outerData->impacts.end()) {
                it->second = std::min(50, std::max(ringValue, it->second) + 2);
            } else {
                outerData->impacts[type] = ringValue;
            }
        });
    }
}

void TileDataMap::placeImpact(ImpactType type, const tile::Tile* tile, int radius) {
    if (tile == nullptr) {
        throw std::invalid_argument("TileDataMap::placeImpact called with null Tile");
    }
    placeImpact(type, *tile, radius);
}

// --- MapRegions companion constants ---

const std::unordered_map<int, int>& MapRegions::minimumFoodForRing() {
    static const std::unordered_map<int, int> kMap = {{1, 1}, {2, 4}, {3, 4}};
    return kMap;
}

const std::unordered_map<int, int>& MapRegions::minimumProdForRing() {
    static const std::unordered_map<int, int> kMap = {{1, 0}, {2, 0}, {3, 2}};
    return kMap;
}

const std::unordered_map<int, int>& MapRegions::minimumGoodForRing() {
    static const std::unordered_map<int, int> kMap = {{1, 3}, {2, 6}, {3, 8}};
    return kMap;
}

const std::vector<int>& MapRegions::firstRingFoodScores() {
    static const std::vector<int> kScores = {0, 8, 14, 19, 22, 24, 25};
    return kScores;
}

const std::vector<int>& MapRegions::firstRingProdScores() {
    static const std::vector<int> kScores = {0, 10, 16, 20, 20, 12, 0};
    return kScores;
}

const std::vector<int>& MapRegions::secondRingFoodScores() {
    static const std::vector<int> kScores = {0, 2, 5, 10, 20, 25, 28, 30, 32, 34, 35};
    return kScores;
}

const std::vector<int>& MapRegions::secondRingProdScores() {
    static const std::vector<int> kScores = {0, 10, 20, 25, 30, 35};
    return kScores;
}

const gdx::OrderedMap<int, int>& MapRegions::closeStartPenaltyForRing() {
    static const gdx::OrderedMap<int, int> kPenalties = {
        {0, 99}, {1, 97}, {2, 95},
        {3, 92}, {4, 89}, {5, 69},
        {6, 57}, {7, 24}, {8, 20},
        {9, 16}, {10, 12}, {11, 8},
        {12, 6}, {13, 4} // at 14, both of us can settle a min distance expand without competing for tiles
    };
    return kPenalties;
}

const gdx::OrderedMap<int, std::vector<float>>& MapRegions::randomLuxuryRatios() {
    static const gdx::OrderedMap<int, std::vector<float>> kRatios = {
        {1, {1.0f}},
        {2, {0.55f, 0.45f}},
        {3, {0.40f, 0.33f, 0.27f}},
        {4, {0.35f, 0.25f, 0.25f, 0.15f}},
        {5, {0.25f, 0.25f, 0.20f, 0.15f, 0.15f}},
        {6, {0.20f, 0.20f, 0.20f, 0.15f, 0.15f, 0.10f}},
        {7, {0.20f, 0.20f, 0.15f, 0.15f, 0.10f, 0.10f, 0.10f}},
        {8, {0.20f, 0.15f, 0.15f, 0.10f, 0.10f, 0.10f, 0.10f, 0.10f}}
    };
    return kRatios;
}

// --- MapRegions lifecycle & hook management ---

MapRegions::MapRegions(const models::ruleset::Ruleset& rulesetRef) : ruleset(rulesetRef) {
    ensureMapRegionsRuntimeHooksRegistered();
}

void MapRegions::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapRegionsHooksMutex());
    mapRegionsHooksSlot() = std::move(hooks);
}

MapRegions::RuntimeHooks MapRegions::getRuntimeHooks() {
    return currentMapRegionsHooks();
}

void MapRegions::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapRegionsHooksMutex());
    mapRegionsHooksSlot() = RuntimeHooks{};
}

void MapRegions::registerRuntimeHooks() {
    Region::registerRuntimeHooks();
}

std::vector<Region*> MapRegions::getRegionPointers() const {
    std::vector<Region*> ptrs;
    ptrs.reserve(regions_.size());
    for (const auto& reg : regions_) {
        if (reg != nullptr) {
            ptrs.push_back(reg.get());
        }
    }
    return ptrs;
}

TileDataMap& MapRegions::getTileData() {
    if (!tileData_.has_value()) {
        throw std::logic_error("MapRegions::tileData has not been initialized (call assignRegions first)");
    }
    return *tileData_;
}

const TileDataMap& MapRegions::getTileData() const {
    if (!tileData_.has_value()) {
        throw std::logic_error("MapRegions::tileData has not been initialized (call assignRegions first)");
    }
    return *tileData_;
}

const std::string& MapRegions::biasTypeName(BiasTypes type) {
    static const std::string kCoastal = "Coastal";
    static const std::string kPositive = "Positive";
    static const std::string kNegative = "Negative";
    static const std::string kRandom = "Random";
    static const std::string kPositiveFallback = "PositiveFallback";
    switch (type) {
        case BiasTypes::Coastal:
            return kCoastal;
        case BiasTypes::Positive:
            return kPositive;
        case BiasTypes::Negative:
            return kNegative;
        case BiasTypes::Random:
            return kRandom;
        case BiasTypes::PositiveFallback:
            return kPositiveFallback;
    }
    return kRandom;
}

// --- Region generation & splitting ---

void MapRegions::generateRegions(TileMap& tileMap, int numRegions) {
    if (numRegions <= 0) {
        return; // Don't bother about regions, probably map editor
    }
    if (tileMap.continentSizes.empty()) {
        throw std::runtime_error("No Continents on this map!");
    }

    const float radius =
        (tileMap.mapParameters.shape == MapShape::hexagonal ||
         tileMap.mapParameters.shape == MapShape::flatEarth)
            ? static_cast<float>(tileMap.mapParameters.mapSize.radius)
            : static_cast<float>(std::max(tileMap.mapParameters.mapSize.width / 2,
                                          tileMap.mapParameters.mapSize.height / 2));
    // A huge box including the entire map.
    const gdx::Rectangle mapRect(-radius, -radius, radius * 2.0f + 1.0f, radius * 2.0f + 1.0f);

    // Lots of small islands - just split out the map in rectangles while ignoring Continents
    // 25% is chosen as limit so Four Corners maps don't fall in this category
    if (tileMap.usingArchipelagoRegions()) {
        // Make a huge rectangle covering the entire map
        auto hugeRect = std::make_shared<Region>(tileMap, mapRect, -1); // -1 meaning ignore continent data
        hugeRect->affectedByWorldWrap = false; // Might as well start at the seam
        hugeRect->updateTiles();
        divideRegion(std::move(hugeRect), numRegions);
        return;
    }

    // Continents type - distribute civs according to total fertility, then split as needed
    std::vector<int> continents;
    continents.reserve(tileMap.continentSizes.size());
    for (const auto& [continentId, size] : tileMap.continentSizes) {
        (void)size;
        continents.push_back(continentId);
    }
    std::sort(continents.begin(), continents.end());

    gdx::OrderedMap<int, int> civsAddedToContinent; // Continent ID, civs added
    std::unordered_map<int, int> continentFertility; // Continent ID, total fertility
    // Keep track of the even-q columns each continent is at, to figure out if they wrap
    std::unordered_map<int, std::unordered_set<int>> continentToColumnsItsIn;

    // Calculate continent fertilities and columns
    for (const std::shared_ptr<tile::Tile>& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        const int continent = tilePtr->getContinent();
        if (continent != -1) {
            continentFertility[continent] += getTileFertility(*tilePtr, true);
            continentToColumnsItsIn[continent].insert(tilePtr->getColumn());
        }
    }

    // Assign regions to the best continents, giving half value for region #2 etc
    for (int i = 0; i < numRegions; ++i) {
        int bestContinent = continents.front();
        bool hasBest = false;
        int bestScore = 0;
        for (int continent : continents) {
            const auto fertIt = continentFertility.find(continent);
            const int fert = fertIt != continentFertility.end() ? fertIt->second : 0;
            const int score = fert / (1 + civsAddedToContinent.getOrDefault(continent, 0));
            if (!hasBest || score > bestScore) {
                bestContinent = continent;
                bestScore = score;
                hasBest = true;
            }
        }
        civsAddedToContinent[bestContinent] =
            civsAddedToContinent.getOrDefault(bestContinent, 0) + 1;
    }

    // Split up the continents
    for (const auto& [continent, numCivsOnContinent] : civsAddedToContinent) {
        auto continentRegion = std::make_shared<Region>(tileMap, mapRect, continent);
        const auto& cols = continentToColumnsItsIn.at(continent);

        // Set origin at the rightmost column which does not have a neighbor on the left
        std::optional<int> originCol;
        std::optional<int> minCol;
        for (int col : cols) {
            if (!minCol.has_value() || col < *minCol) {
                minCol = col;
            }
            if (cols.find(col - 1) == cols.end()) {
                if (!originCol.has_value() || col > *originCol) {
                    originCol = col;
                }
            }
        }
        if (!originCol.has_value() || !minCol.has_value()) {
            throw std::runtime_error(
                "MapRegions::generateRegions found continent with no tile columns");
        }
        continentRegion->rect.x = static_cast<float>(*originCol);
        continentRegion->rect.width = static_cast<float>(cols.size());
        if (tileMap.mapParameters.worldWrap) {
            // Check if the continent is wrapping - if the leftmost col is not the one we set origin by
            if (static_cast<float>(*minCol) < continentRegion->rect.x) {
                continentRegion->affectedByWorldWrap = true;
            }
        }
        continentRegion->updateTiles();
        divideRegion(std::move(continentRegion), numCivsOnContinent);
    }
}

void MapRegions::divideRegion(std::shared_ptr<Region> region, int numDivisions) {
    if (numDivisions <= 1) {
        // We're all set, save the region and return
        regions_.push_back(std::move(region));
        return;
    }

    const int firstDivisions = numDivisions / 2; // Since int division rounds down, works for all numbers
    auto [firstRegion, secondRegion] =
        splitRegion(std::move(region), (100 * firstDivisions) / numDivisions);
    divideRegion(std::move(firstRegion), firstDivisions);
    divideRegion(std::move(secondRegion), numDivisions - firstDivisions);
}

std::pair<std::shared_ptr<Region>, std::shared_ptr<Region>> MapRegions::splitRegion(
    std::shared_ptr<Region> regionToSplit,
    int firstPercent) {
    const int targetFertility = (regionToSplit->totalFertility * firstPercent) / 100;

    auto splitOffRegion = std::make_shared<Region>(
        regionToSplit->tileMap, regionToSplit->rect, regionToSplit->continentID);

    const bool widerThanTall = regionToSplit->rect.width > regionToSplit->rect.height;

    int bestSplitPoint = 1; // will be the size of the split-off region
    int closestFertility = 0;
    int cumulativeFertility = 0;

    const int highestPointToTry = widerThanTall
                                      ? static_cast<int>(regionToSplit->rect.width)
                                      : static_cast<int>(regionToSplit->rect.height);
    const int halfwayPoint = highestPointToTry / 2;

    for (int splitPoint = 1; splitPoint <= highestPointToTry; ++splitPoint) {
        const gdx::Rectangle sliceRect =
            widerThanTall
                ? gdx::Rectangle(splitOffRegion->rect.x + static_cast<float>(splitPoint - 1),
                                 splitOffRegion->rect.y,
                                 1.0f,
                                 splitOffRegion->rect.height)
                : gdx::Rectangle(splitOffRegion->rect.x,
                                 splitOffRegion->rect.y + static_cast<float>(splitPoint - 1),
                                 splitOffRegion->rect.width,
                                 1.0f);
        const std::vector<tile::Tile*> nextRect =
            splitOffRegion->tileMap.getTilesInRectangle(sliceRect);

        int sliceFertility = 0;
        if (splitOffRegion->continentID == -1) {
            for (const tile::Tile* tile : nextRect) {
                if (tile != nullptr) {
                    sliceFertility += getTileFertility(*tile, false);
                }
            }
        } else {
            for (const tile::Tile* tile : nextRect) {
                if (tile != nullptr && tile->getContinent() == splitOffRegion->continentID) {
                    sliceFertility += getTileFertility(*tile, true);
                }
            }
        }
        cumulativeFertility += sliceFertility;

        // Better than last try?
        const int bestSplitPointFertilityDeltaFromTarget =
            std::abs(closestFertility - targetFertility);
        const int currentSplitPointFertilityDeltaFromTarget =
            std::abs(cumulativeFertility - targetFertility);
        if (currentSplitPointFertilityDeltaFromTarget < bestSplitPointFertilityDeltaFromTarget ||
            (currentSplitPointFertilityDeltaFromTarget == bestSplitPointFertilityDeltaFromTarget &&
             std::abs(halfwayPoint - splitPoint) < std::abs(halfwayPoint - bestSplitPoint))) {
            bestSplitPoint = splitPoint;
            closestFertility = cumulativeFertility;
        }
    }

    if (widerThanTall) {
        splitOffRegion->rect.width = static_cast<float>(bestSplitPoint);
        regionToSplit->rect.x = splitOffRegion->rect.x + splitOffRegion->rect.width;
        regionToSplit->rect.width -= static_cast<float>(bestSplitPoint);
    } else {
        splitOffRegion->rect.height = static_cast<float>(bestSplitPoint);
        regionToSplit->rect.y = splitOffRegion->rect.y + splitOffRegion->rect.height;
        regionToSplit->rect.height -= static_cast<float>(bestSplitPoint);
    }
    splitOffRegion->updateTiles();
    regionToSplit->updateTiles();

    return {std::move(splitOffRegion), std::move(regionToSplit)};
}

// --- Region assignment ---

void MapRegions::assignRegions(TileMap& tileMap,
                               const std::vector<civilization::Civilization*>& civilizations,
                               const models::metadata::GameParameters& gameParameters) {
    if (civilizations.empty()) {
        return;
    }

    assignRegionTypes();

    // Generate tile data for all tiles
    tileData_.emplace(static_cast<int>(tileMap.values().size()));
    for (const std::shared_ptr<tile::Tile>& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        Region* owningRegion = nullptr;
        for (const auto& reg : regions_) {
            if (reg != nullptr && reg->tiles.contains(tilePtr.get())) {
                owningRegion = reg.get();
                break;
            }
        }
        tileData_->set(*tilePtr, MapGenTileData(*tilePtr, owningRegion, ruleset));
    }

    // Sort regions by fertility so the worse regions get to pick first
    std::vector<Region*> sortedRegions = getRegionPointers();
    std::stable_sort(
        sortedRegions.begin(),
        sortedRegions.end(),
        [](const Region* a, const Region* b) { return a->totalFertility < b->totalFertility; });
    for (Region* region : sortedRegions) {
        RegionStartFinder::findStart(*region, *tileData_);
    }
    for (const auto& region : regions_) {
        StartNormalizer::normalizeStart(
            tileMap[*region->startPosition], tileMap, *tileData_, ruleset, false);
    }

    gdx::OrderedMap<civilization::Civilization*, gdx::OrderedSet<std::string>> civBiases;
    for (civilization::Civilization* civ : civilizations) {
        if (civ == nullptr) {
            continue;
        }
        const std::string civName = resolveCivName(*civ);
        const models::ruleset::nation::Nation& nation = ruleset.nations.at(civName);
        civBiases.insertOrAssign(
            civ, nation.getStartBias(ruleset, resolveCivGameContextForStartBias(*civ)));
    }

    // This ensures each civ can only be in one of the buckets
    std::vector<civilization::Civilization*> coastBiasCivs;
    std::vector<civilization::Civilization*> positiveBiasCivs;
    std::vector<civilization::Civilization*> negativeBiasCivs;
    std::vector<civilization::Civilization*> randomCivs;

    for (const auto& [civ, startBias] : civBiases) {
        const bool hasAvoid = std::any_of(
            startBias.begin(),
            startBias.end(),
            [](const std::string& bias) {
                return models::translations::equalsPlaceholderText(bias, "Avoid []");
            });

        if (gameParameters.noStartBias) {
            randomCivs.push_back(civ);
        } else if (hasAvoid) {
            negativeBiasCivs.push_back(civ);
        } else if (startBias.contains("Coast")) {
            coastBiasCivs.push_back(civ);
        } else if (!startBias.empty()) {
            positiveBiasCivs.push_back(civ);
        } else {
            randomCivs.push_back(civ);
        }
    }

    // Civs with only one desired region go first
    std::stable_sort(
        positiveBiasCivs.begin(),
        positiveBiasCivs.end(),
        [&civBiases](civilization::Civilization* a, civilization::Civilization* b) {
            return civBiases.at(a).size() < civBiases.at(b).size();
        });

    // Civs with more complex avoids go first
    std::stable_sort(
        negativeBiasCivs.begin(),
        negativeBiasCivs.end(),
        [&civBiases](civilization::Civilization* a, civilization::Civilization* b) {
            return civBiases.at(a).size() > civBiases.at(b).size();
        });

    std::vector<civilization::Civilization*> positiveBiasFallbackCivs;
    std::vector<Region*> unpickedRegions = getRegionPointers();

    // First assign coast bias civs
    for (civilization::Civilization* civ : coastBiasCivs) {
        // Try to find a coastal start, preferably a really coastal one
        Region* startRegion = pickCoastalCandidate(
            unpickedRegions,
            [&tileMap](const Region& reg) {
                return tileMap[*reg.startPosition].isAdjacentToCoast();
            });
        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Coastal, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        }
        // Else adjacent to a lake
        startRegion = pickCoastalCandidate(
            unpickedRegions,
            [&tileMap](const Region& reg) {
                const auto& nbrs = tileMap[*reg.startPosition].neighbors();
                return std::any_of(
                    nbrs.begin(),
                    nbrs.end(),
                    [](const tile::Tile* neighbor) {
                        return neighbor != nullptr &&
                               neighbor->getBaseTerrain().hasUnique(
                                   models::ruleset::unique::UniqueType::FreshWater);
                    });
            });
        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Coastal, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        }
        // Else adjacent to a river
        startRegion = pickCoastalCandidate(
            unpickedRegions,
            [&tileMap](const Region& reg) {
                return tileMap[*reg.startPosition].isAdjacentToRiver();
            });
        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Coastal, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        }
        // Else at least close to a river
        startRegion = pickCoastalCandidate(
            unpickedRegions,
            [&tileMap](const Region& reg) {
                const auto& nbrs = tileMap[*reg.startPosition].neighbors();
                return std::any_of(
                    nbrs.begin(),
                    nbrs.end(),
                    [](const tile::Tile* neighbor) {
                        return neighbor != nullptr && neighbor->isAdjacentToRiver();
                    });
            });
        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Coastal, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        }
        // Else pick a random region at the end
        logAssignRegion(false, BiasTypes::Coastal, *civ);
        randomCivs.push_back(civ);
    }

    // Next do positive bias civs
    for (civilization::Civilization* civ : positiveBiasCivs) {
        // Try to find a start that matches any of the desired regions, ideally with lots of desired terrain
        const gdx::OrderedSet<std::string>& preferred = civBiases.at(civ);
        Region* startRegion = nullptr;
        int bestTerrainSum = 0;
        for (Region* reg : unpickedRegions) {
            if (reg == nullptr || !preferred.contains(reg->type)) {
                continue;
            }
            int terrainSum = 0;
            for (const auto& [terrainName, count] : reg->terrainCounts) {
                if (preferred.contains(terrainName)) {
                    terrainSum += count;
                }
            }
            if (startRegion == nullptr || terrainSum > bestTerrainSum) {
                startRegion = reg;
                bestTerrainSum = terrainSum;
            }
        }

        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Positive, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        } else if (preferred.size() == 1) {
            // Civs with a single bias (only) get to look for a fallback region
            positiveBiasFallbackCivs.push_back(civ);
        } else {
            // Others get random starts
            logAssignRegion(false, BiasTypes::Positive, *civ);
            randomCivs.push_back(civ);
        }
    }

    // Do a second pass for fallback civs, choosing the region most similar to the desired type
    for (civilization::Civilization* civ : positiveBiasFallbackCivs) {
        const std::string& desiredType = *civBiases.at(civ).begin();
        Region* startRegion = getFallbackRegion(desiredType, unpickedRegions);
        logAssignRegion(true, BiasTypes::PositiveFallback, *civ, startRegion);
        assignCivToRegion(*civ, *startRegion);
        removeRegionFromList(unpickedRegions, startRegion);
    }

    // Next do negative bias ones (i.e. "Avoid []")
    for (civilization::Civilization* civ : negativeBiasCivs) {
        std::unordered_set<std::string> avoided;
        std::unordered_set<std::string> preferred;
        for (const std::string& bias : civBiases.at(civ)) {
            if (models::translations::equalsPlaceholderText(bias, "Avoid []")) {
                const auto params = models::translations::getPlaceholderParameters(bias);
                if (!params.empty()) {
                    avoided.insert(params[0]);
                }
            } else {
                preferred.insert(bias);
            }
        }

        // Try to find a region not of the avoided types, secondary sort by
        // least number of undesired terrains (weighted double) / most number of desired terrains
        Region* startRegion = nullptr;
        int bestPenaltyScore = 0;
        for (Region* reg : unpickedRegions) {
            if (reg == nullptr || avoided.find(reg->type) != avoided.end()) {
                continue;
            }
            int avoidedSum = 0;
            int preferredSum = 0;
            for (const auto& [terrainName, count] : reg->terrainCounts) {
                if (avoided.find(terrainName) != avoided.end()) {
                    avoidedSum += count;
                }
                if (preferred.find(terrainName) != preferred.end()) {
                    preferredSum += count;
                }
            }
            const int penaltyScore = 2 * avoidedSum - preferredSum;
            if (startRegion == nullptr || penaltyScore < bestPenaltyScore) {
                startRegion = reg;
                bestPenaltyScore = penaltyScore;
            }
        }

        if (startRegion != nullptr) {
            logAssignRegion(true, BiasTypes::Negative, *civ, startRegion);
            assignCivToRegion(*civ, *startRegion);
            removeRegionFromList(unpickedRegions, startRegion);
            continue;
        } else {
            logAssignRegion(false, BiasTypes::Negative, *civ);
            randomCivs.push_back(civ); // else pick a random region at the end
        }
    }

    // Finally assign the remaining civs randomly
    for (civilization::Civilization* civ : randomCivs) {
        gdx::Random rng = resolveCivState(*civ).stateBasedRandom("MapRegions.assignRegions");
        // throws if regions.size < civilizations.size or if the assigning mismatched
        if (unpickedRegions.empty()) {
            throw std::out_of_range("No unpicked regions remaining for random civilization assignment");
        }
        Region* startRegion = unpickedRegions[static_cast<std::size_t>(
            rng.nextInt(static_cast<std::int32_t>(unpickedRegions.size())))];
        logAssignRegion(true, BiasTypes::Random, *civ, startRegion);
        assignCivToRegion(*civ, *startRegion);
        removeRegionFromList(unpickedRegions, startRegion);
    }
}

void MapRegions::assignRegionTypes() {
    std::vector<const models::ruleset::tile::Terrain*> regionTypes;
    for (const auto& [terrainKey, terrain] : ruleset.terrains) {
        (void)terrainKey;
        if (getRegionPriority(&terrain).has_value()) {
            regionTypes.push_back(&terrain);
        }
    }
    std::stable_sort(
        regionTypes.begin(),
        regionTypes.end(),
        [](const models::ruleset::tile::Terrain* a, const models::ruleset::tile::Terrain* b) {
            return *getRegionPriority(a) < *getRegionPriority(b);
        });

    for (const auto& region : regions_) {
        if (region == nullptr) {
            continue;
        }
        region->countTerrains();
        const int regionTileCount = static_cast<int>(region->tiles.size());

        for (const models::ruleset::tile::Terrain* type : regionTypes) {
            // Test exclusion criteria first
            const auto exclusionUniques = type->getMatchingUniques(
                models::ruleset::unique::UniqueType::RegionRequireFirstLessThanSecond);
            const bool excluded = std::any_of(
                exclusionUniques.begin(),
                exclusionUniques.end(),
                [&region](const models::ruleset::unique::Unique* u) {
                    return u != nullptr && u->params.size() >= 2 &&
                           region->getTerrainAmount(u->params[0]) >=
                               region->getTerrainAmount(u->params[1]);
                });
            if (excluded) {
                continue;
            }

            // Test inclusion criteria
            const auto singleTypeUniques = type->getMatchingUniques(
                models::ruleset::unique::UniqueType::RegionRequirePercentSingleType);
            const bool matchesSingle = std::any_of(
                singleTypeUniques.begin(),
                singleTypeUniques.end(),
                [&region, regionTileCount](const models::ruleset::unique::Unique* u) {
                    return u != nullptr && u->params.size() >= 2 &&
                           region->getTerrainAmount(u->params[1]) >=
                               (parseIntParam(u->params[0]) * regionTileCount) / 100;
                });

            bool matchesTwo = false;
            if (!matchesSingle) {
                const auto twoTypeUniques = type->getMatchingUniques(
                    models::ruleset::unique::UniqueType::RegionRequirePercentTwoTypes);
                matchesTwo = std::any_of(
                    twoTypeUniques.begin(),
                    twoTypeUniques.end(),
                    [&region, regionTileCount](const models::ruleset::unique::Unique* u) {
                        return u != nullptr && u->params.size() >= 3 &&
                               (region->getTerrainAmount(u->params[1]) +
                                region->getTerrainAmount(u->params[2])) >=
                                   (parseIntParam(u->params[0]) * regionTileCount) / 100;
                    });
            }

            if (matchesSingle || matchesTwo) {
                region->type = type->name;
                break;
            }
        }
    }
}

void MapRegions::logAssignRegion(bool success,
                                 BiasTypes startBiasType,
                                 const civilization::Civilization& civ,
                                 const Region* region) const {
    if (utils::Log::getBackend().isRelease()) {
        return;
    }

    auto logCiv = [this, &civ]() -> std::string {
        const std::string civName = resolveCivName(civ);
        const auto bias = ruleset.nations.at(civName).getStartBias(
            ruleset, resolveCivGameContextForStartBias(civ));
        const std::vector<std::string> biasList = bias.toVector();
        return civName + " " + gdx::str::join(biasList, ",", "(", ")");
    };

    const utils::Tag tag("assignRegions");
    if (success) {
        auto logRegion = [region]() -> std::string {
            return region != nullptr ? region->toString() : std::string("null");
        };
        utils::Log::debug(
            tag,
            "(%s): %s to %s",
            biasTypeName(startBiasType),
            logCiv,
            logRegion);
    } else {
        utils::Log::debug(
            tag,
            "no region (%s) found for %s",
            biasTypeName(startBiasType),
            logCiv);
    }
}

void MapRegions::assignCivToRegion(const civilization::Civilization& civ, Region& region) {
    tile::Tile& tile = region.tileMap[*region.startPosition];
    region.tileMap.addStartingLocation(resolveCivId(civ), tile);

    // Place impacts to keep city states etc at appropriate distance
    TileDataMap& data = getTileData();
    data.placeImpact(ImpactType::MinorCiv, tile, 6);
    data.placeImpact(ImpactType::Luxury, tile, 3);
    data.placeImpact(ImpactType::Strategic, tile, 0);
    data.placeImpact(ImpactType::Bonus, tile, 3);
}

Region* MapRegions::getFallbackRegion(const std::string& type,
                                      const std::vector<Region*>& candidates) {
    Region* best = nullptr;
    int bestCount = 0;
    for (Region* candidate : candidates) {
        if (candidate == nullptr) {
            continue;
        }
        const int count = candidate->terrainCounts.getOrDefault(type, 0);
        if (best == nullptr || count > bestCount) {
            best = candidate;
            bestCount = count;
        }
    }
    if (best == nullptr) {
        throw std::out_of_range("MapRegions::getFallbackRegion called with empty candidates");
    }
    return best;
}

void MapRegions::placeResourcesAndMinorCivs(TileMap& tileMap,
                                            const std::vector<civilization::Civilization*>& minorCivs) {
    placeNaturalWonderImpacts(tileMap);

    TileDataMap& data = getTileData();
    const std::vector<Region*> regionPtrs = getRegionPointers();
    const RuntimeHooks hooks = currentMapRegionsHooks();

    std::vector<std::string> cityStateLuxuries;
    std::vector<std::string> randomLuxuries;
    if (hooks.assignLuxuries) {
        auto assigned = hooks.assignLuxuries(regionPtrs, data, ruleset);
        cityStateLuxuries = std::move(assigned.first);
        randomLuxuries = std::move(assigned.second);
    }

    MinorCivPlacer::placeMinorCivs(regionPtrs, tileMap, minorCivs, data, ruleset);

    if (hooks.placeLuxuries) {
        hooks.placeLuxuries(regionPtrs, tileMap, data, ruleset, cityStateLuxuries, randomLuxuries);
    }
    if (hooks.placeStrategicAndBonuses) {
        hooks.placeStrategicAndBonuses(tileMap, regionPtrs, data);
    }
}

void MapRegions::placeNaturalWonderImpacts(TileMap& tileMap) {
    TileDataMap& data = getTileData();
    for (const std::shared_ptr<tile::Tile>& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr || !tilePtr->isNaturalWonder()) {
            continue;
        }
        data.placeImpact(ImpactType::Bonus, *tilePtr, 1);
        data.placeImpact(ImpactType::Strategic, *tilePtr, 1);
        data.placeImpact(ImpactType::Luxury, *tilePtr, 1);
        data.placeImpact(ImpactType::MinorCiv, *tilePtr, 1);
    }
}

// --- Top-level functions ---

int getTileFertility(const tile::Tile& tile, bool checkCoasts) {
    int fertility = 0;
    for (const models::ruleset::tile::Terrain* terrain : tile.allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        if (terrain->hasUnique(models::ruleset::unique::UniqueType::OverrideFertility)) {
            const auto overrides =
                terrain->getMatchingUniques(models::ruleset::unique::UniqueType::OverrideFertility);
            return parseIntParam(overrides.front()->params.at(0));
        } else {
            terrain->forEachMatchingUnique(
                models::ruleset::unique::UniqueType::AddFertility,
                models::ruleset::unique::GameContext::emptyState(),
                [&fertility](const models::ruleset::unique::Unique& unique) {
                    if (!unique.params.empty()) {
                        fertility += parseIntParam(unique.params[0]);
                    }
                });
        }
    }
    if (tile.isAdjacentToRiver()) {
        fertility += 1;
    }
    if (tile.isAdjacentTo(kConstFreshWater)) {
        fertility += 1; // meaning total +2 for river
    }
    if (checkCoasts && tile.isAdjacentToCoast()) {
        fertility += 2;
    }
    return fertility;
}

std::optional<int> getRegionPriority(const models::ruleset::tile::Terrain* terrain) {
    if (terrain == nullptr) {
        return 99999; // i.e. "hybrid", a big number
    }
    const bool hasSingle =
        terrain->hasUnique(models::ruleset::unique::UniqueType::RegionRequirePercentSingleType);
    const bool hasTwo =
        terrain->hasUnique(models::ruleset::unique::UniqueType::RegionRequirePercentTwoTypes);
    if (!hasSingle && !hasTwo) {
        return std::nullopt;
    }
    if (hasSingle) {
        const auto uniques = terrain->getMatchingUniques(
            models::ruleset::unique::UniqueType::RegionRequirePercentSingleType);
        return parseIntParam(uniques.front()->params.at(2));
    }
    const auto uniques = terrain->getMatchingUniques(
        models::ruleset::unique::UniqueType::RegionRequirePercentTwoTypes);
    return parseIntParam(uniques.front()->params.at(3));
}

std::optional<int> getRegionPriority(const models::ruleset::tile::Terrain& terrain) {
    return getRegionPriority(&terrain);
}

models::ruleset::unique::Unique anonymizeUnique(const models::ruleset::unique::Unique& unique) {
    std::vector<const models::ruleset::unique::Unique*> sortedModifiers;
    sortedModifiers.reserve(unique.modifiers.size());
    for (const auto& modifier : unique.modifiers) {
        sortedModifiers.push_back(&modifier);
    }
    std::stable_sort(
        sortedModifiers.begin(),
        sortedModifiers.end(),
        [](const models::ruleset::unique::Unique* a, const models::ruleset::unique::Unique* b) {
            return a->text < b->text;
        });

    std::string result = "RULE ";
    for (std::size_t i = 0; i < sortedModifiers.size(); ++i) {
        if (i > 0) {
            result += ' ';
        }
        result += '<';
        result += sortedModifiers[i]->text;
        result += '>';
    }
    return models::ruleset::unique::Unique(std::move(result));
}

bool isWaterOnlyResource(const models::ruleset::tile::TileResource& resource,
                         const models::ruleset::Ruleset& ruleset) {
    return std::all_of(
        resource.terrainsCanBeFoundOn.begin(),
        resource.terrainsCanBeFoundOn.end(),
        [&ruleset](const std::string& terrainName) {
            return ruleset.terrains.at(terrainName).type ==
                   models::ruleset::tile::TerrainType::Water;
        });
}

models::ruleset::unique::Unique getTerrainRule(const models::ruleset::tile::Terrain& terrain,
                                               const models::ruleset::Ruleset& ruleset) {
    if (terrain.type == models::ruleset::tile::TerrainType::TerrainFeature) {
        if (terrain.hasUnique(models::ruleset::unique::UniqueType::VisibilityElevation)) {
            return models::ruleset::unique::Unique("RULE <in [" + terrain.name + "] tiles>");
        }
        std::vector<std::string> exclusions;
        for (const auto& [terrainKey, candidate] : ruleset.terrains) {
            (void)terrainKey;
            if (candidate.type == models::ruleset::tile::TerrainType::TerrainFeature &&
                candidate.hasUnique(models::ruleset::unique::UniqueType::VisibilityElevation)) {
                exclusions.push_back("<in tiles without [" + candidate.name + "]>");
            }
        }
        return models::ruleset::unique::Unique(
            "RULE <in [" + terrain.name + "] tiles> " + gdx::str::join(exclusions, " "));
    }
    return models::ruleset::unique::Unique(
        "RULE <in [{Featureless} {" + terrain.name + "}] tiles>");
}

} // namespace unciv::logic::map::mapgenerator::mapregions
