#pragma once

#include "gdx/Scene2D.hpp"

#include <memory>
#include <vector>

namespace unciv::logic::city {
class City;
} // namespace unciv::logic::city

namespace unciv::logic::civilization {
class Civilization;
namespace diplomacy {
class DiplomacyManager;
} // namespace diplomacy
namespace managers::quests {
class AssignedQuest;
} // namespace managers::quests
} // namespace unciv::logic::civilization

namespace unciv::logic::map::tile {
class Tile;
} // namespace unciv::logic::map::tile

namespace unciv::ui::screens::diplomacyscreen {

class DiplomacyScreen;

/**
 * Builds the right-side diplomacy table for a City-State.
 *
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.CityStateDiplomacyTable` 1:1.
 */
class CityStateDiplomacyTable {
public:
    explicit CityStateDiplomacyTable(DiplomacyScreen& diplomacyScreen);
    ~CityStateDiplomacyTable() = default;

    logic::civilization::Civilization& viewingCiv;

    std::shared_ptr<gdx::Table> getCityStateDiplomacyTable(
        logic::civilization::Civilization& otherCiv);

private:
    std::shared_ptr<gdx::Table> getCityStateDiplomacyTableHeader(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::TextButton> getRevokeProtectionButton(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::TextButton> getPledgeToProtectButton(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::TextButton> getNegotiatePeaceCityStateButton(
        logic::civilization::Civilization& otherCiv,
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::TextButton> getImproveTilesButton(
        logic::civilization::Civilization& otherCiv,
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::TextButton> getDiplomaticMarriageButton(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::Table> getGoldGiftTable(
        logic::civilization::Civilization& otherCiv);
    std::vector<logic::map::tile::Tile*> getImprovableResourceTiles(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::Table> getImprovementGiftTable(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::Table> getDemandTributeTable(
        logic::civilization::Civilization& otherCiv);
    std::shared_ptr<gdx::Table> getQuestTable(
        const logic::civilization::managers::quests::AssignedQuest& assignedQuest);
    std::shared_ptr<gdx::Table> getWarWithMajorTable(
        logic::civilization::Civilization& target,
        logic::civilization::Civilization& otherCiv);

    DiplomacyScreen* diplomacyScreen_ = nullptr;
};

} // namespace unciv::ui::screens::diplomacyscreen
