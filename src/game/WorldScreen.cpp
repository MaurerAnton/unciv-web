#include "game/WorldScreen.hpp"
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"
#include "models/HexMath.hpp"
#include "models/TileInfo.hpp"
#include "models/Unit.hpp"
#include "models/Battle.hpp"
#include "models/TileMap.hpp"
#include "game/WorldTileGroup.hpp"
#include "game/pickerscreens/TechPickerScreen.hpp"

namespace unciv {
namespace game {

WorldScreen::WorldScreen(UnCivGame* game) : CameraStageBaseScreen(game) {
    buttonScale = game->settings.buttonScale;
    
    // Add tiles
    addTiles();
    
    // Create tech button
    TechButton = new TextButton("", skin);
    
    setCenterPosition(Vector2::Zero());
    
    update();
    createNextTurnButton();
    addOptionsTable();

    // 9dad8908d: the first things a new player is told - the map, and the two
    // units that are waiting for orders.
    displayTutorialsForNewGame();
}

// 53e332e9e: only the name is given now - the texts themselves are read from
// GameBasics, which filled itself from Tutorials.json.
void WorldScreen::displayTutorials(const std::string& tutorialName) {
    if (!game || !game->civInfo) return;
    if (game->civInfo->hasTutorial(tutorialName)) return; // already read once
    game->civInfo->tutorial.push_back(tutorialName);
    // Upstream shows these as a table that blocks the screen until dismissed.
    // The port has no pop-up tables yet, so every lesson joins the notification
    // list at the bottom left, which at least keeps the text on screen.
    for (const std::string& text : GameBasics::instance().tutorialTexts(tutorialName))
        game->civInfo->addNotification(text);
    updateNotifications();
}

void WorldScreen::displayTutorialsForNewGame() {
    displayTutorials("NewGame");
}

// 53e332e9e: coming back out of the city screen is what brings this lesson up,
// and its texts are in Tutorials.json as well.
void WorldScreen::displayTutorialsForNextTurn() {
    displayTutorials("AfterCityEntered");
}

void WorldScreen::update() {
    // 532dc75c3: the unit the player is looking at may have been killed since -
    // a barbarian walking into him ends the turn with the screen still pointing
    // at his tile. Everything that draws the selected unit asks this first, so
    // forgetting him here keeps the rest of the update from talking about a unit
    // that is no longer there.
    forgetDestroyedUnit();

    // 6c035c79b: once the player has been inside a city, the turn cycle itself
    // is worth explaining.
    if (game && game->civInfo && game->civInfo->hasTutorial("CityEntered"))
        displayTutorialsForNextTurn();

    // f59102a2a: upstream moved these two offers off this screen update and onto
    // the "next turn" button instead, so that a free tech or a new policy does
    // not swallow the click that was meant to end the turn. There is no next
    // turn button yet in the port, so update() still does the asking.
    // 13974b635: a free tech waiting to be picked opens the tech picker at once.
    if (game && game->civInfo && game->civInfo->Tech.FreeTechs != 0)
        game->setScreen(new TechPickerScreen(game, true));

    // f7e7506b7: enough culture piled up to adopt a policy opens the policy
    // picker. The picker screen itself is still to be ported - see the note in
    // CivilizationInfo::NextTurn - so for now it is only announced.
    // 561fd417e: only one picker at a time - a free tech comes first.
    else if (game && game->civInfo && game->civInfo->policiesCanBeAdopted) {
        game->civInfo->policiesCanBeAdopted = false;
        game->civInfo->addNotification("A new policy can be adopted!");
    }

    // 85ffcc58e: Liberty finished - until there is a picker screen to choose
    // one from, the offer is announced instead.
    if (game && game->civInfo && game->civInfo->greatPersonCanBePicked) {
        game->civInfo->greatPersonCanBePicked = false;
        game->civInfo->addNotification("You may pick a great person!");
    }

    updateExploredTiles();

    updateTechButton();
    updateNotifications();
}

void WorldScreen::forgetDestroyedUnit() {
    if (!unitTile) return;
    // 532dc75c3: a tile whose every unit id is gone no longer selects anything.
    for (int unitId : unitTile->unitIds)
        if (UnitRegistry::instance().findById(unitId)) return;
    unitTile = nullptr;
}

void WorldScreen::updateExploredTiles() {
    // 05d61e498: this runs every turn whether or not anything was clicked, so a
    // newly seen tile is shown straight away - upstream only refreshed it on the
    // next click, and the map kept its darkness until then.
    // 9d3fd22d1: a tile nobody ever laid eyes on is drawn as nothing but
    // darkness, and it stays that way until this civilization sees it. Who sees
    // what was only worked out two commits later, in 63f24db67 - a city or a
    // standing unit looks two tiles around it, further from a hill.
    if (!game || !game->civInfo || !game->civInfo->tileMap) return;
    TileMap* tileMap = game->civInfo->tileMap;

    std::vector<TileInfo*> watching;
    for (auto& tile : tileMap->tiles) {
        if (!tile) continue;
        if (tile->IsCityCenter() || !tile->unitIds.empty()) watching.push_back(tile.get());
    }
    for (TileInfo* watcher : watching) {
        for (TileInfo* seen : tileMap->getViewableTiles(Vector2((float)watcher->x, (float)watcher->y), 2))
            seen->explored = true;
    }
}

void WorldScreen::updateNotifications() {
    // The notifications table at the bottom left simply lists what the
    // civilization reported during this turn (65bff0790).
    notifications.clear();
    if (game && game->civInfo) notifications = game->civInfo->notifications;
}

// What the notification list actually draws - everything else on the entry,
// like the tile it points at (5b2884094), is only used when one is clicked.
std::vector<std::string> WorldScreen::notificationTexts() const {
    std::vector<std::string> texts;
    texts.reserve(notifications.size());
    for (const Notification& notification : notifications) texts.push_back(notification.text);
    return texts;
}

// bd1a191b1: a click hands the screen two things - the tile to look at, and the
// unit to command when one stands on it. Upstream keeps these two in UnitTable
// and the tile info table, and only picks units belonging to the player - the
// port will do the same once a game can hold more than one civilization, which
// today it cannot (bd1a191b1 is also where upstream adds the Barbarians).
// 2c2a4e5da: choosing a unit lights up every tile it can still reach this turn,
// and the hexes of the map get corners instead of flat edges - both so that what
// a unit can do is on the board rather than in the player's head. The port draws
// its map hexagon by hexagon and keeps no selection state beyond the tile below.
// 9c576d6bd: upstream's actors learn their own centre, so a thing drawn on a tile
// no longer has to be told where the tile is; the port's renderer is given the
// rectangle outright.
void WorldScreen::onTileClicked(TileInfo* tile) {
    selectedTile = tile;
    unitTile = nullptr;
    if (!tile) return;
    for (int unitId : tile->unitIds)
        if (UnitRegistry::instance().findById(unitId)) { unitTile = tile; break; }
}

namespace {

// Whether one of our own units can see this tile (c56a67211 / d8a5acb6f). Tiles
// that belong to nobody have no map to ask, so they count as seen.
bool canSee(const TileInfo* tile, int owner) {
    if (!tile || !tile->civInfo || !tile->civInfo->tileMap) return true;
    return tile->civInfo->tileMap->isVisibleTo(owner, tile);
}

} // namespace

BattlePreview WorldScreen::simulateBattle(TileInfo* attackerTile, TileInfo* defenderTile) const {
    if (!attackerTile || !defenderTile || attackerTile == defenderTile) return BattlePreview();
    Unit* attacker = nullptr;
    Unit* defender = nullptr;
    for (int unitId : attackerTile->unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && !unit->isCivilian()) { attacker = unit; break; }
    }
    for (int unitId : defenderTile->unitIds) {
        Unit* unit = UnitRegistry::instance().findById(unitId);
        if (unit && unit != attacker) { defender = unit; break; }
    }
    // 17307f16f: with nobody standing on it the walls themselves are what we
    // would be fighting - the battle table shows a siege the same way.
    if (attacker && !defender && defenderTile->IsCityCenter() && defenderTile->civInfo) {
        CivilizationInfo* defenderCiv = defenderTile->civInfo;
        for (auto& city : defenderCiv->Cities) {
            const bool here = (int)city->cityLocation.x == defenderTile->x &&
                              (int)city->cityLocation.y == defenderTile->y;
            if (here) return Battle::previewAgainstCity(attacker, city.get(), attackerTile, defenderTile);
        }
    }
    if (!attacker || !defender) return BattlePreview();
    // d8a5acb6f: nothing is shown of a fight the player has no business watching
    // - an enemy unit standing where none of our own can see him. So much as
    // walking past a city centre once is enough to know it is there, so a fight
    // with somebody in a city is only hidden while its tile is unexplored.
    if (defender->owner != attacker->owner) {
        const bool defenderInACity = defenderTile->IsCityCenter();
        if (defenderInACity ? !defenderTile->explored : !canSee(defenderTile, attacker->owner))
            return BattlePreview();
    }
    // 5eec4deb8: upstream used to walk a melee attacker up to his target even
    // when he was already standing next to it, and the walk cost him the attack.
    // The port has no attack button of its own yet - the table below only
    // describes what a fight would be - so nothing moves here either way.
    // 7ff9f1794: both tiles matter now - each side defends itself on its own
    // ground, so the same two units fight differently on a hill than in a marsh.
    return Battle::preview(attacker, defender, attackerTile, defenderTile);
}

// 96a096113: upstream pulls the resources, the stats and the menu into one bar
// across the top of the screen - the numbers the civilization runs on stop being
// a table in the corner and become the header of the game. Nothing of the port
// draws a top bar yet, so this is the shape of where it would go.
// a4fcc3a69: the happiness in that bar wears a frown and turns red once the
// people are unhappy; the port keeps happiness as a number in the model only.
// 3e0e1b2a4: the turn count in it became a date - "Turn 1 | 3960 BCE", and the
// later it gets the slower the years pass (CivilizationInfo::getYear), which is
// what a player reads as the age of his world.
void WorldScreen::updateTechButton() {
    // TODO: Update tech button text and state
}

void WorldScreen::createNextTurnButton() {
    // TODO: Create next turn button
}

// 7155bfb92: upstream gathered every table along the bottom of the screen - what
// the tile is, what the unit on it can do, what has happened - into one bar of
// its own, so that they no longer sit in separate corners. The port has no such
// bar yet, so this is only noted here.
void WorldScreen::addOptionsTable() {
    // TODO: Add options table
}

void WorldScreen::setCenterPosition(Vector2 pos) {
    // TODO: Center the world view on the given position
}

void WorldScreen::addTiles() {
    // TODO: Add tile groups to the world screen
}

} // namespace game
} // namespace unciv
