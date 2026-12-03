#include "game/pickerscreens/TechPickerScreen.hpp"

// f4af9f7d8: upstream found this screen rebuilt every policy it reaches for and
// made the adopted policies a set looked up once instead. The port keeps the
// adopted policies in one list either way (CivilizationInfo::policies), so there
// is nothing to speed up here.
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"

#include <algorithm>
#include <deque>
#include <sstream>

namespace unciv {
namespace game {

TechPickerScreen::TechPickerScreen(UnCivGame* game)
    : PickerScreen(game), civInfo(game ? game->civInfo : nullptr) {
    // 53e332e9e: picking a technology is worth a lesson of its own the first
    // time; the paragraphs come from Tutorials.json.
    if (civInfo && !civInfo->hasTutorial("TechPickerScreen")) {
        civInfo->tutorial.push_back("TechPickerScreen");
        for (const std::string& text : GameBasics::instance().tutorialTexts("TechPickerScreen"))
            civInfo->addNotification(text);
    }
    if (civInfo) civInfo->Tech.TechsToResearch.clear();
    addTechs();
}

TechPickerScreen::TechPickerScreen(UnCivGame* game, CivilizationInfo* civInfo)
    : PickerScreen(game), civInfo(civInfo) {
    addTechs();
}

TechPickerScreen::TechPickerScreen(UnCivGame* game, bool freeTechPick)
    : PickerScreen(game), civInfo(game ? game->civInfo : nullptr),
      isFreeTechPick(freeTechPick) {
    rightSideButton.setText("Pick a tech");
    setRightSideButtonEnabled(false);
    rightSideButton.onClick = [this]() { confirmSelection(); };
    addTechs();
}

void TechPickerScreen::update() {
    PickerScreen::update();
    topTable.clear();
    addTechs();
}

void TechPickerScreen::addTechs() {
    if (!civInfo) return;

    for (const auto& [techName, technology] : GameBasics::instance().technologies) {
        if (!technology) continue;

        ::unciv::Technology* chosen = technology.get();
        std::ostringstream caption;
        caption << (technology->type.empty() ? techName : technology->type);

        // A researched tech is green in the original and has no turns left.
        const bool researched = civInfo->Tech.IsResearched(chosen->type);

        if (!civInfo->Tech.CanBeResearched(chosen->type) && !researched) caption << " (?)";

        if (!researched) {
            const auto& queue = civInfo->Tech.TechsToResearch;
            auto it = std::find(queue.begin(), queue.end(), chosen->type);
            if (it != queue.end() && queue.size() > 1)
                caption << " (" << (std::distance(queue.begin(), it) + 1) << ")";
            caption << "\r\n" << civInfo->TurnsToTech(chosen->type) << " turns";
        }

        addChoice(caption.str(), [this, chosen]() { selectTechnology(chosen); });
    }
}

void TechPickerScreen::selectTechnology(::unciv::Technology* tech) {
    if (!civInfo || !tech) return;
    selectedTech = tech;
    descriptionLabel = tech->description;

    if (isFreeTechPick) {
        selectTechnologyForFreeTech(tech);
        return;
    }

    setRightSideButtonEnabled(true);
    rightSideButton.setText("Research \r\n" + tech->type);
    rightSideButton.onClick = [this]() { confirmSelection(); };

    civInfo->Tech.TechsToResearch = getRequiredTechs(tech);
}

std::vector<std::string> TechPickerScreen::getRequiredTechs(::unciv::Technology* tech) const {
    std::vector<std::string> required;
    if (!civInfo || !tech) return required;

    if (civInfo->Tech.CanBeResearched(tech->type)) {
        required.push_back(tech->type);
        return required;
    }

    // Everything the tech needs is researched first, deepest prerequisite last.
    std::vector<std::string> prerequisites;
    std::deque<std::string> toCheck{tech->type};
    while (!toCheck.empty()) {
        const std::string techToCheck = toCheck.front();
        toCheck.pop_front();
        if (std::find(prerequisites.begin(), prerequisites.end(), techToCheck) != prerequisites.end())
            continue;
        if (civInfo->Tech.IsResearched(techToCheck)) continue;

        auto it = GameBasics::instance().technologies.find(techToCheck);
        if (it == GameBasics::instance().technologies.end() || !it->second) continue;

        for (const std::string& prerequisite : it->second->prerequisites)
            toCheck.push_back(prerequisite);
        prerequisites.insert(prerequisites.begin(), techToCheck);
    }

    for (const std::string& prerequisite : prerequisites) required.push_back(prerequisite);
    return required;
}

void TechPickerScreen::selectTechnologyForFreeTech(::unciv::Technology* tech) {
    if (!civInfo || !tech) return;
    if (!civInfo->Tech.CanBeResearched(tech->type)) {
        setRightSideButtonEnabled(false);
        return;
    }
    setRightSideButtonEnabled(true);
    rightSideButton.setText("Pick " + tech->type + "\r\n as free tech!");
}

void TechPickerScreen::confirmSelection() {
    if (!civInfo || !selectedTech) return;

    if (isFreeTechPick) {
        if (civInfo->Tech.FreeTechs <= 0) return;
        civInfo->Tech.AddTechnology(selectedTech->type);
        civInfo->Tech.FreeTechs -= 1;
        civInfo->addNotification("We have stumbled upon the discovery of " + selectedTech->type + "!");
    }

    if (game) game->setWorldScreen();
}

bool TechPickerScreen::canResearch(::unciv::Technology* tech) {
    if (!civInfo || !tech) return false;
    return civInfo->Tech.CanBeResearched(tech->type);
}

} // namespace game
} // namespace unciv
