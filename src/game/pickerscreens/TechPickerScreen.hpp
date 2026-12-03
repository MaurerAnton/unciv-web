#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

#include "game/pickerscreens/PickerScreen.hpp"
#include "models/Technology.hpp"
#include "models/CivilizationInfo.hpp"

namespace unciv {
namespace game {

// TechPickerScreen - matches original project's TechPickerScreen class.
// The original lays the techs out as a grid of columns and rows; this port keeps
// them as the flat list of choices PickerScreen gives it, but it follows the same
// logic: clicking a tech either queues it (and everything it needs) for research
// or, while free techs are waiting to be picked, offers it as a free discovery
// (13974b635).
class TechPickerScreen : public PickerScreen {
public:
    CivilizationInfo* civInfo = nullptr;

    // The tech the player highlighted.
    ::unciv::Technology* selectedTech = nullptr;

    // Set when the screen was opened because the civilization has free techs to
    // pick - then the confirmation button takes one of them instead of setting
    // the research queue.
    bool isFreeTechPick = false;

    explicit TechPickerScreen(UnCivGame* game);
    TechPickerScreen(UnCivGame* game, CivilizationInfo* civInfo);
    // 13974b635: opened automatically when there is a free tech to pick.
    TechPickerScreen(UnCivGame* game, bool freeTechPick);

    void update() override;
    void addTechs();

    // Fills in the description and either queues the tech for research or offers
    // it as a free one.
    void selectTechnology(::unciv::Technology* tech);
    void selectTechnologyForFreeTech(::unciv::Technology* tech);

    bool canResearch(::unciv::Technology* tech);

private:
    // The whole chain of techs leading up to the one that was clicked, in the
    // order they have to be researched.
    std::vector<std::string> getRequiredTechs(::unciv::Technology* tech) const;
    void confirmSelection();
};

} // namespace game
} // namespace unciv
