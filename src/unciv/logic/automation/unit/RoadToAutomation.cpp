#include "unciv/logic/automation/unit/RoadToAutomation.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/utils/Log.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using map::mapunit::MapUnit;
using map::mapunit::movement::UnitMovement;
using map::tile::RoadStatus;
using map::tile::RoadStatusUtil;
using map::tile::Tile;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileImprovement;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::MapUnitAction;
using unciv::logic::civilization::NotificationCategory;
using unciv::logic::civilization::NotificationIcon;

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

std::string formatTilePositions(const std::vector<Tile*>& tiles) {
    std::ostringstream oss;
    oss << '[';
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        if (tiles[i] != nullptr) {
            oss << tiles[i]->position.toString();
        } else {
            oss << "null";
        }
    }
    oss << ']';
    return oss.str();
}

} // namespace

RoadToAutomation::RoadToAutomation(Civilization& civInfoRef)
    : civInfo(civInfoRef),
      actualBestRoadAvailable_(civInfoRef.tech.getBestRoadAvailable()) {}

void RoadToAutomation::automateConnectRoad(
    MapUnit& unit,
    const std::unordered_set<Tile*>& tilesWhereWeWillBeCaptured) {
    (void)tilesWhereWeWillBeCaptured; // Reserved for future capture-avoidance checks

    if (actualBestRoadAvailable_ == RoadStatus::None) {
        return;
    }

    Tile* currentTile = &unit.getTile();

    Tile* destinationTile = nullptr;
    if (unit.automatedRoadConnectionDestination.has_value() && civInfo.gameInfo != nullptr) {
        destinationTile =
            &civInfo.gameInfo->tileMap[*unit.automatedRoadConnectionDestination];
    }
    if (destinationTile == nullptr) {
        stopAndCleanAutomation(unit);
        return;
    }

    auto notify = [this, &unit](const std::string& msg) {
        civInfo.addNotification(
            msg,
            std::make_shared<MapUnitAction>(unit),
            NotificationCategory::Units,
            {NotificationIcon::Construction});
    };

    UnitMovement& movement = getUnitMovement(unit);
    const utils::Tag logTag("RoadToAutomation");

    // The path is rebuilt on every call, so it always starts from wherever the worker is now
    const std::optional<std::vector<Tile*>> pathToDestOpt =
        movement.getRoadPath(*destinationTile);
    if (!pathToDestOpt.has_value()) {
        utils::Log::debug(logTag, "WorkerAutomation: %s -> connect road failed", unit.name);
        stopAndCleanAutomation(unit);
        notify("Connect road failed!");
        return;
    }

    const std::vector<Tile*>& pathToDest = *pathToDestOpt;
    utils::Log::debug(
        logTag,
        "WorkerAutomation: %s -> found connect road path to destination tile: %s, %s",
        unit.name,
        destinationTile->position.toString(),
        formatTilePositions(pathToDest));

    int currTileIndex = -1;
    for (std::size_t i = 0; i < pathToDest.size(); ++i) {
        if (pathToDest[i] == currentTile) {
            currTileIndex = static_cast<int>(i);
            break;
        }
    }

    const int lastIndex = static_cast<int>(pathToDest.size()) - 1;

    // Cannot build a road on this tile; search forward for the furthest reachable tile
    // in the path that we can move to and stop on the first one that needs a road.
    if (unit.hasMovement() && !shouldBuildRoadOnTile(*currentTile)) {
        if (currTileIndex == lastIndex) {
            // The last tile in the path is unbuildable or already has the target road
            stopAndCleanAutomation(unit);
            notify("Connect road completed");
            return;
        }

        if (currTileIndex < lastIndex) {
            Tile* nextTile = currentTile;
            for (int idx = currTileIndex + 1; idx < static_cast<int>(pathToDest.size()); ++idx) {
                Tile* futureTile = pathToDest[static_cast<std::size_t>(idx)];
                if (futureTile != nullptr &&
                    movement.canReachInCurrentTurn(*futureTile) &&
                    movement.canMoveTo(*futureTile)) {
                    nextTile = futureTile;
                    if (shouldBuildRoadOnTile(*futureTile)) {
                        break; // Stop on this tile
                    }
                }
            }

            if (nextTile != currentTile) {
                movement.moveToTile(*nextTile);
                currentTile = &unit.getTile();
            }
        }
    }

    // Re-check remaining movement after potentially moving
    if (!unit.hasMovement()) {
        return;
    }

    // Repair pillaged roads first - try to build a new one if a mod removed repair
    const Ruleset* ruleset =
        currentTile->ruleset != nullptr
            ? currentTile->ruleset
            : (civInfo.gameInfo != nullptr ? &civInfo.gameInfo->ruleset : nullptr);
    if (ruleset == nullptr) {
        return;
    }

    const TileImprovement* repairImprovement = nullptr;
    if (currentTile->roadStatus != RoadStatus::None && currentTile->roadIsPillaged) {
        repairImprovement = ruleset->tileImprovements.getPtr(Constants::repair);
    }

    const TileImprovement* buildImprovement = nullptr;
    if (shouldBuildRoadOnTile(*currentTile) &&
        currentTile->getImprovementInProgress() !=
            RoadStatusUtil::name(actualBestRoadAvailable_)) {
        buildImprovement = RoadStatusUtil::improvement(actualBestRoadAvailable_, *ruleset);
    }

    const TileImprovement* chosenImprovement =
        repairImprovement != nullptr ? repairImprovement : buildImprovement;
    if (chosenImprovement != nullptr) {
        unit.getTile().startWorkingOnImprovement(*chosenImprovement, civInfo, unit);
    }
}

void RoadToAutomation::stopAndCleanAutomation(MapUnit& unit) {
    unit.automated = false;
    unit.action = std::nullopt;
    unit.automatedRoadConnectionDestination = std::nullopt;

    Tile& tile = unit.getTile();
    const std::optional<std::string> inProgress = tile.getImprovementInProgress();
    const Ruleset* ruleset =
        tile.ruleset != nullptr
            ? tile.ruleset
            : (civInfo.gameInfo != nullptr ? &civInfo.gameInfo->ruleset : nullptr);
    if (inProgress.has_value() && ruleset != nullptr) {
        const TileImprovement* improvement = ruleset->tileImprovements.getPtr(*inProgress);
        if (improvement != nullptr && improvement->isRoad()) {
            tile.stopWorkingOnImprovement();
        }
    }
}

bool RoadToAutomation::shouldBuildRoadOnTile(const Tile& tile) const {
    if (tile.isMarkedForCreatesOneImprovement()) {
        return false;
    }
    if (tile.roadIsPillaged) {
        return true;
    }
    return !tile.isCityCenter() && // Cannot build road on city center tiles
           // Special case for civs that treat forests/jungles as roads inside territory:
           // do not build roads until railroads are unlocked
           !(tile.hasConnection(civInfo) && actualBestRoadAvailable_ == RoadStatus::Road) &&
           tile.roadStatus != actualBestRoadAvailable_; // Build or upgrade if possible
}

} // namespace unciv::logic::automation::unit
