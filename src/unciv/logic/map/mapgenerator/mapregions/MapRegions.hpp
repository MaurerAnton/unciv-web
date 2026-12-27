#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapGenTileData.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapgenerator::mapregions {

/**
 * Dense tile-indexed map storing per-tile [MapGenTileData] and applying radial impact heatmaps.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.TileDataMap` 1:1.
 */
class TileDataMap {
public:
    TileDataMap() = default;
    explicit TileDataMap(int sizeVal);
    TileDataMap(const TileDataMap&) = default;
    TileDataMap& operator=(const TileDataMap&) = default;
    TileDataMap(TileDataMap&&) noexcept = default;
    TileDataMap& operator=(TileDataMap&&) noexcept = default;
    ~TileDataMap() = default;

    int size() const noexcept { return static_cast<int>(data_.size()); }
    int getSize() const noexcept { return size(); }

    MapGenTileData* get(const tile::Tile& tile);
    const MapGenTileData* get(const tile::Tile& tile) const;
    MapGenTileData* get(const tile::Tile* tile);
    const MapGenTileData* get(const tile::Tile* tile) const;

    MapGenTileData* operator[](const tile::Tile& tile) { return get(tile); }
    const MapGenTileData* operator[](const tile::Tile& tile) const { return get(tile); }
    MapGenTileData* operator[](const tile::Tile* tile) { return get(tile); }
    const MapGenTileData* operator[](const tile::Tile* tile) const { return get(tile); }

    void set(const tile::Tile& tile, MapGenTileData value);
    void set(const tile::Tile* tile, MapGenTileData value);

    /** Adds numbers to tileData in a similar way to closeStartPenalty, but for different types. */
    void placeImpact(ImpactType type, const tile::Tile& tile, int radius);
    void placeImpact(ImpactType type, const tile::Tile* tile, int radius);

private:
    std::vector<std::optional<MapGenTileData>> data_;
};

/**
 * Divides a generated [TileMap] into balanced starting [Region]s, assigns major civilizations
 * according to their start biases, places natural wonder impacts, and coordinates luxury,
 * minor-civilization, strategic, and bonus resource placement.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.MapRegions` 1:1.
 */
class MapRegions {
public:
    /** Alias mirroring nested `MapRegions.ImpactType` without circular header dependencies. */
    using ImpactType = mapregions::ImpactType;

    /**
     * Runtime callbacks decoupling `MapRegions` from forward-declared `Civilization` and
     * higher-layer resource placement modules (`LuxuryResourcePlacementLogic`,
     * `StrategicBonusResourcePlacementLogic`).
     */
    struct RuntimeHooks {
        // --- Civilization accessors ---
        /** Mirrors `civ.civID`. Falls back to `Tile`/`TileMap`/`GameContext` hooks. */
        std::function<std::string(const civilization::Civilization& civ)> getCivId;

        /** Mirrors `civ.civName`. Falls back to `getCivId`. */
        std::function<std::string(const civilization::Civilization& civ)> getCivName;

        /** Mirrors `civ.state`. Falls back to `GameContext(&civ)`. */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization& civ)>
            getCivState;

        /**
         * Mirrors `civ.getGameContextForStartBias()`.
         * Falls back to `GameContext(gameInfo = ...)` when `GameContext::RuntimeHooks::getCivGameInfo`
         * returns non-null, otherwise `GameContext::IgnoreConditionals`.
         */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization& civ)>
            getCivGameContextForStartBias;

        // --- Resource placement logic delegates ---
        /**
         * Mirrors `LuxuryResourcePlacementLogic.assignLuxuries(regions, tileData, ruleset)`.
         * Returns `(cityStateLuxuries, randomLuxuries)`.
         */
        std::function<std::pair<std::vector<std::string>, std::vector<std::string>>(
            const std::vector<Region*>& regions,
            TileDataMap& tileData,
            const models::ruleset::Ruleset& ruleset)>
            assignLuxuries;

        /**
         * Mirrors `LuxuryResourcePlacementLogic.placeLuxuries(regions, tileMap, tileData, ruleset, cityStateLuxuries, randomLuxuries)`.
         */
        std::function<void(const std::vector<Region*>& regions,
                           TileMap& tileMap,
                           TileDataMap& tileData,
                           const models::ruleset::Ruleset& ruleset,
                           const std::vector<std::string>& cityStateLuxuries,
                           const std::vector<std::string>& randomLuxuries)>
            placeLuxuries;

        /**
         * Mirrors `StrategicBonusResourcePlacementLogic.placeStrategicAndBonuses(tileMap, regions, tileData)`.
         */
        std::function<void(TileMap& tileMap,
                           const std::vector<Region*>& regions,
                           TileDataMap& tileData)>
            placeStrategicAndBonuses;
    };

    // --- Companion constants mirroring `MapRegions.Companion` ---

    static const std::unordered_map<int, int>& minimumFoodForRing();
    static const std::unordered_map<int, int>& minimumProdForRing();
    static const std::unordered_map<int, int>& minimumGoodForRing();
    static constexpr int maximumJunk = 9;

    static const std::vector<int>& firstRingFoodScores();
    static const std::vector<int>& firstRingProdScores();
    static const std::vector<int>& secondRingFoodScores();
    static const std::vector<int>& secondRingProdScores();

    static const gdx::OrderedMap<int, int>& closeStartPenaltyForRing();
    static const gdx::OrderedMap<int, std::vector<float>>& randomLuxuryRatios();

    // This number is 23 in G&K, but there's a bug where hills are exempt so this number brings
    // the result closer to the density and distribution that was probably intended.
    static constexpr int baseMinorDepositFrequency = 30;

    // --- Public field ---

    const models::ruleset::Ruleset& ruleset;

    // --- Lifecycle ---

    explicit MapRegions(const models::ruleset::Ruleset& rulesetRef);
    MapRegions(const MapRegions&) = delete;
    MapRegions& operator=(const MapRegions&) = delete;
    MapRegions(MapRegions&&) = delete;
    MapRegions& operator=(MapRegions&&) = delete;
    ~MapRegions() = default;

    // --- Core API ---

    /** Creates [numRegions] number of balanced regions for civ starting locations. */
    void generateRegions(TileMap& tileMap, int numRegions);

    /** Assigns region types, evaluates starts, normalizes them, and matches civs by start bias. */
    void assignRegions(TileMap& tileMap,
                       const std::vector<civilization::Civilization*>& civilizations,
                       const models::metadata::GameParameters& gameParameters);

    /** Places natural wonder impacts, luxuries, minor civs, strategic and bonus resources. */
    void placeResourcesAndMinorCivs(TileMap& tileMap,
                                    const std::vector<civilization::Civilization*>& minorCivs);

    // --- State inspection helpers ---

    const std::vector<std::shared_ptr<Region>>& getRegions() const noexcept { return regions_; }
    std::vector<Region*> getRegionPointers() const;
    bool hasTileData() const noexcept { return tileData_.has_value(); }
    TileDataMap& getTileData();
    const TileDataMap& getTileData() const;

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
    static void registerRuntimeHooks();

private:
    /** Buckets for startBias to region assignments, used only in [assignRegions]. [PositiveFallback] is only for logging. */
    enum class BiasTypes {
        Coastal,
        Positive,
        Negative,
        Random,
        PositiveFallback
    };

    static const std::string& biasTypeName(BiasTypes type);

    /** Recursive function, divides a region into [numDivisions] parts of equal-ish fertility. */
    void divideRegion(std::shared_ptr<Region> region, int numDivisions);

    /** Splits a region in 2, with the first having [firstPercent] of total fertility. */
    std::pair<std::shared_ptr<Region>, std::shared_ptr<Region>> splitRegion(
        std::shared_ptr<Region> regionToSplit,
        int firstPercent);

    /** Sets `region.type` for every generated region. */
    void assignRegionTypes();

    void logAssignRegion(bool success,
                         BiasTypes startBiasType,
                         const civilization::Civilization& civ,
                         const Region* region = nullptr) const;

    void assignCivToRegion(const civilization::Civilization& civ, Region& region);

    /** @returns the region most similar to a region of [type]. */
    static Region* getFallbackRegion(const std::string& type,
                                     const std::vector<Region*>& candidates);

    /** Places impacts from Natural Wonders that have been generated just prior to this step. */
    void placeNaturalWonderImpacts(TileMap& tileMap);

    std::vector<std::shared_ptr<Region>> regions_;
    std::optional<TileDataMap> tileData_;
};

// --- Top-level functions mirroring MapRegions.kt ---

/** For dividing the map into Regions to determine start locations. Mirrors `Tile.getTileFertility`. */
int getTileFertility(const tile::Tile& tile, bool checkCoasts);

/** Returns the region evaluation priority for [terrain], `99999` if null ("Hybrid"), or `std::nullopt` if not a region type. */
std::optional<int> getRegionPriority(const models::ruleset::tile::Terrain* terrain);
std::optional<int> getRegionPriority(const models::ruleset::tile::Terrain& terrain);

/**
 * @return a fake unique with the same conditionals, but sorted alphabetically.
 * Used to save some memory and time when building resource lists.
 */
models::ruleset::unique::Unique anonymizeUnique(const models::ruleset::unique::Unique& unique);

/** Returns `true` iff every terrain in `resource.terrainsCanBeFoundOn` is `TerrainType::Water`. */
bool isWaterOnlyResource(const models::ruleset::tile::TileResource& resource,
                         const models::ruleset::Ruleset& ruleset);

/** @return a fake unique with conditionals that will satisfy the same conditions as `terrainsCanBeFoundOn`. */
models::ruleset::unique::Unique getTerrainRule(const models::ruleset::tile::Terrain& terrain,
                                               const models::ruleset::Ruleset& ruleset);

} // namespace unciv::logic::map::mapgenerator::mapregions
