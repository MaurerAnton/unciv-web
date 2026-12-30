#include "unciv/logic/automation/unit/EspionageAutomation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Spy.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using unciv::logic::city::City;
using models::Spy;
using models::SpyAction;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::diplomacy::DiplomacyManager;
using unciv::logic::civilization::diplomacy::RelationshipLevel;

int findSpyIndex(const std::vector<std::shared_ptr<Spy>>& spies, const Spy& spy) {
    for (std::size_t i = 0; i < spies.size(); ++i) {
        if (spies[i].get() == &spy) {
            return static_cast<int>(i);
        }
    }
    for (std::size_t i = 0; i < spies.size(); ++i) {
        if (spies[i] && *spies[i] == spy) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace

EspionageAutomation::EspionageAutomation(Civilization& civInfoRef)
    : civInfo(civInfoRef) {
    // Eagerly mirrors `private val getCivsToStealFromSorted: List<Civilization>`
    civsToStealFromSorted_ = getCivsToStealFrom();
    const auto& spies = civInfo.espionageManager.spyList;
    std::stable_sort(
        civsToStealFromSorted_.begin(),
        civsToStealFromSorted_.end(),
        [&spies](const Civilization* lhs, const Civilization* rhs) {
            auto countWorkingSpies = [&spies](const Civilization* otherCiv) -> int {
                int count = 0;
                for (const auto& spyPtr : spies) {
                    if (!spyPtr || !spyPtr->isDoingWork()) {
                        continue;
                    }
                    const City* spyCity = spyPtr->getCityOrNull();
                    if (spyCity != nullptr && spyCity->civ == otherCiv) {
                        ++count;
                    }
                }
                return count;
            };
            return countWorkingSpies(lhs) < countWorkingSpies(rhs);
        });
}

const std::vector<Civilization*>& EspionageAutomation::getCivsToStealFrom() {
    if (!civsToStealFromCache_.has_value()) {
        std::vector<Civilization*> result;
        for (Civilization* otherCiv : civInfo.getKnownCivs()) {
            if (otherCiv == nullptr || !otherCiv->isMajorCiv) {
                continue;
            }
            bool hasUnassignedExploredCity = false;
            for (const auto& cityPtr : otherCiv->cities) {
                if (cityPtr && cityPtr->getCenterTile().isExplored(civInfo) &&
                    civInfo.espionageManager.getSpyAssignedToCity(*cityPtr) == nullptr) {
                    hasUnassignedExploredCity = true;
                    break;
                }
            }
            if (hasUnassignedExploredCity &&
                !civInfo.espionageManager.getTechsToSteal(*otherCiv).empty()) {
                result.push_back(otherCiv);
            }
        }
        civsToStealFromCache_ = std::move(result);
    }
    return *civsToStealFromCache_;
}

const std::vector<Civilization*>& EspionageAutomation::getCityStatesToRig() {
    if (!cityStatesToRigCache_.has_value()) {
        std::vector<Civilization*> result;
        for (Civilization* otherCiv : civInfo.getKnownCivs()) {
            if (otherCiv != nullptr && otherCiv->isMinorCiv && otherCiv->knows(civInfo) &&
                !civInfo.isAtWarWith(*otherCiv)) {
                result.push_back(otherCiv);
            }
        }
        cityStatesToRigCache_ = std::move(result);
    }
    return *cityStatesToRigCache_;
}

void EspionageAutomation::automateSpies() {
    const auto& spies = civInfo.espionageManager.spyList;
    std::vector<Spy*> spiesToMove;
    spiesToMove.reserve(spies.size());
    for (const auto& spyPtr : spies) {
        if (spyPtr && spyPtr->isAlive() && !spyPtr->isDoingWork()) {
            spiesToMove.push_back(spyPtr.get());
        }
    }

    const int currentTurns = civInfo.gameInfo != nullptr ? civInfo.gameInfo->turns : 0;

    for (Spy* spy : spiesToMove) {
        const int randomSeed =
            static_cast<int>(spies.size()) + findSpyIndex(spies, *spy) + currentTurns;
        const int randomAction = gdx::Random(randomSeed).nextInt(10);

        // Try each operation based on the random value and success rate.
        // If an operation was not successful, try the next one.
        City* capital = civInfo.getCapital();
        bool capitalHasSpy = false;
        if (capital != nullptr) {
            for (const auto& existingSpy : spies) {
                if (existingSpy && existingSpy->getCityOrNull() == capital) {
                    capitalHasSpy = true;
                    break;
                }
            }
        }

        if (capital != nullptr && !capitalHasSpy) {
            spy->moveTo(capital);
            continue;
        }
        if (randomAction <= 7 && automateSpyStealTech(*spy)) {
            continue;
        }
        if (randomAction <= 9 && automateSpyRigElection(*spy)) {
            continue;
        }
        if (automateSpyCounterInteligence(*spy)) {
            continue;
        }
        // We might have been doing counter-intelligence and wanted to look for something better
        if (spy->isDoingWork()) {
            continue;
        }
        // Retry initial operations one more time without the randomAction check
        if (automateSpyStealTech(*spy)) {
            continue;
        }
        if (automateSpyRigElection(*spy)) {
            continue;
        }

        // There is nothing specific for our spy to do; place it in the highest-science reachable city
        City* chosenCity = nullptr;
        float bestScience = -std::numeric_limits<float>::infinity();
        if (civInfo.gameInfo != nullptr) {
            for (City* candidate : civInfo.gameInfo->getCities()) {
                if (candidate == nullptr || !spy->canMoveTo(*candidate)) {
                    continue;
                }
                const float science = candidate->cityStats.currentCityStats.science;
                if (chosenCity == nullptr || science > bestScience) {
                    bestScience = science;
                    chosenCity = candidate;
                }
            }
        }
        spy->moveTo(chosenCity);
    }

    for (const auto& spyPtr : spies) {
        if (spyPtr) {
            checkIfShouldStageCoup(*spyPtr);
        }
    }
}

bool EspionageAutomation::automateSpyStealTech(Spy& spy) {
    if (getCivsToStealFrom().empty() || civsToStealFromSorted_.empty()) {
        return false;
    }

    // Move the spy to the highest-population eligible city of the top target civilization
    City* cityToMoveTo = nullptr;
    int maxPopulation = std::numeric_limits<int>::min();
    for (const auto& cityPtr : civsToStealFromSorted_.front()->cities) {
        if (!cityPtr || !spy.canMoveTo(*cityPtr)) {
            continue;
        }
        const int pop = cityPtr->population.population;
        if (cityToMoveTo == nullptr || pop > maxPopulation) {
            maxPopulation = pop;
            cityToMoveTo = cityPtr.get();
        }
    }

    spy.moveTo(cityToMoveTo);
    return cityToMoveTo != nullptr;
}

bool EspionageAutomation::automateSpyRigElection(Spy& spy) {
    City* cityToMoveTo = nullptr;
    float bestInfluence = -std::numeric_limits<float>::infinity();

    for (Civilization* cityState : getCityStatesToRig()) {
        if (cityState == nullptr) {
            continue;
        }
        for (const auto& cityPtr : cityState->cities) {
            if (!cityPtr || cityPtr->isBeingRazed || !spy.canMoveTo(*cityPtr) ||
                cityPtr->civ == nullptr) {
                continue;
            }
            const DiplomacyManager* diplomacy = cityPtr->civ->getDiplomacyManager(civInfo);
            if (diplomacy == nullptr) {
                continue;
            }
            const float influence = diplomacy->getInfluence();
            if (!(influence < 150.0f || cityPtr->civ->getAllyCiv() != &civInfo)) {
                continue;
            }
            if (cityToMoveTo == nullptr || influence > bestInfluence) {
                bestInfluence = influence;
                cityToMoveTo = cityPtr.get();
            }
        }
    }

    spy.moveTo(cityToMoveTo);
    return cityToMoveTo != nullptr;
}

bool EspionageAutomation::automateSpyCounterInteligence(Spy& spy) {
    City* cityToMoveTo = nullptr;
    float bestScience = -std::numeric_limits<float>::infinity();

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr || !spy.canMoveTo(*cityPtr)) {
            continue;
        }
        const float science = cityPtr->cityStats.currentCityStats.science;
        if (cityToMoveTo == nullptr || science > bestScience) {
            bestScience = science;
            cityToMoveTo = cityPtr.get();
        }
    }

    if (cityToMoveTo == nullptr) {
        return false;
    }
    spy.moveTo(cityToMoveTo);
    return true;
}

void EspionageAutomation::checkIfShouldStageCoup(Spy& spy) {
    if (!spy.canDoCoup()) {
        return;
    }
    if (static_cast<double>(spy.getCoupChanceOfSuccess(false)) < 0.7) {
        return;
    }

    const City& spyCity = spy.getCity();
    const Civilization* allyCiv = spyCity.civ != nullptr ? spyCity.civ->getAllyCiv() : nullptr;
    // Don't coup city-states whose allies are our friends
    if (allyCiv != nullptr) {
        const DiplomacyManager* diplomacy = civInfo.getDiplomacyManager(*allyCiv);
        if (diplomacy != nullptr && diplomacy->isRelationshipLevelGE(RelationshipLevel::Friend)) {
            return;
        }
    }

    const auto& spies = civInfo.espionageManager.spyList;
    const int currentTurns = civInfo.gameInfo != nullptr ? civInfo.gameInfo->turns : 0;
    const int randomSeed =
        static_cast<int>(spies.size()) + findSpyIndex(spies, spy) + currentTurns;
    const int randomAction = gdx::Random(randomSeed).nextInt(100);
    if (randomAction < 20) {
        spy.setAction(SpyAction::Coup, 1);
    }
}

} // namespace unciv::logic::automation::unit
