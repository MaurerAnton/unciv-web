#pragma once

#include "unciv/ui/screens/worldscreen/worldmap/WorldMapHolder.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/SpyView.hpp"

namespace unciv::ui::screens::worldscreen::worldmap {

/**
 * Updates all `WorldTileGroup` visuals and selection-specific map overlays (unit movement,
 * swap targets, road connection paths, air/nuke blast ranges, attack crosshairs, settler
 * recommendations, spy destination cities, and city bombardment targets).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.worldmap.WorldMapTileUpdater` 1:1.
 */
class WorldMapTileUpdater {
public:
    WorldMapTileUpdater() = delete;

    static void updateTiles(WorldMapHolder& mapHolder, view::CivView& civView);
    static void updateTiles(WorldMapHolder& mapHolder, const view::CivView& civView);

private:
    static void updateTilesForSelectedUnit(WorldMapHolder& mapHolder,
                                           const view::MapUnitView& unitView);
    static void updateTilesForSelectedSpy(WorldMapHolder& mapHolder,
                                          const view::SpyView& spyView);
    static void updateBombardableTilesForSelectedCity(WorldMapHolder& mapHolder,
                                                      const view::ForeignCityView& city);
};

/** Top-level helper mirroring the Kotlin extension `WorldMapHolder.updateTiles(civView)`. */
void updateTiles(WorldMapHolder& mapHolder, view::CivView& civView);
void updateTiles(WorldMapHolder& mapHolder, const view::CivView& civView);

} // namespace unciv::ui::screens::worldscreen::worldmap
