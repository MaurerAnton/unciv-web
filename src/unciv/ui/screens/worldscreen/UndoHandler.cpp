#include "unciv/ui/screens/worldscreen/UndoHandler.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& undoHandlerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UndoHandler::RuntimeHooks& undoHandlerHooksSlot() {
    static UndoHandler::RuntimeHooks hooks;
    return hooks;
}

UndoHandler::RuntimeHooks currentUndoHandlerHooks() {
    std::lock_guard<std::mutex> lock(undoHandlerHooksMutex());
    return undoHandlerHooksSlot();
}

} // namespace

UndoHandler::UndoHandler(WorldScreen& worldScreen)
    : worldScreen_(worldScreen),
      preActionGameInfo_(resolveGameInfo(worldScreen)) {}

bool UndoHandler::canUndo() const {
    const std::shared_ptr<logic::GameInfo> currentGameInfo = resolveGameInfo(worldScreen_);
    return preActionGameInfo_ != nullptr &&
           currentGameInfo != nullptr &&
           preActionGameInfo_.get() != currentGameInfo.get() &&
           resolveCanChangeState(worldScreen_);
}

void UndoHandler::recordCheckpoint() {
    if (const std::shared_ptr<logic::GameInfo> currentGameInfo = resolveGameInfo(worldScreen_)) {
        preActionGameInfo_ = currentGameInfo->cloneShared();
    }
}

void UndoHandler::restoreCheckpoint() {
    const std::shared_ptr<logic::GameInfo> checkpoint = preActionGameInfo_;
    if (!checkpoint) {
        return;
    }
    WorldScreen* wsPtr = &worldScreen_;
    utils::Concurrency::run([checkpoint, wsPtr]() {
        // Most of the time we won't load this, so we only set transients once we see it's relevant.
        checkpoint->setTransients();
        if (const std::shared_ptr<logic::GameInfo> currentGameInfo = resolveGameInfo(*wsPtr)) {
            checkpoint->isUpToDate = currentGameInfo->isUpToDate; // Multiplayer!
        }
        if (UncivGame* game = resolveGame(*wsPtr)) {
            game->loadGame(checkpoint);
        }
    });
}

void UndoHandler::clearCheckpoints() {
    preActionGameInfo_ = resolveGameInfo(worldScreen_);
}

bool UndoHandler::canUndo(const WorldScreen& worldScreen) {
    if (const UndoHandler* handler = resolveUndoHandler(worldScreen)) {
        return handler->canUndo();
    }
    return false;
}

void UndoHandler::recordUndoCheckpoint(WorldScreen& worldScreen) {
    if (UndoHandler* handler = resolveUndoHandler(worldScreen)) {
        handler->recordCheckpoint();
    }
}

void UndoHandler::restoreUndoCheckpoint(WorldScreen& worldScreen) {
    if (UndoHandler* handler = resolveUndoHandler(worldScreen)) {
        handler->restoreCheckpoint();
    }
}

void UndoHandler::clearUndoCheckpoints(WorldScreen& worldScreen) {
    if (UndoHandler* handler = resolveUndoHandler(worldScreen)) {
        handler->clearCheckpoints();
    }
}

void UndoHandler::registerRuntimeHooks() {
    auto guiHooks = GUI::getRuntimeHooks();
    if (!guiHooks.clearWorldScreenUndoCheckpoints) {
        guiHooks.clearWorldScreenUndoCheckpoints = [](WorldScreen& ws) {
            UndoHandler::clearUndoCheckpoints(ws);
        };
        GUI::setRuntimeHooks(std::move(guiHooks));
    }
}

void UndoHandler::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(undoHandlerHooksMutex());
    undoHandlerHooksSlot() = std::move(hooks);
}

UndoHandler::RuntimeHooks UndoHandler::getRuntimeHooks() {
    return currentUndoHandlerHooks();
}

void UndoHandler::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(undoHandlerHooksMutex());
    undoHandlerHooksSlot() = RuntimeHooks{};
}

std::shared_ptr<logic::GameInfo> UndoHandler::resolveGameInfo(const WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentUndoHandlerHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

bool UndoHandler::resolveCanChangeState(const WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentUndoHandlerHooks();
    if (hooks.canWorldScreenChangeState) {
        return hooks.canWorldScreenChangeState(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return true;
}

UncivGame* UndoHandler::resolveGame(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentUndoHandlerHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* game = hooks.getWorldScreenGame(worldScreen)) {
            return game;
        }
    }
    return UncivGame::currentOrNull();
}

UndoHandler* UndoHandler::resolveUndoHandler(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentUndoHandlerHooks();
    if (hooks.getWorldScreenUndoHandler) {
        return hooks.getWorldScreenUndoHandler(worldScreen);
    }
    return nullptr;
}

const UndoHandler* UndoHandler::resolveUndoHandler(const WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentUndoHandlerHooks();
    if (hooks.getWorldScreenUndoHandlerConst) {
        return hooks.getWorldScreenUndoHandlerConst(worldScreen);
    }
    if (hooks.getWorldScreenUndoHandler) {
        return hooks.getWorldScreenUndoHandler(const_cast<WorldScreen&>(worldScreen));
    }
    return nullptr;
}

bool canUndo(const WorldScreen& worldScreen) {
    return UndoHandler::canUndo(worldScreen);
}

void recordUndoCheckpoint(WorldScreen& worldScreen) {
    UndoHandler::recordUndoCheckpoint(worldScreen);
}

void restoreUndoCheckpoint(WorldScreen& worldScreen) {
    UndoHandler::restoreUndoCheckpoint(worldScreen);
}

void clearUndoCheckpoints(WorldScreen& worldScreen) {
    UndoHandler::clearUndoCheckpoints(worldScreen);
}

} // namespace unciv::ui::screens::worldscreen
