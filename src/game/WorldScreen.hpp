#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "game/CameraStageBaseScreen.hpp"
#include "game/TextButton.hpp"
#include "game/WorldTileGroup.hpp"
#include "models/TileInfo.hpp"
#include "models/Unit.hpp"
#include "models/CityInfo.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/Vector2.hpp"
#include "models/LinqHashMap.hpp"

namespace unciv {
namespace game {

// WorldScreen
// 7cbddd883: upstream took this screen apart into a civ stats table, tile info
// table, tile map holder, notifications scroll and idle unit button, and drew
// tile yields on the tiles themselves. The port keeps them together until there
// are widgets to split them into; FullStats::toDict (upstream's toDict) is the
// part of that commit which is not about drawing, and it is ported. Two later
// commits belong to that same table and wait for it as well: e476e5862, which
// stops it showing health for a civilian, and 32efae340, which shows ranged
// strength instead of melee strength for an archer. - matches original project's WorldScreen class
class WorldScreen : public CameraStageBaseScreen {
public:
    TileInfo* selectedTile = nullptr;
    TileInfo* unitTile = nullptr;
    
    float buttonScale;
    
    LinqHashMap<std::string, class WorldTileGroup> tileGroups;
    
    TextButton* TechButton = nullptr;
    
    WorldScreen(UnCivGame* game);
    
    void update() override;
    // 532dc75c3: forgets the selected unit once it has been destroyed.
    void forgetDestroyedUnit();
    void updateTechButton();
    // bd1a191b1: clicking a tile now picks two things out of it - the tile the
    // player wants to look at, and, when his own unit stands on it, the unit he
    // wants to give orders to. A unit belonging to somebody else is looked at,
    // not commanded.
    void onTileClicked(TileInfo* tile);
    // bd1a191b1: what a fight would cost both sides - this is what the battle
    // table shows before the order is given. Nothing to fight (no unit on one of
    // the two tiles, or a civilian picked as the attacker) means valid=false.
    BattlePreview simulateBattle(TileInfo* attackerTile, TileInfo* defenderTile) const;
    // 65bff0790: the notifications table at the bottom left of the screen.
    void updateNotifications();
    // 9d3fd22d1: the fog of war - tiles nobody has seen yet stay black.
    void updateExploredTiles();
    // 9dad8908d: the little lessons shown at the start of a game. Each set goes
    // by a name and is only ever shown once.
    // 53e332e9e: the texts of a lesson are not written here any more - only its
    // name is given and the paragraphs are looked up in GameBasics.
    void displayTutorials(const std::string& tutorialName);
    void displayTutorialsForNewGame();
    void displayTutorialsForNextTurn();
    // 5b2884094: the notifications themselves - a click on one brings the
    // player to the tile it happened on.
    std::vector<Notification> notifications;
    std::vector<std::string> notificationTexts() const;
    void createNextTurnButton();
    // 7cbddd883: the yields shown on a tile - deferred with the widgets, see
    // the note above. FullStats::toDict already hands over the numbers.
    // void addYieldGroup(TileInfo* tile);
    void addOptionsTable();
    void setCenterPosition(Vector2 pos);
    void addTiles();
};

} // namespace game
} // namespace unciv
