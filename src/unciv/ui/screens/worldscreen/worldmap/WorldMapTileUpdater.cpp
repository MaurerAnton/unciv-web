#include "unciv/ui/screens/worldscreen/worldmap/WorldMapTileUpdater.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/unit/CityLocationTileRanker.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerCityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerUnitFlag.hpp"
#include "unciv/view/AttackableTileView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {

void updateTiles(WorldMapHolder& mapHolder, view::CivView& civView) {
    WorldMapTileUpdater::updateTiles(mapHolder, civView);
}

void updateTiles(WorldMapHolder& mapHolder, const view::CivView& civView) {
    WorldMapTileUpdater::updateTiles(mapHolder, civView);
}

void WorldMapTileUpdater::updateTiles(WorldMapHolder& mapHolder, const view::CivView& civView) {
    view::CivView mutableCopy = civView;
    updateTiles(mapHolder, mutableCopy);
}

void WorldMapTileUpdater::updateTiles(WorldMapHolder& mapHolder, view::CivView& civView) {
    // General update of all tiles
    for (auto& [tile, tileGroup] : mapHolder.tileGroups) {
        (void)tile;
        if (tileGroup) {
            tileGroup->update(&civView);
        }
    }

    // Update tiles according to selected unit/city/spy
    const auto selectedSpy = mapHolder.getSelectedSpy();
    const auto selectedCity = mapHolder.getSelectedCity();
    const auto selectedUnit = mapHolder.getSelectedUnit();
    const auto selectedUnits = mapHolder.getSelectedUnits();

    if (selectedSpy.has_value()) {
        updateTilesForSelectedSpy(mapHolder, *selectedSpy);
    } else if (selectedCity.has_value()) {
        updateBombardableTilesForSelectedCity(mapHolder, *selectedCity);
        // Still show road paths to the selected city if present
        if (mapHolder.isSelectedUnitConnectingRoad() && !selectedUnits.empty()) {
            updateTilesForSelectedUnit(mapHolder, selectedUnits.front());
        }
    } else if (selectedUnit.has_value()) {
        for (const auto& unitView : selectedUnits) {
            updateTilesForSelectedUnit(mapHolder, unitView);
        }
    } else if (!mapHolder.unitActionOverlays.empty()) {
        mapHolder.removeUnitActionOverlay();
    }

    // Guarded lookup in case tileGroups does not contain selectedTile
    if (mapHolder.selectedTile.has_value()) {
        const auto selIt = mapHolder.tileGroups.find(*mapHolder.selectedTile);
        if (selIt != mapHolder.tileGroups.end() && selIt->second && selIt->second->layerOverlay) {
            selIt->second->layerOverlay->showHighlight(gdx::Color::WHITE);
        }
    }

    // Zoom to current scale to set the size of the city buttons after "next turn"
    mapHolder.zoom(mapHolder.getScaleX());
}

void WorldMapTileUpdater::updateTilesForSelectedUnit(WorldMapHolder& mapHolder,
                                                     const view::MapUnitView& unitView) {
    const auto unitTilePtr = unitView.getTile();
    if (!unitTilePtr) {
        return;
    }
    const auto tgIt = mapHolder.tileGroups.find(*unitTilePtr);
    if (tgIt == mapHolder.tileGroups.end() || !tgIt->second) {
        return;
    }
    const auto& tileGroup = tgIt->second;

    // Update flags for units which have them
    if (!unitView.isAirUnit() && tileGroup->layerUnitFlag) {
        tileGroup->layerUnitFlag->selectFlag(unitView);
    }

    // Fade out less relevant images if a military unit is selected
    if (unitView.isMilitary()) {
        for (auto& [tile, group] : mapHolder.tileGroups) {
            (void)tile;
            if (!group) {
                continue;
            }

            // Fade out population icons
            if (group->layerMisc) {
                group->layerMisc->dimPopulation(true);
            }

            if (group->tileView() != nullptr && group->layerImprovement) {
                const auto shownImprovementName = group->tileView()->getShownImprovement();
                if (shownImprovementName.has_value()) {
                    const auto* shownImprovement =
                        group->tileView()->getRuleset().tileImprovements.getPtr(
                            *shownImprovementName);
                    // Fade out improvement icons (but not barb camps or ruins)
                    if (shownImprovement != nullptr &&
                        !shownImprovement->isBarbarianCampEquivalent() &&
                        !shownImprovement->isAncientRuinsEquivalent()) {
                        group->layerImprovement->dimImprovement(true);
                    }
                }
            }
        }
    }

    const bool singleTapMove =
        UncivGame::isCurrentInitialized() && UncivGame::current().settings.singleTapMove;

    // Z-Layer: 0
    // Highlight suitable tiles in swapping-mode
    if (mapHolder.isSelectedUnitSwapping()) {
        const gdx::Color swapUnitsTileOverlayColor = gdx::Color::PURPLE;
        const float alpha = singleTapMove ? 0.7f : 0.3f;
        for (const auto& tvPtr : unitView.getUnitSwappableTiles()) {
            if (!tvPtr) {
                continue;
            }
            const auto it = mapHolder.tileGroups.find(*tvPtr);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(swapUnitsTileOverlayColor, alpha);
            }
        }
        // In swapping-mode we do not show other overlays
        return;
    }

    // Z-Layer: 0
    // Highlight suitable tiles in road connecting mode
    if (mapHolder.isSelectedUnitConnectingRoad()) {
        if (unitTilePtr->getRuleset().roadImprovement() == nullptr) {
            return;
        }
        const gdx::Color connectRoadTileOverlayColor = gdx::Color::RED;
        for (const auto& tvPtr : unitView.getValidRoadConnectionTiles()) {
            if (!tvPtr) {
                continue;
            }
            const auto it = mapHolder.tileGroups.find(*tvPtr);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(connectRoadTileOverlayColor, 0.3f);
            }
        }

        const auto roadPathIt = mapHolder.unitConnectRoadPaths.find(unitView);
        if (roadPathIt != mapHolder.unitConnectRoadPaths.end()) {
            for (const auto& tv : roadPathIt->second) {
                const auto it = mapHolder.tileGroups.find(tv);
                if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                    it->second->layerOverlay->showHighlight(gdx::Color::ORANGE, 0.8f);
                }
            }
        }

        // In road connecting mode we do not show other overlays
        return;
    }

    const bool isAirUnit = unitView.isAirUnit();
    const gdx::Color moveTileOverlayColor =
        unitView.isPreparingParadrop() ? gdx::Color::BLUE : gdx::Color::WHITE;
    const auto tilesInMoveRange = unitView.getReachableTilesInCurrentTurn();

    // Prepare special Nuke blast radius display
    const int nukeBlastRadius = (unitView.isNuclearWeapon() && mapHolder.selectedTile.has_value() &&
                                 *mapHolder.selectedTile != *unitTilePtr)
                                    ? unitView.getNukeBlastRadius()
                                    : -1;

    const bool useCirclesForMovable =
        UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.useCirclesToIndicateMovableTiles;

    // Z-Layer: 1
    // Highlight tiles within movement range
    for (const auto& tvPtr : tilesInMoveRange) {
        if (!tvPtr) {
            continue;
        }
        const auto it = mapHolder.tileGroups.find(*tvPtr);
        if (it == mapHolder.tileGroups.end() || !it->second) {
            continue;
        }
        const auto& group = it->second;

        // Air units have additional highlights
        if (isAirUnit && !unitView.isPreparingAirSweep() && group->layerMisc) {
            if (nukeBlastRadius >= 0 && mapHolder.selectedTile.has_value() &&
                tvPtr->aerialDistanceTo(*mapHolder.selectedTile) <= nukeBlastRadius) {
                // The tile is within the nuke blast radius
                group->layerMisc->overlayTerrain(gdx::Color::FIREBRICK, 0.6f);
            } else if (tvPtr->aerialDistanceTo(*unitTilePtr) <= unitView.getRange()) {
                // The tile is within attack range
                group->layerMisc->overlayTerrain(gdx::Color::RED);
            } else if (unitView.civ().hasExplored(*tvPtr) &&
                       tvPtr->aerialDistanceTo(*unitTilePtr) <= unitView.getRange() * 2) {
                // The tile is within move range
                group->layerMisc->overlayTerrain(unitView.canMoveTo(*tvPtr) ? gdx::Color::WHITE
                                                                            : gdx::Color::BLUE);
            }
        }

        // Highlight tile unit can move to
        if (unitView.canMoveTo(*tvPtr) ||
            (unitView.isUnknownTileWeShouldAssumeToBePassable(*tvPtr) && !isAirUnit)) {
            if (useCirclesForMovable) {
                const float alpha = singleTapMove ? 0.7f : 0.3f;
                if (group->layerOverlay) {
                    group->layerOverlay->showHighlight(moveTileOverlayColor, alpha);
                }
            } else if (group->layerMisc) {
                group->layerMisc->overlayTerrain(moveTileOverlayColor, 0.4f);
            }
        }
    }

    // Z-Layer: 2
    // Add back red markers for Air Unit attack range when they cannot move but can still attack
    if (unitView.cannotMove() && isAirUnit && !unitView.isPreparingAirSweep()) {
        for (const auto& tvPtr : unitView.getTilesInAttackRange()) {
            if (!tvPtr) {
                continue;
            }
            const auto it = mapHolder.tileGroups.find(*tvPtr);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(gdx::Color::RED, 0.3f);
            }
        }
    }

    // Z-Layer: 3
    // Movement paths
    const auto movePathIt = mapHolder.unitMovementPaths.find(unitView);
    if (movePathIt != mapHolder.unitMovementPaths.end()) {
        for (const auto& tv : movePathIt->second) {
            const auto it = mapHolder.tileGroups.find(tv);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(gdx::Color::SKY, 0.8f);
            }
        }
    }

    // Z-Layer: 4
    // Highlight road path for workers currently connecting roads
    if (unitView.isAutomatingRoadConnection()) {
        const auto futureTiles = unitView.getFutureAutomatedRoadConnectionTiles();
        if (!futureTiles.has_value()) {
            return;
        }
        const float alpha = singleTapMove ? 0.7f : 0.3f;
        for (const auto& tvPtr : *futureTiles) {
            if (!tvPtr) {
                continue;
            }
            const auto it = mapHolder.tileGroups.find(*tvPtr);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(gdx::Color::ORANGE, alpha);
            }
        }
    }

    // Z-Layer: 5
    // Highlight movement destination tile
    if (unitView.isMoving()) {
        if (auto dest = unitView.getMovementDestination()) {
            const auto it = mapHolder.tileGroups.find(*dest);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showHighlight(gdx::Color::WHITE, 0.7f);
            }
        }
    }

    // Z-Layer: 6
    // Highlight attackable tiles
    if (unitView.isMilitary()) {
        // For nukes, getAttackableEnemies already only returns legal nuke targets regardless of
        // visible enemies; for everything else only show tiles currently visible.
        std::vector<std::shared_ptr<view::AttackableTileView>> attackableTiles;
        std::unordered_set<view::TileView> seenAttackTargets;
        const bool isNuke = unitView.isNuclearWeapon();

        for (const auto& candidate : unitView.getAttackableEnemies()) {
            if (!candidate) {
                continue;
            }
            const view::TileView& targetTile = candidate->getTileToAttack();
            if (!isNuke && !targetTile.isVisible()) {
                continue;
            }
            if (seenAttackTargets.insert(targetTile).second) {
                attackableTiles.push_back(candidate);
            }
        }

        const gdx::Color attackHighlightColor = components::extensions::colorFromRGB(237, 41, 57);
        for (const auto& attackableTile : attackableTiles) {
            const view::TileView& targetTile = attackableTile->getTileToAttack();
            const auto targetIt = mapHolder.tileGroups.find(targetTile);
            if (targetIt != mapHolder.tileGroups.end() && targetIt->second &&
                targetIt->second->layerOverlay) {
                targetIt->second->layerOverlay->showHighlight(attackHighlightColor);
                // Targets that cannot be attacked without moving are shown with reduced opacity
                const float crosshairAlpha =
                    (attackableTile->getTileToAttackFrom() != *unitTilePtr) ? 0.5f : 1.0f;
                targetIt->second->layerOverlay->showCrosshair(crosshairAlpha);
            }
            if (mapHolder.selectedTile.has_value() && targetTile == *mapHolder.selectedTile) {
                const auto fromIt = mapHolder.tileGroups.find(attackableTile->getTileToAttackFrom());
                if (fromIt != mapHolder.tileGroups.end() && fromIt->second &&
                    fromIt->second->layerOverlay) {
                    fromIt->second->layerOverlay->showHighlight(gdx::Color::SKY, 0.7f);
                }
            }
        }
    }

    // Z-Layer: 7
    // Highlight best tiles for city founding
    if (unitView.hasUnique(models::ruleset::unique::UniqueType::FoundCity) &&
        UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.showSettlersSuggestedCityLocations) {
        view::MapUnitView mutableUnitView = unitView;
        const auto bestTiles =
            logic::automation::unit::CityLocationTileRanker::getBestTilesToFoundCity(
                mutableUnitView.getUnit(), 5, 50.0f);

        std::vector<std::pair<logic::map::tile::Tile*, float>> rankedEntries;
        rankedEntries.reserve(bestTiles.tileRankMap.size());
        for (const auto& [tilePtr, score] : bestTiles.tileRankMap) {
            if (tilePtr != nullptr) {
                rankedEntries.emplace_back(tilePtr, score);
            }
        }

        std::stable_sort(rankedEntries.begin(),
                         rankedEntries.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });

        view::GameView* gameView = mapHolder.getSelectedGameView();
        const std::size_t maxSuggested =
            (std::min)(rankedEntries.size(), static_cast<std::size_t>(3));
        for (std::size_t i = 0; i < maxSuggested; ++i) {
            if (gameView == nullptr) {
                break;
            }
            const view::TileView& rankedTileView =
                gameView->tileMapView.getTile(*rankedEntries[i].first);
            const auto it = mapHolder.tileGroups.find(rankedTileView);
            if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                it->second->layerOverlay->showGoodCityLocationIndicator();
            }
        }
    }
}

void WorldMapTileUpdater::updateTilesForSelectedSpy(WorldMapHolder& mapHolder,
                                                    const view::SpyView& spyView) {
    for (auto& [tile, group] : mapHolder.tileGroups) {
        (void)tile;
        if (!group) {
            continue;
        }
        if (group->layerOverlay) {
            group->layerOverlay->reset();
        }
        if (group->tileView() != nullptr && !group->tileView()->isCityCenter() &&
            group->layerImprovement) {
            group->layerImprovement->dimImprovement(true);
        }
        if (group->layerCityButton) {
            group->layerCityButton->moveDown();
        }
    }

    view::GameView* gameView = mapHolder.getSelectedGameView();
    if (gameView == nullptr) {
        return;
    }

    for (const auto& foreignCivView : gameView->civView.getKnownCivs()) {
        for (const auto& cityView : foreignCivView.cities()) {
            if (spyView.canMoveTo(cityView)) {
                const auto it = mapHolder.tileGroups.find(cityView.getCenterTile());
                if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
                    it->second->layerOverlay->showHighlight(gdx::Color::CYAN, 0.7f);
                }
            }
        }
    }
}

void WorldMapTileUpdater::updateBombardableTilesForSelectedCity(
    WorldMapHolder& mapHolder,
    const view::ForeignCityView& city) {
    if (!city.canBombard()) {
        return;
    }
    const gdx::Color bombardHighlightColor = components::extensions::colorFromRGB(237, 41, 57);
    for (const auto& tileView : city.getBombardableTiles()) {
        const auto it = mapHolder.tileGroups.find(tileView);
        if (it != mapHolder.tileGroups.end() && it->second && it->second->layerOverlay) {
            it->second->layerOverlay->showHighlight(bombardHighlightColor);
            it->second->layerOverlay->showCrosshair();
        }
    }
}

} // namespace unciv::ui::screens::worldscreen::worldmap
