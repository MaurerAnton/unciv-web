#include "game/WorldTileGroup.hpp"
#include "game/UnCivGame.hpp"

namespace unciv {
namespace game {

// 146c4111f: upstream keeps every tile group inside TileMapHolder, which owns
// the map view and hands each tile its group - instead of the world screen
// building them into its own table. The port's world screen still keeps its own
// list of them, because there is nothing else to own it yet.
WorldTileGroup::WorldTileGroup(TileInfo* tileInfo) : TileGroup(tileInfo) {}

void WorldTileGroup::updateIsExplored() {
    // TODO: Update explored status
}

void WorldTileGroup::updateViewable() {
    // TODO: Update viewable status
}

void WorldTileGroup::updateTerrain() {
    // TODO: Update terrain rendering
}

void WorldTileGroup::updateFeature() {
    // TODO: Update feature rendering
}

void WorldTileGroup::updateResource() {
    // TODO: Update resource rendering
}

void WorldTileGroup::updateImprovement() {
    // TODO: Update improvement rendering
}

void WorldTileGroup::updateUnit() {
    // TODO: Update unit rendering
    // 3045fe040: nothing is drawn unless the tile this unit stands on is itself
    // visible - TileMap::isVisibleTo decides, and UnitRenderer draws only the
    // units it is handed (c56a67211 put the same rule into Unciv).
    // 2bac292ce: while a unit is selected the tiles it can reach are marked with
    // a blue circle each, rather than every other tile being greyed out.
    // e476e5862: and a civilian never has its health drawn - only soldiers do.
    // e9c69eed6: a unit that can be reached by the selected one gets a red
    // circle to mark it out - 42ed4e574: but not one standing out of sight, for
    // the ring gave away where the enemy was hiding.
    // 221a8668f: the selected unit itself gets a white circle around it.
}

void WorldTileGroup::updateCity() {
    // TODO: Update city rendering
    // 39cc236fa: the label carries the colour of the civilization the city
    // belongs to, and it shrinks as the player zooms in. 4de9ee106: the city
    // button is padded more generously around it. 7e2015572: the little head
    // marking a worked tile is drawn for our own cities only - how many people
    // an enemy city has is none of the player's business.
    // ca7fb9c3b: everything here is the drawing half of commits that also touch
    // the logic; the bits an IDE suggested upstream (naming, dead imports) have
    // no counterpart worth keeping.
    // 017d1f3f8: the capital is picked out with a star over it - a new Star.png
    // beside the label, and CityInfo knows itself to be the capital. The port
    // already answers IsCapital from the civilization's first city, which is
    // what Monarchy's happiness and the trade route test in GetCityStats ask,
    // so only the icon itself has nothing to stand in for yet.
}

void WorldTileGroup::setForceVisible(bool visible) {
    // TODO: Set force visible
}

bool WorldTileGroup::isViewable() {
    return isExplored;
}

} // namespace game
} // namespace unciv
