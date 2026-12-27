#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::logic::civilization {
class Civilization;
namespace diplomacy {
class DiplomacyManager;
} // namespace diplomacy
} // namespace unciv::logic::civilization

namespace unciv::ui::screens::diplomacyscreen {

class DiplomacyScreen;

/**
 * Builds the right-side diplomacy table for a major civilization.
 *
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.MajorCivDiplomacyTable` 1:1.
 */
class MajorCivDiplomacyTable {
public:
    explicit MajorCivDiplomacyTable(DiplomacyScreen& diplomacyScreen);
    ~MajorCivDiplomacyTable() = default;

    logic::civilization::Civilization& viewingCiv;

    std::shared_ptr<gdx::Table> getMajorCivDiplomacyTable(
        logic::civilization::Civilization& otherCiv);

private:
    enum class ModifierColor {
        VeryNegative,
        Negative,
        Insignificant,
        Positive,
        VeryPositive
    };

    static gdx::Color getModifierColor(int modifierValue);

    std::shared_ptr<gdx::TextButton> getNegotiatePeaceMajorCivButton(
        logic::civilization::Civilization& otherCiv,
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::TextButton> getDenounceButton(
        logic::civilization::Civilization& otherCiv,
        logic::civilization::diplomacy::DiplomacyManager& diplomacyManager);
    std::shared_ptr<gdx::TextButton> getDeclareFriendshipButton(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::TextButton> getTradeButton(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::Table> getPromisesTable(
        logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::Table> getDiplomacyModifiersTable(
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::Table> getDemandsTable(
        logic::civilization::Civilization& viewingCivArg,
        logic::civilization::Civilization& otherCiv);

    DiplomacyScreen* diplomacyScreen_ = nullptr;
};

} // namespace unciv::ui::screens::diplomacyscreen
