#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"

#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapGenerationRandomness::RuntimeHooks& hooksSlot() {
    static MapGenerationRandomness::RuntimeHooks hooks;
    return hooks;
}

MapGenerationRandomness::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

} // namespace

void MapGenerationRandomness::seedRNG(std::int64_t seed) {
    RNG = gdx::Random(seed);
}

double MapGenerationRandomness::getPerlinNoise(const unciv::logic::map::tile::Tile& tile,
                                               double seed,
                                               int nOctaves,
                                               double persistence,
                                               double lacunarity,
                                               double scale) const {
    return getNoise(tile, seed, nOctaves, persistence, lacunarity, scale, &Perlin::noise3d);
}

double MapGenerationRandomness::getPerlinNoise(const TileNoiseContext& ctx,
                                               double seed,
                                               int nOctaves,
                                               double persistence,
                                               double lacunarity,
                                               double scale) const {
    return getNoise(ctx, seed, nOctaves, persistence, lacunarity, scale, &Perlin::noise3d);
}

std::vector<unciv::logic::map::tile::Tile*> MapGenerationRandomness::chooseSpreadOutLocations(
    int number,
    const std::vector<unciv::logic::map::tile::Tile*>& suitableTiles,
    int mapRadius) {
    if (number <= 0) {
        return {};
    }

    const RuntimeHooks hooks = currentHooks();
    if (!hooks.getTileBaseTerrain || !hooks.getTilesInDistance) {
        throw std::runtime_error(
            "MapGenerationRandomness::chooseSpreadOutLocations requires RuntimeHooks::getTileBaseTerrain "
            "and RuntimeHooks::getTilesInDistance to be registered");
    }

    return chooseSpreadOutLocationsWith(
        number,
        suitableTiles,
        mapRadius,
        [&hooks](const unciv::logic::map::tile::Tile* tile) -> std::string {
            return hooks.getTileBaseTerrain(*tile);
        },
        [&hooks](const unciv::logic::map::tile::Tile* tile, int distance)
            -> std::vector<unciv::logic::map::tile::Tile*> {
            return hooks.getTilesInDistance(*tile, distance);
        });
}

void MapGenerationRandomness::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

MapGenerationRandomness::RuntimeHooks MapGenerationRandomness::getRuntimeHooks() {
    return currentHooks();
}

void MapGenerationRandomness::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

MapGenerationRandomness::TileNoiseContext MapGenerationRandomness::resolveTileNoiseContext(
    const unciv::logic::map::tile::Tile& tile) {
    const RuntimeHooks hooks = currentHooks();
    if (!hooks.getTileNoiseContext) {
        throw std::runtime_error(
            "MapGenerationRandomness::getNoise requires RuntimeHooks::getTileNoiseContext to be registered");
    }
    return hooks.getTileNoiseContext(tile);
}

float MapGenerationRandomness::getHexagonalRadiusForArea(int numberOfTiles) noexcept {
    if (numberOfTiles < 1) {
        return 0.0f;
    }
    return (std::sqrt(12.0f * static_cast<float>(numberOfTiles) - 3.0f) - 3.0f) / 6.0f;
}

int MapGenerationRandomness::kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr float kMaxInt = static_cast<float>(std::numeric_limits<int>::max());
    constexpr float kMinInt = static_cast<float>(std::numeric_limits<int>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<int>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

} // namespace unciv::logic::map::mapgenerator
