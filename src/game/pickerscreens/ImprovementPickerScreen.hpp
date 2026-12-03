#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

#include "game/pickerscreens/PickerScreen.hpp"
#include "models/TileInfo.hpp"
#include "models/TileImprovement.hpp"

namespace unciv {
namespace game {

// ImprovementPickerScreen - matches original project's ImprovementPickerScreen class
class ImprovementPickerScreen : public PickerScreen {
public:
    ::unciv::TileInfo* tileInfo;
    ::unciv::TileImprovement* selectedImprovement = nullptr;
    
    ImprovementPickerScreen(UnCivGame* game, ::unciv::TileInfo* tileInfo);
    
    void update() override;
    void addImprovements();
    bool canBuild(::unciv::TileImprovement* improvement);
};

} // namespace game
} // namespace unciv
