#include "unciv/logic/automation/civilization/ReligionAutomation.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::civilization {

namespace {

float parseFloatParam(const std::vector<std::string>& params, std::size_t index) {
    if (index >= params.size()) {
        return 0.0f;
    }
    try {
        return std::stof(params[index]);
    } catch (...) {
        return 0.0f;
    }
}

const models::ruleset::unit::BaseUnit* findCheapestFaithUnit(
    const logic::civilization::Civilization& civInfo,
    const std::vector<const models::ruleset::unit::BaseUnit*>& candidateUnits) {
    using models::stats::Stat;

    // Deduplicate candidate units in insertion order matching Kotlin `associateBy({ it })`
    gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> uniqueUnits;
    for (const auto* unit : candidateUnits) {
        if (unit != nullptr) {
            uniqueUnits.insert(unit);
        }
    }

    const models::ruleset::unit::BaseUnit* cheapestUnit = nullptr;
    int lowestCost = std::numeric_limits<int>::max();

    for (const auto* unit : uniqueUnits) {
        bool hasAnyCity = false;
        int unitMinCost = std::numeric_limits<int>::max();
        for (const auto& cityPtr : civInfo.cities) {
            if (!cityPtr) {
                continue;
            }
            if (!unit->isPurchasable(cityPtr->cityConstructions) ||
                !unit->canBePurchasedWithStat(cityPtr.get(), Stat::Faith)) {
                continue;
            }
            const auto cost = unit->getStatBuyCost(*cityPtr, Stat::Faith);
            if (!cost.has_value()) {
                continue;
            }
            hasAnyCity = true;
            if (*cost < unitMinCost) {
                unitMinCost = *cost;
            }
        }
        if (hasAnyCity && (cheapestUnit == nullptr || unitMinCost < lowestCost)) {
            cheapestUnit = unit;
            lowestCost = unitMinCost;
        }
    }

    return cheapestUnit;
}

} // namespace

// --- Faith spending ---

void ReligionAutomation::spendFaithOnReligion(logic::civilization::Civilization& civInfo) {
    using logic::civilization::managers::ReligionState;
    using models::ruleset::unique::UniqueType;

    if (civInfo.cities.empty()) {
        return;
    }

    // Save for Great Prophet until religion is enhanced (or no more religions can be founded)
    if (civInfo.religionManager.religionState() != ReligionState::EnhancedReligion &&
        (civInfo.religionManager.remainingFoundableReligions() != 0 ||
         civInfo.religionManager.religionState() > ReligionState::Pantheon)) {
        buyGreatProphetInAnyCity(civInfo);
        return;
    }

    if (civInfo.religionManager.remainingFoundableReligions() == 0) {
        buyGreatPerson(civInfo);
        tryBuyAnyReligiousBuilding(civInfo);
        return;
    }

    // If we do not have majority in all our own cities, buy missionaries and inquisitors
    const models::Religion* ourReligion = civInfo.religionManager.religion;
    std::vector<logic::city::City*> citiesWithoutOurReligion;
    for (const auto& cityPtr : civInfo.cities) {
        if (cityPtr && cityPtr->religion.getMajorityReligion() != ourReligion) {
            citiesWithoutOurReligion.push_back(cityPtr.get());
        }
    }

    int religiousUnitCount = 0;
    for (const auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr &&
            (unit->hasUnique(UniqueType::CanSpreadReligion) ||
             unit->hasUnique(UniqueType::CanRemoveHeresy))) {
            ++religiousUnitCount;
        }
    }

    if (static_cast<int>(citiesWithoutOurReligion.size()) > 4 * religiousUnitCount) {
        const std::optional<std::string> ourReligionName =
            ourReligion != nullptr ? std::optional<std::string>(ourReligion->name) : std::nullopt;
        logic::city::City* highestDeficitCity = nullptr;
        int maxPressureDifference = std::numeric_limits<int>::min();
        for (logic::city::City* city : citiesWithoutOurReligion) {
            const int deficit = city->religion.getPressureDeficit(ourReligionName);
            if (highestDeficitCity == nullptr || deficit > maxPressureDifference) {
                highestDeficitCity = city;
                maxPressureDifference = deficit;
            }
        }
        if (highestDeficitCity != nullptr &&
            static_cast<float>(maxPressureDifference) >=
                Constants::aiPreferInquisitorOverMissionaryPressureDifference) {
            buyInquisitorNear(civInfo, *highestDeficitCity);
        }
        buyMissionaryInAnyCity(civInfo);
        return;
    }

    // Get an inquisitor to defend our Holy City
    logic::city::City* holyCity = civInfo.religionManager.getHolyCity();
    if (holyCity != nullptr) {
        bool holyCityIsOurs = false;
        for (const auto& cityPtr : civInfo.cities) {
            if (cityPtr.get() == holyCity) {
                holyCityIsOurs = true;
                break;
            }
        }
        int inquisitorDefenderCount = 0;
        for (const auto* unit : civInfo.units.getCivUnits()) {
            if (unit != nullptr && unit->hasUnique(UniqueType::PreventSpreadingReligion)) {
                ++inquisitorDefenderCount;
            }
        }
        if (holyCityIsOurs && inquisitorDefenderCount == 0 &&
            !holyCity->religion.isProtectedByInquisitor()) {
            buyInquisitorNear(civInfo, *holyCity);
            return;
        }
    }

    // Buy missionaries to spread our religion outside our civilization
    int spreaderCount = 0;
    for (const auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr && unit->hasUnique(UniqueType::CanSpreadReligion)) {
            ++spreaderCount;
        }
    }
    if (spreaderCount < 4) {
        buyMissionaryInAnyCity(civInfo);
        return;
    }
}

void ReligionAutomation::tryBuyAnyReligiousBuilding(logic::civilization::Civilization& civInfo) {
    using models::stats::Stat;

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        const auto* majorityReligion = cityPtr->religion.getMajorityReligion();
        if (majorityReligion == nullptr) {
            continue;
        }
        const auto& buildings = majorityReligion->buildingsPurchasableByBeliefs();
        const models::ruleset::Building* buildingToBePurchased = nullptr;
        int cheapestCost = std::numeric_limits<int>::max();

        for (const std::string& buildingName : buildings) {
            const auto& building = civInfo.getEquivalentBuilding(buildingName);
            if (!building.isPurchasable(cityPtr->cityConstructions)) {
                continue;
            }
            const auto cost = building.getStatBuyCost(*cityPtr, Stat::Faith);
            if (!cost.has_value() || *cost > civInfo.religionManager.storedFaith) {
                continue;
            }
            if (buildingToBePurchased == nullptr || *cost < cheapestCost) {
                buildingToBePurchased = &building;
                cheapestCost = *cost;
            }
        }

        if (buildingToBePurchased == nullptr) {
            continue;
        }
        cityPtr->cityConstructions.purchaseConstruction(
            *buildingToBePurchased, -1, true, Stat::Faith);
        return;
    }
}

void ReligionAutomation::buyMissionaryInAnyCity(logic::civilization::Civilization& civInfo) {
    using logic::civilization::managers::ReligionState;
    using models::ruleset::unique::UniqueType;
    using models::stats::Stat;

    if (civInfo.religionManager.religionState() < ReligionState::Religion ||
        civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<const models::ruleset::unit::BaseUnit*> missionaries;
    for (const auto& [unitName, unit] : civInfo.gameInfo->ruleset.units) {
        (void)unitName;
        if (unit.hasUnique(UniqueType::CanSpreadReligion)) {
            missionaries.push_back(&civInfo.getEquivalentUnit(unit));
        }
    }

    const auto* missionaryConstruction = findCheapestFaithUnit(civInfo, missionaries);
    if (missionaryConstruction == nullptr) {
        return;
    }

    const bool hasUniqueToTakeCivReligion =
        missionaryConstruction->hasUnique(UniqueType::TakeReligionOverBirthCity);

    std::vector<logic::city::City*> validCitiesToBuy;
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        if (cityPtr->getCenterTile().civilianUnit != nullptr) {
            continue; // Cannot purchase a civilian unit on an occupied tile
        }
        if (!hasUniqueToTakeCivReligion &&
            cityPtr->religion.getMajorityReligion() != civInfo.religionManager.religion) {
            continue;
        }
        const auto cost = missionaryConstruction->getStatBuyCost(*cityPtr, Stat::Faith);
        if (!cost.has_value() || *cost > civInfo.religionManager.storedFaith) {
            continue;
        }
        if (missionaryConstruction->isPurchasable(cityPtr->cityConstructions) &&
            missionaryConstruction->canBePurchasedWithStat(cityPtr.get(), Stat::Faith)) {
            validCitiesToBuy.push_back(cityPtr.get());
        }
    }
    if (validCitiesToBuy.empty()) {
        return;
    }

    logic::city::City* cityWithBonusCharges = nullptr;
    for (logic::city::City* city : validCitiesToBuy) {
        const auto& ruleset = city->getRuleset();
        for (const auto* unique : city->getMatchingUniques(UniqueType::UnitStartingPromotions)) {
            if (unique == nullptr || unique->params.size() <= 2) {
                continue;
            }
            const auto* promotion = ruleset.unitPromotions.getPtr(unique->params[2]);
            if (promotion != nullptr && promotion->hasUnique(UniqueType::CanSpreadReligion)) {
                cityWithBonusCharges = city;
                break;
            }
        }
        if (cityWithBonusCharges != nullptr) {
            break;
        }
    }

    logic::city::City* holyCity = nullptr;
    if (civInfo.religionManager.religion != nullptr) {
        const std::string& religionName = civInfo.religionManager.religion->name;
        for (logic::city::City* city : validCitiesToBuy) {
            if (city->isHolyCityOf(std::string_view(religionName))) {
                holyCity = city;
                break;
            }
        }
    }

    logic::city::City* cityToBuyMissionary = nullptr;
    if (cityWithBonusCharges != nullptr) {
        cityToBuyMissionary = cityWithBonusCharges;
    } else if (holyCity != nullptr) {
        cityToBuyMissionary = holyCity;
    } else {
        cityToBuyMissionary = validCitiesToBuy.front();
    }

    cityToBuyMissionary->cityConstructions.purchaseConstruction(
        *missionaryConstruction, -1, true, Stat::Faith);
}

void ReligionAutomation::buyGreatProphetInAnyCity(logic::civilization::Civilization& civInfo) {
    using logic::civilization::managers::ReligionState;
    using models::stats::Stat;

    if (civInfo.religionManager.religionState() < ReligionState::Religion) {
        return;
    }
    const auto* greatProphetUnit = civInfo.religionManager.getGreatProphetEquivalent();
    if (greatProphetUnit == nullptr) {
        return;
    }
    greatProphetUnit = &civInfo.getEquivalentUnit(*greatProphetUnit);

    logic::city::City* cityToBuyGreatProphet = nullptr;
    int lowestCost = std::numeric_limits<int>::max();
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        if (!greatProphetUnit->isPurchasable(cityPtr->cityConstructions) ||
            !greatProphetUnit->canBePurchasedWithStat(cityPtr.get(), Stat::Faith)) {
            continue;
        }
        const auto cost = greatProphetUnit->getStatBuyCost(*cityPtr, Stat::Faith);
        if (!cost.has_value() || *cost > civInfo.religionManager.storedFaith) {
            continue;
        }
        if (cityToBuyGreatProphet == nullptr || *cost < lowestCost) {
            cityToBuyGreatProphet = cityPtr.get();
            lowestCost = *cost;
        }
    }

    if (cityToBuyGreatProphet == nullptr) {
        return;
    }
    cityToBuyGreatProphet->cityConstructions.purchaseConstruction(
        *greatProphetUnit, -1, true, Stat::Faith);
}

void ReligionAutomation::buyInquisitorNear(logic::civilization::Civilization& civInfo,
                                           logic::city::City& city) {
    using logic::civilization::managers::ReligionState;
    using models::ruleset::unique::UniqueType;
    using models::stats::Stat;

    if (civInfo.religionManager.religionState() < ReligionState::Religion ||
        civInfo.gameInfo == nullptr) {
        return;
    }

    std::vector<const models::ruleset::unit::BaseUnit*> inquisitors;
    for (const auto& [unitName, unit] : civInfo.gameInfo->ruleset.units) {
        (void)unitName;
        if (unit.hasUnique(UniqueType::CanRemoveHeresy) ||
            unit.hasUnique(UniqueType::PreventSpreadingReligion)) {
            inquisitors.push_back(&civInfo.getEquivalentUnit(unit));
        }
    }

    const auto* inquisitorConstruction = findCheapestFaithUnit(civInfo, inquisitors);
    if (inquisitorConstruction == nullptr) {
        return;
    }

    const bool hasUniqueToTakeCivReligion =
        inquisitorConstruction->hasUnique(UniqueType::TakeReligionOverBirthCity);

    logic::city::City* cityToBuy = nullptr;
    int minDist = std::numeric_limits<int>::max();
    const map::tile::Tile& targetCenter = city.getCenterTile();

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        if (!hasUniqueToTakeCivReligion &&
            cityPtr->religion.getMajorityReligion() != civInfo.religionManager.religion) {
            continue;
        }
        const auto cost = inquisitorConstruction->getStatBuyCost(*cityPtr, Stat::Faith);
        if (!cost.has_value() || *cost > civInfo.religionManager.storedFaith) {
            continue;
        }
        if (!inquisitorConstruction->isPurchasable(cityPtr->cityConstructions) ||
            !inquisitorConstruction->canBePurchasedWithStat(cityPtr.get(), Stat::Faith)) {
            continue;
        }
        const int dist = cityPtr->getCenterTile().aerialDistanceTo(targetCenter);
        if (cityToBuy == nullptr || dist < minDist) {
            cityToBuy = cityPtr.get();
            minDist = dist;
        }
    }

    if (cityToBuy == nullptr) {
        return;
    }
    cityToBuy->cityConstructions.purchaseConstruction(*inquisitorConstruction, -1, true, Stat::Faith);
}

void ReligionAutomation::buyGreatPerson(logic::civilization::Civilization& civInfo) {
    using models::ruleset::unique::UniqueType;
    using models::stats::Stat;

    if (civInfo.gameInfo == nullptr) {
        return;
    }

    // Exclude Great Prophets (units with MayFoundReligion)
    std::vector<const models::ruleset::unit::BaseUnit*> greatPersonUnits;
    for (const auto& [unitName, unit] : civInfo.gameInfo->ruleset.units) {
        (void)unitName;
        if (unit.hasUnique(UniqueType::GreatPerson) &&
            !unit.hasUnique(UniqueType::MayFoundReligion)) {
            greatPersonUnits.push_back(&unit);
        }
    }

    const auto* greatPersonConstruction = findCheapestFaithUnit(civInfo, greatPersonUnits);
    if (greatPersonConstruction == nullptr) {
        return;
    }

    logic::city::City* cityToBuy = nullptr;
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        const auto cost = greatPersonConstruction->getStatBuyCost(*cityPtr, Stat::Faith);
        if (cost.has_value() && *cost <= civInfo.religionManager.storedFaith) {
            cityToBuy = cityPtr.get();
            break;
        }
    }

    if (cityToBuy == nullptr) {
        return;
    }
    cityToBuy->cityConstructions.purchaseConstruction(
        *greatPersonConstruction, -1, true, Stat::Faith);
}

// --- Rate beliefs ---

float ReligionAutomation::rateBelief(const logic::civilization::Civilization& civInfo,
                                     const models::ruleset::Belief& belief) {
    using models::ruleset::BeliefType;
    using models::ruleset::unique::GameContext;

    float score = 0.0f; // Roughly equivalent to the sum of stats gained across all cities

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        const logic::city::City& city = *cityPtr;
        city.getCenterTile().forEachTileInDistance(city.getWorkRange(), [&](map::tile::Tile& tile) {
            auto tileRng = tile.stateThisTile.stateBasedRandom("ReligionAutomation.rateBelief");
            const float tileScore = beliefBonusForTile(belief, tile, city);

            float workWeight = 0.5f; // unavailable - for now
            if (city.isWorked(tile)) {
                workWeight = 1.0f; // worked
            } else if (tile.getCity() == &city) {
                workWeight = 0.7f; // workable
            }
            score += tileScore * workWeight * (tileRng.nextFloat() * 0.05f + 0.975f);
        });

        auto cityRng = city.state.stateBasedRandom("ReligionAutomation.rateBelief");
        score += beliefBonusForCity(civInfo, belief, city) * (cityRng.nextFloat() * 0.1f + 0.95f);
    }

    auto civRng = civInfo.state.stateBasedRandom("ReligionAutomation.rateBelief");
    score += beliefBonusForPlayer(civInfo, belief) * (civRng.nextFloat() * 0.3f + 0.85f);

    if (belief.type == BeliefType::Pantheon) {
        score *= 0.9f;
    }

    score *= belief.getWeightForAiDecision(
        GameContext(const_cast<logic::civilization::Civilization*>(&civInfo)));

    return score;
}

float ReligionAutomation::beliefBonusForTile(const models::ruleset::Belief& belief,
                                             const map::tile::Tile& tile,
                                             const logic::city::City& city) {
    using models::ruleset::unique::UniqueType;

    float bonusYield = 0.0f;
    for (const auto& unique : belief.uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }
        switch (*unique.type) {
            case UniqueType::StatsFromObject: {
                if (unique.params.size() <= 1) {
                    break;
                }
                const std::string& filter = unique.params[1];
                const auto* resource = tile.tileResource();
                if (tile.matchesFilter(filter)) {
                    const bool isRemovableForestLike =
                        tile.lastTerrain != nullptr &&
                        tile.lastTerrain->hasUnique(UniqueType::ProductionBonusWhenRemoved) &&
                        tile.lastTerrain->matchesFilter(filter);
                    if (!isRemovableForestLike) {
                        bonusYield += unique.stats().sum();
                    } else if (resource != nullptr &&
                               (resource->matchesFilter(filter) || resource->isImprovedBy(filter))) {
                        // Resource pantheons remain good because we want to work the tile anyway
                        bonusYield += unique.stats().sum();
                    }
                } else if (resource != nullptr &&
                           (resource->matchesFilter(filter) || resource->isImprovedBy(filter))) {
                    bonusYield += unique.stats().sum();
                }
                break;
            }
            case UniqueType::StatsFromTilesWithout: {
                if (unique.params.size() > 3 && city.matchesInFilter(unique.params[3]) &&
                    tile.matchesFilter(unique.params[1]) &&
                    !tile.matchesFilter(unique.params[2])) {
                    bonusYield += unique.stats().sum();
                }
                break;
            }
            default:
                break;
        }
    }
    return bonusYield;
}

float ReligionAutomation::beliefBonusForCity(const logic::civilization::Civilization& civInfo,
                                             const models::ruleset::Belief& belief,
                                             const logic::city::City& city) {
    using models::ruleset::Building;
    using models::ruleset::unique::UniqueType;

    if (civInfo.gameInfo == nullptr) {
        return 0.0f;
    }

    float score = 0.0f;
    const auto& ruleSet = civInfo.gameInfo->ruleset;

    for (const auto& unique : belief.uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }
        const float modifier = std::pow(0.5f, static_cast<float>(unique.modifiers.size()));
        float uniqueScore = 0.0f;

        switch (*unique.type) {
            case UniqueType::GrowthPercentBonus:
                uniqueScore = parseFloatParam(unique.params, 0) / 3.0f;
                break;
            case UniqueType::BorderGrowthPercentage:
                uniqueScore = -parseFloatParam(unique.params, 0) / 10.0f;
                break;
            case UniqueType::StrengthForCities:
                uniqueScore = parseFloatParam(unique.params, 0) / 10.0f;
                break;
            case UniqueType::CityHealingUnits:
                uniqueScore = parseFloatParam(unique.params, 1) / 10.0f;
                break;
            case UniqueType::PercentProductionBuildings:
            case UniqueType::PercentProductionWonders:
            case UniqueType::PercentProductionUnits:
                uniqueScore = parseFloatParam(unique.params, 0) / 3.0f;
                break;
            case UniqueType::StatsFromCitiesOnSpecificTiles:
                if (unique.params.size() > 1 &&
                    city.getCenterTile().matchesFilter(unique.params[1])) {
                    uniqueScore = unique.stats().sum();
                }
                break;
            case UniqueType::StatsFromObject: {
                if (unique.params.size() <= 1) {
                    break;
                }
                const std::string& objName = unique.params[1];
                if (const auto* building = ruleSet.buildings.getPtr(objName); building != nullptr) {
                    // National wonders occur at most once per empire; regular buildings scale broadly
                    uniqueScore = unique.stats().sum() *
                                  (building->type() == Building::BuildingType::NationalWonder
                                       ? 0.25f
                                       : 1.0f);
                } else if (ruleSet.specialists.contains(objName)) {
                    uniqueScore =
                        unique.stats().sum() * (city.population.population > 8 ? 2.0f : 1.0f);
                } else {
                    uniqueScore = 0.0f;
                }
                break;
            }
            case UniqueType::StatsFromTradeRoute:
                uniqueScore = unique.stats().sum() * (city.isConnectedToCapital() ? 1.0f : 0.0f);
                break;
            case UniqueType::StatPercentFromReligionFollowers:
                uniqueScore = std::min(
                    parseFloatParam(unique.params, 0) *
                        static_cast<float>(city.population.population),
                    parseFloatParam(unique.params, 2));
                break;
            case UniqueType::StatsPerCity:
                if (unique.params.size() > 1 && city.matchesInFilter(unique.params[1])) {
                    uniqueScore = unique.stats().sum();
                }
                break;
            default:
                uniqueScore = 0.0f;
                break;
        }

        score += modifier * uniqueScore;
    }

    return score;
}

float ReligionAutomation::beliefBonusForPlayer(const logic::civilization::Civilization& civInfo,
                                               const models::ruleset::Belief& belief) {
    using logic::civilization::managers::ReligionState;
    using models::ruleset::unique::UniqueType;
    using models::stats::StatUtil;

    if (civInfo.gameInfo == nullptr) {
        return 0.0f;
    }

    float score = 0.0f;
    int numberOfFoundedReligions = 0;
    for (const auto& civPtr : civInfo.gameInfo->civilizations) {
        if (civPtr && civPtr->religionManager.religion != nullptr &&
            civPtr->religionManager.religionState() >= ReligionState::Religion) {
            ++numberOfFoundedReligions;
        }
    }
    const int maxNumberOfReligions =
        numberOfFoundedReligions + civInfo.religionManager.remainingFoundableReligions();

    // Adjust scores as religion slots fill (adapted from Civ 5 AI belief selection)
    int gameTimeScalingPercent = 100;
    switch (civInfo.religionManager.religionState()) {
        case ReligionState::FoundingReligion: {
            if (maxNumberOfReligions > 0) {
                gameTimeScalingPercent =
                    100 - ((numberOfFoundedReligions * 100) / maxNumberOfReligions);
            }
            break;
        }
        case ReligionState::EnhancingReligion: {
            int amountOfEnhancedReligions = 0;
            for (const auto& civPtr : civInfo.gameInfo->civilizations) {
                if (civPtr && civPtr->religionManager.religion != nullptr &&
                    civPtr->religionManager.religionState() == ReligionState::EnhancedReligion) {
                    ++amountOfEnhancedReligions;
                }
            }
            if (maxNumberOfReligions > 0) {
                gameTimeScalingPercent =
                    100 - ((amountOfEnhancedReligions * 100) / maxNumberOfReligions);
            }
            break;
        }
        default:
            break; // Pantheon scaling does not depend on founded religion slots
    }

    float goodEarlyModifier = 4.0f;
    if (gameTimeScalingPercent < 33) {
        goodEarlyModifier = 1.0f;
    } else if (gameTimeScalingPercent < 66) {
        goodEarlyModifier = 2.0f;
    }

    float goodLateModifier = 0.5f;
    if (gameTimeScalingPercent < 33) {
        goodLateModifier = 2.0f;
    } else if (gameTimeScalingPercent < 66) {
        goodLateModifier = 1.0f;
    }

    const auto* greatProphet = civInfo.religionManager.getGreatProphetEquivalent();

    for (const auto& unique : belief.uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }

        bool isGreatProphetConditional = false;
        if (greatProphet != nullptr) {
            for (const auto& cond : unique.getModifiers(UniqueType::ConditionalOurUnit)) {
                if (!cond.params.empty() && cond.params[0] == greatProphet->name) {
                    isGreatProphetConditional = true;
                    break;
                }
            }
        }
        const float modifier = isGreatProphetConditional ? 0.5f : 1.0f;

        float uniqueScore = 0.0f;
        switch (*unique.type) {
            case UniqueType::KillUnitPlunderNearCity:
                // AI does not farm barbarian camps specifically for plunder beliefs
                uniqueScore = 0.0f;
                break;
            case UniqueType::BuyUnitsForAmountStat:
            case UniqueType::BuyBuildingsForAmountStat: {
                if (civInfo.religionManager.religion != nullptr &&
                    !civInfo.religionManager.religion->followerBeliefUniqueMap
                         .getUniques(*unique.type)
                         .empty()) {
                    uniqueScore = 0.0f;
                } else if (unique.params.size() > 2) {
                    const auto statOpt = StatUtil::safeValueOf(unique.params[2]);
                    if (statOpt.has_value()) {
                        uniqueScore = civInfo.stats.statsForNextTurn.get(*statOpt) * 300.0f /
                                      parseFloatParam(unique.params, 1);
                    }
                }
                break;
            }
            case UniqueType::BuyUnitsWithStat:
            case UniqueType::BuyBuildingsWithStat: {
                if (civInfo.religionManager.religion != nullptr &&
                    !civInfo.religionManager.religion->followerBeliefUniqueMap
                         .getUniques(*unique.type)
                         .empty()) {
                    uniqueScore = 0.0f;
                } else if (unique.params.size() > 1) {
                    const auto statOpt = StatUtil::safeValueOf(unique.params[1]);
                    if (statOpt.has_value()) {
                        uniqueScore = civInfo.stats.statsForNextTurn.get(*statOpt) * 300.0f /
                                      static_cast<float>(civInfo.getEra().baseUnitBuyCost);
                    }
                }
                break;
            }
            case UniqueType::BuyUnitsByProductionCost:
                // Spending faith on production-cost units competes with Great People
                uniqueScore = 0.0f;
                break;
            case UniqueType::StatsWhenSpreading:
                uniqueScore = parseFloatParam(unique.params, 0) / 15.0f;
                break;
            case UniqueType::StatsWhenAdoptingReligion:
                uniqueScore = unique.stats().sum() / 50.0f;
                break;
            case UniqueType::RestingPointOfCityStatesFollowingReligionChange:
                uniqueScore = parseFloatParam(unique.params, 0) / 8.0f;
                break;
            case UniqueType::StatsFromGlobalCitiesFollowingReligion:
                uniqueScore = unique.stats().sum() * 2.0f;
                break;
            case UniqueType::StatsFromGlobalFollowers:
                uniqueScore = 10.0f * (unique.stats().sum() / parseFloatParam(unique.params, 1));
                break;
            case UniqueType::Strength:
                uniqueScore = parseFloatParam(unique.params, 0) * 3.0f;
                break;
            case UniqueType::ReligionSpreadDistance:
                uniqueScore = (10.0f + parseFloatParam(unique.params, 0)) * goodEarlyModifier;
                break;
            case UniqueType::NaturalReligionSpreadStrength:
                uniqueScore = parseFloatParam(unique.params, 0) * goodEarlyModifier / 10.0f;
                break;
            case UniqueType::SpreadReligionStrength:
                uniqueScore = parseFloatParam(unique.params, 0) * goodLateModifier / 10.0f;
                break;
            case UniqueType::FaithCostOfGreatProphetChange:
                uniqueScore = -parseFloatParam(unique.params, 0) * goodLateModifier / 10.0f;
                break;
            case UniqueType::BuyBuildingsDiscount:
            case UniqueType::BuyUnitsDiscount:
                uniqueScore = -parseFloatParam(unique.params, 2) * goodLateModifier / 5.0f;
                break;
            case UniqueType::BuyItemsDiscount:
                uniqueScore = -parseFloatParam(unique.params, 1) * goodLateModifier / 5.0f;
                break;
            default:
                uniqueScore = 0.0f;
                break;
        }

        score += modifier * uniqueScore;
    }

    return score;
}

// --- Belief selection ---

void ReligionAutomation::chooseReligiousBeliefs(logic::civilization::Civilization& civInfo) {
    choosePantheon(civInfo);
    foundReligion(civInfo);
    enhanceReligion(civInfo);
    chooseFreeBeliefs(civInfo);
}

void ReligionAutomation::choosePantheon(logic::civilization::Civilization& civInfo) {
    using models::ruleset::BeliefType;

    if (!civInfo.religionManager.canFoundOrExpandPantheon()) {
        return;
    }
    const auto* chosenPantheon = pickBeliefOfType(civInfo, BeliefType::Pantheon);
    if (chosenPantheon == nullptr) {
        return;
    }
    civInfo.religionManager.chooseBeliefs({chosenPantheon},
                                          civInfo.religionManager.usingFreeBeliefs());
}

void ReligionAutomation::foundReligion(logic::civilization::Civilization& civInfo) {
    using logic::civilization::managers::ReligionState;

    if (civInfo.religionManager.religionState() != ReligionState::FoundingReligion ||
        civInfo.gameInfo == nullptr) {
        return;
    }

    auto rng = civInfo.state.stateBasedRandom("ReligionAutomation.foundReligion");

    std::unordered_set<std::string> usedReligions;
    for (const auto& [relKey, rel] : civInfo.gameInfo->religions) {
        (void)relKey;
        usedReligions.insert(rel.name);
    }

    std::vector<std::string> availableReligions;
    for (const std::string& relName : civInfo.gameInfo->ruleset.religions) {
        if (!usedReligions.contains(relName)) {
            availableReligions.push_back(relName);
        }
    }

    std::optional<std::string> favoredReligion;
    if (civInfo.nation().favoredReligion.has_value()) {
        const std::string& fav = *civInfo.nation().favoredReligion;
        if (std::find(availableReligions.begin(), availableReligions.end(), fav) !=
            availableReligions.end()) {
            favoredReligion = fav;
        }
    }

    std::unordered_set<std::string> allFavoredReligions;
    for (const auto& civPtr : civInfo.gameInfo->civilizations) {
        if (civPtr && civPtr->nation().favoredReligion.has_value()) {
            allFavoredReligions.insert(*civPtr->nation().favoredReligion);
        }
    }

    std::vector<std::string> nonFavoredReligions;
    for (const std::string& relName : availableReligions) {
        if (!allFavoredReligions.contains(relName)) {
            nonFavoredReligions.push_back(relName);
        }
    }

    std::optional<std::string> chosenReligion;
    if (favoredReligion.has_value()) {
        chosenReligion = *favoredReligion;
    } else if (!nonFavoredReligions.empty()) {
        // Allow other civs to found their own favored religion when possible
        chosenReligion = nonFavoredReligions[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(nonFavoredReligions.size())))];
    } else if (!availableReligions.empty()) {
        chosenReligion = availableReligions[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(availableReligions.size())))];
    } else {
        return;
    }

    const auto chosenBeliefs =
        chooseBeliefs(civInfo, civInfo.religionManager.getBeliefsToChooseAtFounding());
    civInfo.religionManager.foundReligion(*chosenReligion, *chosenReligion);
    civInfo.religionManager.chooseBeliefs(chosenBeliefs);
}

void ReligionAutomation::enhanceReligion(logic::civilization::Civilization& civInfo) {
    using logic::civilization::managers::ReligionState;

    if (civInfo.religionManager.religionState() != ReligionState::EnhancingReligion) {
        return;
    }
    civInfo.religionManager.chooseBeliefs(
        chooseBeliefs(civInfo, civInfo.religionManager.getBeliefsToChooseAtEnhancing()));
}

void ReligionAutomation::chooseFreeBeliefs(logic::civilization::Civilization& civInfo) {
    if (!civInfo.religionManager.hasFreeBeliefs()) {
        return;
    }
    civInfo.religionManager.chooseBeliefs(
        chooseBeliefs(civInfo, civInfo.religionManager.freeBeliefsAsEnums()), true);
}

std::vector<const models::ruleset::Belief*> ReligionAutomation::chooseBeliefs(
    const logic::civilization::Civilization& civInfo,
    const models::Counter<models::ruleset::BeliefType>& beliefsToChoose) {
    using models::ruleset::BeliefType;
    using models::ruleset::BeliefTypeUtil;

    gdx::OrderedSet<const models::ruleset::Belief*> chosenBeliefs;

    // Gracefully skip if there are not enough available beliefs of a requested type
    for (BeliefType beliefType : BeliefTypeUtil::entries()) {
        if (beliefType == BeliefType::None) {
            continue;
        }
        const int count = beliefsToChoose[beliefType];
        for (int i = 0; i < count; ++i) {
            const auto* picked = pickBeliefOfType(civInfo, beliefType, chosenBeliefs);
            if (picked == nullptr) {
                continue;
            }
            chosenBeliefs.insert(picked);
        }
    }

    return std::vector<const models::ruleset::Belief*>(chosenBeliefs.begin(), chosenBeliefs.end());
}

const models::ruleset::Belief* ReligionAutomation::pickBeliefOfType(
    const logic::civilization::Civilization& civInfo,
    models::ruleset::BeliefType beliefType,
    const gdx::OrderedSet<const models::ruleset::Belief*>& additionalBeliefsToExclude) {
    using models::ruleset::BeliefType;
    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::UniqueType;

    if (civInfo.gameInfo == nullptr) {
        return nullptr;
    }

    const models::ruleset::Belief* bestBelief = nullptr;
    float bestScore = -std::numeric_limits<float>::infinity();

    for (const auto& [beliefName, belief] : civInfo.gameInfo->ruleset.beliefs) {
        (void)beliefName;
        if (belief.type != beliefType && beliefType != BeliefType::Any) {
            continue;
        }
        if (additionalBeliefsToExclude.contains(&belief)) {
            continue;
        }
        if (civInfo.religionManager.getReligionWithBelief(belief) != nullptr) {
            continue;
        }

        bool failsOnlyAvailable = false;
        for (const auto* unique : belief.getMatchingUniques(
                 UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext())) {
            if (unique != nullptr && !unique->conditionalsApply(civInfo.state)) {
                failsOnlyAvailable = true;
                break;
            }
        }
        if (failsOnlyAvailable) {
            continue;
        }

        if (!belief.getMatchingUniques(UniqueType::Unavailable, civInfo.state).empty()) {
            continue;
        }

        const float score = rateBelief(civInfo, belief);
        if (bestBelief == nullptr || score > bestScore) {
            bestBelief = &belief;
            bestScore = score;
        }
    }

    return bestBelief;
}

} // namespace unciv::logic::automation::civilization
