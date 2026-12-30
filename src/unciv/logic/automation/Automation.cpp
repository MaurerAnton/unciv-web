#include "unciv/logic/automation/Automation.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::automation {

namespace {

using logic::city::City;
using logic::city::CityFocus;
using logic::city::CityFocusUtil;
using logic::civilization::Civilization;
using logic::civilization::RankingType;
using map::BFS;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::PerpetualConstruction;
using models::ruleset::Specialist;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::Stats;

std::mutex& automationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Automation::RuntimeHooks& automationHooksSlot() {
    static Automation::RuntimeHooks hooks;
    return hooks;
}

Automation::RuntimeHooks currentAutomationHooks() {
    std::lock_guard<std::mutex> lock(automationHooksMutex());
    return automationHooksSlot();
}

const std::array<std::string, THREAT_LEVEL_COUNT>& threatLevelNameTable() {
    static const std::array<std::string, THREAT_LEVEL_COUNT> kNames = {
        "VeryLow",
        "Low",
        "Medium",
        "High",
        "VeryHigh",
    };
    return kNames;
}

std::size_t threatLevelIndex(ThreatLevel level) {
    const auto idx = static_cast<std::size_t>(level);
    if (idx >= THREAT_LEVEL_COUNT) {
        throw std::invalid_argument("Invalid ThreatLevel enum value");
    }
    return idx;
}

float parseFloatOrZero(const std::string& text) {
    try {
        return std::stof(text);
    } catch (...) {
        return 0.0f;
    }
}

const Civilization& requireCivFromView(const view::CivView& civView) {
    const auto hooks = currentAutomationHooks();
    if (hooks.getCivViewCiv) {
        if (const Civilization* civ = hooks.getCivViewCiv(civView); civ != nullptr) {
            return *civ;
        }
    }
    throw std::logic_error("Automation::RuntimeHooks::getCivViewCiv is not registered");
}

const Civilization& requireForeignCivFromView(const view::ForeignCivView& civView) {
    const auto hooks = currentAutomationHooks();
    if (hooks.getForeignCivViewCiv) {
        if (const Civilization* civ = hooks.getForeignCivViewCiv(civView); civ != nullptr) {
            return *civ;
        }
    }
    throw std::logic_error("Automation::RuntimeHooks::getForeignCivViewCiv is not registered");
}

const Tile& requireTileFromView(const view::TileView& tileView) {
    const auto hooks = currentAutomationHooks();
    if (hooks.getTileViewTile) {
        if (const Tile* tile = hooks.getTileViewTile(tileView); tile != nullptr) {
            return *tile;
        }
    }
    throw std::logic_error("Automation::RuntimeHooks::getTileViewTile is not registered");
}

} // namespace

// ============================================================================
// ThreatLevel utilities
// ============================================================================

const std::array<ThreatLevel, THREAT_LEVEL_COUNT>& ThreatLevelUtil::entries() {
    static const std::array<ThreatLevel, THREAT_LEVEL_COUNT> kEntries = {
        ThreatLevel::VeryLow,
        ThreatLevel::Low,
        ThreatLevel::Medium,
        ThreatLevel::High,
        ThreatLevel::VeryHigh,
    };
    return kEntries;
}

const std::array<ThreatLevel, THREAT_LEVEL_COUNT>& ThreatLevelUtil::values() {
    return entries();
}

const std::string& ThreatLevelUtil::name(ThreatLevel level) {
    return threatLevelNameTable()[threatLevelIndex(level)];
}

int ThreatLevelUtil::ordinal(ThreatLevel level) noexcept {
    return static_cast<int>(level);
}

ThreatLevel ThreatLevelUtil::valueOf(std::string_view levelName) {
    if (const auto parsed = safeValueOf(levelName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown ThreatLevel: " + std::string(levelName));
}

std::optional<ThreatLevel> ThreatLevelUtil::safeValueOf(std::string_view levelName) {
    const auto& table = threatLevelNameTable();
    for (std::size_t i = 0; i < THREAT_LEVEL_COUNT; ++i) {
        if (table[i] == levelName) {
            return static_cast<ThreatLevel>(i);
        }
    }
    return std::nullopt;
}

bool ThreatLevelUtil::isValid(std::string_view levelName) {
    return safeValueOf(levelName).has_value();
}

const gdx::OrderedSet<std::string>& ThreatLevelUtil::names() {
    static const gdx::OrderedSet<std::string> kNameSet = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& entryName : threatLevelNameTable()) {
            set.insert(entryName);
        }
        return set;
    }();
    return kNameSet;
}

nlohmann::json ThreatLevelUtil::toJson(ThreatLevel level) {
    return nlohmann::json(name(level));
}

ThreatLevel ThreatLevelUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get<std::string>());
    }
    throw std::invalid_argument("Expected JSON string for ThreatLevel");
}

const std::string& threatLevelName(ThreatLevel level) {
    return ThreatLevelUtil::name(level);
}

int threatLevelOrdinal(ThreatLevel level) noexcept {
    return ThreatLevelUtil::ordinal(level);
}

ThreatLevel threatLevelValueOf(std::string_view levelName) {
    return ThreatLevelUtil::valueOf(levelName);
}

std::optional<ThreatLevel> threatLevelSafeValueOf(std::string_view levelName) {
    return ThreatLevelUtil::safeValueOf(levelName);
}

std::ostream& operator<<(std::ostream& os, ThreatLevel level) {
    return os << ThreatLevelUtil::name(level);
}

void to_json(nlohmann::json& j, ThreatLevel level) {
    j = ThreatLevelUtil::toJson(level);
}

void from_json(const nlohmann::json& j, ThreatLevel& level) {
    level = ThreatLevelUtil::fromJson(j);
}

// ============================================================================
// Automation::CityWorkRankingContext
// ============================================================================

Automation::CityWorkRankingContext::CityWorkRankingContext(const City& cityRef)
    : city(cityRef),
      cityAIFocus(cityRef.getCityFocus()),
      cityStatsObj(cityRef.cityStats),
      currentConstruction(cityRef.cityConstructions.getCurrentConstruction()),
      isPerpetualConstruction(
          dynamic_cast<const PerpetualConstruction*>(&currentConstruction) != nullptr),
      allTechsAreResearched(cityRef.civ != nullptr && cityRef.civ->tech.allTechsAreResearched()),
      isSmallCity(cityRef.population.population < 10),
      civGoldNegative(cityRef.civ != nullptr && cityRef.civ->stats.statsForNextTurn.gold < 0.0f),
      civHappiness(cityRef.civ != nullptr ? cityRef.civ->getHappiness() : 0),
      isAI(cityRef.civ != nullptr && cityRef.civ->isAI()),
      foodToNextPopThreshold(
          (cityRef.civ != nullptr && cityRef.civ->gameInfo != nullptr)
              ? static_cast<float>(cityRef.population.getFoodToNextPopulation()) /
                    (10.0f * cityRef.civ->gameInfo->speed.modifier)
              : static_cast<float>(cityRef.population.getFoodToNextPopulation()) / 10.0f) {
    bool nullified = false;
    city.forEachMatchingUnique(UniqueType::NullifiesGrowth, city.state,
                               [&nullified](const Unique&) { nullified = true; });
    growthNullified = nullified;

    if (nullified) {
        growthMultiplier = 0.0f;
    } else {
        float bonus = 1.0f;
        const models::stats::StatMap growthBonuses = cityStatsObj.getGrowthBonus(1.0f);
        for (const auto& [source, stats] : growthBonuses) {
            (void)source;
            bonus += stats.food;
        }
        if (city.isWeLoveTheKingDayActive() && civHappiness >= 0) {
            bonus += 0.25f;
        }
        growthMultiplier = bonus;
    }

    float specHappiness = 0.0f;
    city.forEachMatchingUnique(
        UniqueType::UnhappinessFromPopulationTypePercentageChange, city.state,
        [this, &specHappiness](const Unique& unique) {
            if (unique.params.size() >= 3 && unique.params[1] == "Specialists" &&
                city.matchesInFilter(unique.params[2])) {
                specHappiness -= parseFloatOrZero(unique.params[0]) / 100.0f;
            }
        });
    specialistHappinessBonus = specHappiness;
}

float Automation::CityWorkRankingContext::getFoodModWeight(float surplusFood) const noexcept {
    if (civHappiness < -8) {
        return 0.0f;
    }
    if (isAI) {
        return 1.5f;
    }
    if (cityAIFocus == CityFocus::NoFocus) {
        if (city.population.population < 5) {
            return 2.0f;
        }
        if (surplusFood > foodToNextPopThreshold) {
            return 0.75f;
        }
    }
    return 1.0f;
}

// ============================================================================
// Automation methods
// ============================================================================

float Automation::rankTileForCityWork(const Tile& tile, const City& city) {
    const Stats stats = tile.stats.getTileStats(&city, city.civ);
    return rankStatsForCityWork(stats, city, false);
}

float Automation::rankSpecialist(const std::string& specialist, const City& city) {
    const CityWorkRankingContext context(city);
    return rankSpecialist(specialist, context);
}

float Automation::rankSpecialist(const std::string& specialist,
                                 const CityWorkRankingContext& context) {
    const City& city = context.city;
    const Stats stats = city.cityStats.getStatsOfSpecialist(specialist);
    float rank = rankStatsForCityWork(stats, context, true);
    // derive GPP score
    float gpp = 0.0f;
    const models::ruleset::Ruleset& ruleset = city.getRuleset();
    if (const Specialist* specialistInfo = ruleset.specialists.getPtr(specialist);
        specialistInfo != nullptr) {
        // To solve problems in total remake mods
        gpp = static_cast<float>(specialistInfo->greatPersonPoints.sumValues());
    }
    gpp = gpp * static_cast<float>(100 + city.currentGPPBonus) / 100.0f;
    rank += gpp; // GPP weight
    return rank;
}

float Automation::rankStatsForCityWork(const Stats& stats,
                                       const City& city,
                                       bool areWeRankingSpecialist) {
    const CityWorkRankingContext context(city);
    return rankStatsForCityWork(stats, context, areWeRankingSpecialist);
}

float Automation::rankStatsForCityWork(const Stats& stats,
                                       const CityWorkRankingContext& context,
                                       bool areWeRankingSpecialist) {
    return Timers::timeThis("Automation.rankStatsForCityWork", [&]() -> float {
        const City& city = context.city;
        const CityFocus cityAIFocus = context.cityAIFocus;
        Stats yieldStats = stats.clone();
        const logic::city::CityStats& cityStatsObj = context.cityStatsObj;

        if (areWeRankingSpecialist) {
            // Specialist Happiness Percentage Change 0f-1f
            yieldStats.happiness += context.specialistHappinessBonus;
            if (yieldStats.science == 3.0f || yieldStats.science >= 5.0f) {
                yieldStats.science *= 1.3f;
            }
        }

        const float surplusFood = cityStatsObj.currentCityStats[Stat::Food];
        const bool starving = surplusFood < 0.0f;
        // If current Production converts Food into Production, then calculate increased Production Yield
        if (cityStatsObj.canConvertFoodToProduction(surplusFood, context.currentConstruction)) {
            // calculate delta increase of food->prod. This isn't linear
            yieldStats.production +=
                logic::city::CityStats::getProductionFromExcessiveFood(
                    surplusFood + yieldStats.food) -
                logic::city::CityStats::getProductionFromExcessiveFood(surplusFood);
            yieldStats.food = 0.0f; // all food goes to 0
        }

        // Split Food Yield into feedFood, amount needed to not Starve
        // and growthFood, any amount above that
        float feedFood = 0.0f;
        if (starving) {
            feedFood = std::max(std::min(yieldStats.food, -surplusFood), 0.0f);
        }
        float growthFood = yieldStats.food - feedFood; // how much extra Food we yield
        // Avoid Growth, only count Food that gets you not-starving, but no more
        if (city.avoidGrowth) {
            growthFood = 0.0f;
        }
        yieldStats.food = 1.0f;

        // Apply base weights
        yieldStats.applyRankingWeights();

        const float foodBaseWeight = yieldStats.food;

        // If starving, need Food, so feedFood > 0
        // scale feedFood by 14(base weight)*8(super important)
        // By only scaling what we need to reach Not Starving by x8, we can pick a tile that gives
        // exactly as much Food as we need to Not Starve that also has other good yields instead of
        // always picking the Highest Food tile until Not Starving
        yieldStats.food = feedFood * (foodBaseWeight * 8.0f);
        // growthFood is any additional food not required to meet Starvation

        // Growth is penalized when Unhappy, see GlobalUniques.json
        // No Growth if <-10, 1/4 if <0
        if (!context.growthNullified) {
            const float newGrowthFood = std::max(growthFood * context.growthMultiplier, 0.0f);
            yieldStats.food +=
                newGrowthFood * foodBaseWeight * context.getFoodModWeight(surplusFood);
        }

        if (context.isSmallCity) {
            // "small city" - we care more about food and less about global problems like gold science and culture
            // Food already handled above. Gold/Culture have low weights in Stats already
            yieldStats.science /= 2.0f;
        }

        if (context.civGoldNegative) {
            // We have a global problem, we need to deal with it before it leads to science loss
            yieldStats.gold *= 2.0f;
        }

        if (context.civHappiness < 5) {
            yieldStats.happiness *= 2.0f;
        }

        if (context.allTechsAreResearched) {
            // Science is useless at this point
            yieldStats.science *= 0.0f;
        }

        if (context.isPerpetualConstruction) {
            // With 4:1 conversion of production to science, production is overvalued by a factor (12*4)/7 = 6.9
            yieldStats.production /= 6.0f;
        }

        // Apply City focus
        for (const Stat stat : CityFocusUtil::statValuesForFocus(cityAIFocus)) {
            const float currentStat = yieldStats[stat];
            if (currentStat == 0.0f) {
                continue;
            }
            const float statMultiplier = CityFocusUtil::getStatMultiplier(cityAIFocus, stat);
            yieldStats[stat] = currentStat * statMultiplier;
        }

        return yieldStats.sum();
    });
}

void Automation::tryTrainMilitaryUnit(City& city) {
    if (city.isPuppet || city.civ == nullptr || city.civ->gameInfo == nullptr) {
        return;
    }
    const auto* currentUnit =
        dynamic_cast<const BaseUnit*>(&city.cityConstructions.getCurrentConstruction());
    if (currentUnit != nullptr && currentUnit->isMilitary()) {
        return; // already training a military unit
    }

    std::vector<const BaseUnit*> availableUnits;
    const auto& unitsMap = city.civ->gameInfo->ruleset.units;
    availableUnits.reserve(unitsMap.size());
    for (const auto& [unitName, unitObj] : unitsMap) {
        (void)unitName;
        availableUnits.push_back(&unitObj);
    }

    const BaseUnit* chosenUnit = chooseMilitaryUnit(city, availableUnits);
    if (chosenUnit != nullptr) {
        city.cityConstructions.setCurrentConstruction(chosenUnit->name);
    }
}

const BaseUnit* Automation::chooseMilitaryUnit(
    const City& city,
    const std::vector<const BaseUnit*>& availableUnits) {
    if (city.civ == nullptr) {
        return nullptr;
    }

    gdx::Random rng = city.state.stateBasedRandom("Automation.chooseMilitaryUnit");
    const IConstruction& currentChoice = city.cityConstructions.getCurrentConstruction();
    if (const auto* currentUnit = dynamic_cast<const BaseUnit*>(&currentChoice);
        currentUnit != nullptr && !currentUnit->isCivilian()) {
        return currentUnit;
    }

    // if not coastal, removeShips == true so don't even consider ships
    bool removeShips = true;
    bool isMissingNavalUnitsForCityDefence = false;

    const auto isNavalMeleeUnit = [](const BaseUnit& unit) -> bool {
        return unit.isMelee() && unit.type().isWaterUnit();
    };

    if (city.isCoastal()) {
        // in the future this could be simplified by assigning every distinct non-lake body of
        // water their own ID like a continent ID
        BFS findWaterConnectedCitiesAndEnemies(
            const_cast<Tile*>(&city.getCenterTile()),
            [](Tile* tile) -> bool {
                return tile != nullptr &&
                       ((tile->isWater && !tile->isImpassible()) || tile->isCityCenter());
            });
        findWaterConnectedCitiesAndEnemies.stepToEnd();

        const auto reachedTiles = findWaterConnectedCitiesAndEnemies.getReachedTiles();

        int numberOfOurConnectedCities = 0;
        int numberOfOurNavalMeleeUnits = 0;
        bool hasForeignCityOrMilitaryUnit = false;

        for (Tile* tile : reachedTiles) {
            if (tile == nullptr) {
                continue;
            }
            if (tile->isCityCenter() && tile->getOwner() == city.civ) {
                ++numberOfOurConnectedCities;
            }
            for (const MapUnit* unit : tile->getUnits()) {
                if (unit != nullptr && unit->civ == city.civ &&
                    isNavalMeleeUnit(unit->getBaseUnit())) {
                    ++numberOfOurNavalMeleeUnits;
                }
            }
            if ((tile->isCityCenter() && tile->getOwner() != city.civ) ||
                (tile->militaryUnit != nullptr && tile->militaryUnit->civ != city.civ)) {
                hasForeignCityOrMilitaryUnit = true;
            }
        }

        isMissingNavalUnitsForCityDefence =
            numberOfOurConnectedCities > numberOfOurNavalMeleeUnits;
        // If false, there is absolutely no reason to make water units on this body of water.
        removeShips = !hasForeignCityOrMilitaryUnit;
    }

    std::vector<const BaseUnit*> militaryUnits;
    militaryUnits.reserve(availableUnits.size());
    for (const BaseUnit* unit : availableUnits) {
        if (unit == nullptr) {
            continue;
        }
        if (!unit->isMilitary()) {
            continue;
        }
        if (removeShips && unit->isWaterUnit()) {
            continue;
        }
        if (!allowSpendingResource(*city.civ, *unit)) {
            continue;
        }
        // units that can't attack may be very strong meatshields, but current AI
        // has trouble using them properly, and this conveniently filters out aircraft carriers
        // (they're kinda useless compared to investing in battleships or extended-range bombers,
        // and are obsoleted at Stealth. Excluding units based on their carrying slots being
        // not needed filters out nuclear submarines and missile cruisers, which is not correct)
        if (unit->hasUnique(UniqueType::CannotAttack)) {
            continue;
        }
        // Only now do we filter out the constructable units because that's a heavier check
        if (!unit->isBuildable(city.cityConstructions)) {
            continue;
        }
        militaryUnits.push_back(unit);
    }

    bool anyCityUngarrisoned = false;
    for (const auto& civCity : city.civ->cities) {
        if (civCity != nullptr && civCity->getCenterTile().militaryUnit == nullptr) {
            anyCityUngarrisoned = true;
            break;
        }
    }

    const BaseUnit* bestRanged = nullptr;
    for (const BaseUnit* unit : militaryUnits) {
        if (unit->isRanged() && (bestRanged == nullptr || unit->cost > bestRanged->cost)) {
            bestRanged = unit;
        }
    }

    const BaseUnit* bestNavalMelee = nullptr;
    for (const BaseUnit* unit : militaryUnits) {
        if (isNavalMeleeUnit(*unit) &&
            (bestNavalMelee == nullptr || unit->cost > bestNavalMelee->cost)) {
            bestNavalMelee = unit;
        }
    }

    if (!city.civ->isAtWar() && anyCityUngarrisoned && bestRanged != nullptr) {
        // this is for city defence so get a ranged unit if we can
        return bestRanged;
    }

    if (isMissingNavalUnitsForCityDefence && bestNavalMelee != nullptr) {
        return bestNavalMelee;
    }

    // randomize type of unit and take the strongest of its kind
    gdx::OrderedMap<std::string, const BaseUnit*> bestUnitsForType;
    for (const BaseUnit* unit : militaryUnits) {
        const BaseUnit* const* existing = bestUnitsForType.getPtr(unit->unitType);
        if (existing == nullptr ||
            (*existing)->getForceEvaluation() < unit->getForceEvaluation()) {
            bestUnitsForType.insertOrAssign(unit->unitType, unit);
        }
    }

    // Check the maximum force evaluation for the shortlist so we can prune useless ones (ie scouts)
    if (bestUnitsForType.empty()) {
        return nullptr;
    }
    int bestForce = std::numeric_limits<int>::min();
    for (const auto& [typeName, unitPtr] : bestUnitsForType) {
        (void)typeName;
        bestForce = std::max(bestForce, unitPtr->getForceEvaluation());
    }

    std::vector<const BaseUnit*> candidates;
    candidates.reserve(bestUnitsForType.size());
    for (const auto& [typeName, unitPtr] : bestUnitsForType) {
        (void)typeName;
        if (unitPtr->uniqueTo.has_value() || unitPtr->getForceEvaluation() > bestForce / 3) {
            candidates.push_back(unitPtr);
        }
    }

    if (candidates.empty()) {
        return nullptr;
    }
    return rng.random(candidates);
}

bool Automation::afraidOfBarbarians(const Civilization& civInfo) {
    if (civInfo.isCityState || civInfo.isBarbarian || civInfo.gameInfo == nullptr) {
        return false;
    }

    if (civInfo.gameInfo->gameParameters.noBarbarians) {
        return false; // If there are no barbarians we are not afraid
    }

    const models::ruleset::Speed& speed = civInfo.gameInfo->speed;
    if (static_cast<float>(civInfo.gameInfo->turns) > 200.0f * speed.barbarianModifier) {
        return false; // Very late in the game we are not afraid
    }

    // We're slightly more afraid of raging barbs
    float multiplier = civInfo.gameInfo->gameParameters.ragingBarbarians ? 1.3f : 1.0f;

    // Past the early game we are less afraid
    if (static_cast<float>(civInfo.gameInfo->turns) >
        120.0f * speed.barbarianModifier * multiplier) {
        multiplier /= 2.0f;
    }

    // If we have no cities or a lot of units we are not afraid
    if (civInfo.cities.empty() ||
        static_cast<float>(civInfo.units.getCivUnitsSize()) >= 4.0f * multiplier) {
        return false;
    }

    // If we have vision of our entire starting continent (ish) we are not afraid
    civInfo.gameInfo->tileMap.assignContinents(TileMap::AssignContinentsMode::Ensure);
    const City* capital = civInfo.getCapital();
    if (capital != nullptr) {
        const int startingContinent = capital->getCenterTile().getContinent();
        const auto sizeIt = civInfo.gameInfo->tileMap.continentSizes.find(startingContinent);
        if (sizeIt != civInfo.gameInfo->tileMap.continentSizes.end() &&
            static_cast<float>(sizeIt->second) <
                static_cast<float>(civInfo.viewableTiles.size()) * multiplier) {
            return false;
        }
    }

    // Otherwise we're afraid
    return true;
}

bool Automation::afraidOfBarbarians(const view::CivView& civView) {
    return afraidOfBarbarians(requireCivFromView(civView));
}

bool Automation::allowAutomatedConstruction(const Civilization& civInfo,
                                            const City& city,
                                            const INonPerpetualConstruction& construction) {
    return allowSpendingResource(civInfo, construction, &city);
}

bool Automation::allowAutomatedConstruction(const view::CivView& civView,
                                            const City& city,
                                            const INonPerpetualConstruction& construction) {
    return allowSpendingResource(requireCivFromView(civView), construction, &city);
}

bool Automation::allowSpendingResource(const Civilization& civInfo,
                                       const INonPerpetualConstruction& construction,
                                       const City* cityInfo) {
    // City states do whatever they want
    if (civInfo.isCityState) {
        return true;
    }

    if (civInfo.gameInfo == nullptr) {
        return true;
    }

    // Spaceships are always allowed
    if (civInfo.gameInfo->spaceResources.contains(construction.name)) {
        return true;
    }

    const models::Counter<std::string> requiredResources =
        (dynamic_cast<const BaseUnit*>(&construction) != nullptr)
            ? construction.getResourceRequirementsPerTurn(civInfo.state)
            : construction.getResourceRequirementsPerTurn(cityInfo != nullptr ? cityInfo->state
                                                                              : civInfo.state);

    // Does it even require any resources?
    if (requiredResources.isEmpty()) {
        return true;
    }

    const gdx::OrderedMap<std::string, int> civResources = civInfo.getCivResourcesByName();
    const bool constructionIsBuilding = dynamic_cast<const Building*>(&construction) != nullptr;

    // Rule of thumb: reserve 2-3 for spaceship, then reserve half each for buildings and units
    // Assume that no buildings provide any resources
    for (const auto& [resource, amount] : requiredResources) {
        // Also count things under construction
        int futureForUnits = 0;
        int futureForBuildings = 0;

        for (const auto& cityPtr : civInfo.cities) {
            if (cityPtr == nullptr) {
                continue;
            }
            const IConstruction& otherConstruction =
                cityPtr->cityConstructions.getCurrentConstruction();
            if (dynamic_cast<const Building*>(&otherConstruction) != nullptr) {
                futureForBuildings +=
                    otherConstruction.getResourceRequirementsPerTurn(cityPtr->state)[resource];
            } else {
                futureForUnits +=
                    otherConstruction.getResourceRequirementsPerTurn(civInfo.state)[resource];
            }
        }

        const int civResourceAvailable = civResources.getOrDefault(resource, 0);

        // Make sure we have some for space
        if (civInfo.gameInfo->spaceResources.contains(resource) &&
            civResourceAvailable - amount - futureForBuildings - futureForUnits < 2) {
            return false;
        }

        // Assume buildings remain useful
        const bool neededForBuilding =
            civInfo.cache.lastEraResourceUsedForBuilding.contains(resource);
        // Don't care about old units
        const int* lastEraForUnit = civInfo.cache.lastEraResourceUsedForUnit.getPtr(resource);
        const bool neededForUnits =
            lastEraForUnit != nullptr && *lastEraForUnit >= civInfo.getEraNumber();

        // No need to save for both
        if (!neededForBuilding || !neededForUnits) {
            continue;
        }

        int usedForUnits = 0;
        int usedForBuildings = 0;
        for (const auto& supply : civInfo.detailedCivResources) {
            if (supply.resource.name != resource) {
                continue;
            }
            if (supply.origin == "Units") {
                usedForUnits += -supply.amount;
            } else if (supply.origin == "Buildings") {
                usedForBuildings += -supply.amount;
            }
        }

        if (constructionIsBuilding) {
            // Will more than half the total resources be used for buildings after this construction?
            if (civResourceAvailable + usedForUnits <
                usedForBuildings + amount + futureForBuildings) {
                return false;
            }
        } else {
            // Will more than half the total resources be used for units after this construction?
            if (civResourceAvailable + usedForBuildings <
                usedForUnits + amount + futureForUnits) {
                return false;
            }
        }
    }
    return true;
}

bool Automation::allowSpendingResource(const view::CivView& civView,
                                       const INonPerpetualConstruction& construction,
                                       const City* cityInfo) {
    return allowSpendingResource(requireCivFromView(civView), construction, cityInfo);
}

ThreatLevel Automation::threatAssessment(const Civilization& assessor,
                                         const Civilization& assessed) {
    const float powerLevelComparison =
        static_cast<float>(assessed.getStatForRanking(RankingType::Force)) /
        static_cast<float>(assessor.getStatForRanking(RankingType::Force));
    if (powerLevelComparison > 2.0f) {
        return ThreatLevel::VeryHigh;
    }
    if (powerLevelComparison > 1.5f) {
        return ThreatLevel::High;
    }
    if (powerLevelComparison < 0.5f) {
        return ThreatLevel::VeryLow;
    }
    if (powerLevelComparison < (1.0f / 1.5f)) {
        return ThreatLevel::Low;
    }
    return ThreatLevel::Medium;
}

ThreatLevel Automation::threatAssessment(const view::CivView& assessorView,
                                         const view::ForeignCivView& assessedView) {
    return threatAssessment(requireCivFromView(assessorView),
                            requireForeignCivFromView(assessedView));
}

bool Automation::improvementIsRemovable(const City& city, const Tile& tile) {
    GameContext::Params params;
    params.civInfo = city.civ;
    params.city = const_cast<City*>(&city);
    params.tile = const_cast<Tile*>(&tile);
    const GameContext gameContext(params);

    const TileImprovement* improvement = tile.tileImprovement();
    if (improvement == nullptr) {
        return false;
    }
    return !improvement->hasUnique(UniqueType::AutomatedUnitsWillNotReplace, gameContext) &&
           !improvement->hasUnique(UniqueType::Irremovable, gameContext);
}

Tile* Automation::getTileForConstructionImprovement(const City& city,
                                                    const TileImprovement& improvement) {
    if (city.civ == nullptr) {
        return nullptr;
    }
    const Civilization& civ = *city.civ;
    const bool hasDefensiveBonus = improvement.hasUnique(UniqueType::DefensiveBonus);

    Tile* bestTile = nullptr;
    float bestScore = -std::numeric_limits<float>::infinity();

    for (Tile* tile : city.getTiles()) {
        if (tile == nullptr) {
            continue;
        }
        if (tile->tileImprovement() != nullptr && !improvementIsRemovable(city, *tile)) {
            continue;
        }
        if (!tile->improvementFunctions.canBuildImprovement(improvement, city.state)) {
            continue;
        }

        // Needs to take into account future improvement layouts, and better placement of citadel-like improvements
        const Stats currentTileStats = tile->stats.getTileStats(&city, &civ);
        const Stats statDiff =
            tile->stats.getStatDiffForImprovement(improvement, civ, &city, &currentTileStats);
        float score = rankStatsValue(statDiff, civ);
        if (hasDefensiveBonus) {
            score += static_cast<float>(tile->aerialDistanceTo(city.getCenterTile())) +
                     tile->getDefensiveBonus(false);
        }

        if (bestTile == nullptr || score > bestScore) {
            bestTile = tile;
            bestScore = score;
        }
    }

    return bestTile;
}

float Automation::rankTile(const Tile& tile, const Civilization& civInfo) {
    const Civilization* tileOwner = tile.getOwner();
    if (tileOwner != nullptr && tileOwner != &civInfo) {
        return 0.0f; // Already belongs to another civilization, useless to us
    }
    const Stats stats = tile.stats.getTileStats(&civInfo);
    float rank = rankStatsValue(stats, civInfo);
    if (!tile.improvement.has_value()) {
        rank += 0.5f; // improvement potential!
    }
    const bool isPillaged = tile.improvementIsPillaged || tile.roadIsPillaged;
    if (isPillaged) {
        rank += 0.6f;
    }
    const TileResource* rawResource = tile.tileResource();
    const TileResource* resource =
        (rawResource != nullptr && civInfo.canSeeResource(rawResource)) ? rawResource : nullptr;
    if (resource != nullptr) {
        if (resource->resourceType != ResourceType::Bonus) {
            rank += 1.0f; // for usage
        }
        if (!tile.improvement.has_value()) {
            rank += 1.0f; // improvement potential - resources give lots when improved!
        }
        if (isPillaged) {
            rank += 1.1f; // even better, repair is faster
        }
    }
    return rank;
}

float Automation::rankTile(const view::TileView& tileView, const view::CivView& civView) {
    return rankTile(requireTileFromView(tileView), requireCivFromView(civView));
}

float Automation::rankStatsValue(const Stats& stats, const Civilization& civInfo) {
    float rank = 0.0f;
    rank += stats.food * 1.2f; // food gets more value to keep city growing

    if (civInfo.gold < 0 && civInfo.stats.statsForNextTurn.gold <= 0.0f) {
        // build more gold infrastructure if in serious gold problems
        // This could lead to oscillatory behaviour however: gold problem -> build trade post -> no gold problem -> replace trade posts -> gold problem
        rank += stats.gold;
    } else {
        // Gold is valued less than is the case for citizen assignment,
        // otherwise the AI would replace tiles with trade posts upon entering a golden age,
        // and replace the trade post again when the golden age ends.
        // We need a way to take golden age gold into account before the GA actually takes place
        rank += stats.gold / 3.0f;
    }

    rank += stats.happiness;
    rank += stats.production;
    rank += stats.science;
    rank += stats.culture;
    rank += stats.faith;
    return rank;
}

float Automation::rankStatsValue(const Stats& stats, const view::CivView& civView) {
    return rankStatsValue(stats, requireCivFromView(civView));
}

void Automation::registerRuntimeHooks() {
    {
        auto popHooks = logic::city::managers::CityPopulationManager::getRuntimeHooks();
        if (!popHooks.createCityWorkRankingContext) {
            popHooks.createCityWorkRankingContext = [](const City& city) -> std::shared_ptr<void> {
                return std::make_shared<CityWorkRankingContext>(city);
            };
        }
        if (!popHooks.rankStatsForCityWorkWithContext) {
            popHooks.rankStatsForCityWorkWithContext =
                [](const Stats& stats, const std::shared_ptr<void>& rankingContext,
                   bool areWeRankingSpecialist) -> float {
                const auto* ctx = static_cast<const CityWorkRankingContext*>(rankingContext.get());
                return ctx != nullptr ? rankStatsForCityWork(stats, *ctx, areWeRankingSpecialist)
                                      : 0.0f;
            };
        }
        if (!popHooks.rankSpecialistWithContext) {
            popHooks.rankSpecialistWithContext =
                [](const std::string& specialist,
                   const std::shared_ptr<void>& rankingContext) -> float {
                const auto* ctx = static_cast<const CityWorkRankingContext*>(rankingContext.get());
                return ctx != nullptr ? rankSpecialist(specialist, *ctx) : 0.0f;
            };
        }
        if (!popHooks.rankStatsForCityWork) {
            popHooks.rankStatsForCityWork = [](const Stats& stats, const City& city,
                                               bool areWeRankingSpecialist) -> float {
                return rankStatsForCityWork(stats, city, areWeRankingSpecialist);
            };
        }
        if (!popHooks.rankTileForCityWork) {
            popHooks.rankTileForCityWork = [](const Tile& tile, const City& city) -> float {
                return rankTileForCityWork(tile, city);
            };
        }
        if (!popHooks.rankSpecialist) {
            popHooks.rankSpecialist = [](const std::string& specialist, const City& city) -> float {
                return rankSpecialist(specialist, city);
            };
        }
        logic::city::managers::CityPopulationManager::setRuntimeHooks(std::move(popHooks));
    }

    {
        auto cityHooks = City::getRuntimeHooks();
        if (!cityHooks.getTileForConstructionImprovement) {
            cityHooks.getTileForConstructionImprovement =
                [](const City& city, const TileImprovement& improvement) -> Tile* {
                return getTileForConstructionImprovement(city, improvement);
            };
            City::setRuntimeHooks(std::move(cityHooks));
        }
    }

    // Wire view-unwrapping hooks for Automation view overloads
    {
        auto hooks = Automation::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](const view::CivView& civView) -> const Civilization* {
                return &civView.getCiv();
            };
        }
        if (!hooks.getForeignCivViewCiv) {
            hooks.getForeignCivViewCiv =
                [](const view::ForeignCivView& civView) -> const Civilization* {
                return &civView.getCiv();
            };
        }
        Automation::setRuntimeHooks(std::move(hooks));
    }
}

void Automation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(automationHooksMutex());
    automationHooksSlot() = std::move(hooks);
}

Automation::RuntimeHooks Automation::getRuntimeHooks() {
    return currentAutomationHooks();
}

void Automation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(automationHooksMutex());
    automationHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::automation
