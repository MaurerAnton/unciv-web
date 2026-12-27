#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/Versioning.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/PlatformSpecific.hpp"

#include <atomic>
#include <concepts>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

// Forward declarations for higher-layer UI/audio types not listed in ForwardDecls.hpp.
namespace unciv::ui {
namespace audio {
class MusicController;
} // namespace audio

namespace screens {
namespace mainmenuscreen {
class MainMenuScreen;
} // namespace mainmenuscreen

namespace worldscreen::unit {
class AutoPlay;
} // namespace worldscreen::unit
} // namespace screens
} // namespace unciv::ui

namespace unciv {

namespace detail {

template <typename T>
struct SharedPtrElement {
    using type = void;
    static constexpr bool value = false;
};

template <typename T>
struct SharedPtrElement<std::shared_ptr<T>> {
    using type = T;
    static constexpr bool value = true;
};

template <typename Fn, bool Invocable = std::invocable<Fn&>>
struct SharedPtrReturn {
    using element_type = void;
    static constexpr bool is_shared_ptr = false;
};

template <typename Fn>
struct SharedPtrReturn<Fn, true> {
    using decayed_ret = std::decay_t<std::invoke_result_t<Fn&>>;
    using element_type = typename SharedPtrElement<decayed_ret>::type;
    static constexpr bool is_shared_ptr = SharedPtrElement<decayed_ret>::value;
};

} // namespace detail

/**
 * Represents the Unciv application itself:
 * - Implements the `gdx::Game` lifecycle interface.
 * - Marshals platform-specific hooks (`utils::PlatformSpecific`).
 * - Owns references to the active game (`gameInfo`), settings, translations,
 *   file/multiplayer/audio controllers, and the active screen stack.
 *
 * Mirrors `com.unciv.UncivGame` 1:1.
 */
class UncivGame : public gdx::Game, public utils::PlatformSpecific {
public:
    /**
     * Runtime callbacks decoupling `UncivGame` from not-yet-translated or higher-layer
     * modules (`UncivFiles`, `Multiplayer`, `MusicController`, `SoundPlayer`,
     * `ImageGetter`, `FontRulesetIcons`, `InputDisabling`, `Timers`, `GameInfo`,
     * `BaseScreen`, `WorldScreen`, `MainMenuScreen`, `LoadingScreen`, `CrashScreen`,
     * `ConfirmPopup`, `Popup`, `LoadGameScreen`).
     */
    struct RuntimeHooks {
        // --- Files, Settings & Autosaves ---
        /** Mirrors `UncivFiles(Gdx.files, customDataDirectory)`. */
        std::function<std::shared_ptr<logic::files::UncivFiles>(
            const gdx::Files& files, const std::optional<std::string>& customDataDirectory)>
            createFiles;

        /** Mirrors `files.getLocalFile(path)`. */
        std::function<gdx::FileHandle(
            const std::shared_ptr<logic::files::UncivFiles>& files, const std::string& path)>
            getLocalFile;

        /** Mirrors `files.getGeneralSettings()`. */
        std::function<models::metadata::GameSettings(
            const std::shared_ptr<logic::files::UncivFiles>& files)>
            loadGeneralSettings;

        /** Mirrors `files.setGeneralSettings(settings)`. */
        std::function<void(
            const std::shared_ptr<logic::files::UncivFiles>& files,
            const models::metadata::GameSettings& settings)>
            saveGeneralSettings;

        /** Mirrors writing text via `files.fileWriter(path, append)`. */
        std::function<void(
            const std::shared_ptr<logic::files::UncivFiles>& files,
            const std::string& path,
            const std::string& content,
            bool append)>
            writeFileText;

        /** Mirrors `files.autosaves.requestAutoSaveUnCloned(gameInfo)`. */
        std::function<void(logic::files::UncivFiles& files, logic::GameInfo& gameInfo)>
            requestAutoSaveUnCloned;

        /** Mirrors `files.autosaves.autoSaveJob`. */
        std::function<utils::Job(const logic::files::UncivFiles& files)> getAutoSaveJob;

        // --- Audio & Music ---
        /** Mirrors `MusicController()`. */
        std::function<std::shared_ptr<ui::audio::MusicController>()> createMusicController;

        /** Mirrors `musicController.chooseTrack(suffixes = ..., flags = ...)`. */
        std::function<void(
            ui::audio::MusicController& musicController,
            const std::vector<std::string>& suffixes,
            const std::vector<std::string>& flags)>
            chooseMusicTrack;

        /** Mirrors `musicController.setModList(fullModList)`. */
        std::function<void(
            ui::audio::MusicController& musicController,
            const gdx::OrderedSet<std::string>& modList)>
            setMusicModList;

        /** Mirrors `musicController.pause()`. */
        std::function<void(ui::audio::MusicController& musicController)> pauseMusic;

        /** Mirrors `musicController.resumeFromShutdown()`. */
        std::function<void(ui::audio::MusicController& musicController)> resumeMusicFromShutdown;

        /** Mirrors `musicController.gracefulShutdown()`. */
        std::function<void(ui::audio::MusicController& musicController)> gracefulShutdownMusic;

        /** Mirrors `SoundPlayer.clearCache()`. */
        std::function<void()> clearSoundPlayerCache;

        // --- Online Multiplayer ---
        /** Mirrors `Multiplayer()`. */
        std::function<std::shared_ptr<logic::multiplayer::Multiplayer>()> createMultiplayer;

        /** Mirrors `onlineMultiplayer.multiplayerServer.checkServerStatus()`. */
        std::function<void(logic::multiplayer::Multiplayer& multiplayer)>
            checkMultiplayerServerStatus;

        /** Mirrors `onlineMultiplayer.downloadGame(gameId)`. */
        std::function<void(logic::multiplayer::Multiplayer& multiplayer, const std::string& gameId)>
            downloadMultiplayerGame;

        /** Mirrors `onlineMultiplayer.multiplayerGameUpdater.cancel()`. */
        std::function<void(logic::multiplayer::Multiplayer& multiplayer)>
            cancelMultiplayerGameUpdater;

        // --- Graphics, Fonts & Input ---
        /** Mirrors `BaseScreen.recreateBatch()`. */
        std::function<void()> recreateBaseScreenBatch;

        /** Mirrors `BaseScreen.setSkin()`. */
        std::function<void()> setBaseScreenSkin;

        /** Mirrors `FontRulesetIcons.reset()`. */
        std::function<void()> resetFontRulesetIcons;

        /** Mirrors `ImageGetter.resetAtlases()`. */
        std::function<void()> resetImageGetterAtlases;

        /** Mirrors `ImageGetter.reloadImages()`. */
        std::function<void()> reloadImageGetterImages;

        /** Mirrors `ImageGetter.ruleset = vanillaRuleset`. */
        std::function<void(const std::shared_ptr<models::ruleset::Ruleset>& ruleset)>
            setImageGetterRuleset;

        /** Mirrors `ImageGetter.setNewRuleset(ruleset, setDefault)`. */
        std::function<void(const models::ruleset::Ruleset& ruleset, bool setDefault)>
            setImageGetterNewRuleset;

        /** Mirrors `InputDisabling.disableInput()`. */
        std::function<gdx::InputProcessor*()> disableInput;

        // --- GameInfo & Civilization ---
        /** Mirrors `&gameInfo.gameParameters`. */
        std::function<const models::metadata::GameParameters*(const logic::GameInfo& gameInfo)>
            getGameInfoParameters;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const logic::GameInfo& gameInfo)>
            getGameInfoRuleset;

        /** Mirrors `gameInfo.gameId`. */
        std::function<std::string(const logic::GameInfo& gameInfo)> getGameInfoId;

        /** Mirrors `gameInfo.civilizations.any { it.playerId == userId }`. */
        std::function<bool(const logic::GameInfo& gameInfo, const std::string& userId)>
            hasPlayerWithId;

        /** Mirrors `gameInfo.getPlayerToViewAs()`. */
        std::function<std::shared_ptr<logic::civilization::Civilization>(logic::GameInfo& gameInfo)>
            getPlayerToViewAs;

        /** Mirrors `civ.civID`. */
        std::function<std::string(const logic::civilization::Civilization& civ)> getCivId;

        /** Mirrors `gameInfo.civilizations.count { it.playerType == PlayerType.Human }`. */
        std::function<int(const logic::GameInfo& gameInfo)> countHumanPlayers;

        // --- Screen Factories & Conversions ---
        /** Mirrors `GameStartScreen()`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> createGameStartScreen;

        /** Mirrors `LanguagePickerScreen()`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()>
            createLanguagePickerScreen;

        /** Mirrors `MainMenuScreen()` returning `BaseScreen`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> createMainMenuScreen;

        /** Mirrors `MainMenuScreen()` returning typed `MainMenuScreen`. */
        std::function<std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>()>
            createMainMenuScreenTyped;

        /** Upcasts `MainMenuScreen` to `BaseScreen`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            const std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>& screen)>
            mainMenuScreenToBaseScreen;

        /** Downcasts `BaseScreen` to `MainMenuScreen`, or nullptr if unrelated. */
        std::function<std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen)>
            asMainMenuScreen;

        /** Mirrors `LoadingScreen(previousScreen)`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& previousScreen)>
            createLoadingScreen;

        /** Mirrors `AutoPlay(settings.autoPlay)`. */
        std::function<std::shared_ptr<ui::screens::worldscreen::unit::AutoPlay>(
            const models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings)>
            createAutoPlay;

        /** Mirrors `WorldScreen(newGameInfo, autoPlay, viewingCiv, restoreState)`. */
        std::function<std::shared_ptr<ui::screens::worldscreen::WorldScreen>(
            std::shared_ptr<logic::GameInfo> gameInfo,
            std::shared_ptr<ui::screens::worldscreen::unit::AutoPlay> autoPlay,
            std::shared_ptr<logic::civilization::Civilization> viewingCiv,
            std::shared_ptr<void> restoreState)>
            createWorldScreen;

        /** Mirrors `PlayerReadyScreen(newWorldScreen)`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            const std::shared_ptr<ui::screens::worldscreen::WorldScreen>& worldScreen)>
            createPlayerReadyScreen;

        /** Mirrors `CrashScreen(ex)`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(std::exception_ptr ex)>
            createCrashScreen;

        /** Upcasts `BaseScreen` to `gdx::Screen`. */
        std::function<std::shared_ptr<gdx::Screen>(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen)>
            baseScreenToGdxScreen;

        /** Downcasts `gdx::Screen` to `BaseScreen`, or nullptr if unrelated. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            const std::shared_ptr<gdx::Screen>& screen)>
            gdxScreenToBaseScreen;

        /** Upcasts `WorldScreen` to `BaseScreen`. */
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>(
            const std::shared_ptr<ui::screens::worldscreen::WorldScreen>& screen)>
            worldScreenToBaseScreen;

        /** Downcasts `BaseScreen` to `WorldScreen`, or nullptr if unrelated. */
        std::function<std::shared_ptr<ui::screens::worldscreen::WorldScreen>(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen)>
            asWorldScreen;

        /** Mirrors `screen is GameStartScreen`. */
        std::function<bool(const ui::screens::basescreen::BaseScreen& screen)> isGameStartScreen;

        /** Returns the `gdx::Stage*` owned by `screen` for `ScreenReaderController`. */
        std::function<gdx::Stage*(ui::screens::basescreen::BaseScreen& screen)> getScreenStage;

        /** Optional override for `ScreenReaderController.onScreenChanged(newScreen)`. */
        std::function<std::shared_ptr<gdx::InputProcessor>(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen)>
            onScreenChangedInputProcessor;

        /** Mirrors `screen.dispose()`. */
        std::function<void(ui::screens::basescreen::BaseScreen& screen)> disposeBaseScreen;

        /** Mirrors `screen.resume()`. */
        std::function<void(ui::screens::basescreen::BaseScreen& screen)> resumeBaseScreen;

        /** Mirrors `screen.resize(width, height)`. */
        std::function<void(ui::screens::basescreen::BaseScreen& screen, int width, int height)>
            resizeBaseScreen;

        /** Mirrors `screen.toString()` for debug logging. */
        std::function<std::string(const ui::screens::basescreen::BaseScreen& screen)>
            describeBaseScreen;

        /** Mirrors `screen::class` (`std::type_index`) for `getScreensOfType`/`removeScreensOfType`. */
        std::function<std::type_index(const ui::screens::basescreen::BaseScreen& screen)>
            getScreenTypeIndex;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;

        /** Mirrors `worldScreen.viewingCiv.civID`. */
        std::function<std::string(const ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenViewingCivId;

        /** Mirrors `worldScreen.getRestoreState()`. */
        std::function<std::shared_ptr<void>(
            const ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenRestoreState;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(
            const ui::screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `worldScreen.autoPlay.stopAutoPlay()`. */
        std::function<void(ui::screens::worldscreen::WorldScreen& worldScreen)>
            stopWorldScreenAutoPlay;

        // --- Popups, Profiling & Diagnostics ---
        /**
         * Mirrors:
         * `ConfirmPopup(screen, question, confirmText, restoreDefault, action).open(force = true)`.
         */
        std::function<void(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen,
            const std::string& question,
            const std::string& confirmText,
            std::function<void()> restoreDefault,
            std::function<void()> action,
            bool force)>
            showExitConfirmPopup;

        /** Mirrors `LoadGameScreen.getLoadExceptionMessage(ex).first`. */
        std::function<std::string(std::exception_ptr ex)> getLoadExceptionMessage;

        /**
         * Mirrors:
         * `Popup(screen).apply { addGoodSizedLabel(message); row(); addCloseButton(); open() }`.
         */
        std::function<void(
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen,
            const std::string& message)>
            showMessagePopup;

        /** Mirrors `Timers.singleton.endTiming()`. */
        std::function<void()> endTimersTiming;

        /** Optional GC count metric provider mirroring `PlatformSpecific::getGcCount`. */
        std::function<std::optional<int>()> getGcCount;

        /** Optional active thread enumerator for `logRunningThreads()`. */
        std::function<std::vector<std::string>()> enumerateRunningThreadNames;

        /**
         * Optional platform-specific uncaught exception handler attempted before `CrashScreen`.
         * Return `true` if handled and `CrashScreen` should be skipped.
         */
        std::function<bool(std::exception_ptr ex)> platformUncaughtThrowableHandler;
    };

    //region Companion constants and global state

    // AUTOMATICALLY GENERATED VERSION DATA - DO NOT CHANGE THIS REGION, INCLUDING THIS COMMENT
    static const logic::Version VERSION;
    // endregion

    /** Initialization-order-safe accessor for `VERSION` (`Version("5.0.10", 1295)`). */
    static const logic::Version& version();

    /**
     * Global reference to the one `UncivGame` instance created by the platform launchers.
     * Check `isCurrentInitialized()` before dereferencing.
     */
    static UncivGame* Current;

    /** Returns a reference to `Current`, throwing `std::logic_error` if uninitialized. */
    static UncivGame& current();

    /** Returns `Current` or `nullptr` if not yet initialized. */
    static UncivGame* currentOrNull() noexcept;

    /**
     * Registers the active `UncivGame` instance and wires core lower-layer hooks
     * (`PlatformSpecific`, `Concurrency`, `Versioning`, `UncivKtor`, `Translations`,
     * `TranslationCache`, `TranslationExtensions`, `LocaleCode`, `GameSettings`).
     */
    static void setCurrent(UncivGame* instance);
    static void setCurrent(UncivGame& instance);

    /** Clears the active `Current` pointer and detaches active translation bindings. */
    static void clearCurrent();

    /** @return `true` if `Current` has been set and can be accessed. */
    static bool isCurrentInitialized() noexcept;

    /**
     * Gets the game currently in progress safely - returns `nullptr` if `Current` is not set
     * or if its `gameInfo` field has no game.
     */
    static std::shared_ptr<logic::GameInfo> getGameInfoOrNull();

    /** Returns `true` if `Current` has an active game matching `gameId`. */
    static bool isCurrentGame(std::string_view gameId);

    /** Returns `true` if `Current` has a pending deep-linked multiplayer game to load. */
    static bool isDeepLinkedGameLoading() noexcept;

    /** Formats the HTTP `User-Agent` header string for Unciv. */
    static std::string getUserAgent(const std::string& fallbackStr = "Unknown");

    /**
     * Handles an uncaught exception or error. Ignores `CancellationException`, logs the error,
     * writes `lasterror.txt`, attempts any platform-specific handler, and posts transition to
     * `CrashScreen` on the GL thread.
     */
    static void handleUncaughtThrowable(std::exception_ptr ex);
    static void handleUncaughtThrowable(const std::exception& ex);

    /** Runtime hook registry management. */
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    //endregion

    //region Public fields mirroring UncivGame.kt

    const bool isConsoleMode = false;

    std::optional<std::string> deepLinkedMultiplayerGame = std::nullopt;
    std::optional<std::string> customDataDirectory = std::nullopt;

    /** The game currently in progress. */
    std::shared_ptr<logic::GameInfo> gameInfo;

    models::metadata::GameSettings settings;
    std::shared_ptr<ui::audio::MusicController> musicController;
    std::shared_ptr<logic::multiplayer::Multiplayer> onlineMultiplayer;
    std::shared_ptr<logic::files::UncivFiles> files;

    bool isTutorialTaskCollapsed = false;

    models::translations::Translations translations;

    //endregion

    explicit UncivGame(bool consoleMode = false);
    ~UncivGame() override;

    UncivGame(const UncivGame&) = delete;
    UncivGame& operator=(const UncivGame&) = delete;
    UncivGame(UncivGame&&) = delete;
    UncivGame& operator=(UncivGame&&) = delete;

    // PlatformSpecific overrides
    std::optional<std::string> getCustomDataDirectory() const override {
        return customDataDirectory;
    }
    void setCustomDataDirectory(const std::optional<std::string>& path) override {
        customDataDirectory = path;
    }
    std::optional<int> getGcCount() const override;

    /** Active `WorldScreen`, or `nullptr` if no game is currently loaded into a world screen. */
    std::shared_ptr<ui::screens::worldscreen::WorldScreen> worldScreen() const {
        return worldScreen_;
    }

    /** Initialization flags mirroring Kotlin `::lateinit.isInitialized` checks. */
    bool isSettingsInitialized() const noexcept { return settingsInitialized_; }
    bool isMusicControllerInitialized() const noexcept { return musicController != nullptr; }
    bool isOnlineMultiplayerInitialized() const noexcept { return onlineMultiplayer != nullptr; }
    bool isFilesInitialized() const noexcept { return files != nullptr; }

    /** Replaces `settings` and marks it initialized (useful in console mode and unit tests). */
    void setSettings(models::metadata::GameSettings newSettings);
    void markSettingsInitialized(bool initialized = true) noexcept {
        settingsInitialized_ = initialized;
    }

    //region gdx::Game / ApplicationListener lifecycle overrides

    void create() override;
    void resume() override;
    void pause() override;
    void resize(int width, int height) override;
    void render() override;
    void dispose() override;

    //endregion

    /**
     * Loads a game, disposing all active screens, initializing ruleset/music resources,
     * displaying a `LoadingScreen` while building the new `WorldScreen`, and presenting
     * either `PlayerReadyScreen` (hotseat) or the new `WorldScreen`.
     *
     * Automatically switches between the daemon thread pool and GL context.
     */
    std::shared_ptr<ui::screens::worldscreen::WorldScreen> loadGame(
        std::shared_ptr<logic::GameInfo> newGameInfo,
        std::shared_ptr<ui::screens::worldscreen::unit::AutoPlay> autoPlay = nullptr,
        bool callFromLoadScreen = false,
        bool skipPlayerReadyScreen = false);

    /** Re-creates the current `worldScreen`, if there is any. */
    void reloadWorldscreen();

    /**
     * Always throws `std::logic_error`: use `pushScreen` or `replaceCurrentScreen` instead.
     * Kept solely to mirror `gdx::Game::setScreen`.
     */
    [[deprecated("Never use this, it's only here because it's part of the gdx.Game interface. "
                 "Use pushScreen or replaceCurrentScreen instead.")]]
    void setScreen(std::shared_ptr<gdx::Screen> screen);

    /** Returns the currently active `BaseScreen`, or `nullptr`. */
    std::shared_ptr<ui::screens::basescreen::BaseScreen> getScreen() const;

    /**
     * Adds a screen to be displayed instead of the current screen, with an option to go back
     * to the previous screen by calling `popScreen`.
     *
     * @param onScreenCreated Optional callback invoked once the new screen is created and pushed.
     * @param getScreen Factory invoked on the GL thread to construct the new screen.
     */
    void pushScreen(
        std::function<void(const std::shared_ptr<ui::screens::basescreen::BaseScreen>&)>
            onScreenCreated,
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen);

    /** Convenience overload mirroring `pushScreen { MyScreen() }` with empty `onScreenCreated`. */
    void pushScreen(
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen);

    /** Typed overload mirroring Kotlin `fun <T : BaseScreen> pushScreen(onScreenCreated, getScreen)`. */
    template <typename OnCreatedFn, typename GetScreenFn,
              typename ScreenT = typename detail::SharedPtrReturn<GetScreenFn>::element_type>
        requires (detail::SharedPtrReturn<GetScreenFn>::is_shared_ptr &&
                  !std::is_same_v<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::derived_from<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::invocable<OnCreatedFn&, const std::shared_ptr<ScreenT>&>)
    void pushScreen(OnCreatedFn&& onScreenCreated, GetScreenFn&& getScreen) {
        auto sharedTyped = std::make_shared<std::shared_ptr<ScreenT>>();
        auto onCreatedCopy =
            std::make_shared<std::decay_t<OnCreatedFn>>(std::forward<OnCreatedFn>(onScreenCreated));
        auto getScreenCopy =
            std::make_shared<std::decay_t<GetScreenFn>>(std::forward<GetScreenFn>(getScreen));
        pushScreen(
            std::function<void(const std::shared_ptr<ui::screens::basescreen::BaseScreen>&)>(
                [sharedTyped, onCreatedCopy](
                    const std::shared_ptr<ui::screens::basescreen::BaseScreen>&) {
                    if (*sharedTyped) {
                        (*onCreatedCopy)(*sharedTyped);
                    }
                }),
            std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()>(
                [sharedTyped, getScreenCopy]()
                    -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                    *sharedTyped = (*getScreenCopy)();
                    return *sharedTyped;
                }));
    }

    /** Typed single-argument overload mirroring Kotlin `fun <T : BaseScreen> pushScreen(getScreen)`. */
    template <typename GetScreenFn,
              typename ScreenT = typename detail::SharedPtrReturn<GetScreenFn>::element_type>
        requires (detail::SharedPtrReturn<GetScreenFn>::is_shared_ptr &&
                  !std::is_same_v<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::derived_from<ScreenT, ui::screens::basescreen::BaseScreen>)
    void pushScreen(GetScreenFn&& getScreen) {
        auto getScreenCopy =
            std::make_shared<std::decay_t<GetScreenFn>>(std::forward<GetScreenFn>(getScreen));
        pushScreen(std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()>(
            [getScreenCopy]() -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                return (*getScreenCopy)();
            }));
    }

    /**
     * Pops the currently displayed screen off the screen stack and shows the previous screen.
     *
     * If there is only one screen left, asks the user to confirm exit (or exits immediately when
     * `silentQuit` is true) and returns `nullptr`.
     * Automatically disposes the popped screen asynchronously on the GL thread.
     */
    std::shared_ptr<ui::screens::basescreen::BaseScreen> popScreen(bool silentQuit = false);

    /** Replaces the current screen with a new one and disposes the old screen on the GL thread. */
    std::shared_ptr<ui::screens::basescreen::BaseScreen> replaceCurrentScreen(
        std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen);

    /** Typed overload mirroring Kotlin `fun <T : BaseScreen> replaceCurrentScreen(getScreen): T`. */
    template <typename GetScreenFn,
              typename ScreenT = typename detail::SharedPtrReturn<GetScreenFn>::element_type>
        requires (detail::SharedPtrReturn<GetScreenFn>::is_shared_ptr &&
                  !std::is_same_v<ScreenT, ui::screens::basescreen::BaseScreen> &&
                  std::derived_from<ScreenT, ui::screens::basescreen::BaseScreen>)
    std::shared_ptr<ScreenT> replaceCurrentScreen(GetScreenFn&& getScreen) {
        std::shared_ptr<ScreenT> typedScreen;
        auto getScreenCopy =
            std::make_shared<std::decay_t<GetScreenFn>>(std::forward<GetScreenFn>(getScreen));
        replaceCurrentScreen(std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()>(
            [&typedScreen, getScreenCopy]()
                -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                typedScreen = (*getScreenCopy)();
                return typedScreen;
            }));
        return typedScreen;
    }

    /**
     * Resets the game to the stored `WorldScreen`, disposes all other screens asynchronously on
     * the GL thread, and restores `translations.translationActiveMods` and `ImageGetter` ruleset.
     */
    std::shared_ptr<ui::screens::worldscreen::WorldScreen> resetToWorldScreen();

    /**
     * Returns all currently existing screens in `screenStack` whose dynamic type equals `typeIndex`.
     * Mirrors `fun getScreensOfType(clazz: KClass<out BaseScreen>): Sequence<BaseScreen>`.
     */
    std::vector<std::shared_ptr<ui::screens::basescreen::BaseScreen>> getScreensOfType(
        std::type_index typeIndex) const;

    /** Typed convenience overload mirroring `getScreensOfType(ScreenT::class)`. */
    template <typename ScreenT>
    std::vector<std::shared_ptr<ui::screens::basescreen::BaseScreen>> getScreensOfType() const {
        return getScreensOfType(std::type_index(typeid(ScreenT)));
    }

    /**
     * Disposes and removes all currently existing screens in `screenStack` whose dynamic type
     * equals `typeIndex`.
     * Mirrors `fun removeScreensOfType(clazz: KClass<out BaseScreen>)`.
     */
    void removeScreensOfType(std::type_index typeIndex);

    /** Typed convenience overload mirroring `removeScreensOfType(ScreenT::class)`. */
    template <typename ScreenT>
    void removeScreensOfType() {
        removeScreensOfType(std::type_index(typeid(ScreenT)));
    }

    /** Returns `worldScreen` if it is currently the active screen, otherwise `nullptr`. */
    std::shared_ptr<ui::screens::worldscreen::WorldScreen> getWorldScreenIfActive() const;

    /**
     * Requests an uncloned autosave of the current game (if any) and pushes a new `MainMenuScreen`.
     */
    void goToMainMenu(
        std::function<void(const std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>&)>
            onScreenCreated = {});

protected:
    /** Flag used during initialization until the end of `create()` / `initialize()`. */
    bool isInitialized() const noexcept { return isInitialized_.load(); }

private:
    void initialize();
    void initializeResources(const logic::GameInfo& newGameInfo);
    void setScreen(std::shared_ptr<ui::screens::basescreen::BaseScreen> newScreen);
    void setAsRootScreen(std::shared_ptr<ui::screens::basescreen::BaseScreen> root);
    utils::Job tryLoadDeepLinkedGame();
    void logRunningThreads() const;

    static void dumpLastError(std::exception_ptr ex);
    static void installCoreRuntimeHooks(UncivGame* instance);

    void disableInputInternal() const;
    void disposeScreen(const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    void resumeScreen(const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    bool isWorldScreenInstance(
        const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    std::shared_ptr<ui::screens::worldscreen::WorldScreen> asWorldScreenInstance(
        const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    bool isGameStartScreenInstance(
        const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    std::string describeScreen(
        const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const;
    std::string describeScreenStack() const;
    gdx::FileHandle resolveLocalFile(const std::string& path) const;

    std::shared_ptr<ui::screens::worldscreen::WorldScreen> worldScreen_;
    std::shared_ptr<ui::screens::basescreen::BaseScreen> currentBaseScreen_;
    std::shared_ptr<gdx::InputProcessor> activeInputProcessor_;
    std::atomic<bool> isInitialized_{false};
    bool settingsInitialized_ = false;

    /** A wrapped `render()` method that routes unhandled exceptions to `CrashScreen`. */
    std::function<void()> wrappedCrashHandlingRender_;

    std::deque<std::shared_ptr<ui::screens::basescreen::BaseScreen>> screenStack_;
};

} // namespace unciv
