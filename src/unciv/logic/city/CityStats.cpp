#include "unciv/logic/city/CityStats.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::logic::city {

namespace {

using map::tile::RoadStatus;
using map::tile::Tile;
using models::Counter;
using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::Ruleset;
using models::ruleset::Specialist;
using models::ruleset::nation::Difficulty;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::StatMap;
using models::stats::Stats;
using models::stats::StatUtil;

constexpr float toPercent(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

int safeFloatToInt(float value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

int safeDoubleToInt(double value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

void runTimed(const City::RuntimeHooks& hooks,
              std::string_view spanName,
              const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.timeThis) {
        mapUnitHooks.timeThis(spanName, body);
        return;
    }
    body();
}

GameInfo* resolveCivGameInfo(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

City* resolveCivCapital(const City::RuntimeHooks& hooks,
                        const civilization::Civilization& civ) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivCapital) {
        return const_cast<City*>(condHooks.getCivCapital(civ));
    }
    if (hooks.getCivCities) {
        for (City* c : hooks.getCivCities(civ)) {
            if (c != nullptr && c->isCapital()) {
                return c;
            }
        }
    }
    return nullptr;
}

std::vector<City*> resolveCivCities(const City::RuntimeHooks& hooks,
                                    const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivCities) {
        return mapUnitHooks.getCivCities(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivCities) {
        return buildingHooks.getCivCities(civ);
    }
    return {};
}

GameContext resolveCivState(const City::RuntimeHooks& hooks,
                            const civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivState) {
        return mapUnitHooks.getCivState(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivState) {
        return buildingHooks.getCivState(civ);
    }
    return GameContext(const_cast<civilization::Civilization*>(&civ));
}

std::vector<const Unique*> resolveCivMatchingUniques(const City::RuntimeHooks& hooks,
                                                     const civilization::Civilization& civ,
                                                     UniqueType uniqueType) {
    const GameContext civState = resolveCivState(hooks, civ);
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, civState);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        return buildingHooks.getCivMatchingUniques(civ, uniqueType, civState);
    }
    std::vector<const Unique*> out;
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(
            civ, uniqueType, civState, [&](const Unique& u) { out.push_back(&u); });
    }
    return out;
}

void resolveForEachCivMatchingUnique(const City::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     UniqueType uniqueType,
                                     const std::function<void(const Unique&)>& op) {
    const GameContext civState = resolveCivState(hooks, civ);
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, civState, op);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, civState, op);
        return;
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCivMatchingUnique) {
        mapUnitHooks.forEachCivMatchingUnique(civ, uniqueType, civState, op);
        return;
    }
    for (const Unique* u : resolveCivMatchingUniques(hooks, civ, uniqueType)) {
        if (u != nullptr) {
            op(*u);
        }
    }
}

bool resolveCivIsTechResearched(const City::RuntimeHooks& hooks,
                                const civilization::Civilization& civ,
                                std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.civIsTechResearched) {
        return buildingHooks.civIsTechResearched(civ, techName);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    return false;
}

bool resolveIsCivHuman(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.isCivHuman) {
        return buildingHooks.isCivHuman(civ);
    }
    return false;
}

bool resolveIsCivInGoldenAge(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.isCivInGoldenAge) {
        return hooks.isCivInGoldenAge(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.isCivInGoldenAge) {
        return tileHooks.isCivInGoldenAge(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.isCivInGoldenAge) {
        return condHooks.isCivInGoldenAge(civ);
    }
    return false;
}

int resolveCivHappiness(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivHappiness) {
        return hooks.getCivHappiness(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivHappiness) {
        return condHooks.getCivHappiness(civ);
    }
    return 0;
}

const Difficulty* resolveCivDifficulty(const City::RuntimeHooks& hooks,
                                       const civilization::Civilization& civ) {
    if (hooks.getCivDifficulty) {
        return hooks.getCivDifficulty(civ);
    }
    return nullptr;
}

const Difficulty* resolveGameInfoDifficulty(const City::RuntimeHooks& hooks,
                                            const GameInfo* gameInfo) {
    if (gameInfo != nullptr && hooks.getGameInfoDifficulty) {
        return hooks.getGameInfoDifficulty(*gameInfo);
    }
    return nullptr;
}

} // namespace

// ============================================================================
// StatTreeNode
// ============================================================================

void StatTreeNode::setInnerStat(Stat stat, float value) {
    if (!innerStats_.has_value()) {
        innerStats_ = Stats();
    }
    (*innerStats_)[stat] = value;
}

void StatTreeNode::addInnerStats(const Stats& stats) {
    if (!innerStats_.has_value()) {
        innerStats_ = stats.clone(); // Copy the stats instead of referencing them
    } else {
        innerStats_->add(stats); // Accumulate when adding multiple stats to the same leaf
    }
}

void StatTreeNode::addStatsAtDepth(const Stats& newStats,
                                   const std::vector<std::string>& hierarchyList,
                                   std::size_t depth) {
    if (depth >= hierarchyList.size()) {
        addInnerStats(newStats);
        return;
    }
    const std::string& childName = hierarchyList[depth];
    if (!children.contains(childName)) {
        children.put(childName, StatTreeNode());
    }
    children.at(childName).addStatsAtDepth(newStats, hierarchyList, depth + 1);
}

void StatTreeNode::addStats(const Stats* newStats, const std::vector<std::string>& hierarchyList) {
    if (newStats == nullptr || newStats->isEmpty()) {
        return;
    }
    addStatsAtDepth(*newStats, hierarchyList, 0);
}

void StatTreeNode::addStats(const Stats& newStats, const std::vector<std::string>& hierarchyList) {
    addStats(&newStats, hierarchyList);
}

void StatTreeNode::addStats(const std::optional<Stats>& newStats,
                            const std::vector<std::string>& hierarchyList) {
    if (newStats.has_value()) {
        addStats(&(*newStats), hierarchyList);
    }
}

void StatTreeNode::add(const StatTreeNode& otherTree) {
    if (otherTree.innerStats_.has_value()) {
        addInnerStats(*otherTree.innerStats_);
    }
    for (const auto& [key, value] : otherTree.children) {
        if (!children.contains(key)) {
            children.put(key, value.clone());
        } else {
            children.at(key).add(value);
        }
    }
}

StatTreeNode StatTreeNode::clone() const {
    StatTreeNode copy;
    if (innerStats_.has_value()) {
        copy.innerStats_ = innerStats_->clone();
    }
    for (const auto& [key, value] : children) {
        copy.children.put(key, value.clone());
    }
    return copy;
}

Stats StatTreeNode::totalStats() const {
    Stats toReturn;
    if (innerStats_.has_value()) {
        toReturn.add(*innerStats_);
    }
    for (const auto& [key, child] : children) {
        (void)key;
        toReturn.add(child.totalStats());
    }
    return toReturn;
}

// ============================================================================
// CityStats
// ============================================================================

City& CityStats::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityStats.city has not been initialized");
    }
    return *city;
}

const City& CityStats::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityStats.city has not been initialized");
    }
    return *city;
}

Stats CityStats::getStatsFromTradeRoute() const {
    const City& targetCity = getCity();
    Stats stats;
    if (targetCity.civ == nullptr) {
        return stats;
    }
    const auto hooks = City::getRuntimeHooks();
    const City* capitalForTradeRoutePurposes = resolveCivCapital(hooks, *targetCity.civ);
    if (capitalForTradeRoutePurposes != nullptr &&
        &targetCity != capitalForTradeRoutePurposes &&
        targetCity.isConnectedToCapital()) {
        // Calculated by http://civilization.wikia.com/wiki/Trade_route_(Civ5)
        stats.gold =
            static_cast<float>(capitalForTradeRoutePurposes->population.population) * 0.15f +
            static_cast<float>(targetCity.population.population) * 1.1f - 1.0f;
        targetCity.forEachMatchingUnique(UniqueType::StatsFromTradeRoute,
                                         [&](const Unique& unique) { stats.add(unique.stats()); });
        Stats percentageStats;
        targetCity.forEachMatchingUnique(UniqueType::StatPercentFromTradeRoutes,
                                         [&](const Unique& unique) {
                                             if (unique.params.size() >= 2) {
                                                 percentageStats[StatUtil::valueOf(unique.params[1])] +=
                                                     parseFloatStrict(unique.params[0]);
                                             }
                                         });
        for (const Stat stat : StatUtil::entries()) {
            if (stats[stat] != 0.0f) {
                stats[stat] *= toPercent(percentageStats[stat]);
            }
        }
    }
    return stats;
}

std::optional<Stats> CityStats::getStatsFromProduction(float production) const {
    const City& targetCity = getCity();
    // Single read: the queue can change between two reads
    const std::string currentName = targetCity.cityConstructions.currentConstructionName();
    if (StatUtil::isStat(currentName)) {
        Stats stats;
        const Stat stat = StatUtil::valueOf(currentName);
        stats[stat] = production * getStatConversionRate(stat);
        return stats;
    }
    return std::nullopt;
}

float CityStats::getStatConversionRate(Stat stat) const {
    const City& targetCity = getCity();
    float conversionRate = 1.0f / 4.0f;
    if (targetCity.civ == nullptr) {
        return conversionRate;
    }
    const auto hooks = City::getRuntimeHooks();
    const std::string& statNameStr = StatUtil::name(stat);
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, *targetCity.civ, UniqueType::ProductionToStatConversionBonus)) {
        if (unique != nullptr && unique->params.size() >= 2 && unique->params[0] == statNameStr) {
            conversionRate *= toPercent(parseFloatStrict(unique->params[1]));
            break;
        }
    }
    return conversionRate;
}

std::optional<Stats> CityStats::getStatPercentBonusesFromRailroad() const {
    const City& targetCity = getCity();
    const Ruleset* ruleset = targetCity.getRulesetOrNull();
    if (ruleset == nullptr || targetCity.civ == nullptr) {
        return std::nullopt;
    }
    const TileImprovement* railroadImprovement = ruleset->railroadImprovement();
    if (railroadImprovement == nullptr) {
        return std::nullopt; // for mods
    }
    const std::optional<std::string>& techEnablingRailroad = railroadImprovement->techRequired;
    const auto hooks = City::getRuntimeHooks();
    // If we conquered enemy cities connected by railroad, but we don't yet have that tech,
    // we shouldn't get bonuses: the tracks are laid out but we cannot operate them.
    if ((!techEnablingRailroad.has_value() ||
         resolveCivIsTechResearched(hooks, *targetCity.civ, *techEnablingRailroad)) &&
        (targetCity.isCapital() || isConnectedToCapital(RoadStatus::Railroad))) {
        return Stats(Stats::Values{.production = 25.0f});
    }
    return std::nullopt;
}

std::optional<Stats> CityStats::getStatPercentBonusesFromPuppetCity() const {
    const City& targetCity = getCity();
    if (!targetCity.isPuppet) {
        return std::nullopt;
    }
    return Stats(Stats::Values{.science = -25.0f, .culture = -25.0f});
}

StatMap CityStats::getGrowthBonus(float totalFood) const {
    const City& targetCity = getCity();
    StatMap growthSources;
    // "[amount]% growth [inCityFilter]"
    targetCity.forEachMatchingUnique(
        UniqueType::GrowthPercentBonus, targetCity.state, [&](const Unique& unique) {
            if (unique.params.size() < 2 || !targetCity.matchesInFilter(unique.params[1])) {
                return;
            }
            growthSources.add(
                unique.getSourceNameForUser(),
                Stats(Stats::Values{.food = parseFloatStrict(unique.params[0]) / 100.0f * totalFood}));
        });
    return growthSources;
}

bool CityStats::hasExtraAnnexUnhappiness() const {
    const City& targetCity = getCity();
    if (targetCity.civ == targetCity.getFoundingCivObject() || targetCity.isPuppet) {
        return false;
    }
    return !targetCity.containsBuildingUnique(UniqueType::RemovesAnnexUnhappiness);
}

Stats CityStats::getStatsOfSpecialist(const std::string& specialistName) const {
    const City& targetCity = getCity();
    const Ruleset* ruleset = targetCity.getRulesetOrNull();
    if (ruleset == nullptr) {
        return Stats();
    }
    const Specialist* specialist = ruleset->specialists.getPtr(specialistName);
    if (specialist == nullptr) {
        return Stats();
    }
    Stats stats = specialist->cloneStats();
    targetCity.forEachMatchingUnique(
        UniqueType::StatsFromSpecialist, targetCity.state, [&](const Unique& unique) {
            if (unique.params.size() >= 2 && targetCity.matchesInFilter(unique.params[1])) {
                stats.add(unique.stats());
            }
        });
    targetCity.forEachMatchingUnique(
        UniqueType::StatsFromObject, targetCity.state, [&](const Unique& unique) {
            if (unique.params.size() >= 2 && unique.params[1] == specialistName) {
                stats.add(unique.stats());
            }
        });
    return stats;
}

Stats CityStats::getStatsFromSpecialists(const Counter<std::string>& specialists) const {
    Stats stats;
    // Snapshot entries to avoid concurrent modification when calculating construction costs
    std::vector<std::pair<std::string, int>> snapshot;
    for (const auto& [key, value] : specialists) {
        if (value > 0) {
            snapshot.emplace_back(key, value);
        }
    }
    for (const auto& [key, value] : snapshot) {
        stats.add(getStatsOfSpecialist(key) * static_cast<float>(value));
    }
    return stats;
}

StatTreeNode CityStats::getStatsFromUniquesBySource() const {
    const City& targetCity = getCity();
    StatTreeNode sourceToStats;

    std::vector<const Unique*> cityStateStatsMultipliers;
    if (targetCity.civ != nullptr) {
        cityStateStatsMultipliers = resolveCivMatchingUniques(
            City::getRuntimeHooks(), *targetCity.civ, UniqueType::BonusStatsFromCityStates);
    }

    auto addUniqueStats = [&](const Unique& unique) {
        Stats stats = unique.stats().clone();
        if (unique.sourceObjectType == UniqueTarget::CityState) {
            for (const Unique* multiplierUnique : cityStateStatsMultipliers) {
                if (multiplierUnique != nullptr && multiplierUnique->params.size() >= 2) {
                    stats[StatUtil::valueOf(multiplierUnique->params[1])] *=
                        toPercent(parseFloatStrict(multiplierUnique->params[0]));
                }
            }
        }
        sourceToStats.addStats(
            stats, unique.getSourceNameForUser(), unique.sourceObjectName.value_or(""));
    };

    targetCity.forEachMatchingUnique(UniqueType::StatsPerCity, [&](const Unique& unique) {
        if (unique.params.size() >= 2 && targetCity.matchesInFilter(unique.params[1])) {
            addUniqueStats(unique);
        }
    });

    // "[stats] per [amount] population [inCityFilter]"
    targetCity.forEachMatchingUnique(UniqueType::StatsPerPopulation, [&](const Unique& unique) {
        if (unique.params.size() >= 3 && targetCity.matchesInFilter(unique.params[2])) {
            const int divisor = parseIntStrict(unique.params[1]);
            if (divisor != 0) {
                const float amountOfEffects =
                    static_cast<float>(targetCity.population.population / divisor);
                sourceToStats.addStats(unique.stats().times(amountOfEffects),
                                       unique.getSourceNameForUser(),
                                       unique.sourceObjectName.value_or(""));
            }
        }
    });

    targetCity.forEachMatchingUnique(
        UniqueType::StatsFromCitiesOnSpecificTiles, [&](const Unique& unique) {
            if (unique.params.size() >= 2 && targetCity.getCenterTileOrNull() != nullptr &&
                targetCity.getCenterTile().matchesTerrainFilter(unique.params[1], targetCity.civ)) {
                addUniqueStats(unique);
            }
        });

    return sourceToStats;
}

std::optional<Stats> CityStats::getStatPercentBonusesFromGoldenAge(bool isGoldenAge) {
    if (!isGoldenAge) {
        return std::nullopt;
    }
    return Stats(Stats::Values{.production = 20.0f, .culture = 20.0f});
}

StatTreeNode CityStats::getStatsPercentBonusesFromUniquesBySource(
    const IConstruction& currentConstruction) const {
    const City& targetCity = getCity();
    StatTreeNode sourceToStats;

    auto addUniqueStats = [&](const Unique& unique, Stat stat, float amount) {
        Stats stats;
        stats.add(stat, amount);
        sourceToStats.addStats(
            stats, unique.getSourceNameForUser(), unique.sourceObjectName.value_or(""));
    };

    targetCity.forEachMatchingUnique(UniqueType::StatPercentBonus, [&](const Unique& unique) {
        if (unique.params.size() >= 2) {
            addUniqueStats(
                unique, StatUtil::valueOf(unique.params[1]), parseFloatStrict(unique.params[0]));
        }
    });

    targetCity.forEachMatchingUnique(UniqueType::StatPercentBonusCities, [&](const Unique& unique) {
        if (unique.params.size() >= 3 && targetCity.matchesInFilter(unique.params[2])) {
            addUniqueStats(
                unique, StatUtil::valueOf(unique.params[1]), parseFloatStrict(unique.params[0]));
        }
    });

    std::vector<const Unique*> uniquesToCheck;
    const auto* buildingPtr = dynamic_cast<const Building*>(&currentConstruction);
    const auto* unitPtr = dynamic_cast<const BaseUnit*>(&currentConstruction);
    if (unitPtr != nullptr) {
        uniquesToCheck = targetCity.getMatchingUniques(UniqueType::PercentProductionUnits);
    } else if (buildingPtr != nullptr && buildingPtr->type() != Building::BuildingType::Building) {
        uniquesToCheck = targetCity.getMatchingUniques(UniqueType::PercentProductionWonders);
    } else if (buildingPtr != nullptr && buildingPtr->type() == Building::BuildingType::Building) {
        uniquesToCheck = targetCity.getMatchingUniques(UniqueType::PercentProductionBuildings);
    }

    for (const Unique* unique : uniquesToCheck) {
        if (unique != nullptr && unique->params.size() >= 3 &&
            constructionMatchesFilter(currentConstruction, unique->params[1]) &&
            targetCity.matchesInFilter(unique->params[2])) {
            addUniqueStats(*unique, Stat::Production, parseFloatStrict(unique->params[0]));
        }
    }

    targetCity.forEachMatchingUnique(
        UniqueType::StatPercentFromReligionFollowers, [&](const Unique& unique) {
            if (unique.params.size() >= 3) {
                const float rawAmount =
                    parseFloatStrict(unique.params[0]) *
                    static_cast<float>(targetCity.religion.getFollowersOfMajorityReligion());
                const float cap = parseFloatStrict(unique.params[2]);
                addUniqueStats(unique, StatUtil::valueOf(unique.params[1]), std::min(rawAmount, cap));
            }
        });

    if (buildingPtr != nullptr && targetCity.civ != nullptr) {
        const City* capital = resolveCivCapital(City::getRuntimeHooks(), *targetCity.civ);
        if (capital != nullptr && capital->cityConstructions.isBuilt(buildingPtr->name)) {
            targetCity.forEachMatchingUnique(
                UniqueType::PercentProductionBuildingsInCapital, [&](const Unique& unique) {
                    if (!unique.params.empty()) {
                        addUniqueStats(unique, Stat::Production, parseFloatStrict(unique.params[0]));
                    }
                });
        }
    }

    return sourceToStats;
}

std::optional<Stats> CityStats::getStatPercentBonusesFromUnitSupply() const {
    const City& targetCity = getCity();
    if (targetCity.civ == nullptr) {
        return std::nullopt;
    }
    const auto hooks = City::getRuntimeHooks();
    const int supplyDeficit =
        hooks.getCivUnitSupplyDeficit ? hooks.getCivUnitSupplyDeficit(*targetCity.civ) : 0;
    if (supplyDeficit > 0) {
        const float penalty = hooks.getCivUnitSupplyProductionPenalty
                                  ? hooks.getCivUnitSupplyProductionPenalty(*targetCity.civ)
                                  : 0.0f;
        return Stats(Stats::Values{.production = penalty});
    }
    return std::nullopt;
}

bool CityStats::constructionMatchesFilter(const IConstruction& construction,
                                          std::string_view filter) const {
    const GameContext& state = getCity().state;
    if (const auto* building = dynamic_cast<const Building*>(&construction)) {
        return building->matchesFilter(filter, state);
    }
    if (const auto* unit = dynamic_cast<const BaseUnit*>(&construction)) {
        return unit->matchesFilter(filter, state);
    }
    return false;
}

bool CityStats::isConnectedToCapital(RoadStatus roadType) const {
    const City& targetCity = getCity();
    if (targetCity.civ == nullptr) {
        return false;
    }
    const auto hooks = City::getRuntimeHooks();
    if (resolveCivCities(hooks, *targetCity.civ).size() < 2) {
        return false; // first city
    }

    // Railroad, or harbor from railroad
    if (roadType == RoadStatus::Railroad) {
        return targetCity.isConnectedToCapital(
            [](const gdx::OrderedSet<CapitalConnectionMedium>& mediums) {
                for (const CapitalConnectionMedium medium : mediums) {
                    if (capitalConnectionMediumRoadType(medium) == RoadStatus::Railroad) {
                        return true;
                    }
                }
                return false;
            });
    }
    return targetCity.isConnectedToCapital();
}

RoadStatus CityStats::getRoadTypeOfConnectionToCapital() const {
    const City& targetCity = getCity();
    if (targetCity.civ == nullptr) {
        return RoadStatus::None;
    }
    const auto hooks = City::getRuntimeHooks();
    if (!hooks.getCivCityCapitalConnectionMediums) {
        return RoadStatus::None;
    }
    const auto mediumsOpt = hooks.getCivCityCapitalConnectionMediums(*targetCity.civ, targetCity);
    if (!mediumsOpt.has_value() || mediumsOpt->empty()) {
        return RoadStatus::None;
    }
    RoadStatus best = RoadStatus::None;
    bool hasAny = false;
    for (const CapitalConnectionMedium medium : *mediumsOpt) {
        const RoadStatus candidate = capitalConnectionMediumRoadType(medium);
        if (!hasAny || static_cast<int>(candidate) > static_cast<int>(best)) {
            best = candidate;
            hasAny = true;
        }
    }
    return best;
}

float CityStats::getBuildingMaintenanceCosts() const {
    const City& targetCity = getCity();
    float buildingsMaintenance =
        targetCity.cityConstructions.getMaintenanceCosts(); // AFTER the bonus calculation
    if (targetCity.civ != nullptr) {
        const auto hooks = City::getRuntimeHooks();
        if (!resolveIsCivHuman(hooks, *targetCity.civ)) {
            const GameInfo* gameInfo = resolveCivGameInfo(hooks, *targetCity.civ);
            const Difficulty* difficulty = resolveGameInfoDifficulty(hooks, gameInfo);
            if (difficulty != nullptr) {
                buildingsMaintenance *= difficulty->aiBuildingMaintenanceModifier;
            }
        }
    }
    return buildingsMaintenance;
}

void CityStats::updateTileStats() {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    runTimed(hooks, "updateTileStats", [&]() {
        Stats stats;
        std::vector<Tile*> workedTilesSnapshot;
        workedTilesSnapshot.reserve(targetCity.tilesInRange.size());
        for (Tile* tile : targetCity.tilesInRange) {
            if (tile == nullptr) {
                continue;
            }
            const bool qualifies =
                targetCity.location == tile->position ||
                targetCity.isWorked(*tile) ||
                (tile->owningCity == &targetCity &&
                 ((tile->getUnpillagedTileImprovement() != nullptr &&
                   tile->getUnpillagedTileImprovement()->hasUnique(
                       UniqueType::TileProvidesYieldWithoutPopulation, tile->stateThisTile)) ||
                  tile->terrainHasUnique(
                      UniqueType::TileProvidesYieldWithoutPopulation, tile->stateThisTile)));
            if (qualifies) {
                workedTilesSnapshot.push_back(tile);
            }
        }

        for (Tile* tile : workedTilesSnapshot) {
            if (tile->isBlockaded() && targetCity.isWorked(*tile)) {
                targetCity.stopWorkingTile(*tile);
                targetCity.shouldReassignPopulation = true;
                continue;
            }
            const Stats tileStats = tile->stats.getTileStats(&targetCity, targetCity.civ);
            stats.add(tileStats);
        }
        statsFromTiles = stats;
    });
}

void CityStats::updateCityHappiness(const StatTreeNode& statsFromBuildings) {
    const City& targetCity = getCity();
    updateCityHappiness(statsFromBuildings,
                        getStatsFromSpecialists(targetCity.population.getNewSpecialists()),
                        getStatsFromUniquesBySource());
}

void CityStats::updateCityHappiness(const StatTreeNode& statsFromBuildings,
                                    const Stats& statsFromSpecialists,
                                    const StatTreeNode& statsFromUniquesBySource) {
    const City& targetCity = getCity();
    gdx::OrderedMap<std::string, float> newHappinessList;
    const auto hooks = City::getRuntimeHooks();

    float unhappinessModifier = 1.0f;
    if (targetCity.civ != nullptr) {
        if (const Difficulty* civDiff = resolveCivDifficulty(hooks, *targetCity.civ)) {
            unhappinessModifier = civDiff->unhappinessModifier;
        }
        if (!resolveIsCivHuman(hooks, *targetCity.civ)) {
            const GameInfo* gameInfo = resolveCivGameInfo(hooks, *targetCity.civ);
            if (const Difficulty* gameDiff = resolveGameInfoDifficulty(hooks, gameInfo)) {
                unhappinessModifier *= gameDiff->aiUnhappinessModifier;
            }
        }
    }

    float unhappinessFromCity = -3.0f; // -3 happiness per city
    if (hasExtraAnnexUnhappiness()) {
        unhappinessFromCity -= 2.0f;
    }

    float uniqueUnhappinessModifier = 0.0f;
    if (targetCity.civ != nullptr) {
        resolveForEachCivMatchingUnique(
            hooks,
            *targetCity.civ,
            UniqueType::UnhappinessFromCitiesPercentage,
            [&](const Unique& unique) {
                if (!unique.params.empty()) {
                    uniqueUnhappinessModifier += parseFloatStrict(unique.params[0]);
                }
            });
    }

    newHappinessList.put(
        "Cities", unhappinessFromCity * unhappinessModifier * toPercent(uniqueUnhappinessModifier));

    float unhappinessFromCitizens = static_cast<float>(targetCity.population.population);

    targetCity.forEachMatchingUnique(
        UniqueType::UnhappinessFromPopulationTypePercentageChange, [&](const Unique& unique) {
            if (unique.params.size() >= 3 && targetCity.matchesInFilter(unique.params[2])) {
                unhappinessFromCitizens +=
                    (parseFloatStrict(unique.params[0]) / 100.0f) *
                    static_cast<float>(
                        targetCity.population.getPopulationFilterAmount(unique.params[1]));
            }
        });

    if (hasExtraAnnexUnhappiness()) {
        // Civ V GlobalDefines: UNHAPPINESS_PER_OCCUPIED_POPULATION
        unhappinessFromCitizens *= 1.34f;
    }

    if (unhappinessFromCitizens < 0.0f) {
        unhappinessFromCitizens = 0.0f;
    }

    newHappinessList.put("Population", -unhappinessFromCitizens * unhappinessModifier);

    const float happinessFromSpecialists =
        static_cast<float>(safeFloatToInt(statsFromSpecialists.happiness));
    if (happinessFromSpecialists > 0.0f) {
        newHappinessList.put("Specialists", happinessFromSpecialists);
    }

    newHappinessList.put(
        "Buildings", static_cast<float>(safeFloatToInt(statsFromBuildings.totalStats().happiness)));

    newHappinessList.put("Tile yields", statsFromTiles.happiness);

    for (const auto& [source, stats] : statsFromUniquesBySource.children) {
        const float uniqueHappiness = stats.totalStats().happiness;
        if (uniqueHappiness != 0.0f) {
            const float current = newHappinessList.getOrDefault(source, 0.0f);
            newHappinessList.put(source, current + uniqueHappiness);
        }
    }

    // "[relativeAmount]% [Happiness]" scales the happiness this city produces, not its unhappiness
    const float happinessPercentBonus = statPercentBonusTree.totalStats().happiness;
    if (happinessPercentBonus != 0.0f) {
        const float factor = toPercent(happinessPercentBonus);
        for (auto& [source, amount] : newHappinessList) {
            (void)source;
            if (amount > 0.0f) {
                amount *= factor;
            }
        }
    }

    // Swap in cleanly to mirror concurrency-safe replacement in upstream
    happinessList = std::move(newHappinessList);
}

void CityStats::updateBaseStatList(const StatTreeNode& statsFromBuildings,
                                   const Stats& statsFromSpecialists,
                                   const StatTreeNode& statsFromUniquesBySource) {
    const City& targetCity = getCity();
    StatTreeNode newBaseStatTree;

    StatMap newBaseStatList;

    newBaseStatTree.addStats(
        Stats(Stats::Values{
            .production = static_cast<float>(targetCity.population.getFreePopulation()),
            .science = static_cast<float>(targetCity.population.population)}),
        "Population");
    newBaseStatList.put("Tile yields", statsFromTiles);
    newBaseStatList.put("Specialists", statsFromSpecialists);
    newBaseStatList.put("Trade routes", getStatsFromTradeRoute());
    newBaseStatTree.children.put("Buildings", statsFromBuildings);

    for (const auto& [source, stats] : newBaseStatList) {
        newBaseStatTree.addStats(stats, source);
    }

    newBaseStatTree.add(statsFromUniquesBySource);
    baseStatTree = std::move(newBaseStatTree);
}

StatTreeNode CityStats::getStatPercentBonusList(const IConstruction& currentConstruction) const {
    const City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    StatTreeNode newStatsBonusTree;

    runTimed(hooks, "CityStats.getStatPercentBonusList", [&]() {
        const bool isGoldenAge =
            targetCity.civ != nullptr && resolveIsCivInGoldenAge(hooks, *targetCity.civ);
        newStatsBonusTree.addStats(getStatPercentBonusesFromGoldenAge(isGoldenAge), "Golden Age");
        newStatsBonusTree.addStats(getStatPercentBonusesFromRailroad(), "Railroad");
        newStatsBonusTree.addStats(getStatPercentBonusesFromPuppetCity(), "Puppet City");
        newStatsBonusTree.addStats(getStatPercentBonusesFromUnitSupply(), "Unit Supply");
        newStatsBonusTree.add(getStatsPercentBonusesFromUniquesBySource(currentConstruction));

        for (const Building* building : targetCity.cityConstructions.getBuiltBuildings()) {
            if (building != nullptr) {
                newStatsBonusTree.addStats(
                    building->getStatPercentageBonuses(targetCity), "Buildings", building->name);
            }
        }

        if (utils::DebugUtils::SUPERCHARGED) {
            Stats stats;
            for (const Stat stat : StatUtil::entries()) {
                stats[stat] = 10000.0f;
            }
            newStatsBonusTree.addStats(stats, "Supercharged");
        }
    });

    return newStatsBonusTree;
}

void CityStats::updateStatPercentBonusList(const IConstruction& currentConstruction) {
    statPercentBonusTree = getStatPercentBonusList(currentConstruction);
}

void CityStats::update(const IConstruction* currentConstruction,
                       bool updateTileStatsFlag,
                       bool updateCivStats,
                       bool calculateGrowthModifiers) {
    City& targetCity = getCity();
    const IConstruction& effectiveConstruction =
        currentConstruction != nullptr ? *currentConstruction
                                       : targetCity.cityConstructions.getCurrentConstruction();
    update(effectiveConstruction, updateTileStatsFlag, updateCivStats, calculateGrowthModifiers);
}

void CityStats::update(const IConstruction& currentConstruction,
                       bool updateTileStatsFlag,
                       bool updateCivStats,
                       bool calculateGrowthModifiers) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();

    runTimed(hooks, "CityStats.update", [&]() {
        if (updateTileStatsFlag) {
            updateTileStats();
        }

        // We need to compute Tile yields before happiness
        const StatTreeNode statsFromBuildings =
            targetCity.cityConstructions.getStats(); // performance heavy, calculate once
        const Stats statsFromSpecialists =
            getStatsFromSpecialists(targetCity.population.getNewSpecialists());
        const StatTreeNode statsFromUniquesBySource = getStatsFromUniquesBySource();

        updateBaseStatList(statsFromBuildings, statsFromSpecialists, statsFromUniquesBySource);
        // Percent bonuses first, so "[relativeAmount]% [Happiness]" can apply to city happiness
        updateStatPercentBonusList(currentConstruction);
        updateCityHappiness(statsFromBuildings, statsFromSpecialists, statsFromUniquesBySource);

        updateFinalStatList(currentConstruction, calculateGrowthModifiers);

        Stats newCurrentCityStats;
        for (const auto& [key, stat] : finalStatList) {
            (void)key;
            newCurrentCityStats.add(stat);
        }
        currentCityStats = newCurrentCityStats;

        if (updateCivStats && targetCity.civ != nullptr && hooks.updateCivStatsForNextTurn) {
            hooks.updateCivStatsForNextTurn(*targetCity.civ);
        }
    });
}

void CityStats::updateFinalStatList(const IConstruction& currentConstruction,
                                    bool calculateGrowthModifiers) {
    const City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    StatMap newFinalStatList;

    for (const auto& [key, value] : baseStatTree.children) {
        newFinalStatList.put(key, value.totalStats().clone());
    }

    const Stats statPercentBonusesSum = statPercentBonusTree.totalStats();
    const float prodMult = toPercent(statPercentBonusesSum.production);
    for (auto& [key, entry] : newFinalStatList) {
        (void)key;
        entry.production *= prodMult;
    }

    // Add 'extra stats from production' only AFTER calculating production INCLUDING BONUSES
    float totalProduction = 0.0f;
    for (const auto& [key, entry] : newFinalStatList) {
        (void)key;
        totalProduction += entry.production;
    }
    const std::optional<Stats> statsFromProduction = getStatsFromProduction(totalProduction);
    if (statsFromProduction.has_value() && !statsFromProduction->isEmpty()) {
        StatTreeNode updatedBase;
        for (const auto& [key, value] : baseStatTree.children) {
            updatedBase.children.put(key, value.clone());
        }
        updatedBase.addStats(*statsFromProduction, "Production");
        baseStatTree = std::move(updatedBase);
        newFinalStatList.put("Construction", *statsFromProduction);
    }

    const float goldMult = toPercent(statPercentBonusesSum.gold);
    const float cultureMult = toPercent(statPercentBonusesSum.culture);
    const float foodMult = toPercent(statPercentBonusesSum.food);
    const float faithMult = toPercent(statPercentBonusesSum.faith);
    for (auto& [key, entry] : newFinalStatList) {
        (void)key;
        entry.gold *= goldMult;
        entry.culture *= cultureMult;
        entry.food *= foodMult;
        entry.faith *= faithMult;
    }

    // AFTER we've gotten all the gold stats figured out, only THEN do we convert gold to science
    if (const Ruleset* ruleset = targetCity.getRulesetOrNull();
        ruleset != nullptr && ruleset->modOptions.hasUnique(UniqueType::ConvertGoldToScience) &&
        targetCity.civ != nullptr) {
        double totalGold = 0.0;
        for (const auto& [key, entry] : newFinalStatList) {
            (void)key;
            totalGold += static_cast<double>(entry.gold);
        }
        const float goldPercent =
            hooks.getCivGoldPercentConvertedToScience
                ? hooks.getCivGoldPercentConvertedToScience(*targetCity.civ)
                : 0.0f;
        const float amountConverted =
            static_cast<float>(safeDoubleToInt(totalGold * static_cast<double>(goldPercent)));
        if (amountConverted > 0.0f) {
            newFinalStatList.put(
                "Gold -> Science",
                Stats(Stats::Values{.gold = -amountConverted, .science = amountConverted}));
        }
    }

    const float scienceMult = toPercent(statPercentBonusesSum.science);
    for (auto& [key, entry] : newFinalStatList) {
        (void)key;
        entry.science *= scienceMult;
    }

    // Apply NullifiesStat uniques deduplicated by (Unique, Stat) pair
    std::vector<std::pair<const Unique*, Stat>> distinctNullifications;
    for (const Unique* unique : targetCity.getMatchingUniques(UniqueType::NullifiesStat)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const Stat statToBeRemoved = StatUtil::valueOf(unique->params[0]);
        bool alreadySeen = false;
        for (const auto& [existingUnique, existingStat] : distinctNullifications) {
            if (existingStat == statToBeRemoved && *existingUnique == *unique) {
                alreadySeen = true;
                break;
            }
        }
        if (!alreadySeen) {
            distinctNullifications.emplace_back(unique, statToBeRemoved);
        }
    }
    for (const auto& [unique, statToBeRemoved] : distinctNullifications) {
        double removedAmount = 0.0;
        for (const auto& [key, entry] : newFinalStatList) {
            (void)key;
            removedAmount += static_cast<double>(entry[statToBeRemoved]);
        }
        Stats removal;
        removal[statToBeRemoved] = -static_cast<float>(removedAmount);
        newFinalStatList.add(unique->getSourceNameForUser(), removal);
    }

    /* Food calculation:
     * First generate food and apply production/percent bonuses.
     * Then deduct food eaten from the total produced.
     * Now apply growth modifiers only to excess food. */
    const float foodEaten = calcFoodEaten();
    newFinalStatList["Population"].food -= foodEaten;

    auto sumFood = [&]() {
        float total = 0.0f;
        for (const auto& [key, entry] : newFinalStatList) {
            (void)key;
            total += entry.food;
        }
        return total;
    };

    float totalFood = sumFood();

    // Apply growth modifiers only when positive food
    if (totalFood > 0.0f && calculateGrowthModifiers) {
        const StatMap growthBonuses = getGrowthBonus(totalFood);
        for (const auto& [key, value] : growthBonuses) {
            newFinalStatList.add("[" + key + "] ([Growth])", value);
        }
        if (targetCity.isWeLoveTheKingDayActive() && targetCity.civ != nullptr &&
            resolveCivHappiness(hooks, *targetCity.civ) >= 0) {
            // We Love The King Day +25%, only if not unhappy
            newFinalStatList.add("We Love The King Day",
                                 Stats(Stats::Values{.food = totalFood / 4.0f}));
        }
        // Recalculate after all additive growth bonuses are applied
        totalFood = sumFood();
    }

    const float buildingsMaintenance = getBuildingMaintenanceCosts();
    newFinalStatList.put(
        "Maintenance",
        Stats(Stats::Values{.gold = -static_cast<float>(safeFloatToInt(buildingsMaintenance))}));

    if (canConvertFoodToProduction(totalFood, currentConstruction)) {
        newFinalStatList.put("Excess food to production",
                             Stats(Stats::Values{
                                 .production = getProductionFromExcessiveFood(totalFood),
                                 .food = -totalFood}));
    }

    const auto growthNullifyingUniques =
        targetCity.getMatchingUniques(UniqueType::NullifiesGrowth);
    if (!growthNullifyingUniques.empty() && growthNullifyingUniques.front() != nullptr) {
        // Does not nullify negative growth (starvation)
        double currentGrowth = 0.0;
        for (const auto& [key, entry] : newFinalStatList) {
            (void)key;
            currentGrowth += static_cast<double>(entry[Stat::Food]);
        }
        if (currentGrowth > 0.0) {
            newFinalStatList.add(
                growthNullifyingUniques.front()->getSourceNameForUser(),
                Stats(Stats::Values{.food = -static_cast<float>(currentGrowth)}));
        }
    }

    if (targetCity.isInResistance()) {
        newFinalStatList.clear();
    }

    float finalProduction = 0.0f;
    for (const auto& [key, entry] : newFinalStatList) {
        (void)key;
        finalProduction += entry.production;
    }
    if (finalProduction < 1.0f) { // Minimum production for things to progress
        newFinalStatList.put("Production", Stats(Stats::Values{.production = 1.0f}));
    }

    finalStatList = std::move(newFinalStatList);
}

bool CityStats::canConvertFoodToProduction(float food,
                                           const IConstruction& currentConstruction) const {
    if (food <= 0.0f) {
        return false;
    }
    const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&currentConstruction);
    return nonPerpetual != nullptr &&
           nonPerpetual->hasUnique(UniqueType::ConvertFoodToProductionWhenConstructed);
}

float CityStats::getProductionFromExcessiveFood(float food) noexcept {
    if (food >= 4.0f) {
        return 2.0f + static_cast<float>(safeFloatToInt(food / 4.0f));
    }
    if (food >= 2.0f) {
        return 2.0f;
    }
    if (food >= 1.0f) {
        return 1.0f;
    }
    return 0.0f;
}

float CityStats::calcFoodEaten() const {
    const City& targetCity = getCity();
    const float foodEatenBySpecialists =
        2.0f * static_cast<float>(targetCity.population.getNumberOfSpecialists());
    float foodEaten =
        static_cast<float>(targetCity.population.population) * 2.0f - foodEatenBySpecialists;

    foodEaten += foodEatenBySpecialists;

    targetCity.forEachMatchingUnique(
        UniqueType::FoodConsumptionByPopulation, [&](const Unique& unique) {
            if (unique.params.size() >= 3 && targetCity.matchesInFilter(unique.params[2])) {
                const float foodEatenByPopulationFilter =
                    2.0f * static_cast<float>(
                               targetCity.population.getPopulationFilterAmount(unique.params[1]));
                foodEaten -=
                    foodEatenByPopulationFilter * (1.0f - toPercent(parseFloatStrict(unique.params[0])));
            }
        });

    return foodEaten;
}

} // namespace unciv::logic::city
