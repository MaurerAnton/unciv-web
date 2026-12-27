#pragma once

#include "gdx/Scene2D.hpp"

#include <string>

namespace unciv::logic::civilization {
class Civilization;
} // namespace unciv::logic::civilization

namespace unciv::ui::screens::diplomacyscreen {

/**
 * Header widget used for any kind of civilization introduction (DiplomacyScreen, AlertPopup, etc.).
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.LeaderIntroTable` 1:1.
 */
class LeaderIntroTable : public gdx::Table {
public:
    explicit LeaderIntroTable(logic::civilization::Civilization& civInfo,
                              const std::string& hello = "");
    ~LeaderIntroTable() override = default;
};

} // namespace unciv::ui::screens::diplomacyscreen
