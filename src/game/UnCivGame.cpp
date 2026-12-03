#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"
#include "models/Unit.hpp"
#include "game/WorldScreen.hpp"
#include "game/pickerscreens/GameSaver.hpp"
#include "models/MapGenerator.hpp"
#include "models/TileMap.hpp"

namespace unciv {
namespace game {

UnCivGame* UnCivGame::Current = nullptr;

UnCivGame::UnCivGame() {
    settings = GameSettings();
}

void UnCivGame::create() {
    Current = this;
    SetupGameBasics();
    
    if (GameSaver::SaveExists("Autosave")) {
        GameSaver::LoadGame(this, "Autosave");
    } else {
        startNewGame();
    }
    
    worldScreen = new WorldScreen(this);
    setWorldScreen();
}

void UnCivGame::startNewGame() {
    // bd1a191b1: upstream adds a second civilization here - the Barbarians.
    // 541c73a9a: they no longer get a single scout of their own; five warriors
    // are put out in the dark beyond what the player can see, so that there is
    // something to protect the settler and the worker from from the first turn.
    // A game in the port holds one civilization, so who owns whom is a number
    // rather than a CivilizationInfo - see kBarbarianOwner in Unit.hpp.
    civInfo = new CivilizationInfo();
    // 4d6b5c997: until now a game began on a map that already existed - the one
    // loaded from a save, or nothing at all. The world is made here instead,
    // ground, features, resources and all, before anybody is put on it.
    auto generated = std::make_unique<::unciv::TileMap>(::unciv::RandomMapGenerator::kDefaultWidth,
                                                        ::unciv::RandomMapGenerator::kDefaultHeight);
    ::unciv::RandomMapGenerator generator(*generated);
    generator.generate();
    ::unciv::TileMap* tileMap = generated.release();
    civInfo->tileMap = tileMap;
    for (const auto& owned : tileMap->tiles)
        if (owned) owned->civInfo = civInfo;

    // 9c8e173f4: the settler and his scout no longer go onto a fixed tile but
    // onto the ground the generator picked out for them.
    std::vector<::unciv::TileInfo*> starts = generator.chooseStartingLocations(1);
    ::unciv::Vector2 start(0, 0);
    if (!starts.empty()) start = ::unciv::Vector2((float)starts[0]->x, (float)starts[0]->y);

    // Set starting unit
    if (civInfo->tileMap) {
        // c274367ab: the map now knows how to put a unit next to a tile, and it
        // keeps the unit alive for us.
        civInfo->tileMap->placeUnitNearTile(start, "Settler");
        // 6c035c79b: a scout goes out with the settler, so the map does not stay
        // black for long. 68b64ca66: it is a warrior who goes out with him now -
        // barbarians are abroad from the first turn, and a scout cannot hold a
        // field against them.
        civInfo->tileMap->placeUnitNearTile(start, "Warrior");
        // 4bc598dcd: and a scout goes out besides him - the warrior is not to
        // hold the field alone against the barbarians, for there is now ground
        // to look for, and looking for it is what a scout is for.
        civInfo->tileMap->placeUnitNearTile(start, "Scout");
        // 541c73a9a: the barbarians themselves (upstream GameInfo.placeBarbarianUnit
        // five times over when the game is started).
        for (int i = 0; i < 5; ++i) civInfo->tileMap->placeBarbarianUnit();
    }
    
    worldScreen = new WorldScreen(this);
    setWorldScreen();
}

void UnCivGame::setScreen(CameraStageBaseScreen* screen) {
    currentScreen = screen;
    if (screen) screen->update();
}

void UnCivGame::setWorldScreen() {
    // TODO: Set the world screen as active
    if (worldScreen) {
        worldScreen->update();
    }
}

void UnCivGame::SetupGameBasics() {
    // Load game basics from JSON files
    GameBasics& basics = GameBasics::instance();
    basics.loadFromDirectory("data/jsons");
}

} // namespace game
} // namespace unciv
