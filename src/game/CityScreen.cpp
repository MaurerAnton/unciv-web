#include "game/CityScreen.hpp"
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"

namespace unciv {
namespace game {

CityScreen::CityScreen(UnCivGame* game, CityInfo* cityInfo) : CameraStageBaseScreen(game) {
    this->cityInfo = cityInfo;
    // 53e332e9e: the first time the player looks at a city it explains itself.
    // Having read it is also what brings up the world screen's next lesson, and
    // like every other lesson its paragraphs come from Tutorials.json.
    if (game && game->civInfo && !game->civInfo->hasTutorial("CityEntered")) {
        game->civInfo->tutorial.push_back("CityEntered");
        for (const std::string& text : GameBasics::instance().tutorialTexts("CityEntered"))
            game->civInfo->addNotification(text);
    }
    update();
}

void CityScreen::update() {
    // TODO(bed7a37a6): a city joined to the capital by road is marked with the
    // connection symbol next to its name. CityInfo::IsConnectedToCapital knows
    // which ones are joined, so only the drawing of it is missing here.
    // TODO: Update city screen
    // TODO(0959cc3b6): the city's own name is shown with how many souls are in
    // it, and offers to put it to the torch - or to stop, if it is already
    // burning. The models know both (CityInfo::isBeingRazed); this screen has
    // no buttons of its own to hang them on yet. The world screen likewise has
    // to drop whatever stood for a city that has burned down.
}

void CityScreen::createNextTurnButton() {
    // TODO: Create next turn button for city
}

void CityScreen::addCityInfo() {
    // TODO: Add city info to screen
}

void CityScreen::addWorkedTiles() {
    // TODO: Add worked tiles to screen
}

void CityScreen::addStatsTable() {
    // TODO: Add stats table to screen
    // TODO(c50a919e2): the table shows happiness as well now, both the city's
    // total and where it comes from - CityInfo::GetCityHappiness reckons every
    // entry out loud in CityInfo::happinessList (and CivilizationInfo does the
    // same for the whole empire, fe1b74c19) for this table to list.
}

void CityScreen::addBuyButtons() {
    // TODO: Add buy buttons to screen
}

void CityScreen::addBuildingsTable() {
    // TODO: Draw the wonders, specialist buildings and buildings lists.
    // 80e3d1689: a heading whose list would be empty is left out entirely.
}

} // namespace game
} // namespace unciv
