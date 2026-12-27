#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapgenerator::mapregions {

class Region;

/**
 * Placement spacing impact categories tracked per tile during region and resource generation.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.MapRegions.ImpactType` 1:1.
 * Defined at namespace scope so `MapGenTileData` and `MapRegions` share the exact type
 * without circular header dependencies (`MapRegions` aliases `using ImpactType = mapregions::ImpactType;`).
 */
enum class ImpactType {
    Strategic,
    Luxury,
    Bonus,
    MinorCiv
};

inline constexpr std::size_t IMPACT_TYPE_COUNT = 4;

/** Companion utilities and lookup helpers for [ImpactType]. */
class ImpactTypeUtil {
public:
    static const std::array<ImpactType, IMPACT_TYPE_COUNT>& entries();
    static const std::array<ImpactType, IMPACT_TYPE_COUNT>& values();
    static const std::string& name(ImpactType type);
    static int ordinal(ImpactType type);
    static ImpactType valueOf(std::string_view typeName);
    static std::optional<ImpactType> safeValueOf(std::string_view typeName);
    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();
    static nlohmann::json toJson(ImpactType type);
    static ImpactType fromJson(const nlohmann::json& j);
};

const std::string& impactTypeName(ImpactType type);
std::ostream& operator<<(std::ostream& os, ImpactType type);
void to_json(nlohmann::json& j, ImpactType type);
void from_json(const nlohmann::json& j, ImpactType& type);

/**
 * Holds transient per-tile evaluation data that is only interesting during map generation
 * (close-start penalties, resource/minor-civ impact heatmaps, tile quality flags, and start scoring).
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.mapregions.MapGenTileData` 1:1.
 */
class MapGenTileData {
public:
    /**
     * Extracted tile properties needed by `MapGenTileData::evaluate(ruleset)`.
     */
    struct TileSnapshot {
        /** `tile.isAdjacentToCoast()`. */
        bool isAdjacentToCoast = false;
        /** `tile.neighbors.any { it.isAdjacentToCoast() }`. */
        bool anyNeighborAdjacentToCoast = false;
        /** `!tile.terrainFeatures.isEmpty()`. */
        bool hasTerrainFeatures = false;
        /** `tile.isWater`. */
        bool isWater = false;
        /** `&tile.getBaseTerrain()`. */
        const unciv::models::ruleset::tile::Terrain* baseTerrain = nullptr;
        /** `tile.terrainFeatureObjects` in tile order. */
        std::vector<const unciv::models::ruleset::tile::Terrain*> terrainFeatureObjects;
    };

    /**
     * Runtime callbacks decoupling `MapGenTileData` from forward-declared `logic::map::tile::Tile`.
     */
    struct RuntimeHooks {
        /** Extracts a [TileSnapshot] from a concrete `Tile`. */
        std::function<TileSnapshot(const unciv::logic::map::tile::Tile& tile)> inspectTile;
    };

    unciv::logic::map::tile::Tile* tile = nullptr;
    Region* region = nullptr;

    int closeStartPenalty = 0;
    std::unordered_map<ImpactType, int> impacts;

    bool isGoodStart = true;
    int startScore = 0;

    /**
     * Constructs and evaluates map-gen tile data for [tile] using registered [RuntimeHooks].
     * Mirrors `MapGenTileData(tile: Tile, region: Region?, ruleset: Ruleset)`.
     */
    MapGenTileData(unciv::logic::map::tile::Tile& tile,
                   Region* region,
                   const unciv::models::ruleset::Ruleset& ruleset);

    /**
     * Pointer overload mirroring `MapGenTileData(tile: Tile, region: Region?, ruleset: Ruleset)`.
     * Throws `std::invalid_argument` if [tile] is null.
     */
    MapGenTileData(unciv::logic::map::tile::Tile* tile,
                   Region* region,
                   const unciv::models::ruleset::Ruleset& ruleset);

    /**
     * Direct constructor evaluating from an explicit [TileSnapshot] without requiring [RuntimeHooks].
     */
    MapGenTileData(unciv::logic::map::tile::Tile* tile,
                   Region* region,
                   const TileSnapshot& snapshot,
                   const unciv::models::ruleset::Ruleset& ruleset);

    MapGenTileData(const MapGenTileData&) = default;
    MapGenTileData& operator=(const MapGenTileData&) = default;
    MapGenTileData(MapGenTileData&&) noexcept = default;
    MapGenTileData& operator=(MapGenTileData&&) noexcept = default;
    ~MapGenTileData() = default;

    // Read-only accessors mirroring Kotlin `var ... private set` fields.
    bool isFood() const noexcept { return isFood_; }
    bool isProd() const noexcept { return isProd_; }
    bool isGood() const noexcept { return isGood_; }
    bool isJunk() const noexcept { return isJunk_; }
    bool isTwoFromCoast() const noexcept { return isTwoFromCoast_; }

    /**
     * Applies a close-start proximity penalty.
     * Multiple overlapping values take the higher one and add 20%, capped at 97.
     *
     * Mirrors `MapGenTileData.addCloseStartPenalty(penalty: Int)`.
     */
    void addCloseStartPenalty(int penalty) noexcept;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Populates all private-set quality fields. Mirrors `private fun evaluate(ruleset: Ruleset)`. */
    void evaluate(const TileSnapshot& snapshot, const unciv::models::ruleset::Ruleset& ruleset);

    static TileSnapshot inspectTileViaHooks(const unciv::logic::map::tile::Tile& tile);

    bool isFood_ = false;
    bool isProd_ = false;
    bool isGood_ = false;
    bool isJunk_ = false;
    bool isTwoFromCoast_ = false;
};

} // namespace unciv::logic::map::mapgenerator::mapregions
