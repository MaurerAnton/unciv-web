#include "unciv/ui/screens/worldscreen/status/AutoPlayStatusButton.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/AutoPlayMenu.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/GameView.hpp"

namespace unciv::ui::screens::worldscreen::status {

class AutoPlayStatusButton::PressTracker : public gdx::InputListener {
public:
    bool touchDown(gdx::InputEvent&, float, float, int, int) override {
        pressed_ = true;
        return false;
    }

    void touchUp(gdx::InputEvent&, float, float, int, int) override {
        pressed_ = false;
    }

    bool isPressed() const noexcept { return pressed_; }

private:
    bool pressed_ = false;
};

AutoPlayStatusButton::AutoPlayStatusButton(WorldScreen& worldScreenRef,
                                           NextTurnButton& nextTurnButton)
    : gdx::Button(basescreen::BaseScreen::defaultButtonStyle),
      worldScreen(worldScreenRef),
      autoPlayImage_(createAutoplayImage()),
      pressTracker_(std::make_shared<PressTracker>()) {
    addListener(pressTracker_);

    auto stack = std::make_shared<gdx::Stack>();
    stack->addActor(autoPlayImage_);
    add(stack).pad(5.0f);

    NextTurnButton* ntb = &nextTurnButton;
    components::input::onActivation(
        *this,
        components::input::KeyboardBinding::AutoPlayMenu,
        [this, ntb]() {
            if (worldScreen.autoPlayHandle().isAutoPlaying()) {
                worldScreen.autoPlayHandle().stopAutoPlay();
            } else if (worldScreen.isPlayersTurn) {
                gdx::Stage* targetStage = getStage();
                if (targetStage == nullptr && worldScreen.stage != nullptr) {
                    targetStage = worldScreen.stage.get();
                }
                if (targetStage != nullptr && ntb != nullptr) {
                    AutoPlayMenu::create(*targetStage, *this, *ntb, worldScreen);
                }
            }
        });

    auto directAutoPlay = [this, ntb]() {
        if (worldScreen.gameInfo &&
            !worldScreen.gameInfo->gameParameters.isOnlineMultiplayer &&
            worldScreen.selectedGameView &&
            &worldScreen.selectedGameView->civView.getCiv() ==
                worldScreen.gameInfo->currentPlayerCiv) {
            worldScreen.autoPlayHandle().startMultiturnAutoPlay();
            if (ntb != nullptr) {
                ntb->update();
            }
        }
    };

    components::input::onRightClick(*this, directAutoPlay);
    components::input::keyShortcuts(*this).add(
        components::input::KeyboardBinding::AutoPlay, directAutoPlay);
}

bool AutoPlayStatusButton::isPressed() const {
    if (pressTracker_ && pressTracker_->isPressed()) {
        return true;
    }
    for (const auto& listener : getListeners()) {
        if (const auto* clickListener = dynamic_cast<const gdx::ClickListener*>(listener.get())) {
            if (clickListener->isPressed()) {
                return true;
            }
        }
    }
    return false;
}

std::shared_ptr<gdx::Image> AutoPlayStatusButton::createAutoplayImage() {
    auto img = images::ImageGetter::getImage("OtherIcons/NationSwap");
    if (img) {
        components::extensions::setSize(*img, 40.0f);
    }
    return img;
}

void AutoPlayStatusButton::dispose() {
    if (isPressed() && worldScreen.autoPlayHandle().isAutoPlaying()) {
        worldScreen.autoPlayHandle().stopAutoPlay();
    }
}

} // namespace unciv::ui::screens::worldscreen::status
