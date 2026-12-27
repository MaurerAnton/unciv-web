#include "unciv/logic/BackwardCompatibility.hpp"

#include <algorithm>
#include <regex>
#include <vector>

#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

namespace unciv::logic {

void BackwardCompatibility::removeMissingModReferences(GameInfo& gameInfo) {
    gameInfo.tileMap.removeMissingTerrainModReferences(gameInfo.ruleset);

    removeUnitsAndPromotions(gameInfo);
    removeMissingGreatPersonPoints(gameInfo);

    // Mod decided you can't repair things anymore - get rid of old pillaged improvements
    removeOldPillagedImprovements(gameInfo);
    removeMissingLastSeenImprovements(gameInfo);

    handleMissingReferencesForEachCity(gameInfo);

    removeMissingInternationalProjects(gameInfo);

    removeTechAndPolicies(gameInfo);
    updateMissingStartingEra(gameInfo);
    migrateCivID(gameInfo);
}

void BackwardCompatibility::migrateCivID(GameInfo& gameInfo) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (civPtr && civPtr->civID.empty()) {
            civPtr->civID = civPtr->civName;
        }
    }
}

void BackwardCompatibility::migrateCivID(GameInfoPreview& preview) {
    for (auto& civ : preview.civilizations) {
        if (civ.civID.empty()) {
            civ.civID = civ.civName;
        }
    }
}

void BackwardCompatibility::updateMissingStartingEra(GameInfo& gameInfo) {
    if (gameInfo.ruleset.eras.contains(gameInfo.gameParameters.startingEra)) {
        return;
    }
    if (!gameInfo.ruleset.eras.empty()) {
        gameInfo.gameParameters.startingEra = gameInfo.ruleset.eras.begin()->first;
    }
}

void BackwardCompatibility::migrateGreatGeneralPools(GameInfo& gameInfo) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        auto& gp = civPtr->greatPeople;
        const int counterVal = gp.pointsForNextGreatGeneralCounter.get("Great General");
        if (gp.pointsForNextGreatGeneral >= counterVal) {
            gp.pointsForNextGreatGeneralCounter.set("Great General", gp.pointsForNextGreatGeneral);
        } else {
            gp.pointsForNextGreatGeneral = counterVal;
        }
    }
}

void BackwardCompatibility::removeUnitsAndPromotions(GameInfo& gameInfo) {
    for (auto& tilePtr : gameInfo.tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        const auto units = tilePtr->getUnits();
        for (auto* unit : units) {
            if (unit == nullptr) {
                continue;
            }
            if (!gameInfo.ruleset.units.contains(unit->name)) {
                tilePtr->removeUnit(unit);
            }

            std::vector<std::string> existingPromotions(
                unit->promotions.promotions.begin(), unit->promotions.promotions.end());
            for (const auto& promotion : existingPromotions) {
                if (!gameInfo.ruleset.unitPromotions.contains(promotion)) {
                    unit->promotions.promotions.erase(promotion);
                }
            }
        }
    }
}

void BackwardCompatibility::removeMissingGreatPersonPoints(GameInfo& gameInfo) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        // Don't remove the 'points to next' counters, since pools do not necessarily correspond to unit names
        for (const auto& key : civPtr->greatPeople.greatGeneralPointsCounter.keys()) {
            if (!gameInfo.ruleset.units.contains(key)) {
                civPtr->greatPeople.greatGeneralPointsCounter.remove(key);
            }
        }
        for (const auto& key : civPtr->greatPeople.greatPersonPointsCounter.keys()) {
            if (!gameInfo.ruleset.units.contains(key)) {
                civPtr->greatPeople.greatPersonPointsCounter.remove(key);
            }
        }
    }
}

void BackwardCompatibility::removeOldPillagedImprovements(GameInfo& gameInfo) {
    if (!gameInfo.ruleset.tileImprovements.contains(Constants::repair)) {
        for (auto& tilePtr : gameInfo.tileMap.values()) {
            if (!tilePtr) {
                continue;
            }
            if (tilePtr->roadIsPillaged) {
                tilePtr->removeRoad();
            }
            if (tilePtr->improvementIsPillaged) {
                tilePtr->improvement.reset();
                tilePtr->improvementIsPillaged = false;
            }
        }
    }
}

void BackwardCompatibility::removeMissingLastSeenImprovements(GameInfo& gameInfo) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        const auto entries = civPtr->lastSeenImprovement.toList();
        for (const auto& [vector, improvementName] : entries) {
            if (!gameInfo.ruleset.tileImprovements.contains(improvementName)) {
                civPtr->lastSeenImprovement.remove(vector);
            }
        }
    }
}

void BackwardCompatibility::handleMissingReferencesForEachCity(GameInfo& gameInfo) {
    const auto& perpetualMap = models::ruleset::PerpetualConstruction::perpetualConstructionsMap();
    auto isInvalidConstruction = [&](const std::string& construction) -> bool {
        return !gameInfo.ruleset.buildings.contains(construction) &&
               !gameInfo.ruleset.units.contains(construction) &&
               !perpetualMap.contains(construction);
    };

    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        for (auto& cityPtr : civPtr->cities) {
            if (!cityPtr) {
                continue;
            }
            auto& cc = cityPtr->cityConstructions;

            std::vector<std::string> builtCopy(cc.builtBuildings.begin(), cc.builtBuildings.end());
            for (const auto& building : builtCopy) {
                if (!gameInfo.ruleset.buildings.contains(building)) {
                    cc.builtBuildings.erase(building);
                }
            }

            cc.editQueue([&](std::vector<std::string>& queue) {
                queue.erase(
                    std::remove_if(queue.begin(), queue.end(), isInvalidConstruction),
                    queue.end());
            });

            std::vector<std::string> inProgressKeys;
            inProgressKeys.reserve(cc.inProgressConstructions.size());
            for (const auto& [name, progress] : cc.inProgressConstructions) {
                inProgressKeys.push_back(name);
            }
            for (const auto& construction : inProgressKeys) {
                if (isInvalidConstruction(construction)) {
                    cc.inProgressConstructions.erase(construction);
                }
            }
        }
    }
}

void BackwardCompatibility::removeMissingInternationalProjects(GameInfo& gameInfo) {
    std::vector<std::string> projectNames;
    projectNames.reserve(gameInfo.internationalProjects.size());
    for (const auto& [name, proj] : gameInfo.internationalProjects) {
        projectNames.push_back(name);
    }
    for (const auto& projectName : projectNames) {
        const auto* building = gameInfo.ruleset.buildings.getPtr(projectName);
        if (building == nullptr ||
            building->type() != models::ruleset::Building::BuildingType::InternationalProject) {
            gameInfo.internationalProjects.erase(projectName);
        }
    }
}

void BackwardCompatibility::removeTechAndPolicies(GameInfo& gameInfo) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        std::vector<std::string> researchedCopy(
            civPtr->tech.techsResearched.begin(), civPtr->tech.techsResearched.end());
        for (const auto& techName : researchedCopy) {
            if (!gameInfo.ruleset.technologies.contains(techName)) {
                civPtr->tech.techsResearched.erase(techName);
            }
        }

        auto& toResearch = civPtr->tech.techsToResearch;
        toResearch.erase(
            std::remove_if(toResearch.begin(),
                           toResearch.end(),
                           [&](const std::string& techName) {
                               return !gameInfo.ruleset.technologies.contains(techName);
                           }),
            toResearch.end());

        std::vector<std::string> adoptedCopy(
            civPtr->policies.adoptedPolicies.begin(), civPtr->policies.adoptedPolicies.end());
        for (const auto& policyName : adoptedCopy) {
            if (!gameInfo.ruleset.policies.contains(policyName)) {
                civPtr->policies.adoptedPolicies.erase(policyName);
            }
        }
    }
}

void BackwardCompatibility::changeBuildingNameIfNotInRuleset(
    const models::ruleset::Ruleset& ruleSet,
    city::CityConstructions& cityConstructions,
    const std::string& oldBuildingName,
    const std::string& newBuildingName) {
    if (ruleSet.buildings.contains(oldBuildingName)) {
        return;
    }

    // Replace in built buildings
    if (cityConstructions.isBuilt(oldBuildingName)) {
        cityConstructions.removeBuilding(oldBuildingName);
        cityConstructions.addBuilding(newBuildingName);
    }

    // Replace in construction queue
    const auto currentQueue = cityConstructions.getConstructionQueue();
    const bool queueContainsNew =
        std::find(currentQueue.begin(), currentQueue.end(), newBuildingName) != currentQueue.end();
    if (!cityConstructions.isBuilt(newBuildingName) && !queueContainsNew) {
        cityConstructions.editQueue([&](std::vector<std::string>& queue) {
            for (auto& item : queue) {
                if (item == oldBuildingName) {
                    item = newBuildingName;
                }
            }
        });
    } else {
        cityConstructions.editQueue([&](std::vector<std::string>& queue) {
            queue.erase(
                std::remove(queue.begin(), queue.end(), oldBuildingName),
                queue.end());
        });
    }

    // Replace in in-progress constructions
    if (cityConstructions.inProgressConstructions.contains(oldBuildingName)) {
        if (!cityConstructions.isBuilt(newBuildingName) &&
            !cityConstructions.inProgressConstructions.contains(newBuildingName)) {
            const int progress = cityConstructions.inProgressConstructions.at(oldBuildingName);
            cityConstructions.inProgressConstructions.insertOrAssign(newBuildingName, progress);
        }
        cityConstructions.inProgressConstructions.erase(oldBuildingName);
    }
}

void BackwardCompatibility::replaceUpdatedTechName(
    civilization::managers::TechManager& techManager,
    const std::string& oldTechName,
    const std::string& newTechName) {
    if (techManager.techsResearched.contains(oldTechName)) {
        techManager.techsResearched.erase(oldTechName);
        techManager.techsResearched.insert(newTechName);
    }
    auto it = std::find(techManager.techsToResearch.begin(),
                        techManager.techsToResearch.end(),
                        oldTechName);
    if (it != techManager.techsToResearch.end()) {
        *it = newTechName;
    }
    if (techManager.techsInProgress.contains(oldTechName)) {
        const int progress = techManager.researchOfTech(oldTechName);
        techManager.techsInProgress.insertOrAssign(newTechName, progress);
        techManager.techsInProgress.erase(oldTechName);
    }
}

void BackwardCompatibility::replaceDiplomacyFlag(GameInfo& gameInfo,
                                                 civilization::diplomacy::DiplomacyFlags oldFlag,
                                                 civilization::diplomacy::DiplomacyFlags newFlag) {
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        for (auto& [key, dm] : civPtr->diplomacy) {
            if (dm.hasFlag(oldFlag)) {
                const int value = dm.getFlag(oldFlag);
                dm.removeFlag(oldFlag);
                dm.setFlag(newFlag, value);
            }
        }
    }
}

void BackwardCompatibility::updateDeprecations(models::ruleset::ModOptions& /*modOptions*/) noexcept {
    // Intentionally empty, mirroring upstream `fun ModOptions.updateDeprecations() { }`.
}

void BackwardCompatibility::convertFortify(GameInfo& gameInfo) {
    static const std::regex kFortifyRegex(R"(^Fortify\s+(\d+)([\w\s]*)$)");
    for (auto& civPtr : gameInfo.civilizations) {
        if (!civPtr) {
            continue;
        }
        for (auto* unit : civPtr->units.getCivUnits()) {
            if (unit == nullptr || !unit->action.has_value()) {
                continue;
            }
            std::smatch match;
            if (std::regex_match(*unit->action, match, kFortifyRegex)) {
                unit->turnsFortified = std::stoi(match[1].str());
                unit->action = "Fortify" + match[2].str();
            }
        }
    }
}

void BackwardCompatibility::migrateToTileHistory(GameInfo& gameInfo) {
    if (gameInfo.historyStartTurn >= 0) {
        return;
    }
    for (auto* city : gameInfo.getCities()) {
        if (city == nullptr) {
            continue;
        }
        for (auto* tile : city->getTiles()) {
            if (tile != nullptr) {
                tile->history.recordTakeOwnership(*tile);
            }
        }
    }
    gameInfo.historyStartTurn = gameInfo.turns;
}

void BackwardCompatibility::ensureUnitIds(GameInfo& gameInfo) {
    gameInfo.ensureLastUnitId();
    for (auto& tilePtr : gameInfo.tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        for (auto* unit : tilePtr->getUnits()) {
            if (unit != nullptr && unit->id == Constants::NO_ID) {
                unit->id = gameInfo.getNextUnitId();
            }
        }
    }
}

} // namespace unciv::logic
