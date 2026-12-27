#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

/**
 * The thirteen terrain tokens an Open Doctrines map can carry, and what each
 * one maps to in Unciv.
 *
 * One table read both ways: OdMapImport asks forToken() and OdMapExport asks forTile().
 * Declaration order is significant:
 * - Lakes precedes InlandSea, so Lakes tiles export as "lakes" while both "lakes"
 *   and "inland_sea" import as Lakes.
 * - Grassland has no token of its own, so a bare Grassland tile exports as Plains.
 *
 * Mirrors com.unciv.logic.map.OdTerrain 1:1.
 */
enum class OdTerrain {
    Ocean,
    CoastalSea,
    Lakes,
    InlandSea,
    Mountain,
    Hills,
    Desert,
    Plains,
    Forest,
    Jungle,
    Swamp,
    Tundra,
    Frozen
};

inline constexpr std::size_t OD_TERRAIN_COUNT = 13;

/** Static metadata describing an OdTerrain enumerator. */
struct OdTerrainMetadata {
    OdTerrain terrain;
    std::string name;
    /** Token name on the Open Doctrines side. */
    std::string token;
    /** Corresponding Unciv base terrain name. */
    std::string baseTerrain;
    /** Optional Unciv terrain feature implied by this token. */
    std::optional<std::string> feature;
};

/** Utility and lookup helpers mirroring OdTerrain enum properties and companion. */
class OdTerrainUtil {
public:
    /**
     * Runtime callbacks decoupling OdTerrainUtil::forTile(const tile::Tile&)
     * from the complete Tile definition.
     */
    struct RuntimeHooks {
        /** Mirrors tile.baseTerrain. */
        std::function<std::string(const tile::Tile& tile)> getTileBaseTerrain;

        /** Mirrors tile.terrainFeatures. */
        std::function<std::vector<std::string>(const tile::Tile& tile)> getTileTerrainFeatures;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** All 13 OdTerrain entries in canonical declaration order (OdTerrain.entries). */
    static const std::array<OdTerrain, OD_TERRAIN_COUNT>& entries();

    /** Alias for entries() matching Java/Kotlin values(). */
    static const std::array<OdTerrain, OD_TERRAIN_COUNT>& values();

    /** Returns full metadata for the given OdTerrain. */
    static const OdTerrainMetadata& metadata(OdTerrain terrain);

    /** Canonical English enum name (e.g. "CoastalSea", "InlandSea"). */
    static const std::string& name(OdTerrain terrain);

    /** Open Doctrines token string (e.g. "coastal_sea", "inland_sea"). */
    static const std::string& token(OdTerrain terrain);

    /** Corresponding Unciv base terrain name (e.g. "Coast", "Plains"). */
    static const std::string& baseTerrain(OdTerrain terrain);

    /** Optional Unciv terrain feature implied by this token (e.g. "Hill", "Forest", "Marsh"). */
    static const std::optional<std::string>& feature(OdTerrain terrain);

    /** Zero-based declaration ordinal matching Kotlin's OdTerrain.ordinal. */
    static int ordinal(OdTerrain terrain) noexcept;

    /** Exact lookup by canonical enum name; throws std::invalid_argument if invalid. */
    static OdTerrain valueOf(std::string_view terrainName);

    /** Safe lookup by canonical enum name, returning std::nullopt if absent. */
    static std::optional<OdTerrain> safeValueOf(std::string_view terrainName);

    /** Returns true iff terrainName matches a canonical OdTerrain name. */
    static bool isValid(std::string_view terrainName);

    /** Ordered set of all canonical OdTerrain enum names. */
    static const gdx::OrderedSet<std::string>& names();

    /**
     * Case-insensitive lookup by Open Doctrines token.
     * Returns std::nullopt when token is not one of the thirteen defined tokens.
     * Mirrors OdTerrain.forToken(token: String): OdTerrain?.
     */
    static std::optional<OdTerrain> forToken(std::string_view tokenStr);

    /**
     * Resolves what OdTerrain token to write for a tile given its base terrain and features.
     * A match on both baseTerrain and feature takes priority over a baseTerrain-only match;
     * falls back to OdTerrain::Plains (e.g. for bare Grassland).
     */
    static OdTerrain forTile(std::string_view tileBaseTerrain,
                             const std::vector<std::string>& tileTerrainFeatures);

    /**
     * Resolves what OdTerrain token to write for a Tile via RuntimeHooks.
     * Mirrors OdTerrain.forTile(tile: Tile): OdTerrain.
     */
    static OdTerrain forTile(const tile::Tile& tile);

    /** Complete-type template overload reading tile.baseTerrain and tile.terrainFeatures directly. */
    template <typename TileT>
    static OdTerrain forTileDirect(const TileT& tile) {
        return forTile(tile.baseTerrain, tile.terrainFeatures);
    }

    static nlohmann::json toJson(OdTerrain terrain);
    static OdTerrain fromJson(const nlohmann::json& j);
};

// Free helper functions in unciv::logic::map for ergonomic ADL access.
const OdTerrainMetadata& odTerrainMetadata(OdTerrain terrain);
const std::string& odTerrainName(OdTerrain terrain);
const std::string& odTerrainToken(OdTerrain terrain);
const std::string& odTerrainBaseTerrain(OdTerrain terrain);
const std::optional<std::string>& odTerrainFeature(OdTerrain terrain);
std::optional<OdTerrain> odTerrainForToken(std::string_view tokenStr);
OdTerrain odTerrainForTile(std::string_view tileBaseTerrain,
                           const std::vector<std::string>& tileTerrainFeatures);
OdTerrain odTerrainForTile(const tile::Tile& tile);
OdTerrain odTerrainValueOf(std::string_view terrainName);
std::optional<OdTerrain> odTerrainSafeValueOf(std::string_view terrainName);

std::ostream& operator<<(std::ostream& os, OdTerrain terrain);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, OdTerrain terrain);
void from_json(const nlohmann::json& j, OdTerrain& terrain);

} // namespace unciv::logic::map
