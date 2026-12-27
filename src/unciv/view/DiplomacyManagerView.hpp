#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/view/GameBasedView.hpp"

namespace unciv::view {

class GameView;

/**
 * View of a [logic::civilization::diplomacy::DiplomacyManager] from the perspective
 * of [viewer] via [gameView].
 *
 * Mirrors `com.unciv.view.DiplomacyManagerView` 1:1.
 */
class DiplomacyManagerView
    : public GameBasedView<logic::civilization::diplomacy::DiplomacyManager> {
public:
    DiplomacyManagerView(logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
                         logic::civilization::Civilization& viewer,
                         bool spectatorMode,
                         GameView& gameView);

    DiplomacyManagerView(logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
                         logic::civilization::Civilization& viewer,
                         GameView& gameView);

    DiplomacyManagerView(logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
                         logic::civilization::Civilization* viewer,
                         bool spectatorMode,
                         GameView* gameView);

    DiplomacyManagerView(const DiplomacyManagerView&) = default;
    DiplomacyManagerView& operator=(const DiplomacyManagerView&) = default;
    DiplomacyManagerView(DiplomacyManagerView&&) noexcept = default;
    DiplomacyManagerView& operator=(DiplomacyManagerView&&) noexcept = default;
    ~DiplomacyManagerView() override = default;

    bool canDeclareWar() const;
    bool hasFlag(logic::civilization::diplomacy::DiplomacyFlags flag) const;
    bool hasModifier(logic::civilization::diplomacy::DiplomaticModifiers modifier) const;
    int getFlag(logic::civilization::diplomacy::DiplomacyFlags flag) const;
    logic::civilization::diplomacy::RelationshipLevel relationshipLevel() const;
    bool isRelationshipLevelGE(logic::civilization::diplomacy::RelationshipLevel level) const;
    logic::civilization::diplomacy::DiplomaticStatus diplomaticStatus() const;
    logic::civilization::diplomacy::DiplomaticStatus getDiplomaticStatus() const {
        return diplomaticStatus();
    }
    float getInfluence() const;

    /**
     * Registers `DiplomacyManagerView` factory callbacks into `GameView::RuntimeHooks`
     * and `ForeignCivView::RuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();

private:
    logic::civilization::diplomacy::DiplomacyManager* diplomacyManager_ = nullptr;
};

} // namespace unciv::view
