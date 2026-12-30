#include "unciv/logic/automation/unit/ReligiousUnitAutomation.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using unciv::logic::city::City;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActions;
using map::mapunit::actions::UnitActionType;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::Religion;
using models::ruleset::unique::UniqueType;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::RankingType;
using unciv::logic::civilization::diplomacy::DiplomacyFlags;
using unciv::logic::civilization::diplomacy::DiplomacyManager;
using unciv::logic::civilization::diplomacy::RelationshipLevel;

// Matches ThreatLevel enum ordinals in Automation.kt:
// VeryLow = 0, Low = 1, Medium = 2, High = 3, VeryHigh = 4
constexpr int THREAT_LEVEL_VERY_LOW = 0;
constexpr int THREAT_LEVEL_LOW = 1;
constexpr int THREAT_LEVEL_MEDIUM = 2;
constexpr int THREAT_LEVEL_HIGH = 3;
constexpr int THREAT_LEVEL_VERY_HIGH = 4;

std::mutex& religiousAutomationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ReligiousUnitAutomation::RuntimeHooks& religiousAutomationHooksSlot() {
    static ReligiousUnitAutomation::RuntimeHooks hooks;
    return hooks;
}

ReligiousUnitAutomation::RuntimeHooks currentReligiousAutomationHooks() {
    std::lock_guard<std::mutex> lock(religiousAutomationHooksMutex());
    return religiousAutomationHooksSlot();
}

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

bool isUnitVisibleTo(const MapUnit& targetUnit, const Civilization& viewer) {
    return utils::DebugUtils::VISIBLE_MAP || targetUnit.isVisibleTo(viewer);
}

bool sameReligion(const Religion* lhs, const Religion* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    return lhs->name == rhs->name;
}

/**
 * Built-in fallback mirroring `Automation.threatAssessment(assessor, assessed)` 1:1.
 */
int defaultThreatAssessment(const Civilization& assessor, const Civilization& assessed) {
    const int assessorForce = assessor.getStatForRanking(RankingType::Force);
    const int assessedForce = assessed.getStatForRanking(RankingType::Force);
    if (assessorForce == 0) {
        if (assessedForce > 0) {
            return THREAT_LEVEL_VERY_HIGH;
        }
        if (assessedForce < 0) {
            return THREAT_LEVEL_VERY_LOW;
        }
        return THREAT_LEVEL_MEDIUM;
    }
    const float powerLevelComparison =
        static_cast<float>(assessedForce) / static_cast<float>(assessorForce);
    if (powerLevelComparison > 2.0f) {
        return THREAT_LEVEL_VERY_HIGH;
    }
    if (powerLevelComparison > 1.5f) {
        return THREAT_LEVEL_HIGH;
    }
    if (powerLevelComparison < 0.5f) {
        return THREAT_LEVEL_VERY_LOW;
    }
    if (powerLevelComparison < (1.0f / 1.5f)) {
        return THREAT_LEVEL_LOW;
    }
    return THREAT_LEVEL_MEDIUM;
}

int evaluateThreatAssessment(const Civilization& assessor, const Civilization& assessed) {
    const auto hooks = currentReligiousAutomationHooks();
    if (hooks.threatAssessment) {
        return hooks.threatAssessment(assessor, assessed);
    }
    return defaultThreatAssessment(assessor, assessed);
}

/**
 * Built-in fallback mirroring `UnitAutomation.tryEnterOwnClosestCity(unit)` 1:1.
 */
bool defaultTryEnterOwnClosestCity(MapUnit& unit) {
    UnitMovement& movement = getUnitMovement(unit);
    const Tile& unitTile = unit.getTile();
    std::vector<City*> cities = unit.getCiv().getCityPointers();
    std::stable_sort(
        cities.begin(),
        cities.end(),
        [&unitTile](const City* lhs, const City* rhs) {
            return lhs->getCenterTile().aerialDistanceTo(unitTile) <
                   rhs->getCenterTile().aerialDistanceTo(unitTile);
        });

    for (City* city : cities) {
        if (city != nullptr && movement.canReach(city->getCenterTile())) {
            movement.headTowards(city->getCenterTile());
            return true;
        }
    }
    return false;
}

bool invokeTryEnterOwnClosestCity(MapUnit& unit) {
    const auto hooks = currentReligiousAutomationHooks();
    if (hooks.tryEnterOwnClosestCity) {
        return hooks.tryEnterOwnClosestCity(unit);
    }
    return defaultTryEnterOwnClosestCity(unit);
}

} // namespace

void ReligiousUnitAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(religiousAutomationHooksMutex());
    religiousAutomationHooksSlot() = std::move(hooks);
}

ReligiousUnitAutomation::RuntimeHooks ReligiousUnitAutomation::getRuntimeHooks() {
    return currentReligiousAutomationHooks();
}

void ReligiousUnitAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(religiousAutomationHooksMutex());
    religiousAutomationHooksSlot() = RuntimeHooks{};
}

void ReligiousUnitAutomation::automateMissionary(
    MapUnit& unit,
    const std::unordered_set<Tile*>& dangerousTiles) {
    Civilization& civ = unit.getCiv();
    const Religion* civReligion = civ.religionManager.religion;

    if (!unit.religion.has_value() || civReligion == nullptr ||
        *unit.religion != civReligion->name) {
        unit.disband();
        return;
    }

    std::vector<City*> ourCitiesWithoutReligion;
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr && !sameReligion(cityPtr->religion.getMajorityReligion(), civReligion)) {
            ourCitiesWithoutReligion.push_back(cityPtr.get());
        }
    }

    auto isValidSpreadReligionTarget = [&civ](const City& city) -> bool {
        if (city.civ == nullptr) {
            return true;
        }
        const DiplomacyManager* diplomacyManager = civ.getDiplomacyManager(*city.civ);
        if (diplomacyManager != nullptr &&
            diplomacyManager->hasFlag(DiplomacyFlags::AgreedToNotSpreadReligion)) {
            // See NextTurnAutomation - if the agreement conditions still hold, keep it
            if (diplomacyManager->relationshipLevel() == RelationshipLevel::Ally) {
                return false;
            }
            if (evaluateThreatAssessment(civ, *city.civ) >= THREAT_LEVEL_HIGH) {
                return false;
            }
        }
        return true;
    };

    const Tile& unitTile = unit.getTile();

    // Lowest rank value will be chosen
    auto rankCityForReligionSpread = [&civ, &unitTile](const City& city) -> int {
        int rank = city.getCenterTile().aerialDistanceTo(unitTile);
        if (city.civ != nullptr) {
            const DiplomacyManager* diplomacyManager = civ.getDiplomacyManager(*city.civ);
            if (diplomacyManager != nullptr &&
                diplomacyManager->hasFlag(DiplomacyFlags::AgreedToNotSpreadReligion)) {
                rank += 10; // Greatly discourage, unless other options are much farther away
            }
        }
        return rank;
    };

    std::vector<City*> candidateCities;
    if (!ourCitiesWithoutReligion.empty()) {
        candidateCities = std::move(ourCitiesWithoutReligion);
        std::stable_sort(
            candidateCities.begin(),
            candidateCities.end(),
            [&unitTile](const City* lhs, const City* rhs) {
                return lhs->getCenterTile().aerialDistanceTo(unitTile) <
                       rhs->getCenterTile().aerialDistanceTo(unitTile);
            });
    } else {
        for (Civilization* otherCiv : civ.getKnownCivs()) {
            if (otherCiv == nullptr || otherCiv->isAtWarWith(civ)) {
                continue;
            }
            for (const auto& cityPtr : otherCiv->cities) {
                // ForeignCivView.cities() exposes only explored cities
                if (!cityPtr || !cityPtr->getCenterTile().isExplored(civ)) {
                    continue;
                }
                if (sameReligion(cityPtr->religion.getMajorityReligion(), civReligion)) {
                    continue;
                }
                if (isProbablyProtectedByInquisitor(*cityPtr, civ, unit.religion)) {
                    continue;
                }
                if (!isValidSpreadReligionTarget(*cityPtr)) {
                    continue;
                }
                candidateCities.push_back(cityPtr.get());
            }
        }
        std::stable_sort(
            candidateCities.begin(),
            candidateCities.end(),
            [&rankCityForReligionSpread](const City* lhs, const City* rhs) {
                return rankCityForReligionSpread(*lhs) < rankCityForReligionSpread(*rhs);
            });
    }

    // If every reachable tile of a city is dangerous, try the next best city (up to 5)
    UnitMovement& movement = getUnitMovement(unit);
    City* chosenCity = nullptr;
    Tile* destination = nullptr;
    const std::size_t maxCandidates = std::min<std::size_t>(candidateCities.size(), 5);
    for (std::size_t i = 0; i < maxCandidates; ++i) {
        City* candidate = candidateCities[i];
        std::vector<Tile*> safeTiles;
        for (Tile* tile : candidate->getTiles()) {
            if (tile != nullptr &&
                (movement.canMoveTo(*tile) || tile == &unitTile) &&
                dangerousTiles.find(tile) == dangerousTiles.end()) {
                safeTiles.push_back(tile);
            }
        }
        std::stable_sort(
            safeTiles.begin(),
            safeTiles.end(),
            [&unitTile](const Tile* lhs, const Tile* rhs) {
                return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
            });
        for (Tile* tile : safeTiles) {
            if (movement.canReach(*tile)) {
                destination = tile;
                break;
            }
        }
        if (destination != nullptr) {
            chosenCity = candidate;
            break;
        }
    }

    if (chosenCity == nullptr || destination == nullptr) {
        return;
    }

    movement.headTowards(*destination);

    // The action is only enabled if the unit may spread religion in the city it is standing in
    const std::vector<Tile*> cityTiles = chosenCity->getTiles();
    Tile* currentTile = &unit.getTile();
    if (std::find(cityTiles.begin(), cityTiles.end(), currentTile) != cityTiles.end()) {
        UnitActions::invokeUnitAction(unit, UnitActionType::SpreadReligion);
    }
}

bool ReligiousUnitAutomation::isProbablyProtectedByInquisitor(
    const City& city,
    const Civilization& viewer,
    const std::optional<std::string>& fromReligion) {
    for (Tile* tile : city.getCenterTile().getTilesInDistance(1)) {
        if (tile == nullptr || !tile->isExplored(viewer)) {
            continue;
        }
        for (const MapUnit* unit : tile->getUnits()) {
            if (unit != nullptr && isUnitVisibleTo(*unit, viewer) &&
                unit->religion.has_value() &&
                (!fromReligion.has_value() || *unit->religion != *fromReligion) &&
                unit->hasUnique(UniqueType::PreventSpreadingReligion)) {
                return true;
            }
        }
    }
    return false;
}

void ReligiousUnitAutomation::automateInquisitor(
    MapUnit& unit,
    const std::unordered_set<Tile*>& dangerousTiles) {
    Civilization& civ = unit.getCiv();
    const Religion* civReligion = civ.religionManager.religion;

    if (!unit.religion.has_value() || civReligion == nullptr ||
        *unit.religion != civReligion->name) {
        // No need to keep a unit we cannot use, as it only blocks spreads of other religions
        unit.disband();
        return;
    }

    const std::optional<std::string> civReligionName = civReligion->name;
    City* holyCity = civ.religionManager.getHolyCity();
    // Also returns nullptr if the inquisitor cannot convert cities
    City* cityToConvert = determineBestInquisitorCityToConvert(unit);
    const int pressureDeficit =
        (cityToConvert == nullptr) ? 0 : cityToConvert->religion.getPressureDeficit(civReligionName);

    const Tile& unitTile = unit.getTile();

    // Cities with highest population are prioritized for protection
    City* cityToProtect = nullptr;
    int maxProtectPop = std::numeric_limits<int>::min();
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr || !sameReligion(cityPtr->religion.getMajorityReligion(), civReligion)) {
            continue;
        }
        // Only consider cities not currently protected or protected by us
        if (cityPtr->religion.isProtectedByInquisitor() &&
            cityPtr->getCenterTile().aerialDistanceTo(unitTile) > 1) {
            continue;
        }
        if (cityToProtect == nullptr || cityPtr->population.population > maxProtectPop) {
            maxProtectPop = cityPtr->population.population;
            cityToProtect = cityPtr.get();
        }
    }

    City* destinationCity = nullptr;
    if (cityToConvert != nullptr &&
        (cityToConvert == holyCity ||
         static_cast<float>(pressureDeficit) >
             Constants::aiPreferInquisitorOverMissionaryPressureDifference ||
         (cityToConvert->religion.isBlockedHolyCity &&
          cityToConvert->religion.religionThisIsTheHolyCityOf == civReligionName)) &&
        unit.hasUnique(UniqueType::CanRemoveHeresy)) {
        destinationCity = cityToConvert;
    } else if (cityToProtect != nullptr &&
               unit.hasUnique(UniqueType::PreventSpreadingReligion)) {
        // If we are the ones protecting the holy city, stay there instead of leaving it unprotected
        if (holyCity != nullptr &&
            (!holyCity->religion.isProtectedByInquisitor() ||
             holyCity->getCenterTile().aerialDistanceTo(unitTile) <= 1)) {
            destinationCity = holyCity;
        } else {
            destinationCity = cityToProtect;
        }
    } else if (cityToConvert != nullptr) {
        destinationCity = cityToConvert;
    }

    if (destinationCity == nullptr) {
        return;
    }

    UnitMovement& movement = getUnitMovement(unit);
    std::vector<Tile*> neighborCandidates;
    for (Tile* tile : destinationCity->getCenterTile().neighbors()) {
        if (tile != nullptr && tile->isExplored(civ) &&
            (movement.canMoveTo(*tile) || tile == &unitTile) &&
            dangerousTiles.find(tile) == dangerousTiles.end()) {
            neighborCandidates.push_back(tile);
        }
    }

    std::stable_sort(
        neighborCandidates.begin(),
        neighborCandidates.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    Tile* destinationTile = nullptr;
    for (Tile* candidate : neighborCandidates) {
        if (movement.canReach(*candidate)) {
            destinationTile = candidate;
            break;
        }
    }
    if (destinationTile == nullptr) {
        return;
    }

    movement.headTowards(*destinationTile);

    if (cityToConvert != nullptr && unit.getTile().getCity() == destinationCity) {
        UnitActions::invokeUnitAction(unit, UnitActionType::RemoveHeresy);
    }
}

City* ReligiousUnitAutomation::determineBestInquisitorCityToConvert(const MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const Religion* civReligion = civ.religionManager.religion;
    if (civReligion == nullptr || !unit.religion.has_value() ||
        *unit.religion != civReligion->name ||
        !unit.hasUnique(UniqueType::CanRemoveHeresy)) {
        return nullptr;
    }

    City* holyCity = civ.religionManager.getHolyCity();
    // Our own holy city was taken over
    if (holyCity != nullptr && holyCity->civ == &civ &&
        !sameReligion(holyCity->religion.getMajorityReligion(), civReligion)) {
        return holyCity;
    }

    for (const auto& cityPtr : civ.cities) {
        if (cityPtr && cityPtr->religion.isBlockedHolyCity &&
            cityPtr->religion.religionThisIsTheHolyCityOf == unit.religion) {
            return cityPtr.get();
        }
    }

    // Find own cities currently controlled by another majority religion
    std::vector<City*> relevantCities;
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        const Religion* majorityReligion = cityPtr->religion.getMajorityReligion();
        if (majorityReligion != nullptr && !sameReligion(majorityReligion, civReligion)) {
            relevantCities.push_back(cityPtr.get());
        }
    }

    const Tile& unitTile = unit.getTile();
    const std::optional<std::string> civReligionName = civReligion->name;

    City* closeCity = nullptr;
    int minCloseDeficit = std::numeric_limits<int>::max();
    for (City* city : relevantCities) {
        if (city->getCenterTile().aerialDistanceTo(unitTile) <= 20) {
            const int deficit = city->religion.getPressureDeficit(civReligionName);
            if (closeCity == nullptr || deficit < minCloseDeficit) {
                minCloseDeficit = deficit;
                closeCity = city;
            }
        }
    }
    if (closeCity != nullptr) {
        return closeCity;
    }

    City* bestCity = nullptr;
    int minDeficit = std::numeric_limits<int>::max();
    for (City* city : relevantCities) {
        const int deficit = city->religion.getPressureDeficit(civReligionName);
        if (bestCity == nullptr || deficit < minDeficit) {
            minDeficit = deficit;
            bestCity = city;
        }
    }
    return bestCity;
}

void ReligiousUnitAutomation::foundReligion(MapUnit& unit) {
    Tile& unitTile = unit.getTile();
    UnitMovement& movement = getUnitMovement(unit);

    City* cityToFoundReligionAt = nullptr;
    if (unitTile.isCityCenter() && unitTile.owningCity != nullptr &&
        !unitTile.owningCity->isHolyCity()) {
        cityToFoundReligionAt = unitTile.owningCity;
    } else {
        for (const auto& cityPtr : unit.getCiv().cities) {
            if (!cityPtr || cityPtr->isHolyCity()) {
                continue;
            }
            Tile& centerTile = cityPtr->getCenterTile();
            if (movement.canMoveTo(centerTile) && movement.canReach(centerTile)) {
                cityToFoundReligionAt = cityPtr.get();
                break;
            }
        }
    }

    if (cityToFoundReligionAt == nullptr) {
        return;
    }
    if (&unitTile != &cityToFoundReligionAt->getCenterTile()) {
        movement.headTowards(cityToFoundReligionAt->getCenterTile());
        return;
    }

    UnitActions::invokeUnitAction(unit, UnitActionType::FoundReligion);
}

void ReligiousUnitAutomation::enhanceReligion(MapUnit& unit) {
    // Try to go to a nearby city
    if (!unit.getTile().isCityCenter()) {
        invokeTryEnterOwnClosestCity(unit);
    }

    // If unable to reach a city center this turn, nothing else to do
    if (!unit.getTile().isCityCenter()) {
        return;
    }

    UnitActions::invokeUnitAction(unit, UnitActionType::EnhanceReligion);
}

} // namespace unciv::logic::automation::unit
