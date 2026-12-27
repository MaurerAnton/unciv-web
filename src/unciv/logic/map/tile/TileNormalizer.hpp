#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::map::tile {

/**
 * Normalizes a [Tile]'s terrains, natural wonder, terrain features, resource, improvement,
 * queued improvements, and road so they conform to a target [models::ruleset::Ruleset].
 *
 * Mirrors `com.unciv.logic.map.tile.TileNormalizer` 1:1.
 */
class TileNormalizer {
public:
    /**
     * Value snapshot of a `Tile::ImprovementQueueEntry` used while filtering
     * `tile.improvementQueue` in `normalizeImprovementQueue`.
     */
    struct ImprovementQueueItem {
        std::string improvement;
        int turnsToImprovement = 0;

        bool operator==(const ImprovementQueueItem& other) const = default;
        bool operator!=(const ImprovementQueueItem& other) const { return !(*this == other); }
    };

    /**
     * Runtime callbacks decoupling `TileNormalizer` from the full `Tile` and
     * `TileImprovementFunctions` definitions so header dependencies remain acyclic.
     */
    struct RuntimeHooks {
        // Natural wonder
        std::function<std::optional<std::string>(const Tile&)> getNaturalWonderName;
        std::function<void(Tile&, std::optional<std::string>)> setNaturalWonderName;
        /** Mirrors `tile.getNaturalWonder()` (falls back to `ruleset.terrains[naturalWonder]` if unset). */
        std::function<const models::ruleset::tile::Terrain*(const Tile&)> getNaturalWonder;

        // Base terrain and terrain features
        std::function<std::string(const Tile&)> getBaseTerrain;
        std::function<void(Tile&, const std::string&)> setBaseTerrain;
        std::function<std::vector<std::string>(const Tile&)> getTerrainFeatures;
        std::function<void(Tile&, const std::vector<std::string>&)> setTerrainFeatures;
        /** Mirrors `tile.removeTerrainFeatures()` (falls back to `setTerrainFeatures(tile, {})` if unset). */
        std::function<void(Tile&)> removeTerrainFeatures;

        // Tile resource
        std::function<std::optional<std::string>(const Tile&)> getResource;
        /** Mirrors `tile.tileResource` getter (falls back to `ruleset.tileResources[resource]` if unset). */
        std::function<const models::ruleset::tile::TileResource*(const Tile&)> getTileResource;
        /** Mirrors `tile.tileResource = null` (clears both `resource` and `tileResourceCache`). */
        std::function<void(Tile&)> clearTileResource;

        // Improvement and improvement queue
        std::function<std::optional<std::string>(const Tile&)> getImprovement;
        /** Sets `tile.improvement` directly without invoking `TileImprovementFunctions`. */
        std::function<void(Tile&, std::optional<std::string>)> setImprovementName;
        /** Mirrors `tile.stopWorkingOnImprovement()`. */
        std::function<void(Tile&)> stopWorkingOnImprovement;
        /** Mirrors `tile.improvementInProgress`. */
        std::function<std::optional<std::string>(const Tile&)> getImprovementInProgress;
        /** Snapshots `tile.improvementQueue` in queue order. */
        std::function<std::vector<ImprovementQueueItem>(const Tile&)> getImprovementQueue;
        /** Clears `tile.improvementQueue` in place. */
        std::function<void(Tile&)> clearImprovementQueue;
        /** Appends a surviving entry back into `tile.improvementQueue`. */
        std::function<void(Tile&, const ImprovementQueueItem&)> addImprovementQueueEntry;

        /**
         * Mirrors `tile.improvementFunctions.canImprovementBeBuiltHere(
         *     improvementObject, gameContext = GameContext.IgnoreConditionals, isNormalizeCheck = true)`.
         */
        std::function<bool(const Tile&,
                           const models::ruleset::tile::TileImprovement&,
                           const models::ruleset::unique::GameContext&,
                           bool isNormalizeCheck)>
            canImprovementBeBuiltHere;

        // Water, impassability, and road removal
        std::function<bool(const Tile&)> isWater;
        std::function<bool(const Tile&)> isImpassible;
        std::function<void(Tile&)> removeRoad;
    };

    TileNormalizer() = delete;

    /**
     * Normalizes [tile] to be valid under [ruleset] using the registered [RuntimeHooks].
     * Mirrors `TileNormalizer.normalizeToRuleset(tile: Tile, ruleset: Ruleset)`.
     */
    static void normalizeToRuleset(Tile& tile, const models::ruleset::Ruleset& ruleset);

    /**
     * Normalizes [tile] to be valid under [ruleset] using explicit [hooks].
     */
    static void normalizeToRuleset(Tile& tile,
                                   const models::ruleset::Ruleset& ruleset,
                                   const RuntimeHooks& hooks);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void normalizeTileImprovement(Tile& tile,
                                         const models::ruleset::Ruleset& ruleset,
                                         const RuntimeHooks& hooks);

    static void normalizeImprovementQueue(Tile& tile,
                                          const models::ruleset::Ruleset& ruleset,
                                          const RuntimeHooks& hooks);

    static void clearImprovement(Tile& tile, const RuntimeHooks& hooks);
};

} // namespace unciv::logic::map::tile
