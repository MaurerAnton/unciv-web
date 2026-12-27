#include "unciv/logic/map/tile/TileNormalizer.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::tile {

namespace {

std::mutex& normalizerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileNormalizer::RuntimeHooks& normalizerHooksSlot() {
    static TileNormalizer::RuntimeHooks hooks;
    return hooks;
}

TileNormalizer::RuntimeHooks currentNormalizerHooks() {
    std::lock_guard<std::mutex> lock(normalizerHooksMutex());
    return normalizerHooksSlot();
}

bool hasImprovementInProgress(const Tile& tile, const TileNormalizer::RuntimeHooks& hooks) {
    if (hooks.getImprovementInProgress) {
        return hooks.getImprovementInProgress(tile).has_value();
    }
    if (hooks.getImprovementQueue) {
        return !hooks.getImprovementQueue(tile).empty();
    }
    return false;
}

} // namespace

void TileNormalizer::normalizeToRuleset(Tile& tile, const models::ruleset::Ruleset& ruleset) {
    const auto hooks = currentNormalizerHooks();
    normalizeToRuleset(tile, ruleset, hooks);
}

void TileNormalizer::normalizeToRuleset(Tile& tile,
                                        const models::ruleset::Ruleset& ruleset,
                                        const RuntimeHooks& hooks) {
    std::optional<std::string> naturalWonder =
        hooks.getNaturalWonderName ? hooks.getNaturalWonderName(tile) : std::nullopt;
    if (naturalWonder.has_value() && !ruleset.terrains.contains(*naturalWonder)) {
        if (hooks.setNaturalWonderName) {
            hooks.setNaturalWonderName(tile, std::nullopt);
        }
        naturalWonder = std::nullopt;
    }

    if (naturalWonder.has_value()) {
        const models::ruleset::tile::Terrain* wonderTerrain = nullptr;
        if (hooks.getNaturalWonder) {
            wonderTerrain = hooks.getNaturalWonder(tile);
        }
        if (wonderTerrain == nullptr) {
            wonderTerrain = ruleset.terrains.getPtr(*naturalWonder);
        }
        if (wonderTerrain == nullptr) {
            throw std::runtime_error("Natural wonder terrain not found in ruleset: " +
                                     *naturalWonder);
        }

        if (wonderTerrain->turnsInto.has_value()) {
            if (hooks.setBaseTerrain) {
                hooks.setBaseTerrain(tile, *wonderTerrain->turnsInto);
            }
            if (hooks.removeTerrainFeatures) {
                hooks.removeTerrainFeatures(tile);
            } else if (hooks.setTerrainFeatures) {
                hooks.setTerrainFeatures(tile, {});
            }
        } else {
            const std::vector<std::string> currentFeatures =
                hooks.getTerrainFeatures ? hooks.getTerrainFeatures(tile)
                                         : std::vector<std::string>{};
            std::vector<std::string> filteredFeatures;
            filteredFeatures.reserve(currentFeatures.size());
            for (const std::string& feature : currentFeatures) {
                if (gdx::contains(wonderTerrain->occursOn, feature)) {
                    filteredFeatures.push_back(feature);
                }
            }
            if (hooks.setTerrainFeatures) {
                hooks.setTerrainFeatures(tile, filteredFeatures);
            }
        }

        if (hooks.clearTileResource) {
            hooks.clearTileResource(tile);
        }
        clearImprovement(tile, hooks);
    }

    std::string baseTerrain;
    if (hooks.getBaseTerrain) {
        baseTerrain = hooks.getBaseTerrain(tile);
        if (!ruleset.terrains.contains(baseTerrain)) {
            const models::ruleset::tile::Terrain* fallbackLand = nullptr;
            for (const auto& [terrainKey, terrain] : ruleset.terrains) {
                (void)terrainKey;
                if (terrain.type == models::ruleset::tile::TerrainType::Land &&
                    !terrain.impassable) {
                    fallbackLand = &terrain;
                    break;
                }
            }
            if (fallbackLand == nullptr) {
                throw std::out_of_range(
                    "No passable Land terrain found in ruleset while normalizing tile");
            }
            baseTerrain = fallbackLand->name;
            if (hooks.setBaseTerrain) {
                hooks.setBaseTerrain(tile, baseTerrain);
            }
        }
    }

    std::vector<std::string> newFeatures;
    if (hooks.getTerrainFeatures) {
        const std::vector<std::string> currentFeatures = hooks.getTerrainFeatures(tile);
        newFeatures.reserve(currentFeatures.size());
        for (const std::string& terrainFeature : currentFeatures) {
            const models::ruleset::tile::Terrain* terrainFeatureObject =
                ruleset.terrains.getPtr(terrainFeature);
            if (terrainFeatureObject == nullptr) {
                continue;
            }
            if (!terrainFeatureObject->occursOn.empty() &&
                !gdx::contains(terrainFeatureObject->occursOn, baseTerrain)) {
                continue;
            }
            newFeatures.push_back(terrainFeature);
        }
        if (newFeatures.size() != currentFeatures.size()) {
            if (hooks.setTerrainFeatures) {
                hooks.setTerrainFeatures(tile, newFeatures);
            }
        }
    }

    const std::optional<std::string> resourceName =
        hooks.getResource ? hooks.getResource(tile) : std::nullopt;
    if (resourceName.has_value() && !ruleset.tileResources.contains(*resourceName)) {
        if (hooks.clearTileResource) {
            hooks.clearTileResource(tile);
        }
    }

    const models::ruleset::tile::TileResource* resourceObject = nullptr;
    if (hooks.getTileResource) {
        resourceObject = hooks.getTileResource(tile);
    } else if (hooks.getResource) {
        const std::optional<std::string> remainingResource = hooks.getResource(tile);
        if (remainingResource.has_value()) {
            resourceObject = ruleset.tileResources.getPtr(*remainingResource);
        }
    }
    if (resourceObject != nullptr) {
        const std::vector<std::string> effectiveFeatures =
            hooks.getTerrainFeatures ? hooks.getTerrainFeatures(tile) : newFeatures;
        const bool canBeFoundHere = std::any_of(
            resourceObject->terrainsCanBeFoundOn.begin(),
            resourceObject->terrainsCanBeFoundOn.end(),
            [&](const std::string& allowedTerrain) {
                return allowedTerrain == baseTerrain ||
                       gdx::contains(effectiveFeatures, allowedTerrain);
            });
        if (!canBeFoundHere && hooks.clearTileResource) {
            hooks.clearTileResource(tile);
        }
    }

    // If we are checking this at gameInfo.setTransients, we cannot check the top terrain.
    if (hooks.getImprovement && hooks.getImprovement(tile).has_value()) {
        normalizeTileImprovement(tile, ruleset, hooks);
    }
    if (hasImprovementInProgress(tile, hooks)) {
        normalizeImprovementQueue(tile, ruleset, hooks);
    }

    const bool tileIsWater = hooks.isWater && hooks.isWater(tile);
    const bool tileIsImpassible =
        !tileIsWater && hooks.isImpassible && hooks.isImpassible(tile);
    if ((tileIsWater || tileIsImpassible) && hooks.removeRoad) {
        hooks.removeRoad(tile);
    }
}

void TileNormalizer::normalizeTileImprovement(Tile& tile,
                                              const models::ruleset::Ruleset& ruleset,
                                              const RuntimeHooks& hooks) {
    const std::optional<std::string> improvementName =
        hooks.getImprovement ? hooks.getImprovement(tile) : std::nullopt;
    if (!improvementName.has_value()) {
        clearImprovement(tile, hooks);
        return;
    }

    const models::ruleset::tile::TileImprovement* improvementObject =
        ruleset.tileImprovements.getPtr(*improvementName);
    if (improvementObject == nullptr) {
        clearImprovement(tile, hooks);
        return;
    }

    if (hooks.canImprovementBeBuiltHere &&
        hooks.canImprovementBeBuiltHere(
            tile,
            *improvementObject,
            models::ruleset::unique::GameContext::ignoreConditionalsContext(),
            true)) {
        return;
    }

    clearImprovement(tile, hooks);
}

void TileNormalizer::normalizeImprovementQueue(Tile& tile,
                                               const models::ruleset::Ruleset& ruleset,
                                               const RuntimeHooks& hooks) {
    if (!hooks.getImprovementQueue || !hooks.clearImprovementQueue ||
        !hooks.addImprovementQueueEntry) {
        return;
    }

    const std::vector<ImprovementQueueItem> oldImprovementQueue =
        hooks.getImprovementQueue(tile);
    hooks.clearImprovementQueue(tile);

    // Only re-add entries if they are still buildable.
    for (const ImprovementQueueItem& entry : oldImprovementQueue) {
        const models::ruleset::tile::TileImprovement* improvementObject =
            ruleset.tileImprovements.getPtr(entry.improvement);
        if (improvementObject == nullptr) {
            continue;
        }
        if (hooks.canImprovementBeBuiltHere &&
            hooks.canImprovementBeBuiltHere(
                tile,
                *improvementObject,
                models::ruleset::unique::GameContext::ignoreConditionalsContext(),
                true)) {
            hooks.addImprovementQueueEntry(tile, entry);
        }
    }
}

void TileNormalizer::clearImprovement(Tile& tile, const RuntimeHooks& hooks) {
    // This runs from mapgen, so do not go through the side-effect-triggering TileImprovementFunctions.
    if (hooks.setImprovementName) {
        hooks.setImprovementName(tile, std::nullopt);
    }
    if (hooks.stopWorkingOnImprovement) {
        hooks.stopWorkingOnImprovement(tile);
    }
}

void TileNormalizer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(normalizerHooksMutex());
    normalizerHooksSlot() = std::move(hooks);
}

TileNormalizer::RuntimeHooks TileNormalizer::getRuntimeHooks() {
    return currentNormalizerHooks();
}

void TileNormalizer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(normalizerHooksMutex());
    normalizerHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::map::tile
