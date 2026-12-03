// The one piece of UnCivGame that the browser build has to supply.
//
// Upstream the running game is a libGDX ApplicationListener, and the port copies
// that shape: its UnCivGame keeps the screens, and the screens want SDL2, which
// is not available here. The model layer only ever borrows one thing from it -
// the civilization whose policies are in force, which upstream spells
// CivilizationInfo.current() and the port reads out of UnCivGame::Current - so
// this file supplies that much of it and leaves the drawing out.

#include "game/UnCivGame.hpp"

namespace unciv {
namespace game {

UnCivGame* UnCivGame::Current = nullptr;

UnCivGame::UnCivGame() : civInfo(nullptr), worldScreen(nullptr), currentScreen(nullptr) {}

} // namespace game
} // namespace unciv
