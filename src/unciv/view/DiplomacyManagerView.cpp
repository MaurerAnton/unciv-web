#include "unciv/view/DiplomacyManagerView.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"

#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

void ensureDiplomacyManagerViewHooksRegisteredOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { DiplomacyManagerView::registerRuntimeHooks(); });
}

struct DiplomacyManagerViewAutoRegistrar {
    DiplomacyManagerViewAutoRegistrar() { DiplomacyManagerView::registerRuntimeHooks(); }
};

[[maybe_unused]] const DiplomacyManagerViewAutoRegistrar kDiplomacyManagerViewAutoRegistrar{};

} // namespace

DiplomacyManagerView::DiplomacyManagerView(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
    logic::civilization::Civilization& viewer,
    bool isSpectatorMode,
    GameView& gameViewRef)
    : GameBasedView<logic::civilization::diplomacy::DiplomacyManager>(
          diplomacyManager, viewer, isSpectatorMode, gameViewRef),
      diplomacyManager_(&diplomacyManager) {
    ensureDiplomacyManagerViewHooksRegisteredOnce();
}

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
      diplomacyManager_(&diplomacyManager) {
    ensureDiplomacyManagerViewHooksRegisteredOnce();
}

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

void DiplomacyManagerView::registerRuntimeHooks() {
    {
        auto hooks = GameView::getRuntimeHooks();
        if (!hooks.createDiplomacyManagerView) {
            hooks.createDiplomacyManagerView =
                [](logic::civilization::diplomacy::DiplomacyManager& diplo,
                   logic::civilization::Civilization& viewer,
                   bool spectatorMode,
                   GameView& gameView) -> std::shared_ptr<DiplomacyManagerView> {
                return std::make_shared<DiplomacyManagerView>(
                    diplo, viewer, spectatorMode, gameView);
            };
            GameView::setRuntimeHooks(std::move(hooks));
        }
    }
    {
        auto hooks = ForeignCivView::getRuntimeHooks();
        if (!hooks.getDiplomacyManagerView) {
            hooks.getDiplomacyManagerView =
                [](GameView* gameView,
                   logic::civilization::diplomacy::DiplomacyManager& diplo,
                   logic::civilization::Civilization* viewer,
                   bool spectatorMode) -> std::shared_ptr<DiplomacyManagerView> {
                if (gameView != nullptr) {
                    return gameView->getDiplomacyManagerView(diplo);
                }
                return std::make_shared<DiplomacyManagerView>(
                    diplo, viewer, spectatorMode, gameView);
            };
            ForeignCivView::setRuntimeHooks(std::move(hooks));
        }
    }
}

} // namespace unciv::view
