#include "unciv/logic/automation/city/ConstructionAutomation.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::logic::automation::city {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ConstructionAutomation::RuntimeHooks& hooksSlot() {
    static ConstructionAutomation::RuntimeHooks hooks;
    return hooks;
}

ConstructionAutomation::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

float parseFloatInvariant(const std::string& text) {
    std::istringstream iss(text);
    iss.imbue(std::locale::classic());
    float value = 0.0f;
    iss >> value;
    return value;
}

int parseIntInvariant(const std::string& text) {
    std::istringstream iss(text);
    iss.imbue(std::locale::classic());
    int value = 0;
    iss >> value;
    return value;
}

/**
 * RAII guard guaranteeing `city.expansion.setTransients()` runs on exit from
 * `computeCityBaseline()` and `getStatDifferenceFromBuilding()`, reverting temporary
 * tile ownership mutations caused by cloning the city and calling `setTransients`.
 */
struct CityExpansionRevertGuard {
    logic::city::City& city;

    explicit CityExpansionRevertGuard(logic::city::City& cityRef) noexcept : city(cityRef) {}
    CityExpansionRevertGuard(const CityExpansionRevertGuard&) = delete;
    CityExpansionRevertGuard& operator=(const CityExpansionRevertGuard&) = delete;

    ~CityExpansionRevertGuard() {
        city.expansion.setTransients();
    }
};

logic::civilization::Civilization& requireCityCiv(const logic::city::City& city) {
    if (city.civ == nullptr) {
        throw std::logic_error("ConstructionAutomation requires city.civ to be initialized");
    }
    return *city.civ;
}

const gdx::OrderedSet<std::string>& requireSpaceResources(
    const logic::civilization::Civilization& civInfo) {
    if (civInfo.gameInfo == nullptr) {
        throw std::logic_error(
            "ConstructionAutomation requires civInfo.gameInfo to be initialized");
    }
    return civInfo.gameInfo->spaceResources;
}

double computeAverageProduction(const logic::civilization::Civilization& civInfo) {
    if (civInfo.cities.empty()) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    double sum = 0.0;
    for (const auto& cityPtr : civInfo.cities) {
        if (cityPtr != nullptr) {
            sum += static_cast<double>(cityPtr->cityStats.currentCityStats.production);
        }
    }
    return sum / static_cast<double>(civInfo.cities.size());
}

} // namespace

// --- RuntimeHooks ---

void ConstructionAutomation::registerRuntimeHooks() {
    auto cityHooks = logic::city::City::getRuntimeHooks();
    cityHooks.chooseNextConstructionForAI = [](logic::city::CityConstructions& cc) {
        ConstructionAutomation(cc).chooseNextConstruction();
    };
    logic::city::City::setRuntimeHooks(std::move(cityHooks));
}

void ConstructionAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

ConstructionAutomation::RuntimeHooks ConstructionAutomation::getRuntimeHooks() {
    return currentHooks();
}

void ConstructionAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

// --- Construction ---

ConstructionAutomation::ConstructionAutomation(
    logic::city::CityConstructions& cityConstructionsRef)
    : cityConstructions(cityConstructionsRef),
      city_(cityConstructionsRef.getCity()),
      civInfo_(requireCityCiv(city_)),
      cityState_(city_.state),
      cityStats_(city_.cityStats),
      personality_(civInfo_.getPersonality()),
      civUnits_(civInfo_.units.getCivUnits()),
      cities_(static_cast<int>(civInfo_.cities.size())),
      allTechsAreResearched_(civInfo_.tech.allTechsAreResearched()),
      isAtWar_(civInfo_.isAtWar()),
      spaceshipParts_(requireSpaceResources(civInfo_)),
      averageProduction_(computeAverageProduction(civInfo_)),
      cityIsOverAverageProduction_(
          static_cast<double>(city_.cityStats.currentCityStats.production) >= averageProduction_) {
    const auto avoidUniques = personality_.getMatchingUniques(
        models::ruleset::unique::UniqueType::WillNotBuild, cityState_);
    constructionsToAvoid_.reserve(avoidUniques.size());
    for (const auto* unique : avoidUniques) {
        if (unique != nullptr && !unique->params.empty()) {
            constructionsToAvoid_.push_back(unique->params[0]);
        }
    }

    int workerCount = 0;
    for (const auto* unit : civUnits_) {
        if (unit == nullptr) {
            continue;
        }
        if (unit->getBaseUnit().isMilitary()) {
            ++militaryUnits_;
        }
        if (unit->cache.hasUniqueToBuildImprovements) {
            ++workerCount;
        }
    }
    workers_ = static_cast<float>(workerCount);

    for (const auto* victory : civInfo_.victoryManager.getAvailableVictories()) {
        if (victory == nullptr) {
            continue;
        }
        const auto* milestone = civInfo_.victoryManager.getNextMilestone(*victory);
        if (milestone != nullptr && milestone->type.has_value() &&
            (*milestone->type == models::ruleset::MilestoneType::BuiltBuilding ||
             *milestone->type == models::ruleset::MilestoneType::BuildingBuiltGlobally) &&
            !milestone->params.empty()) {
            buildingsForVictory_.push_back(milestone->params[0]);
        }
    }
}

// --- Filtering & Caching Helpers ---

bool ConstructionAutomation::shouldAvoidConstruction(
    const models::ruleset::IConstruction& construction) const {
    const auto& stateForConditionals = cityState_;
    const auto* building = dynamic_cast<const models::ruleset::Building*>(&construction);
    const auto* unit = dynamic_cast<const models::ruleset::unit::BaseUnit*>(&construction);
    for (const auto& toAvoid : constructionsToAvoid_) {
        if (building != nullptr && building->matchesFilter(toAvoid, stateForConditionals)) {
            return true;
        }
        if (unit != nullptr && unit->matchesFilter(toAvoid, stateForConditionals)) {
            return true;
        }
    }
    return false;
}

std::vector<const models::ruleset::Building*> ConstructionAutomation::getBuildings() const {
    const auto& ruleset = city_.getRuleset();
    const bool isHuman = civInfo_.isHuman();
    const auto& disabled = city_.disabledConstructions();
    std::vector<const models::ruleset::Building*> result;
    result.reserve(ruleset.buildings.size());
    for (const auto& [name, building] : ruleset.buildings) {
        (void)name;
        if ((isHuman && disabled.contains(building.name)) || shouldAvoidConstruction(building)) {
            continue;
        }
        result.push_back(&building);
    }
    return result;
}

std::vector<const models::ruleset::Building*> ConstructionAutomation::getNonWonders() const {
    auto allBuildings = getBuildings();
    std::vector<const models::ruleset::Building*> result;
    result.reserve(allBuildings.size());
    for (const auto* building : allBuildings) {
        if (building->type() != models::ruleset::Building::BuildingType::Building) {
            continue;
        }
        const auto it = buildableBuildings_.find(building->name);
        if (it != buildableBuildings_.end() && !it->second) {
            continue;
        }
        result.push_back(building);
    }
    return result;
}

std::vector<const models::ruleset::unit::BaseUnit*> ConstructionAutomation::getUnits() const {
    const auto& ruleset = city_.getRuleset();
    const bool isHuman = civInfo_.isHuman();
    const auto& disabled = city_.disabledConstructions();
    std::vector<const models::ruleset::unit::BaseUnit*> result;
    result.reserve(ruleset.units.size());
    for (const auto& [name, unit] : ruleset.units) {
        (void)name;
        const auto it = buildableUnits_.find(unit.name);
        if ((it != buildableUnits_.end() && !it->second) ||
            (isHuman && disabled.contains(unit.name)) ||
            shouldAvoidConstruction(unit)) {
            continue;
        }
        result.push_back(&unit);
    }
    return result;
}

bool ConstructionAutomation::isBuildingBuildableCached(
    const models::ruleset::Building& building) {
    const auto it = buildableBuildings_.find(building.name);
    if (it != buildableBuildings_.end()) {
        return it->second;
    }
    const bool buildable = building.isBuildable(cityConstructions);
    buildableBuildings_.emplace(building.name, buildable);
    return buildable;
}

bool ConstructionAutomation::isUnitBuildableCached(
    const models::ruleset::unit::BaseUnit& unit) {
    const auto it = buildableUnits_.find(unit.name);
    if (it != buildableUnits_.end()) {
        return it->second;
    }
    const bool buildable = unit.isBuildable(cityConstructions);
    buildableUnits_.emplace(unit.name, buildable);
    return buildable;
}

std::vector<const models::ruleset::Building*> ConstructionAutomation::filterBuildableBuildings(
    const std::vector<const models::ruleset::Building*>& candidates) {
    std::vector<const models::ruleset::Building*> result;
    for (const auto* building : candidates) {
        if (building != nullptr && isBuildingBuildableCached(*building)) {
            result.push_back(building);
        }
    }
    return result;
}

std::vector<const models::ruleset::unit::BaseUnit*> ConstructionAutomation::filterBuildableUnits(
    const std::vector<const models::ruleset::unit::BaseUnit*>& candidates) {
    std::vector<const models::ruleset::unit::BaseUnit*> result;
    for (const auto* unit : candidates) {
        if (unit != nullptr && isUnitBuildableCached(*unit)) {
            result.push_back(unit);
        }
    }
    return result;
}

void ConstructionAutomation::addChoice(std::vector<ConstructionChoice>& choices,
                                       const models::ruleset::IConstruction& choice,
                                       float choiceModifier) {
    float extraAiModifier = 1.0f;
    if (civInfo_.isAI()) {
        if (const auto* nonPerpetual =
                dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&choice)) {
            models::ruleset::unique::GameContext::Params ctxParams;
            ctxParams.civInfo = &civInfo_;
            ctxParams.city = &city_;
            extraAiModifier = nonPerpetual->getWeightForAiDecision(
                models::ruleset::unique::GameContext(ctxParams));
        }
    }
    choices.push_back(ConstructionChoice{
        &choice,
        choiceModifier * extraAiModifier,
        cityConstructions.getRemainingWork(choice.name),
        cityConstructions.productionForConstruction(choice.name)});
}

// --- Entry Point ---

void ConstructionAutomation::chooseNextConstruction() {
    Timers::timeThis("ConstructionAutomation.chooseNextConstruction", [&]() {
        if (dynamic_cast<const models::ruleset::PerpetualConstruction*>(
                &cityConstructions.getCurrentConstruction()) == nullptr) {
            return; // don't want to be stuck on these forever
        }

        addBuildingChoices();

        if (!city_.isPuppet) {
            addSpaceshipPartChoice();
            addWorkerChoice();
            addWorkBoatChoice();
            addMilitaryUnitChoice();
        }

        const models::ruleset::IConstruction* chosenConstruction = nullptr;
        if (relativeCostEffectiveness_.empty()) { // choose one of the special constructions instead
            if (models::ruleset::PerpetualConstruction::science().isBuildable(cityConstructions) &&
                !allTechsAreResearched_) {
                chosenConstruction = &models::ruleset::PerpetualConstruction::science();
            } else if (models::ruleset::PerpetualConstruction::gold().isBuildable(
                           cityConstructions)) {
                chosenConstruction = &models::ruleset::PerpetualConstruction::gold();
            } else if (models::ruleset::PerpetualConstruction::culture().isBuildable(
                           cityConstructions) &&
                       !civInfo_.policies.allPoliciesAdopted(true)) {
                chosenConstruction = &models::ruleset::PerpetualConstruction::culture();
            } else if (models::ruleset::PerpetualConstruction::faith().isBuildable(
                           cityConstructions)) {
                chosenConstruction = &models::ruleset::PerpetualConstruction::faith();
            } else {
                chosenConstruction = &models::ruleset::PerpetualConstruction::idle();
            }
        } else {
            const ConstructionChoice* best = &relativeCostEffectiveness_.front();
            auto scoreOf = [](const ConstructionChoice& item) noexcept -> float {
                const float denom = static_cast<float>(std::max(item.remainingWork, 1));
                return std::max(item.choiceModifier / denom, 0.0f);
            };
            float bestScore = scoreOf(*best);
            for (std::size_t i = 1; i < relativeCostEffectiveness_.size(); ++i) {
                const float candidateScore = scoreOf(relativeCostEffectiveness_[i]);
                if (candidateScore > bestScore) {
                    bestScore = candidateScore;
                    best = &relativeCostEffectiveness_[i];
                }
            }
            chosenConstruction = best->choice;
        }

        // Do not notify while in resistance (you can't do anything about it) - still notify for puppets ("annex already!")
        // Also do not notify while city screen open - might be a buying spree, not helpful
        // Also do not notify when the decision hasn't changed
        const bool noNotification =
            city_.isInResistance() ||
            civInfo_.isAI() ||
            cityConstructions.currentConstructionName() == chosenConstruction->name ||
            isCityScreenCurrentlyOpen();

        cityConstructions.setCurrentConstruction(chosenConstruction->name);
        if (noNotification) {
            return;
        }

        civInfo_.addNotification(
            "[" + city_.name + "] has started working on [" + chosenConstruction->name + "]",
            logic::civilization::CityAction::withLocation(city_),
            logic::civilization::NotificationCategory::Production,
            {logic::civilization::NotificationIcon::Construction});
    });
}

// --- Choice Builders ---

void ConstructionAutomation::addMilitaryUnitChoice() {
    if (!isAtWar_ && !cityIsOverAverageProduction_) {
        return; // don't make any military units here. Infrastructure first!
    }
    if (civInfo_.stats.getUnitSupplyDeficit() > 0) {
        return; // we don't want more units if it's already hurting our empire
    }
    if (!isAtWar_ && (civInfo_.stats.statsForNextTurn.gold < 0.0f ||
                      militaryUnits_ > std::max(7, cities_ * 5))) {
        return;
    }
    if (civInfo_.gold < -50) {
        return;
    }

    const auto* militaryUnit = Automation::chooseMilitaryUnit(city_, getUnits());
    if (militaryUnit == nullptr) {
        return;
    }

    const float unitsToCitiesRatio =
        static_cast<float>(cities_) / static_cast<float>(militaryUnits_ + 1);
    // Most buildings and civilian units contribute to the civ's growth; military units are anti-growth
    float modifier = 1.0f + std::sqrt(unitsToCitiesRatio) / 2.0f;
    if (isAtWar_) {
        modifier *= 2.0f;
    }

    if (Automation::afraidOfBarbarians(civInfo_)) {
        modifier = 2.0f; // military units are pro-growth if pressured by barbs
    }
    if (!cityIsOverAverageProduction_) {
        modifier /= 5.0f; // higher production cities will deal with this
    }

    const auto& centerTile = city_.getCenterTile();
    const auto& civilianUnit = centerTile.civilianUnit;
    if (civilianUnit != nullptr &&
        civilianUnit->hasUnique(models::ruleset::unique::UniqueType::FoundCity)) {
        bool hasNearbyFriendlyMilitary = false;
        for (const auto* tile : centerTile.getTilesInDistance(city_.getExpandRange())) {
            if (tile != nullptr && tile->militaryUnit != nullptr &&
                tile->militaryUnit->civ == &civInfo_) {
                hasNearbyFriendlyMilitary = true;
                break;
            }
        }
        if (!hasNearbyFriendlyMilitary) {
            modifier = 5.0f; // there's a settler just sitting here, doing nothing - BAD
        }
    }

    if (!civInfo_.isAIOrAutoPlaying()) {
        modifier /= 2.0f; // Players prefer to make their own unit choices usually
    }
    modifier *= personality_.modifierFocus(
        models::ruleset::nation::PersonalityValue::Military, 0.3f);
    addChoice(relativeCostEffectiveness_, *militaryUnit, modifier);
}

void ConstructionAutomation::addWorkBoatChoice() {
    // Does the ruleset even have "Workboats"?
    std::vector<const models::ruleset::unit::BaseUnit*> workboatCandidates;
    for (const auto* unit : getUnits()) {
        if (unit->hasUnique(models::ruleset::unique::UniqueType::CreateWaterImprovements) &&
            Automation::allowAutomatedConstruction(civInfo_, city_, *unit)) {
            workboatCandidates.push_back(unit);
        }
    }
    const auto buildableList = filterBuildableUnits(workboatCandidates);
    gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> buildableWorkboatUnits;
    for (const auto* unit : buildableList) {
        buildableWorkboatUnits.insert(unit);
    }
    if (buildableWorkboatUnits.empty()) {
        return;
    }

    // Is there already a Workboat nearby?
    int maxMovement = 0;
    bool firstUnit = true;
    for (const auto* unit : buildableWorkboatUnits) {
        if (firstUnit || unit->movement > maxMovement) {
            maxMovement = unit->movement;
            firstUnit = false;
        }
    }
    const int twoTurnsMovement = maxMovement * 2;

    const auto isOurWorkBoat = [&](const map::mapunit::MapUnit& mapUnit) {
        return mapUnit.cache.hasUniqueToCreateWaterImprovements && mapUnit.civ == &civInfo_;
    };

    bool alreadyHasWorkBoat = false;
    for (const auto* tile : city_.getCenterTile().getTilesInDistance(twoTurnsMovement)) {
        if (tile != nullptr && tile->civilianUnit != nullptr &&
            isOurWorkBoat(*tile->civilianUnit)) {
            alreadyHasWorkBoat = true;
            break;
        }
    }
    if (alreadyHasWorkBoat) {
        return;
    }

    const auto hooks = currentHooks();

    // Define what makes a tile worth sending a Workboat to
    const auto isWorthImproving = [&](const map::tile::Tile& tile) -> bool {
        if (tile.getOwner() != &civInfo_) {
            return false;
        }
        const bool workableSea = hooks.hasWorkableSeaResource
                                     ? hooks.hasWorkableSeaResource(tile, civInfo_)
                                     : hasWorkableSeaResourceDefault(tile, civInfo_);
        if (!workableSea) {
            return false;
        }
        return hooks.isNotBonusResourceOrWorkable
                   ? hooks.isNotBonusResourceOrWorkable(tile, civInfo_)
                   : isNotBonusResourceOrWorkableDefault(tile, civInfo_);
    };

    // Search for a tile justifying producing a Workboat
    const auto findTileWorthImproving = [&]() -> bool {
        const int searchMaxTiles =
            civInfo_.gameInfo->ruleset.modOptions.constants.workboatAutomationSearchMaxTiles;
        map::BFS bfs(&city_.getCenterTile(), [&](map::tile::Tile* t) -> bool {
            if (t == nullptr) {
                return false;
            }
            return (t->isWater || t->isCityCenter()) &&
                   (t->getOwner() == nullptr || t->isFriendlyTerritory(civInfo_)) &&
                   t->isExplored(civInfo_); // Sending workboats through unexplored terrain would be cheating
        });
        do {
            map::tile::Tile* tile = bfs.nextStep();
            if (tile == nullptr) {
                break;
            }
            if (isWorthImproving(*tile)) {
                return true;
            }
        } while (bfs.size() < searchMaxTiles);
        return false;
    };

    if (!findTileWorthImproving()) {
        return;
    }

    const models::ruleset::unit::BaseUnit* cheapestWorkboat = nullptr;
    for (const auto* unit : buildableWorkboatUnits) {
        if (cheapestWorkboat == nullptr || unit->cost < cheapestWorkboat->cost) {
            cheapestWorkboat = unit;
        }
    }
    if (cheapestWorkboat != nullptr) {
        addChoice(relativeCostEffectiveness_, *cheapestWorkboat, 6.0f); // Improving coastal luxuries etc. is quite important
    }
}

void ConstructionAutomation::addWorkerChoice() {
    std::vector<const models::ruleset::unit::BaseUnit*> workerCandidates;
    for (const auto* unit : getUnits()) {
        if (unit->hasUnique(models::ruleset::unique::UniqueType::BuildImprovements) &&
            Automation::allowAutomatedConstruction(civInfo_, city_, *unit)) {
            workerCandidates.push_back(unit);
        }
    }
    const auto workerEquivalents = filterBuildableUnits(workerCandidates);
    if (workerEquivalents.empty()) {
        return; // for mods with no worker units
    }

    // Dedicate 1 worker for the first city (CS), then 1.8 workers per city up to 5 cities,
    // from then on build 1.3 more workers for every additional city.
    const float numberOfWorkersWeWant =
        (cities_ <= 1)
            ? 1.0f
            : (cities_ <= 5 ? static_cast<float>(cities_) * 1.8f
                            : 9.0f + 1.3f * static_cast<float>(cities_ - 5));

    if (workers_ < numberOfWorkersWeWant) {
        const float modifier =
            numberOfWorkersWeWant /
            (workers_ + 0.17f); // The worse our worker to city ratio is, the more desperate we are
        const models::ruleset::unit::BaseUnit* cheapestWorker = workerEquivalents.front();
        for (std::size_t i = 1; i < workerEquivalents.size(); ++i) {
            if (workerEquivalents[i]->cost < cheapestWorker->cost) {
                cheapestWorker = workerEquivalents[i];
            }
        }
        addChoice(relativeCostEffectiveness_, *cheapestWorker, modifier);
    }
}

void ConstructionAutomation::addSpaceshipPartChoice() {
    if (!cityIsOverAverageProduction_) {
        return; // don't waste time building them in low-production cities
    }
    if (!civInfo_.hasUnique(
            models::ruleset::unique::UniqueType::EnablesConstructionOfSpaceshipParts)) {
        return;
    }

    const models::ruleset::INonPerpetualConstruction* spaceshipPart = nullptr;
    for (const auto* building : getNonWonders()) {
        if (spaceshipParts_.contains(building->name) && isBuildingBuildableCached(*building)) {
            spaceshipPart = building;
            break;
        }
    }
    if (spaceshipPart == nullptr) {
        for (const auto* unit : getUnits()) {
            if (spaceshipParts_.contains(unit->name) && isUnitBuildableCached(*unit)) {
                spaceshipPart = unit;
                break;
            }
        }
    }
    if (spaceshipPart == nullptr) {
        return;
    }

    // We're weighing Apollo Program according to personality. If we decided to invest in that,
    // we might as well commit to it.
    constexpr float modifier = 20.0f;
    addChoice(relativeCostEffectiveness_, *spaceshipPart, modifier);
}

void ConstructionAutomation::addBuildingChoices() {
    const models::stats::Stats cityBaseline = computeCityBaseline();
    int totalCivPopulation = 0;
    for (const auto& cityPtr : civInfo_.cities) {
        if (cityPtr != nullptr) {
            totalCivPopulation += cityPtr->population.population;
        }
    }

    for (const auto* building : filterBuildableBuildings(getBuildings())) {
        const bool isRegularBuilding =
            building->type() == models::ruleset::Building::BuildingType::Building;
        if (!isRegularBuilding && city_.isPuppet) {
            continue;
        }
        // We shouldn't try to build wonders in undeveloped cities and empires
        if (!isRegularBuilding && (!cityIsOverAverageProduction_ || totalCivPopulation < 12)) {
            continue;
        }
        addChoice(relativeCostEffectiveness_, *building,
                  getValueOfBuilding(*building, cityBaseline));
    }
}

// --- Building Evaluation ---

float ConstructionAutomation::getValueOfBuilding(const models::ruleset::Building& building,
                                                 const models::stats::Stats& cityBaseline) {
    float value = 0.0f;
    value += applyBuildingStats(building, cityBaseline);
    value += getMilitaryBuildingValue(building);
    value += getVictoryBuildingValue(building);
    value += getOnetimeUniqueBonuses(building);
    return value;
}

float ConstructionAutomation::getOnetimeUniqueBonuses(
    const models::ruleset::Building& building) const {
    using models::ruleset::unique::UniqueType;

    float value = 0.0f;
    if (building.type() != models::ruleset::Building::BuildingType::Building) {
        // Buildings generally don't have these uniques, and Wonders generally only one of these,
        // so we can save some time by not checking every building for every unique.
        auto aliveMajors = civInfo_.gameInfo->getAliveMajorCivs();
        std::stable_sort(
            aliveMajors.begin(), aliveMajors.end(),
            [](const logic::civilization::Civilization* a,
               const logic::civilization::Civilization* b) {
                return a->getStatForRanking(logic::civilization::RankingType::Technologies) >
                       b->getStatForRanking(logic::civilization::RankingType::Technologies);
            });
        int techRankIndex = -1;
        for (std::size_t i = 0; i < aliveMajors.size(); ++i) {
            if (aliveMajors[i] == &civInfo_) {
                techRankIndex = static_cast<int>(i);
                break;
            }
        }
        // Wonders are a one-time occurrence: value less if someone is going to build them before us anyway
        value -= static_cast<float>(techRankIndex);

        const auto& civPersonality = civInfo_.getPersonality();
        if (building.hasUnique(UniqueType::OneTimeFreePolicy) ||
            building.hasUnique(UniqueType::OneTimeAmountFreePolicies)) {
            value += civPersonality.culture;
        } else if (building.hasUnique(UniqueType::OneTimeFreeTech) ||
                   building.hasUnique(UniqueType::OneTimeAmountFreeTechs)) {
            value += civPersonality.science;
        } else if (building.hasUnique(UniqueType::OneTimeAmountFreeUnits) ||
                   building.hasUnique(UniqueType::OneTimeFreeUnit)) {
            value += civPersonality.production; // Pyramids, Louvre
        } else if (building.hasUnique(UniqueType::OneTimeFreeGreatPerson)) {
            value += civPersonality.science; // Will pick scientist
        } else if (building.hasUnique(UniqueType::OneTimeEnterGoldenAge) ||
                   building.hasUnique(UniqueType::GoldenAgeLength) ||
                   building.hasUnique(UniqueType::OneTimeEnterGoldenAgeTurns)) {
            value += civPersonality.expansion; // Relatively more important on many cities
        } else if (building.hasUnique(UniqueType::EnemyUnitsSpendExtraMovement)) {
            value += civPersonality.declareWar;
        } else if (building.hasUnique(UniqueType::OneTimeGainPopulation) ||
                   building.hasUnique(UniqueType::OneTimeGainPopulationRandomCity)) {
            value += civPersonality.food;
        } else if (building.hasUnique(UniqueType::StatPercentFromTradeRoutes)) {
            value += civPersonality.gold;
        } else if (building.hasUnique(UniqueType::Strength)) {
            value += civPersonality.military;
        } else if (building.hasUnique(UniqueType::StatPercentBonusCities)) {
            value += civPersonality.culture; // Sistine Chapel in base game
        }
    } else {
        if (building.hasUnique(UniqueType::CreatesOneImprovement)) {
            value += 5.0f; // District-type buildings
        } else if (building.hasUnique(UniqueType::ProvidesResources)) {
            value += 3.0f;
        } else if (building.hasUnique(UniqueType::StatPercentFromObjectToResource)) {
            value += 1.5f;
        } else if (building.requiredResource.has_value() &&
                   civInfo_.gameInfo->spaceResources.contains(*building.requiredResource)) {
            value += -4.0f;
        }
    }
    return value;
}

float ConstructionAutomation::getVictoryBuildingValue(
    const models::ruleset::Building& building) const {
    using models::ruleset::unique::UniqueType;

    float value = 0.0f;
    if (!cityIsOverAverageProduction_) {
        return value;
    }
    if (building.hasUnique(UniqueType::TriggersCulturalVictory) ||
        building.hasUnique(UniqueType::TriggersVictory)) {
        value += 20.0f; // If we're this close to winning, ignore preferred victory type
    }
    if (building.hasUnique(UniqueType::EnablesConstructionOfSpaceshipParts)) {
        value += 10.0f * personality_.modifierFocus(
                             models::ruleset::nation::PersonalityValue::Science, 0.3f);
    }
    return value;
}

float ConstructionAutomation::getMilitaryBuildingValue(
    const models::ruleset::Building& building) const {
    using models::ruleset::nation::PersonalityValue;
    using models::ruleset::unique::UniqueType;

    float value = 0.0f;
    float warModifier = isAtWar_ ? 1.0f : 0.5f;

    // If this city is the closest city to another civ, that makes it a likely candidate for attack
    const auto hooks = currentHooks();
    for (const auto* knownCiv : civInfo_.getKnownCivs()) {
        if (knownCiv == nullptr) {
            continue;
        }
        const logic::city::City* capital = knownCiv->getCapital();
        const logic::city::City* nearestForeignCity =
            hooks.getForeignCityNearCapital
                ? hooks.getForeignCityNearCapital(capital, civInfo_)
                : getForeignCityNearCapitalDefault(capital, civInfo_);
        if (nearestForeignCity == &city_) {
            warModifier *= 2.0f;
            break;
        }
    }

    const float defensivePersonality =
        personality_.inverseModifierFocus(PersonalityValue::Aggressive, 0.3f);
    value += warModifier * static_cast<float>(building.cityHealth) /
             static_cast<float>(city_.getMaxHealth()) * defensivePersonality;
    // The + 3 here is to reduce the priority of building walls immediately
    value += warModifier * static_cast<float>(building.cityStrength) /
             (city_.getStrength() + 3.0f) * defensivePersonality;

    building.forEachMatchingUnique(
        UniqueType::UnitStartingExperience, cityState_,
        [&](const models::ruleset::unique::Unique& experienceUnique) {
            if (experienceUnique.params.size() < 2) {
                return;
            }
            float modifier = parseFloatInvariant(experienceUnique.params[1]) / 5.0f;
            modifier *= cityIsOverAverageProduction_ ? 1.0f : 0.2f; // You shouldn't be cranking out units anytime soon
            modifier *= personality_.modifierFocus(PersonalityValue::Military, 0.3f);
            // Defensive civs can still want a good military
            modifier *=
                std::max(personality_.modifierFocus(PersonalityValue::Aggressive, 0.2f), 1.0f);
            value += modifier;
        });

    if (building.hasUnique(UniqueType::EnablesNuclearWeapons) &&
        !civInfo_.hasUnique(UniqueType::EnablesNuclearWeapons)) {
        value += 10.0f * personality_.modifierFocus(PersonalityValue::Military, 0.3f);
    }

    return value;
}

float ConstructionAutomation::applyBuildingStats(const models::ruleset::Building& building,
                                                 const models::stats::Stats& cityBaseline) {
    models::stats::Stats buildingStats =
        getStatDifferenceFromBuilding(building.name, cityBaseline);
    buildingStats.add(getBuildingStatsFromUniques(building, buildingStats));

    buildingStats.food *= 3.0f;
    buildingStats.production *= 2.0f;
    // Everything's weighed by rankStatsValue, which ranks gold at 0.3; make that 0.6 (vs Science being 1)
    buildingStats.gold *= 2.0f;

    if (civInfo_.getHappiness() < 10 ||
        civInfo_.getHappiness() < static_cast<int>(civInfo_.cities.size())) {
        buildingStats.happiness *= 3.0f;
    }

    if (city_.cityStats.currentCityStats.culture < 2.0f) {
        buildingStats.culture *= 2.0f; // We need to start growing borders
    }

    for (const auto stat : models::stats::StatUtil::entries()) {
        buildingStats[stat] *=
            personality_.scaledFocus(models::ruleset::nation::PersonalityValueUtil::get(stat));
    }

    return Automation::rankStatsValue(buildingStats.clone(), civInfo_);
}

models::stats::Stats ConstructionAutomation::computeCityBaseline() {
    logic::city::City baselineCity = city_.clone();
    CityExpansionRevertGuard revertGuard(city_);
    baselineCity.setTransients(civInfo_); // Temporarily reassigns owned tiles; reverted by revertGuard
    // Don't consider growth penalties for food values (we can work more mines/specialists instead of farms)
    baselineCity.cityStats.update(nullptr, true, false, false);
    return baselineCity.cityStats.currentCityStats;
}

models::stats::Stats ConstructionAutomation::getStatDifferenceFromBuilding(
    const std::string& buildingName,
    const models::stats::Stats& cityBaseline) {
    logic::city::City newCity = city_.clone();
    CityExpansionRevertGuard revertGuard(city_);
    newCity.setTransients(civInfo_); // Temporarily reassigns owned tiles; reverted by revertGuard
    newCity.cityConstructions.builtBuildings.insert(buildingName);
    newCity.cityConstructions.setTransients();
    newCity.cityStats.update(nullptr, true, false, false);
    return newCity.cityStats.currentCityStats - cityBaseline;
}

models::stats::Stats ConstructionAutomation::getBuildingStatsFromUniques(
    const models::ruleset::Building& building,
    const models::stats::Stats& buildingStats) const {
    using models::ruleset::unique::UniqueType;

    models::stats::Stats stats;
    building.forEachMatchingUnique(
        UniqueType::StatPercentBonusCities, cityState_,
        [&](const models::ruleset::unique::Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            const auto statType = models::stats::StatUtil::valueOf(unique.params[1]);
            const float relativeAmount = parseFloatInvariant(unique.params[0]) / 100.0f;
            const float amount = civInfo_.stats.statsForNextTurn[statType] * relativeAmount;
            stats[statType] += amount;
        });

    building.forEachMatchingUnique(
        UniqueType::CarryOverFood, cityState_,
        [&](const models::ruleset::unique::Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            if (city_.matchesInFilter(unique.params[1]) &&
                parseIntInvariant(unique.params[0]) != 0) {
                const float foodGain = cityStats_.currentCityStats.food + buildingStats.food;
                const float relativeAmount = parseFloatInvariant(unique.params[0]) / 100.0f;
                // Essentially gives us the food per turn this unique saves us
                stats[models::stats::Stat::Food] += foodGain * relativeAmount;
            }
        });

    return stats;
}

// --- Built-in Fallbacks ---

bool ConstructionAutomation::isCityScreenCurrentlyOpen() {
    if (!UncivGame::isCurrentInitialized()) {
        return false;
    }
    const auto screen = UncivGame::current().getScreen();
    if (!screen) {
        return false;
    }
    const auto hooks = currentHooks();
    if (hooks.isCityScreenOpen) {
        return hooks.isCityScreenOpen(screen.get());
    }
    return false;
}

bool ConstructionAutomation::hasWorkableSeaResourceDefault(
    const map::tile::Tile& tile,
    const logic::civilization::Civilization& civ) {
    const auto* resource = tile.tileResource();
    if (resource == nullptr || !civ.canSeeResource(resource) || !tile.isWater) {
        return false;
    }
    if (tile.improvement.has_value() && resource->isImprovedBy(*tile.improvement)) {
        return false;
    }
    if (tile.ruleset == nullptr) {
        return false;
    }
    for (const auto& improvementName : resource->getImprovements()) {
        const auto* improvement = tile.ruleset->tileImprovements.getPtr(improvementName);
        if (improvement != nullptr &&
            tile.improvementFunctions.canBuildImprovement(*improvement, civ.state)) {
            return true;
        }
    }
    return false;
}

bool ConstructionAutomation::isNotBonusResourceOrWorkableDefault(
    const map::tile::Tile& tile,
    const logic::civilization::Civilization& civ) {
    const auto* resource = tile.tileResource();
    if (resource == nullptr || !civ.canSeeResource(resource)) {
        return false;
    }
    if (resource->resourceType != models::ruleset::tile::ResourceType::Bonus) {
        return true;
    }
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr != nullptr &&
            cityPtr->tilesInRange.contains(const_cast<map::tile::Tile*>(&tile))) {
            return true;
        }
    }
    return false;
}

logic::city::City* ConstructionAutomation::getForeignCityNearCapitalDefault(
    const logic::city::City* capital,
    const logic::civilization::Civilization& foreignCiv) {
    if (capital == nullptr || foreignCiv.cities.empty()) {
        return nullptr;
    }
    const auto& capitalTile = capital->getCenterTile();
    logic::city::City* closestCity = nullptr;
    int minDistance = std::numeric_limits<int>::max();
    for (const auto& foreignCityPtr : foreignCiv.cities) {
        if (foreignCityPtr == nullptr) {
            continue;
        }
        const int currentDistance =
            foreignCityPtr->getCenterTile().aerialDistanceTo(capitalTile);
        if (closestCity == nullptr || currentDistance < minDistance) {
            closestCity = foreignCityPtr.get();
            minDistance = currentDistance;
        }
    }
    return closestCity;
}

} // namespace unciv::logic::automation::city
