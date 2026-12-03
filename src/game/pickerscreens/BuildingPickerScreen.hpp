#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "game/pickerscreens/PickerScreen.hpp"
#include "game/TextButton.hpp"
#include "models/Building.hpp"
#include "models/CityInfo.hpp"

namespace unciv {
namespace game {

// BuildingPickerScreen - matches original project's BuildingPickerScreen class.
// Commit 65bff0790 split the scrolling top table into three vertical groups -
// regular buildings, wonders and the special "convert production" options - and
// stopped tracking a Building object in favour of a plain production name, since
// Gold and Science are produced like buildings without being ones.
class BuildingPickerScreen : public PickerScreen {
public:
    explicit BuildingPickerScreen(UnCivGame* game);

    void update() override;
    void addBuildings();
    bool canBuild(const Building* building) const;
    // cd5a3b474: a city is still shown - and can still be told about - whatever
    // it happens to be at work on, even once it is too late to start it again.
    bool isCurrentConstruction(const std::string& buildingName) const;

    // What the player has highlighted; a building name, "Gold" or "Science".
    std::string selectedProduction;

    // The three columns of the picker (upstream regularBuildings/wonders/specials).
    std::vector<TextButton> regularBuildings;
    std::vector<TextButton> wonders;
    std::vector<TextButton> specials;

private:
    // One clickable production option, wired up like upstream's
    // getProductionButton: it selects the production, enables the confirmation
    // button and fills in the description.
    TextButton getProductionButton(const std::string& production, const std::string& buttonText,
                                   const std::string& description,
                                   const std::string& rightSideButtonText);
    class CityInfo* getCity() const;
};

} // namespace game
} // namespace unciv
