#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"

#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnMenu.hpp"
#include "unciv/ui/screens/worldscreen/status/SmallUnitButton.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"

namespace unciv::ui::screens::worldscreen::status {

NextTurnButton::NextTurnButton(WorldScreen& worldScreen)
    : images::IconTextButton("", nullptr, 30),
      worldScreen_(worldScreen),
      nextTurnAction_(NextTurnAction::Default),
      unitsDueLabel_(
          std::make_shared<gdx::Label>("", basescreen::BaseScreen::defaultLabelStyle)) {
    pad(15.0f);

    components::input::onActivation(*this, [this]() {
        NextTurnActionUtil::action(nextTurnAction_, worldScreen_);
    });

    popups::addContextMenu(*this, [this]() -> std::shared_ptr<popups::AnimatedMenuPopup> {
        gdx::Stage* targetStage = getStage();
        if (targetStage == nullptr && worldScreen_.stage != nullptr) {
            targetStage = worldScreen_.stage.get();
        }
        if (targetStage == nullptr) {
            return nullptr;
        }
        return NextTurnMenu::create(*targetStage, *this, worldScreen_);
    });

    components::input::keyShortcuts(*this).add(components::input::KeyboardBinding::NextTurn);
    components::input::keyShortcuts(*this).add(
        components::input::KeyboardBinding::NextTurnAlternate);

    if (labelCell != nullptr) {
        labelCell->row();
    }
    unitsDueCell_ = &add(unitsDueLabel_).padTop(6.0f).colspan(2).center();
}

void NextTurnButton::update() {
    nextTurnAction_ = getNextTurnAction(worldScreen_);
    updateButton(nextTurnAction_);

    auto& autoPlay = worldScreen_.autoPlayHandle();
    if (autoPlay.shouldContinueAutoPlaying() && worldScreen_.isPlayersTurn &&
        !worldScreen_.waitingForAutosave && !worldScreen_.isNextTurnUpdateRunning()) {
        WorldScreen* ws = &worldScreen_;
        auto alive = worldScreen_.aliveToken();
        autoPlay.runAutoPlayJobInNewThread(
            "MultiturnAutoPlay",
            worldScreen_,
            false,
            [ws, alive]() {
                if (!alive->load() || !ws->selectedGameView) {
                    return;
                }
                logic::civilization::managers::TurnManager(
                    ws->selectedGameView->civView.getCiv())
                    .automateTurn();
                utils::Concurrency::runOnGLThread([ws, alive]() {
                    if (alive->load()) {
                        ws->nextTurn();
                    }
                });
                ws->autoPlayHandle().endTurnMultiturnAutoPlay();
            });
    }

    const bool enabled =
        NextTurnActionUtil::getText(nextTurnAction_, worldScreen_) == "AutoPlay" ||
        ((worldScreen_.isPlayersTurn || worldScreen_.failedUpload()) &&
         !worldScreen_.waitingForAutosave && !worldScreen_.isNextTurnUpdateRunning());
    components::extensions::setEnabled(*this, enabled);

    if (components::extensions::isEnabled(*this)) {
        components::addTooltip(*this, components::input::KeyboardBinding::NextTurn);
    } else {
        components::removeTooltips(*this);
    }

    if (worldScreen_.smallUnitButton) {
        worldScreen_.smallUnitButton->update();
    }
}

void NextTurnButton::updateButton(NextTurnAction action) {
    const gdx::Color actionColor = NextTurnActionUtil::color(action);
    if (label) {
        label->setText(models::translations::tr(NextTurnActionUtil::getText(action, worldScreen_)));
        label->setColor(actionColor);
    }

    if (iconCell != nullptr) {
        const auto actionIcon = NextTurnActionUtil::icon(action);
        if (actionIcon.has_value() && images::ImageGetter::imageExists(*actionIcon)) {
            auto iconImage = images::ImageGetter::getImage(*actionIcon);
            if (iconImage) {
                components::extensions::setSize(*iconImage, 30.0f);
                iconImage->setColor(actionColor);
            }
            iconCell->setActor(std::move(iconImage));
        } else {
            iconCell->clearActor();
        }
    }

    if (unitsDueCell_ != nullptr) {
        const auto subText = NextTurnActionUtil::getSubText(action, worldScreen_);
        if (subText.has_value() && unitsDueLabel_) {
            unitsDueLabel_->setText(models::translations::tr(*subText));
            unitsDueCell_->setActor(unitsDueLabel_);
        } else {
            unitsDueCell_->clearActor();
        }
    }

    pack();
}

NextTurnAction NextTurnButton::getNextTurnAction(const WorldScreen& worldScreen) {
    // Guaranteed to return a valid NextTurnAction because the last isChoice always returns true.
    for (const NextTurnAction candidate : NextTurnActionUtil::entries()) {
        if (NextTurnActionUtil::isChoice(candidate, worldScreen)) {
            return candidate;
        }
    }
    return NextTurnAction::NextTurn;
}

} // namespace unciv::ui::screens::worldscreen::status
