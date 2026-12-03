#include "game/CivilopediaScreen.hpp"
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"

namespace unciv {
namespace game {

CivilopediaScreen::CivilopediaScreen(UnCivGame* game) : CameraStageBaseScreen(game) {
    update();
}

void CivilopediaScreen::update() {
    // 8350d000b: the civilopedia is a list of categories to pick from - basics,
    // buildings, resources, terrains, tile improvements and now units as well -
    // whose entry describes the thing picked. The port's screens draw nothing
    // yet, so the categories are gathered here in name only.
    // TODO: Update civilopedia screen
}

void CivilopediaScreen::addTechs() {
    // TODO: Add techs to civilopedia
}

void CivilopediaScreen::addBuildings() {
    // TODO: Add buildings to civilopedia
}

void CivilopediaScreen::addUnits() {
    // 8350d000b: every unit in Units.json is an entry of its own, described by
    // what upstream calls the base description - the port reads the same text
    // into Unit::unitDescription, so nothing has to be renamed here.
    // TODO: Add units to civilopedia
}

void CivilopediaScreen::addImprovements() {
    // TODO: Add improvements to civilopedia
}

void CivilopediaScreen::addResources() {
    // TODO: Add resources to civilopedia
}

void CivilopediaScreen::addTerrains() {
    // TODO: Add terrains to civilopedia
}

} // namespace game
} // namespace unciv
