#pragma once

#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::worldscreen {

/**
 * Encapsulates the Undo functionality.
 *
 * Implementation is based on actively saving `GameInfo` clones and restoring them when needed.
 * For now, there is only one single Undo level (but the class signature could easily support more).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.UndoHandler` 1:1.
 */
class UndoHandler {
public:
    /**
     * Runtime callbacks decoupling `UndoHandler` from the not-yet-translated `WorldScreen`
     * definition (`gameInfo`, `canChangeState`, `game`, and `undoHandler`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.gameInfo`. Falls back to `UncivGame::RuntimeHooks::getWorldScreenGameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `worldScreen.canChangeState`. Falls back to `GUI::RuntimeHooks::canWorldScreenChangeState`. */
        std::function<bool(const WorldScreen& worldScreen)> canWorldScreenChangeState;

        /** Mirrors `worldScreen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `&worldScreen.undoHandler` for companion extension proxies. */
        std::function<UndoHandler*(WorldScreen& worldScreen)> getWorldScreenUndoHandler;

        /** Const variant of `getWorldScreenUndoHandler` for `canUndo(const WorldScreen&)`. */
        std::function<const UndoHandler*(const WorldScreen& worldScreen)>
            getWorldScreenUndoHandlerConst;
    };

    explicit UndoHandler(WorldScreen& worldScreen);
    ~UndoHandler() = default;

    UndoHandler(const UndoHandler&) = delete;
    UndoHandler& operator=(const UndoHandler&) = delete;

    /** Returns `true` if a recorded checkpoint differs from `worldScreen.gameInfo` and state changes are allowed. */
    bool canUndo() const;

    /** Captures a deep clone of `worldScreen.gameInfo` as the undo checkpoint. */
    void recordCheckpoint();

    /** Restores the recorded checkpoint asynchronously via `Concurrency::run`. */
    void restoreCheckpoint();

    /** Drops any recorded checkpoint by resetting it to the current `worldScreen.gameInfo`. */
    void clearCheckpoints();

    // --- Companion readability proxies mirroring `UndoHandler.Companion` ---

    static bool canUndo(const WorldScreen& worldScreen);
    static void recordUndoCheckpoint(WorldScreen& worldScreen);
    static void restoreUndoCheckpoint(WorldScreen& worldScreen);
    static void clearUndoCheckpoints(WorldScreen& worldScreen);

    /**
     * Registers `UndoHandler::clearUndoCheckpoints` into `GUI::RuntimeHooks::clearWorldScreenUndoCheckpoints`
     * while preserving any callbacks already installed (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::shared_ptr<logic::GameInfo> resolveGameInfo(const WorldScreen& worldScreen);
    static bool resolveCanChangeState(const WorldScreen& worldScreen);
    static UncivGame* resolveGame(WorldScreen& worldScreen);
    static UndoHandler* resolveUndoHandler(WorldScreen& worldScreen);
    static const UndoHandler* resolveUndoHandler(const WorldScreen& worldScreen);

    WorldScreen& worldScreen_;
    std::shared_ptr<logic::GameInfo> preActionGameInfo_;
};

// Free-function mirrors of Kotlin extension functions in `UndoHandler.Companion`.
bool canUndo(const WorldScreen& worldScreen);
void recordUndoCheckpoint(WorldScreen& worldScreen);
void restoreUndoCheckpoint(WorldScreen& worldScreen);
void clearUndoCheckpoints(WorldScreen& worldScreen);

} // namespace unciv::ui::screens::worldscreen
