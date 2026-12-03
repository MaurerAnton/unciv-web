#include "game/CameraStageBaseScreen.hpp"
#include "game/UnCivGame.hpp"

namespace unciv {
namespace game {

CameraStageBaseScreen::CameraStageBaseScreen(UnCivGame* game) : game(game) {}

void CameraStageBaseScreen::setScreen(CameraStageBaseScreen* screen) {
    // TODO: Set the active screen in the game
    if (game) {
        game->setScreen(screen);
    }
}

} // namespace game
} // namespace unciv
