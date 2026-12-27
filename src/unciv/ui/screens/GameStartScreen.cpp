#include "unciv/ui/screens/GameStartScreen.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <memory>
#include <utility>

namespace unciv::ui::screens {

GameStartScreen::GameStartScreen()
    : BaseScreen(ConstructionOptions{/*isGameStartScreen=*/true, /*isCrashScreen=*/false}) {
    auto logoImage = images::ImageGetter::getExternalImage("banner.png");
    components::extensions::center(*logoImage, *stage);
    stage->addActor(logoImage);
}

void GameStartScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto hooks = UncivGame::getRuntimeHooks();
    if (!hooks.createGameStartScreen) {
        hooks.createGameStartScreen = []() -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<GameStartScreen>();
        };
    }
    UncivGame::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::ui::screens
