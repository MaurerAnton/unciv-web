#include "unciv/view/DiplomacyManagerView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"

#include <stdexcept>

namespace unciv::view {

DiplomacyManagerView::DiplomacyManagerView(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
    logic::civilization::Civilization& viewer,
    bool isSpectatorMode,
    GameView& gameViewRef)
    : GameBasedView<logic::civilization::diplomacy::DiplomacyManager>(
          diplomacyManager, viewer, isSpectatorMode, gameViewRef),
      diplomacyManager_(&diplomacyManager) {}

DiplomacyManagerView::DiplomacyManagerView(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
    logic::civilization::Civilization& viewer,
    GameView& gameViewRef)
    : DiplomacyManagerView(diplomacyManager, viewer, false, gameViewRef) {}

DiplomacyManagerView::DiplomacyManagerView(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
    logic::civilization::Civilization* viewer,
    bool isSpectatorMode,
    GameView* gameViewPtr)
    : GameBasedView<logic::civilization::diplomacy::DiplomacyManager>(
          &diplomacyManager, viewer, isSpectatorMode, gameViewPtr),
      diplomacyManager_(&diplomacyManager) {}

bool DiplomacyManagerView::canDeclareWar() const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->canDeclareWar();
}

bool DiplomacyManagerView::hasFlag(logic::civilization::diplomacy::DiplomacyFlags flag) const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->hasFlag(flag);
}

bool DiplomacyManagerView::hasModifier(
    logic::civilization::diplomacy::DiplomaticModifiers modifier) const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->hasModifier(modifier);
}

int DiplomacyManagerView::getFlag(logic::civilization::diplomacy::DiplomacyFlags flag) const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->getFlag(flag);
}

logic::civilization::diplomacy::RelationshipLevel DiplomacyManagerView::relationshipLevel() const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->relationshipLevel();
}

bool DiplomacyManagerView::isRelationshipLevelGE(
    logic::civilization::diplomacy::RelationshipLevel level) const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->isRelationshipLevelGE(level);
}

logic::civilization::diplomacy::DiplomaticStatus DiplomacyManagerView::diplomaticStatus() const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->diplomaticStatus;
}

float DiplomacyManagerView::getInfluence() const {
    if (diplomacyManager_ == nullptr) {
        throw std::logic_error("DiplomacyManagerView wraps a null DiplomacyManager");
    }
    return diplomacyManager_->getInfluence();
}

} // namespace unciv::view
