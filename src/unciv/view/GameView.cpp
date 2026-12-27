#include "unciv/view/GameView.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/DiplomacyManagerView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/SpyView.hpp"
#include "unciv/view/TileView.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

namespace unciv::view {

GameView::GameView(logic::GameInfo& gameInfo,
                   logic::civilization::Civilization& viewerRef,
                   bool isSpectatorMode)
    : View<logic::GameInfo>(gameInfo, std::addressof(viewerRef), isSpectatorMode),
      civView(viewerRef, viewerRef, isSpectatorMode, *this),
      tileMapView(gameInfo.tileMap, std::addressof(viewerRef), isSpectatorMode, this),
      mapVisualization_(gameInfo, viewerRef) {}

GameView::~GameView() = default;

logic::civilization::Civilization& GameView::viewer() const {
    if (viewer_ == nullptr) {
        throw std::logic_error("GameView::viewer is null");
    }
    return *viewer_;
}

// --- Navigation ---

CivView GameView::getCivView(logic::civilization::Civilization& civ) const {
    return CivView(civ, viewer(), spectatorMode, *const_cast<GameView*>(this));
}

CityView GameView::getCityView(logic::city::City& city) const {
    return CityView(city, viewer(), spectatorMode, *const_cast<GameView*>(this));
}

ForeignCityView GameView::getForeignCityView(logic::city::City& city) const {
    return ForeignCityView(city, viewer(), spectatorMode, *const_cast<GameView*>(this));
}

ForeignMapUnitView GameView::getForeignMapUnitView(logic::map::mapunit::MapUnit& unit) const {
    return ForeignMapUnitView(unit, viewer(), spectatorMode, const_cast<GameView*>(this));
}

MapUnitView GameView::getMapUnitView(logic::map::mapunit::MapUnit& unit) const {
    return MapUnitView(unit, viewer(), spectatorMode, const_cast<GameView*>(this));
}

ForeignCivView& GameView::getForeignCivView(logic::civilization::Civilization& civ) const {
    std::lock_guard<std::mutex> lock(foreignCivViewsMutex_);
    auto it = foreignCivViews_.find(std::addressof(civ));
    if (it == foreignCivViews_.end()) {
        auto created = std::make_unique<ForeignCivView>(
            civ, viewer(), spectatorMode, *const_cast<GameView*>(this));
        auto [insertedIt, inserted] =
            foreignCivViews_.emplace(std::addressof(civ), std::move(created));
        (void)inserted;
        it = insertedIt;
    }
    return *it->second;
}

ForeignCivView* GameView::getForeignCivView(const std::string& civID) const {
    if (wrapped_ == nullptr) {
        return nullptr;
    }
    logic::civilization::Civilization* civ = wrapped_->getCivilizationOrNull(civID);
    if (civ == nullptr) {
        return nullptr;
    }
    return &getForeignCivView(*civ);
}

DiplomacyManagerView GameView::getDiplomacyManagerView(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager) const {
    return DiplomacyManagerView(
        diplomacyManager, viewer(), spectatorMode, *const_cast<GameView*>(this));
}

SpyView GameView::getSpyView(models::Spy& spy) const {
    return SpyView(spy, viewer(), spectatorMode, *const_cast<GameView*>(this));
}

// --- Data retrieval ---

int GameView::getTurn() const noexcept {
    return wrapped_ != nullptr ? wrapped_->turns : 0;
}

std::optional<logic::VictoryData> GameView::getVictoryData() const {
    return wrapped_ != nullptr ? wrapped_->victoryData : std::nullopt;
}

TileView& GameView::getTile(logic::map::tile::Tile& tile) const {
    return tileMapView.getTile(tile);
}

TileView& GameView::getTile(const TileView& tileView) const {
    return tileMapView.getTile(unwrapView(tileView));
}

std::vector<ForeignMapUnitView> GameView::getUnitsWithVisibleMovementHistory() const {
    std::vector<ForeignMapUnitView> result;
    if (wrapped_ == nullptr) {
        return result;
    }
    for (const auto& civPtr : wrapped_->civilizations) {
        if (!civPtr) {
            continue;
        }
        for (logic::map::mapunit::MapUnit* unit : civPtr->units.getCivUnits()) {
            if (unit != nullptr && mapVisualization_.isUnitPastVisible(*unit)) {
                result.push_back(getForeignMapUnitView(*unit));
            }
        }
    }
    return result;
}

std::vector<std::pair<logic::map::HexCoord, logic::map::HexCoord>> GameView::getVisibleAttacks()
    const {
    std::vector<std::pair<logic::map::HexCoord, logic::map::HexCoord>> attacks;
    if (wrapped_ == nullptr) {
        return attacks;
    }

    // Unit attacks since turn start (preserves upstream concatenation: unitAttacks + civilizationAttacks)
    for (const auto& civPtr : wrapped_->civilizations) {
        if (!civPtr) {
            continue;
        }
        const logic::civilization::Civilization& civ = *civPtr;
        for (const logic::map::mapunit::MapUnit* unit : civ.units.getCivUnits()) {
            if (unit == nullptr || !unit->hasTile()) {
                continue;
            }
            const logic::map::HexCoord sourcePos = unit->getTile().position;
            for (const logic::map::HexCoord& targetPos : unit->attacksSinceTurnStart) {
                if (mapVisualization_.isAttackVisible(civ, sourcePos, targetPos)) {
                    attacks.emplace_back(sourcePos, targetPos);
                }
            }
        }
    }

    // Civilization-level historical attacks retained after the attacking unit disappeared
    for (const auto& civPtr : wrapped_->civilizations) {
        if (!civPtr) {
            continue;
        }
        const logic::civilization::Civilization& civ = *civPtr;
        for (const auto& memory : civ.attacksSinceTurnStart) {
            if (mapVisualization_.isAttackVisible(civ, memory.source, memory.target)) {
                attacks.emplace_back(memory.source, memory.target);
            }
        }
    }

    return attacks;
}

} // namespace unciv::view
