#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

// Forward declarations for WorldScreen UI widgets not listed in ForwardDecls.hpp.
namespace unciv::ui::screens::worldscreen {
namespace worldmap {
class WorldMapHolder;
} // namespace worldmap

namespace unit {
class UnitTable;
} // namespace unit
} // namespace unciv::ui::screens::worldscreen

namespace unciv {

/**
 * Static facade providing convenient access to active UI screens, WorldScreen widgets,
 * game settings, Civilopedia, undo checkpoints, and hardware keyboard detection.
 *
 * Mirrors `com.unciv.GUI` 1:1.
 */
class GUI {
public:
    /**
     * Runtime callbacks decoupling `GUI` from higher-layer `WorldScreen`, `BaseScreen`,
     * `WorldMapHolder`, `UnitTable`, and platform peripheral probing.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.shouldUpdate = value`. Falls back to `UncivGame::RuntimeHooks`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.isPlayersTurn`. */
        std::function<bool(const ui::screens::worldscreen::WorldScreen& worldScreen)>
            isWorldScreenPlayersTurn;

        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const ui::screens::worldscreen::WorldScreen& worldScreen)>
            canWorldScreenChangeState;

        /** Mirrors `&worldScreen.mapHolder`. */
        std::function<ui::screens::worldscreen::worldmap::WorldMapHolder*(
            ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenMapHolder;

        /** Mirrors `&worldScreen.bottomUnitTable`. */
        std::function<ui::screens::worldscreen::unit::UnitTable*(
            ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenUnitTable;

        /** Mirrors `&worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(
            ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenSelectedCiv;

        /** Mirrors `worldScreen.clearUndoCheckpoints()`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen)>
            clearWorldScreenUndoCheckpoints;

        /** Mirrors `screen.openCivilopedia(link)`. */
        std::function<void(
            ui::screens::basescreen::BaseScreen& screen, const std::string& link)>
            openScreenCivilopedia;

        /** Mirrors `Gdx.input.isPeripheralAvailable(Input.Peripheral.HardwareKeyboard)`. */
        std::function<bool()> isHardwareKeyboardAvailable;
    };

    /** Marks the active `WorldScreen` (if any) to update on the next render frame. */
    static void setUpdateWorldOnNextRender();

    /** Pushes a new screen onto `UncivGame::current()`'s screen stack. */
    static void pushScreen(
        std::function<void(const std::shared_ptr<ui::screens::basescreen::BaseScreen>&)>
            onScreenCreated,
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen);

    /** Convenience single-argument overload mirroring `GUI.pushScreen { MyScreen() }`. */
    static void pushScreen(
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen);

    /** Typed overload forwarding derived `BaseScreen` factories to `UncivGame::pushScreen`. */
    template <typename OnCreatedFn, typename GetScreenFn,
              typename ScreenT = typename detail::SharedPtrReturn<GetScreenFn>::element_type>
        requires (detail::SharedPtrReturn<GetScreenFn>::is_shared_ptr &&
                  !std::is_same_v<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::derived_from<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::invocable<OnCreatedFn&, const std::shared_ptr<ScreenT>&>)
    static void pushScreen(OnCreatedFn&& onScreenCreated, GetScreenFn&& getScreen) {
        UncivGame::current().pushScreen(
            std::forward<OnCreatedFn>(onScreenCreated), std::forward<GetScreenFn>(getScreen));
    }

    /** Typed single-argument overload forwarding derived `BaseScreen` factories. */
    template <typename GetScreenFn,
              typename ScreenT = typename detail::SharedPtrReturn<GetScreenFn>::element_type>
        requires (detail::SharedPtrReturn<GetScreenFn>::is_shared_ptr &&
                  !std::is_same_v<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::derived_from<ScreenT, ui::screens::basescreen::BaseScreen>)
    static void pushScreen(GetScreenFn&& getScreen) {
        UncivGame::current().pushScreen(std::forward<GetScreenFn>(getScreen));
    }

    /** Resets the screen stack back to the active `WorldScreen`. */
    static void resetToWorldScreen();

    /** Returns the active `GameSettings` instance from `UncivGame::current()`. */
    static models::metadata::GameSettings& getSettings();

    /** Returns `true` if a `WorldScreen` is currently loaded. */
    static bool isWorldLoaded();

    /**
     * Returns `true` if `UncivGame::Current` is initialized, a `WorldScreen` is loaded,
     * and it is currently the viewing player's turn.
     */
    static bool isMyTurn();

    /** Returns `worldScreen.canChangeState`, throwing if no `WorldScreen` is loaded. */
    static bool isAllowedChangeState();

    /** Returns a reference to the active `WorldScreen`, throwing if none is loaded. */
    static ui::screens::worldscreen::WorldScreen& getWorldScreen();

    /** Returns the shared pointer to the active `WorldScreen`, throwing if none is loaded. */
    static std::shared_ptr<ui::screens::worldscreen::WorldScreen> getWorldScreenPtr();

    /** Returns the `WorldScreen` if it is currently the active screen, otherwise `nullptr`. */
    static std::shared_ptr<ui::screens::worldscreen::WorldScreen> getWorldScreenIfActive();

    /** Returns `worldScreen.mapHolder`, throwing if no `WorldScreen` is loaded. */
    static ui::screens::worldscreen::worldmap::WorldMapHolder& getMap();

    /** Returns `worldScreen.bottomUnitTable`, throwing if no `WorldScreen` is loaded. */
    static ui::screens::worldscreen::unit::UnitTable& getUnitTable();

    /** Returns `worldScreen.selectedCiv`, throwing if no `WorldScreen` is loaded. */
    static logic::civilization::Civilization& getSelectedPlayer();

    /** Disable Undo (forgets the way back, while allowing future undo checkpoints). */
    static void clearUndoCheckpoints();

    /**
     * Fallback in case you have no easy access to a `BaseScreen` that knows which Ruleset
     * Civilopedia should display. Prefer `BaseScreen::openCivilopedia` when available.
     */
    static void openCivilopedia(const std::string& link = "");

    /**
     * Tests availability of a physical keyboard - cached (connecting a keyboard while the game
     * is running is not recognized until relaunch). Defers probing if `Gdx` is not initialized.
     */
    static bool keyboardAvailable();

    /** Resets the cached `keyboardAvailable` probe result (for tests or platform re-init). */
    static void resetKeyboardAvailableCache();

    /** Runtime hook registry management. */
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv
