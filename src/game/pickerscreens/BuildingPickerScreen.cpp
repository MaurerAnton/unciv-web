#include "game/pickerscreens/BuildingPickerScreen.hpp"
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"
#include "models/CivilizationInfo.hpp"

namespace unciv {
namespace game {

BuildingPickerScreen::BuildingPickerScreen(UnCivGame* game) : PickerScreen(game) {
    setRightSideButtonEnabled(false);
    addBuildings();
}

void BuildingPickerScreen::update() {
    PickerScreen::update();

    regularBuildings.clear();
    wonders.clear();
    specials.clear();
    addBuildings();
}

TextButton BuildingPickerScreen::getProductionButton(const std::string& production,
                                                    const std::string& buttonText,
                                                    const std::string& description,
                                                    const std::string& rightSideButtonText) {
    TextButton button(buttonText, skin);
    button.onClick = [this, production, description, rightSideButtonText]() {
        selectedProduction = production;
        setRightSideButtonEnabled(true);
        rightSideButton.setText(rightSideButtonText);
        descriptionLabel = description;
    };
    return button;
}

CityInfo* BuildingPickerScreen::getCity() const {
    if (!game || !game->civInfo) return nullptr;
    return game->civInfo->GetCurrentCity();
}

void BuildingPickerScreen::addBuildings() {
    CityInfo* city = getCity();
    if (!city || !city->civInfo) return;

    CivilizationInfo& civInfo = *city->civInfo;

    for (const auto& [name, building] : GameBasics::instance().buildings) {
        if (!building) continue;
        if (!canBuild(building.get()) && !isCurrentConstruction(building->name)) continue;

        TextButton button = getProductionButton(
            building->name,
            building->name + "\r\n" +
                std::to_string(city->cityBuildings.TurnsToBuilding(building->name)) + " turns",
            building->getDescription(true), "Build " + building->name);

        // 65bff0790: wonders are listed separately from regular buildings.
        if (building->isWonder() && !building->isNationalWonder) wonders.push_back(std::move(button));
        else regularBuildings.push_back(std::move(button));
    }

    if (civInfo.Tech.IsResearched("Education"))
        specials.push_back(getProductionButton(
            CityBuildings::Science, "Produce Science",
            "Convert production to science at a rate of 3 to 1", "Produce Science"));

    if (civInfo.Tech.IsResearched("Currency"))
        specials.push_back(getProductionButton(
            CityBuildings::Gold, "Produce Gold",
            "Convert production to gold at a rate of 3 to 1", "Produce Gold"));

    // fa14b6eeb: and a city can always be told to make nothing - it stands
    // idle and keeps what it earns, for a player who would rather save his
    // production for a purchase than spend it on whichever building the city
    // would otherwise have chosen.
    specials.push_back(getProductionButton(
        CityBuildings::Nothing, "Nothing",
        "The city will not produce anything.", "Produce Nothing"));
}

bool BuildingPickerScreen::canBuild(const Building* building) const {
    CityInfo* city = getCity();
    if (!building || !city) return false;
    return city->cityBuildings.CanBuild(building);
}

bool BuildingPickerScreen::isCurrentConstruction(const std::string& buildingName) const {
    CityInfo* city = getCity();
    if (!city) return false;
    return city->cityBuildings.CurrentBuilding == buildingName;
}

} // namespace game
} // namespace unciv
