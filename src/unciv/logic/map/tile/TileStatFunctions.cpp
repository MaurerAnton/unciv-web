#include "unciv/logic/map/tile/TileStatFunctions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::map::tile {

namespace {

constexpr std::string_view kConstRiver = "River";
constexpr std::string_view kConstFreshWater = "Fresh water";
constexpr std::string_view kNonFreshWater = "non-fresh water";

constexpr float toPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

template <typename Fn>
auto runTimed(std::string_view spanName, Fn&& fn) -> decltype(fn()) {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
    if (hooks.timeThis) {
        using ResultT = decltype(fn());
        if constexpr (std::is_void_v<ResultT>) {
            hooks.timeThis(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            hooks.timeThis(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    const auto uniqueHooks = models::ruleset::unique::Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        using ResultT = decltype(fn());
        if constexpr (std::is_void_v<ResultT>) {
            uniqueHooks.timeThis(spanName, [&]() { fn(); });
            return;
        } else {
            std::optional<ResultT> result;
            uniqueHooks.timeThis(spanName, [&]() { result.emplace(fn()); });
            return std::move(*result);
        }
    }
    return fn();
}

bool civIsTechResearched(const Tile::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    return false;
}

bool canCivSeeResource(const Tile::RuntimeHooks& hooks,
                       const civilization::Civilization& civ,
                       const models::ruleset::tile::TileResource* resource) {
    if (resource == nullptr) {
        return false;
    }
    if (hooks.canCivSeeResource) {
        return hooks.canCivSeeResource(civ, resource);
    }
    if (!resource->revealedBy.has_value()) {
        return true;
    }
    return civIsTechResearched(hooks, civ, *resource->revealedBy);
}

bool isCivInGoldenAge(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivInGoldenAge) {
        return hooks.isCivInGoldenAge(civ);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.isCivInGoldenAge) {
        return condHooks.isCivInGoldenAge(civ);
    }
    return false;
}

bool cityMatchesInFilter(const Tile::RuntimeHooks& hooks,
                         const city::City& city,
                         std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.cityMatchesInFilter) {
        return triggerHooks.cityMatchesInFilter(&city, std::string(filter));
    }
    return false;
}

float parseStrictFloat(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float value in unique parameter: " +
                                    std::string(text));
    }
    return *parsed;
}

} // namespace

models::stats::Stats toStats(
    const std::vector<std::pair<std::string, models::stats::Stats>>& breakdown) {
    models::stats::Stats stats;
    for (const auto& [cause, statsToAdd] : breakdown) {
        (void)cause;
        stats.add(statsToAdd);
    }
    return stats;
}

const models::ruleset::tile::Terrain* TileStatFunctions::getRiverTerrain() const {
    if (!riverTerrainCached_) {
        riverTerrainCache_ =
            tile.ruleset != nullptr ? tile.ruleset->terrains.getPtr(std::string(kConstRiver))
                                    : nullptr;
        riverTerrainCached_ = true;
    }
    return riverTerrainCache_;
}

models::stats::Stats TileStatFunctions::getTileStats(
    const civilization::Civilization* observingCiv) const {
    return getTileStats(tile.getCity(), observingCiv);
}

models::stats::Stats TileStatFunctions::getTileStats(
    const city::City* city,
    const civilization::Civilization* observingCiv) const {
    return runTimed("getTileStats", [&]() {
        auto statsBreakdown = getTileStatsBreakdown(city, observingCiv);

        const std::optional<std::string> improvement = tile.getUnpillagedImprovement();
        const RoadStatus road = tile.getUnpillagedRoad();
        const std::string& roadName = RoadStatusUtil::name(road);

        const auto percentageStats = getTilePercentageStats(observingCiv, city);
        for (auto& [cause, stats] : statsBreakdown) {
            TilePercentageCategory tileType = TilePercentageCategory::Terrain;
            if (improvement.has_value() && cause == *improvement) {
                tileType = TilePercentageCategory::Improvement;
            } else if (cause == roadName) {
                tileType = TilePercentageCategory::Road;
            }
            const auto it = percentageStats.find(tileType);
            if (it != percentageStats.end()) {
                for (const auto& [stat, value] : it->second) {
                    stats[stat] *= toPercent(value);
                }
            }
        }

        return toStats(statsBreakdown);
    });
}

std::vector<std::pair<std::string, models::stats::Stats>>
TileStatFunctions::getTileStatsBreakdown(
    const city::City* city,
    const civilization::Civilization* observingCiv) const {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
    const models::ruleset::unique::GameContext gameContext(
        models::ruleset::unique::GameContext::Params{
            .civInfo = const_cast<civilization::Civilization*>(observingCiv),
            .city = const_cast<city::City*>(city),
            .tile = &tile});

    auto listOfStats = getTerrainStatsBreakdown(gameContext);

    const bool otherYieldsIgnored = std::any_of(
        tile.allTerrains.begin(),
        tile.allTerrains.end(),
        [&](const models::ruleset::tile::Terrain* terrain) {
            return terrain != nullptr &&
                   terrain->hasUnique(models::ruleset::unique::UniqueType::NullifyYields,
                                      gameContext);
        });

    const models::ruleset::tile::TileImprovement* improvement =
        otherYieldsIgnored ? nullptr : tile.getUnpillagedTileImprovement();
    models::stats::Stats improvementStats =
        improvement != nullptr ? improvement->cloneStats() : models::stats::Stats::zero();

    const models::ruleset::tile::TileImprovement* road =
        otherYieldsIgnored ? nullptr : tile.getUnpillagedRoadImprovement();
    models::stats::Stats roadStats =
        road != nullptr ? road->cloneStats() : models::stats::Stats::zero();

    if (city != nullptr && hooks.forEachCityMatchingUnique) {
        const auto addStats = [&](const models::ruleset::unique::Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            const std::string& tileType = unique.params[1];
            if (improvement != nullptr && improvement->matchesFilter(tileType, gameContext)) {
                improvementStats.add(unique.stats());
            } else if (tile.matchesFilter(tileType, observingCiv)) {
                const std::string sourceName = unique.sourceObjectName.value_or("null");
                listOfStats.emplace_back(
                    "{" + sourceName + "} ({" + unique.getDisplayText() + "})", unique.stats());
            } else if (road != nullptr && road->matchesFilter(tileType, gameContext)) {
                roadStats.add(unique.stats());
            }
        };

        hooks.forEachCityMatchingUnique(
            *city,
            models::ruleset::unique::UniqueType::StatsFromTiles,
            gameContext,
            [&](const models::ruleset::unique::Unique& unique) {
                if (unique.params.size() >= 3 &&
                    cityMatchesInFilter(hooks, *city, unique.params[2])) {
                    addStats(unique);
                }
            });

        hooks.forEachCityMatchingUnique(
            *city, models::ruleset::unique::UniqueType::StatsFromObject, gameContext, addStats);

        hooks.forEachCityMatchingUnique(
            *city,
            models::ruleset::unique::UniqueType::StatsFromTilesWithout,
            gameContext,
            [&](const models::ruleset::unique::Unique& unique) {
                if (unique.params.size() >= 4 &&
                    cityMatchesInFilter(hooks, *city, unique.params[3]) &&
                    !tile.matchesFilter(unique.params[2])) {
                    addStats(unique);
                }
            });
    }

    if (tile.isAdjacentToRiver()) {
        const models::ruleset::tile::Terrain* river = getRiverTerrain();
        if (river == nullptr) {
            // Fallback for legacy mods without an explicit River terrain definition
            listOfStats.emplace_back(
                std::string(kConstRiver),
                models::stats::Stats(models::stats::Stats::Values{.gold = 1.0f}));
        } else {
            auto riverStats = getSingleTerrainStats(*river, gameContext);
            for (auto& entry : riverStats) {
                listOfStats.push_back(std::move(entry));
            }
        }
    }

    models::stats::Stats minimumStats =
        tile.isCityCenter() ? models::stats::Stats::defaultCityCenterMinimum()
                            : models::stats::Stats::zero();

    if (observingCiv != nullptr) {
        // Resource base yields
        const models::ruleset::tile::TileResource* resource = tile.getTileResource();
        if (canCivSeeResource(hooks, *observingCiv, resource)) {
            listOfStats.emplace_back(resource->name,
                                     static_cast<const models::stats::Stats&>(*resource));
        }

        if (improvement != nullptr) {
            improvementStats.add(getExtraImprovementStats(*improvement, *observingCiv, city));
        }

        if (road != nullptr) {
            roadStats.add(getExtraImprovementStats(*road, *observingCiv, city));
        }

        if (improvement != nullptr) {
            const auto minUniques = improvement->getMatchingUniques(
                models::ruleset::unique::UniqueType::EnsureMinimumStats, gameContext);
            if (!minUniques.empty() && minUniques.front() != nullptr) {
                minimumStats = minUniques.front()->stats();
            }
        }
    }

    if (road != nullptr) {
        listOfStats.emplace_back(road->name, roadStats);
    }
    if (improvement != nullptr) {
        listOfStats.emplace_back(improvement->name, improvementStats);
    }

    const models::stats::Stats statsFromMinimum =
        missingFromMinimum(toStats(listOfStats), minimumStats);
    listOfStats.emplace_back("Minimum", statsFromMinimum);

    if (observingCiv != nullptr && isCivInGoldenAge(hooks, *observingCiv) &&
        toStats(listOfStats).gold != 0.0f) {
        listOfStats.emplace_back(
            "Golden Age", models::stats::Stats(models::stats::Stats::Values{.gold = 1.0f}));
    }

    // Clone all non-empty entries so callers can safely mutate the returned breakdown
    std::vector<std::pair<std::string, models::stats::Stats>> filtered;
    filtered.reserve(listOfStats.size());
    for (const auto& [label, entryStats] : listOfStats) {
        if (!entryStats.isEmpty()) {
            filtered.emplace_back(label, entryStats.clone());
        }
    }
    return filtered;
}

models::stats::Stats TileStatFunctions::missingFromMinimum(
    const models::stats::Stats& current,
    const models::stats::Stats& minimumStats) {
    // Iterate all Stat entries directly (Stats iterator skips zero values)
    models::stats::Stats missingStats;
    for (models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if (current[stat] < minimumStats[stat]) {
            missingStats[stat] = minimumStats[stat] - current[stat];
        }
    }
    return missingStats;
}

std::vector<std::pair<std::string, models::stats::Stats>>
TileStatFunctions::getSingleTerrainStats(
    const models::ruleset::tile::Terrain& terrain,
    const models::ruleset::unique::GameContext& gameContext) {
    std::vector<std::pair<std::string, models::stats::Stats>> list;
    list.emplace_back(terrain.name, static_cast<const models::stats::Stats&>(terrain));

    terrain.forEachMatchingUnique(
        models::ruleset::unique::UniqueType::Stats,
        gameContext,
        [&](const models::ruleset::unique::Unique& unique) {
            list.emplace_back(terrain.name + ": " + unique.getDisplayText(), unique.stats());
        });
    return list;
}

std::vector<std::pair<std::string, models::stats::Stats>>
TileStatFunctions::getTerrainStatsBreakdown(
    const models::ruleset::unique::GameContext& gameContext) const {
    std::vector<std::pair<std::string, models::stats::Stats>> list;

    // allTerrains iterates over base terrain, natural wonder, then terrain features
    for (const models::ruleset::tile::Terrain* terrain : tile.allTerrains) {
        if (terrain == nullptr) {
            continue;
        }
        auto terrainStats = getSingleTerrainStats(*terrain, gameContext);
        if (terrain->hasUnique(models::ruleset::unique::UniqueType::NullifyYields, gameContext)) {
            return terrainStats;
        }
        if (terrain->overrideStats) {
            list = std::move(terrainStats);
        } else {
            for (auto& entry : terrainStats) {
                list.push_back(std::move(entry));
            }
        }
    }
    return list;
}

std::map<TileStatFunctions::TilePercentageCategory, models::stats::Stats>
TileStatFunctions::getTilePercentageStats(
    const civilization::Civilization* observingCiv,
    const city::City* city) const {
    return runTimed("TileStatFunctions.getTilePercentageStats", [&]() {
        const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
        models::stats::Stats terrainStats;
        const models::ruleset::unique::GameContext gameContext(
            models::ruleset::unique::GameContext::Params{
                .civInfo = const_cast<civilization::Civilization*>(observingCiv),
                .city = const_cast<city::City*>(city),
                .tile = &tile});

        const models::ruleset::tile::TileImprovement* improvement =
            tile.getUnpillagedTileImprovement();
        models::stats::Stats improvementStats;

        const models::ruleset::tile::TileImprovement* road = tile.getUnpillagedRoadImprovement();
        models::stats::Stats roadStats;

        const auto addStats = [&](const std::string& filter, models::stats::Stat stat, float amount) {
            if (improvement != nullptr && improvement->matchesFilter(filter, gameContext)) {
                improvementStats.add(stat, amount);
            } else if (tile.matchesFilter(filter, observingCiv)) {
                terrainStats.add(stat, amount);
            } else if (road != nullptr && road->matchesFilter(filter, gameContext)) {
                roadStats.add(stat, amount);
            }
        };

        if (city != nullptr) {
            if (hooks.forEachCityMatchingUnique) {
                hooks.forEachCityMatchingUnique(
                    *city,
                    models::ruleset::unique::UniqueType::StatPercentFromObject,
                    gameContext,
                    [&](const models::ruleset::unique::Unique& unique) {
                        if (unique.params.size() >= 3) {
                            addStats(unique.params[2],
                                     models::stats::StatUtil::valueOf(unique.params[1]),
                                     parseStrictFloat(unique.params[0]));
                        }
                    });
                hooks.forEachCityMatchingUnique(
                    *city,
                    models::ruleset::unique::UniqueType::AllStatsPercentFromObject,
                    gameContext,
                    [&](const models::ruleset::unique::Unique& unique) {
                        if (unique.params.size() >= 2) {
                            const float amount = parseStrictFloat(unique.params[0]);
                            for (models::stats::Stat stat : models::stats::StatUtil::entries()) {
                                addStats(unique.params[1], stat, amount);
                            }
                        }
                    });
            }
        } else if (observingCiv != nullptr) {
            if (hooks.forEachCivMatchingUnique) {
                hooks.forEachCivMatchingUnique(
                    *observingCiv,
                    models::ruleset::unique::UniqueType::StatPercentFromObject,
                    gameContext,
                    [&](const models::ruleset::unique::Unique& unique) {
                        if (unique.params.size() >= 3) {
                            addStats(unique.params[2],
                                     models::stats::StatUtil::valueOf(unique.params[1]),
                                     parseStrictFloat(unique.params[0]));
                        }
                    });
                hooks.forEachCivMatchingUnique(
                    *observingCiv,
                    models::ruleset::unique::UniqueType::AllStatsPercentFromObject,
                    gameContext,
                    [&](const models::ruleset::unique::Unique& unique) {
                        if (unique.params.size() >= 2) {
                            const float amount = parseStrictFloat(unique.params[0]);
                            for (models::stats::Stat stat : models::stats::StatUtil::entries()) {
                                addStats(unique.params[1], stat, amount);
                            }
                        }
                    });
            }
        }

        std::map<TilePercentageCategory, models::stats::Stats> result;
        result[TilePercentageCategory::Terrain] = terrainStats;
        result[TilePercentageCategory::Improvement] = improvementStats;
        result[TilePercentageCategory::Road] = roadStats;
        return result;
    });
}

float TileStatFunctions::getTileStartScore(
    const models::stats::Stats& cityCenterMinStats) const {
    float sum = 0.0f;
    const std::vector<Tile*>& tileNeighbors = tile.neighbors();

    tile.forEachTileInDistance(2, [&](Tile& closeTile) {
        const float tileYield = closeTile.stats.getTileStartYield(
            &closeTile == &tile ? cityCenterMinStats : models::stats::Stats::zero());
        sum += tileYield;
        if (std::find(tileNeighbors.begin(), tileNeighbors.end(), &closeTile) !=
            tileNeighbors.end()) {
            sum += tileYield;
        }
    });

    if (tile.isHill()) {
        sum -= 2.0f;
    }
    if (tile.isAdjacentToRiver()) {
        sum += 2.0f;
    }
    if (std::any_of(tileNeighbors.begin(), tileNeighbors.end(), [](const Tile* neighbor) {
            return neighbor != nullptr && neighbor->isBaseTerrainObjectInitialized() &&
                   neighbor->getBaseTerrain().isMountain();
        })) {
        sum += 2.0f;
    }
    if (tile.isAdjacentToCoast()) {
        sum += 3.0f;
    }
    if (!tile.isAdjacentToCoast() &&
        std::any_of(tileNeighbors.begin(), tileNeighbors.end(), [](const Tile* neighbor) {
            return neighbor != nullptr && neighbor->isAdjacentToCoast();
        })) {
        sum -= 7.0f;
    }

    return sum;
}

float TileStatFunctions::getTileStartYield(const models::stats::Stats& minimumStats) const {
    models::stats::Stats total = toStats(getTerrainStatsBreakdown());
    if (const models::ruleset::tile::TileResource* res = tile.getTileResource(); res != nullptr) {
        total.add(static_cast<const models::stats::Stats&>(*res));
    }
    total.add(missingFromMinimum(total, minimumStats));
    return total.food + total.production + total.gold;
}

models::stats::Stats TileStatFunctions::getStatDiffForImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    const civilization::Civilization& observingCiv,
    const city::City* city,
    const models::stats::Stats* currentTileStats) const {
    const models::stats::Stats currentStats =
        currentTileStats != nullptr ? *currentTileStats : getTileStats(city, &observingCiv);

    Tile tileClone = tile.clone(false);
    tileClone.setTerrainTransients();

    tileClone.setImprovement(improvement.name);
    const models::stats::Stats futureStats = tileClone.stats.getTileStats(city, &observingCiv);

    return futureStats.minus(currentStats);
}

models::stats::Stats TileStatFunctions::getExtraImprovementStats(
    const models::ruleset::tile::TileImprovement& improvement,
    const civilization::Civilization& observingCiv,
    const city::City* city) const {
    return runTimed("TileStatFunctions.getExtraImprovementStats", [&]() {
        const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
        models::stats::Stats stats;

        const models::ruleset::tile::TileResource* resource = tile.getTileResource();
        if (canCivSeeResource(hooks, observingCiv, resource) &&
            resource->isImprovedBy(improvement.name) &&
            resource->improvementStats.has_value()) {
            stats.add(*resource->improvementStats);
        }

        const models::ruleset::unique::GameContext conditionalState(
            models::ruleset::unique::GameContext::Params{
                .civInfo = const_cast<civilization::Civilization*>(&observingCiv),
                .city = const_cast<city::City*>(city),
                .tile = &tile});

        improvement.forEachMatchingUnique(
            models::ruleset::unique::UniqueType::Stats,
            conditionalState,
            [&](const models::ruleset::unique::Unique& unique) { stats.add(unique.stats()); });

        improvement.forEachMatchingUnique(
            models::ruleset::unique::UniqueType::ImprovementStatsForAdjacencies,
            conditionalState,
            [&](const models::ruleset::unique::Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                const std::string& adjacent = unique.params[1];
                int numberOfBonuses = 0;
                for (const Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr &&
                        (neighbor->matchesFilter(adjacent, &observingCiv) ||
                         RoadStatusUtil::name(neighbor->getUnpillagedRoad()) == adjacent)) {
                        ++numberOfBonuses;
                    }
                }
                stats.add(unique.stats().times(static_cast<float>(numberOfBonuses)));
            });

        improvement.forEachMatchingUnique(
            models::ruleset::unique::UniqueType::ImprovementStatsOnTile,
            conditionalState,
            [&](const models::ruleset::unique::Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                const std::string& param = unique.params[1];
                if (tile.matchesFilter(param) ||
                    (param == kConstFreshWater && tile.isAdjacentTo(kConstFreshWater)) ||
                    (param == kNonFreshWater && !tile.isAdjacentTo(kConstFreshWater))) {
                    stats.add(unique.stats());
                }
            });

        return stats;
    });
}

} // namespace unciv::logic::map::tile
