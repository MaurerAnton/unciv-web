#include "unciv/ui/screens/worldscreen/PlayerReadyScreen.hpp"

#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/view/GameView.hpp"

#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& playerReadyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PlayerReadyScreen::RuntimeHooks& playerReadyHooksSlot() {
    static PlayerReadyScreen::RuntimeHooks hooks;
    return hooks;
}

PlayerReadyScreen::RuntimeHooks currentPlayerReadyHooks() {
    std::lock_guard<std::mutex> lock(playerReadyHooksMutex());
    return playerReadyHooksSlot();
}

} // namespace

PlayerReadyScreen::PlayerReadyScreen(WorldScreen& worldScreen) : BaseScreen() {
    initializeUI(worldScreen, nullptr);
}

PlayerReadyScreen::PlayerReadyScreen(std::shared_ptr<WorldScreen> worldScreen) : BaseScreen() {
    if (!worldScreen) {
        throw std::invalid_argument("PlayerReadyScreen requires a non-null WorldScreen");
    }
    WorldScreen& wsRef = *worldScreen;
    initializeUI(wsRef, std::move(worldScreen));
}

void PlayerReadyScreen::initializeUI(WorldScreen& worldScreen,
                                     std::shared_ptr<WorldScreen> worldScreenShared) {
    auto table = std::make_shared<gdx::Table>();
    table->setTouchable(gdx::Touchable::enabled);

    const std::optional<view::CivView> curCiv = resolveCivView(worldScreen, fallbackGameView_);
    const gdx::Color outerColor = curCiv.has_value() ? curCiv->getOuterColor().toColor()
                                                     : gdx::Color::WHITE;
    const gdx::Color innerColor = curCiv.has_value() ? curCiv->getInnerColor().toColor()
                                                     : gdx::Color::BLACK;
    const std::string civName = curCiv.has_value() ? curCiv->civName() : std::string{};

    table->setBackground(skinStrings.getUiBackground(
        "PlayerReadyScreen/Background", std::nullopt, outerColor));

    table->add(components::extensions::toLabel(
        "[" + civName + "] ready?", innerColor, Constants::headingFontSize));

    WorldScreen* wsPtr = &worldScreen;
    components::input::onActivation(*table, [this, wsPtr, worldScreenShared]() {
        UncivGame* currentGame = resolveGame();
        if (currentGame == nullptr) {
            return;
        }
        currentGame->replaceCurrentScreen([wsPtr, worldScreenShared]() {
            return resolveWorldScreenAsBaseScreen(*wsPtr, worldScreenShared);
        });
    });

    // Doing this separately instead of passing the binding to onActivation avoids the tooltip.
    components::input::keyShortcuts(*table).add(
        components::input::KeyboardBinding::NextTurnAlternate);
    table->setFillParent(true);
    if (stage) {
        stage->addActor(std::move(table));
    }
}

std::optional<view::CivView> PlayerReadyScreen::resolveCivView(
    WorldScreen& worldScreen,
    std::shared_ptr<view::GameView>& fallbackGameViewOwner) {
    const RuntimeHooks hooks = currentPlayerReadyHooks();
    if (hooks.getWorldScreenCivView) {
        if (auto civView = hooks.getWorldScreenCivView(worldScreen)) {
            return civView;
        }
    }

    const auto gameHooks = UncivGame::getRuntimeHooks();
    std::shared_ptr<logic::GameInfo> gameInfo;
    if (gameHooks.getWorldScreenGameInfo) {
        gameInfo = gameHooks.getWorldScreenGameInfo(worldScreen);
    }
    if (!gameInfo) {
        gameInfo = UncivGame::getGameInfoOrNull();
    }
    if (!gameInfo) {
        return std::nullopt;
    }

    logic::civilization::Civilization* viewerCiv = nullptr;
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        viewerCiv = guiHooks.getWorldScreenSelectedCiv(worldScreen);
    }
    if (viewerCiv == nullptr && gameHooks.getWorldScreenViewingCivId) {
        const std::string civId = gameHooks.getWorldScreenViewingCivId(worldScreen);
        if (!civId.empty()) {
            viewerCiv = gameInfo->getCivilizationOrNull(civId);
        }
    }
    if (viewerCiv == nullptr) {
        viewerCiv = gameInfo->currentPlayerCiv;
    }
    if (viewerCiv == nullptr && !gameInfo->civilizations.empty()) {
        viewerCiv = gameInfo->civilizations.front().get();
    }
    if (viewerCiv == nullptr) {
        return std::nullopt;
    }

    fallbackGameViewOwner = std::make_shared<view::GameView>(*gameInfo, *viewerCiv);
    return fallbackGameViewOwner->civView;
}

std::shared_ptr<basescreen::BaseScreen> PlayerReadyScreen::resolveWorldScreenAsBaseScreen(
    WorldScreen& worldScreen,
    const std::shared_ptr<WorldScreen>& worldScreenShared) {
    const RuntimeHooks hooks = currentPlayerReadyHooks();
    if (hooks.worldScreenToBaseScreen) {
        if (auto base = hooks.worldScreenToBaseScreen(worldScreen, worldScreenShared)) {
            return base;
        }
    }

    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.worldScreenToBaseScreen) {
        if (worldScreenShared) {
            return gameHooks.worldScreenToBaseScreen(worldScreenShared);
        }
        if (UncivGame* currentGame = UncivGame::currentOrNull()) {
            if (auto activeWs = currentGame->worldScreen(); activeWs && activeWs.get() == &worldScreen) {
                return gameHooks.worldScreenToBaseScreen(activeWs);
            }
        }
    }
    return nullptr;
}

void PlayerReadyScreen::registerRuntimeHooks() {
    auto gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.createPlayerReadyScreen) {
        gameHooks.createPlayerReadyScreen =
            [](const std::shared_ptr<WorldScreen>& ws)
            -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<PlayerReadyScreen>(ws);
        };
        UncivGame::setRuntimeHooks(std::move(gameHooks));
    }
}

void PlayerReadyScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(playerReadyHooksMutex());
    playerReadyHooksSlot() = std::move(hooks);
}

PlayerReadyScreen::RuntimeHooks PlayerReadyScreen::getRuntimeHooks() {
    return currentPlayerReadyHooks();
}

void PlayerReadyScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(playerReadyHooksMutex());
    playerReadyHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen
