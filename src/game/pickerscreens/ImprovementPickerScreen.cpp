#include "game/pickerscreens/ImprovementPickerScreen.hpp"
#include "game/UnCivGame.hpp"
#include "models/GameBasics.hpp"
#include "models/TileImprovement.hpp"

#include <sstream>

namespace unciv {
namespace game {

ImprovementPickerScreen::ImprovementPickerScreen(UnCivGame* game, ::unciv::TileInfo* tileInfo)
    : PickerScreen(game), tileInfo(tileInfo) {
    rightSideButton = TextButton("Pick improvement", skin);
    // Captured explicitly: inside the constructor 'tileInfo' is still only the
    // parameter, not the member.
    rightSideButton.onClick = [this, tileInfo]() {
        if (tileInfo) tileInfo->StartWorkingOnImprovement(selectedImprovement);
        if (this->game) this->game->setWorldScreen();
    };
    setRightSideButtonEnabled(false);

    addImprovements();
}

void ImprovementPickerScreen::update() {
    PickerScreen::update();
    topTable.clear();
    addImprovements();
}

void ImprovementPickerScreen::addImprovements() {
    if (!tileInfo) return;

    for (const auto& [name, improvement] : GameBasics::instance().improvements) {
        if (!improvement) continue;
        if (!tileInfo->CanBuildImprovement(improvement.get())) continue;
        // 214f64eff: what is already built here is no longer offered again.
        if (!tileInfo->improvement.empty() && improvement->name == tileInfo->improvement) continue;

        std::ostringstream caption;
        caption << improvement->name << "\r\n" << improvement->GetTurnsToBuild(nullptr) << " turns";

        ::unciv::TileImprovement* chosen = improvement.get();
        addChoice(caption.str(), [this, chosen]() {
            selectedImprovement = chosen;
            setRightSideButtonEnabled(true);
            rightSideButton.setText("Construct " + chosen->name);
            descriptionLabel = chosen->GetDescription();
        });
    }
}

bool ImprovementPickerScreen::canBuild(::unciv::TileImprovement* improvement) {
    return tileInfo && tileInfo->CanBuildImprovement(improvement);
}

} // namespace game
} // namespace unciv
