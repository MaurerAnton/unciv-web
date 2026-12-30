#include "unciv/UncivGame.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettingsMigrations.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/skins/SkinCache.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/translations/TranslationCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/utils/Display.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <typeinfo>
#include <utility>

namespace unciv {

namespace {

std::mutex& gameHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

UncivGame::RuntimeHooks& gameHooksSlot() {
    static auto* hooks = new UncivGame::RuntimeHooks();
    return *hooks;
}

void appendExceptionTrace(std::ostringstream& oss, const std::exception& ex, int depth) {
    if (depth > 0) {
        oss << "\nCaused by: ";
    }
    oss << typeid(ex).name() << ": " << (ex.what() ? ex.what() : "");
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        appendExceptionTrace(oss, nested, depth + 1);
    } catch (...) {
        oss << "\nCaused by: <non-std::exception throwable>";
    }
}

std::string formatExceptionTrace(std::exception_ptr ex) {
    if (!ex) {
        return "Unknown exception (null exception_ptr)\n";
    }
    std::ostringstream oss;
    try {
        std::rethrow_exception(ex);
    } catch (const std::exception& e) {
        appendExceptionTrace(oss, e, 0);
        oss << '\n';
    } catch (...) {
        oss << "Unknown non-std::exception throwable\n";
    }
    return oss.str();
}

std::string defaultLoadExceptionMessage(std::exception_ptr ex) {
    if (!ex) {
        return "Could not load game!";
    }
    try {
        std::rethrow_exception(ex);
    } catch (const logic::UncivShowableException& showable) {
        return showable.message();
    } catch (const std::exception& e) {
        const std::string detail = e.what() ? std::string(e.what()) : std::string();
        if (!detail.empty()) {
            return "Could not load game!\n" + detail;
        }
        return "Could not load game!";
    } catch (...) {
        return "Could not load game!";
    }
}

models::metadata::GameSettings loadFallbackGeneralSettings(const gdx::FileHandle& settingsFile) {
    if (settingsFile.exists() && !settingsFile.isDirectory()) {
        try {
            const nlohmann::json parsed = gdx::JsonParser::parseFile(settingsFile);
            models::metadata::GameSettings loaded =
                models::metadata::GameSettings::fromJson(parsed);
            if (models::metadata::isMigrationNecessary(loaded)) {
                models::metadata::doMigrations(loaded, parsed);
            }
            return loaded;
        } catch (const std::exception& ex) {
            utils::Log::error("Exception while deserializing GameSettings JSON", ex);
        }
    }
    models::metadata::GameSettings fresh;
    fresh.isFreshlyCreated = true;
    return fresh;
}

std::string formatPointerAddress(const void* ptr) {
    std::ostringstream oss;
    oss << ptr;
    return oss.str();
}

} // namespace

// ============================================================================
// Companion static members and global helpers
// ============================================================================

const logic::Version UncivGame::VERSION("5.0.10", 1295);
UncivGame* UncivGame::Current = nullptr;

const logic::Version& UncivGame::version() {
    static const logic::Version kVersion("5.0.10", 1295);
    return kVersion;
}

UncivGame& UncivGame::current() {
    if (Current == nullptr) {
        throw std::logic_error("UncivGame::Current has not been initialized");
    }
    return *Current;
}

UncivGame* UncivGame::currentOrNull() noexcept {
    return Current;
}

void UncivGame::setCurrent(UncivGame* instance) {
    Current = instance;
    installCoreRuntimeHooks(instance);
}

void UncivGame::setCurrent(UncivGame& instance) {
    setCurrent(&instance);
}

void UncivGame::clearCurrent() {
    Current = nullptr;
    models::translations::Translations::setCurrent(nullptr);
}

bool UncivGame::isCurrentInitialized() noexcept {
    return Current != nullptr;
}

std::shared_ptr<logic::GameInfo> UncivGame::getGameInfoOrNull() {
    return isCurrentInitialized() ? Current->gameInfo : nullptr;
}

bool UncivGame::isCurrentGame(std::string_view gameId) {
    if (!isCurrentInitialized() || Current->gameInfo == nullptr) {
        return false;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.getGameInfoId) {
        return false;
    }
    return hooks.getGameInfoId(*Current->gameInfo) == gameId;
}

bool UncivGame::isDeepLinkedGameLoading() noexcept {
    return isCurrentInitialized() && Current->deepLinkedMultiplayerGame.has_value();
}

std::string UncivGame::getUserAgent(const std::string& fallbackStr) {
    if (isCurrentInitialized()) {
        return "Unciv/" + version().toNiceString() + "-GNU-Terry-Pratchett";
    }
    return "Unciv/" + fallbackStr + "-GNU-Terry-Pratchett";
}

void UncivGame::handleUncaughtThrowable(std::exception_ptr ex) {
    if (!ex) {
        return;
    }
    try {
        std::rethrow_exception(ex);
    } catch (const utils::CancellationException&) {
        // Coroutines use CancellationException for control flow; ignore them.
        return;
    } catch (...) {
        // Proceed with crash logging and CrashScreen handling.
    }

    utils::Log::error("Uncaught throwable", ex);
    dumpLastError(ex);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.platformUncaughtThrowableHandler && hooks.platformUncaughtThrowableHandler(ex)) {
        return;
    }

    gdx::Gdx::app().postRunnable([ex]() {
        // CrashScreen needs to serialize GameInfo to JSON, which can take a while.
        gdx::Gdx::input().setInputProcessor(nullptr);
        if (!isCurrentInitialized()) {
            return;
        }
        UncivGame& game = current();
        game.activeInputProcessor_.reset();
        const RuntimeHooks currentHooks = getRuntimeHooks();
        if (currentHooks.createCrashScreen) {
            if (auto crashScreen = currentHooks.createCrashScreen(ex)) {
                game.setAsRootScreen(std::move(crashScreen));
            }
        }
    });
}

void UncivGame::handleUncaughtThrowable(const std::exception& ex) {
    if (dynamic_cast<const utils::CancellationException*>(&ex) != nullptr) {
        return;
    }
    try {
        throw std::runtime_error(ex.what() ? ex.what() : "");
    } catch (...) {
        handleUncaughtThrowable(std::current_exception());
    }
}

void UncivGame::dumpLastError(std::exception_ptr ex) {
    try {
        const std::string trace = formatExceptionTrace(ex);
        const RuntimeHooks hooks = getRuntimeHooks();

        std::shared_ptr<logic::files::UncivFiles> targetFiles;
        if (isCurrentInitialized() && Current->isFilesInitialized()) {
            targetFiles = Current->files;
        } else if (hooks.createFiles) {
            targetFiles = hooks.createFiles(gdx::Gdx::files(), std::nullopt);
        }

        if (hooks.writeFileText) {
            hooks.writeFileText(targetFiles, "lasterror.txt", trace, false);
            return;
        }

        gdx::FileHandle errorFile;
        if (hooks.getLocalFile && targetFiles) {
            errorFile = hooks.getLocalFile(targetFiles, "lasterror.txt");
        } else if (isCurrentInitialized() && Current->customDataDirectory.has_value()) {
            errorFile = gdx::Gdx::files()
                            .absolute(*Current->customDataDirectory)
                            .child("lasterror.txt");
        } else {
            errorFile = gdx::Gdx::files().local("lasterror.txt");
        }
        errorFile.writeString(trace, false, "UTF-8");
    } catch (const std::exception&) {
        utils::Log::debug("Failed to write exception to lasterror.txt", ex);
    } catch (...) {
        utils::Log::debug("Failed to write exception to lasterror.txt", ex);
    }
}

void UncivGame::installCoreRuntimeHooks(UncivGame* instance) {
    utils::PlatformSpecific::setCurrentProvider([]() -> utils::PlatformSpecific* {
        return UncivGame::currentOrNull();
    });

    utils::Concurrency::setUncaughtThrowableHandler([](std::exception_ptr ex) {
        UncivGame::handleUncaughtThrowable(std::move(ex));
    });

    logic::CompatibilityVersion::setGameVersionProvider([]() -> logic::Version {
        return UncivGame::version();
    });

    logic::UncivKtor::setUserAgentProvider([]() -> std::string {
        return UncivGame::getUserAgent();
    });

    models::translations::Translations::setCurrent(
        instance != nullptr ? &instance->translations : nullptr);

    models::translations::setTranslationsProvider(
        []() -> const models::translations::Translations* {
            return UncivGame::isCurrentInitialized() ? &UncivGame::current().translations : nullptr;
        });

    models::translations::TranslationCache::setTranslationsProvider(
        []() -> const models::translations::Translations* {
            return UncivGame::isCurrentInitialized() ? &UncivGame::current().translations : nullptr;
        });

    models::translations::TranslationCache::setLanguageProvider([]() -> std::string {
        if (UncivGame::isCurrentInitialized()) {
            return UncivGame::current().settings.language;
        }
        return std::string(Constants::english);
    });

    models::translations::TranslationCache::setActiveGameModsProvider(
        []() -> models::translations::TranslationCache::ActiveGameModsSnapshot {
            models::translations::TranslationCache::ActiveGameModsSnapshot snapshot;
            if (!UncivGame::isCurrentInitialized() || UncivGame::current().gameInfo == nullptr) {
                return snapshot;
            }
            const RuntimeHooks hooks = UncivGame::getRuntimeHooks();
            if (!hooks.getGameInfoParameters) {
                return snapshot;
            }
            if (const auto* params = hooks.getGameInfoParameters(*UncivGame::current().gameInfo)) {
                snapshot.hasGameInfo = true;
                snapshot.mods = params->mods;
                snapshot.baseRuleset = params->baseRuleset;
            }
            return snapshot;
        });

    models::metadata::setDefaultLocaleProvider([]() -> models::metadata::Locale {
        if (UncivGame::isCurrentInitialized()) {
            const utils::PlatformLocale platLoc = UncivGame::current().getDefaultLocale();
            const std::string tag = platLoc.toLanguageTag();
            if (!tag.empty()) {
                return models::metadata::Locale::forLanguageTag(tag);
            }
        }
        return models::metadata::Locale::getDefault();
    });

    models::metadata::GameSettings::setHasUserSelectableSizeCallback([](int screenMode) -> bool {
        return utils::Display::hasUserSelectableSize(screenMode);
    });

    models::metadata::GameSettings::setSaveCallback(
        [](const models::metadata::GameSettings& settingsToSave) {
            const RuntimeHooks hooks = UncivGame::getRuntimeHooks();
            if (hooks.saveGeneralSettings) {
                const std::shared_ptr<logic::files::UncivFiles> targetFiles =
                    UncivGame::isCurrentInitialized() ? UncivGame::current().files : nullptr;
                hooks.saveGeneralSettings(targetFiles, settingsToSave);
                return;
            }
            const gdx::FileHandle target =
                UncivGame::isCurrentInitialized()
                    ? UncivGame::current().resolveLocalFile(
                          models::metadata::GameSettings::kSettingsFileName)
                    : gdx::Gdx::files().local(models::metadata::GameSettings::kSettingsFileName);
            target.writeString(
                gdx::JsonParser::prettyPrint(settingsToSave.toJson()), false, "UTF-8");
        });

    models::ruleset::RulesetCache::RuntimeHooks rulesetHooks =
        models::ruleset::RulesetCache::getRuntimeHooks();
    if (!rulesetHooks.getModsFolder) {
        rulesetHooks.getModsFolder = []() -> gdx::FileHandle {
            if (UncivGame::isCurrentInitialized()) {
                return UncivGame::current().resolveLocalFile("mods");
            }
            return gdx::Gdx::files().local("mods");
        };
        models::ruleset::RulesetCache::setRuntimeHooks(std::move(rulesetHooks));
    }
}

void UncivGame::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gameHooksMutex());
    gameHooksSlot() = std::move(hooks);
}

UncivGame::RuntimeHooks UncivGame::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameHooksMutex());
    return gameHooksSlot();
}

void UncivGame::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameHooksMutex());
    gameHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Construction, destruction & basic properties
// ============================================================================

UncivGame::UncivGame(bool consoleMode) : isConsoleMode(consoleMode) {
    // Store the wrapped render lambda once so the hot render loop avoids reallocations.
    wrappedCrashHandlingRender_ = [this]() {
        try {
            gdx::Game::render();
        } catch (...) {
            UncivGame::handleUncaughtThrowable(std::current_exception());
        }
    };
}

UncivGame::~UncivGame() {
    if (Current == this) {
        clearCurrent();
    }
}

void UncivGame::setSettings(models::metadata::GameSettings newSettings) {
    settings = std::move(newSettings);
    settingsInitialized_ = true;
}

std::optional<int> UncivGame::getGcCount() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGcCount) {
        return hooks.getGcCount();
    }
    return std::nullopt;
}

// ============================================================================
// Lifecycle: create, initialize, resume, pause, resize, render, dispose
// ============================================================================

void UncivGame::create() {
    isInitialized_.store(false); // Could be called on reload; always reset to false.
    utils::Concurrency::setGLThreadId(std::this_thread::get_id());

    gdx::Gdx::input().setCatchKey(gdx::Input::Keys::BACK, true);
    if (gdx::Gdx::app().getType() != gdx::ApplicationType::Desktop) {
        utils::DebugUtils::VISIBLE_MAP = false;
    }

    setCurrent(this);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createFiles) {
        files = hooks.createFiles(gdx::Gdx::files(), customDataDirectory);
    }

    utils::Concurrency::run([this]() {
        // Delete temporary files created when downloading mods.
        const gdx::FileHandle modsDir = resolveLocalFile("mods");
        for (const gdx::FileHandle& file : modsDir.list()) {
            if (!file.isDirectory() && gdx::str::startsWith(file.name(), "temp-")) {
                file.deleteFile();
            }
        }
    });

    // Defer heavy GL/JSON loading so the first frame renders quickly and avoids Android ANRs.
    if (hooks.loadGeneralSettings) {
        settings = hooks.loadGeneralSettings(files);
    } else {
        settings = loadFallbackGeneralSettings(
            resolveLocalFile(models::metadata::GameSettings::kSettingsFileName));
    }
    settingsInitialized_ = true;

    utils::Display::setScreenMode(settings.screenMode, settings);

    if (hooks.recreateBaseScreenBatch) {
        hooks.recreateBaseScreenBatch(); // Old batch belonged to a lost GL context.
    }

    if (hooks.createGameStartScreen) {
        if (auto startScreen = hooks.createGameStartScreen()) {
            setAsRootScreen(std::move(startScreen)); // Not dependent on any atlas or skin.
        }
    }

    // Avoid ANRs until the main menu finishes loading.
    disableInputInternal();

    gdx::Gdx::graphics().setContinuousRendering(settings.continuousRendering);

    if (hooks.createMusicController) {
        musicController = hooks.createMusicController();
    }
    installAudioHooks();

    if (hooks.createMultiplayer) {
        onlineMultiplayer = hooks.createMultiplayer();
    }

    if (supportsOnlineMultiplayer()) {
        utils::Concurrency::run([this]() {
            // Check whether the multiplayer server is reachable in case its feature set changed.
            try {
                const RuntimeHooks currentHooks = getRuntimeHooks();
                if (currentHooks.checkMultiplayerServerStatus && onlineMultiplayer) {
                    currentHooks.checkMultiplayerServerStatus(*onlineMultiplayer);
                }
            } catch (const std::exception& ex) {
                utils::debug(
                    std::string("Couldn't connect to server: ") + (ex.what() ? ex.what() : ""));
            }
        });
    }

    // Post a runnable that posts initialize() so the first frame renders before heavy loading.
    utils::Concurrency::runOnGLThread([this]() {
        utils::Concurrency::runOnGLThread([this]() {
            initialize();
        });
    });
}

void UncivGame::initialize() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.resetFontRulesetIcons) {
        hooks.resetFontRulesetIcons(); // Recreate GL resources.
    }
    if (hooks.resetImageGetterAtlases) {
        hooks.resetImageGetterAtlases();
    }
    if (hooks.reloadImageGetterImages) {
        hooks.reloadImageGetterImages(); // Must come after settings due to default visual mods.
    }

    utils::Concurrency::run(
        std::optional<std::string_view>("LoadJSON"),
        [this](utils::CoroutineScope& scope) {
            models::ruleset::RulesetCache::instance().loadRulesets();

            utils::Concurrency::parallelize({
                [this]() { translations.tryReadTranslationForCurrentLanguage(); },
                [this]() { translations.loadPercentageCompleteOfLanguages(); },
                []() { models::tilesets::TileSetCache::instance().loadTileSetConfigs(); },
                []() { models::skins::SkinCache::instance().loadSkinConfigs(); }
            });

            std::shared_ptr<models::ruleset::Ruleset> vanillaRuleset;
            const std::string& vanillaName =
                models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla);
            if (models::ruleset::RulesetCache::instance().containsKey(vanillaName)) {
                vanillaRuleset = std::make_shared<models::ruleset::Ruleset>(
                    models::ruleset::RulesetCache::instance().getVanillaRuleset());
            }

            if (settings.multiplayer.getUserId().empty()) {
                // Assign a permanent unique user ID on first launch.
                settings.multiplayer.setUserId(gdx::generateUUID());
                settings.save();
            }

            // Finish GL-dependent UI initialization on the main GL thread.
            utils::launchOnGLThread(scope, [this, vanillaRuleset]() {
                const RuntimeHooks currentHooks = getRuntimeHooks();

                if (currentHooks.setBaseScreenSkin) {
                    currentHooks.setBaseScreenSkin();
                }

                if (musicController && currentHooks.chooseMusicTrack) {
                    currentHooks.chooseMusicTrack(
                        *musicController, {"Menu", "Ambient"}, {"SuffixMustMatch"});
                }

                if (vanillaRuleset && currentHooks.setImageGetterRuleset) {
                    // Allow entering the map editor without loading a game first.
                    currentHooks.setImageGetterRuleset(vanillaRuleset);
                }

                if (settings.isFreshlyCreated) {
                    if (currentHooks.createLanguagePickerScreen) {
                        if (auto screen = currentHooks.createLanguagePickerScreen()) {
                            setAsRootScreen(std::move(screen));
                        }
                    }
                } else if (!deepLinkedMultiplayerGame.has_value()) {
                    if (currentHooks.createMainMenuScreen) {
                        if (auto screen = currentHooks.createMainMenuScreen()) {
                            setAsRootScreen(std::move(screen));
                        }
                    }
                } else {
                    tryLoadDeepLinkedGame();
                }

                isInitialized_.store(true);
            });
        });
}

void UncivGame::resume() {
    gdx::Game::resume();
    if (!isInitialized_.load()) {
        return; // Initialization from create() is still in flight.
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (musicController && hooks.resumeMusicFromShutdown) {
        hooks.resumeMusicFromShutdown(*musicController);
    }

    // Re-check deep links on resume when the app was already running.
    tryLoadDeepLinkedGame();
}

void UncivGame::pause() {
    const RuntimeHooks hooks = getRuntimeHooks();
    // Pause music ASAP before the OS forcibly interrupts playback so track state is preserved.
    if (musicController && hooks.pauseMusic) {
        hooks.pauseMusic(*musicController);
    }

    const std::shared_ptr<logic::GameInfo> curGameInfo = gameInfo;
    // No one else mutates gameInfo while pausing, so autosave without cloning.
    if (curGameInfo != nullptr && files != nullptr && hooks.requestAutoSaveUnCloned) {
        hooks.requestAutoSaveUnCloned(*files, *curGameInfo);
    }

    if (hooks.endTimersTiming) {
        hooks.endTimersTiming();
    }

    gdx::Game::pause();
}

void UncivGame::resize(int width, int height) {
    if (screen_) {
        screen_->resize(width, height);
        return;
    }
    if (currentBaseScreen_) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.resizeBaseScreen) {
            hooks.resizeBaseScreen(*currentBaseScreen_, width, height);
        }
    }
}

void UncivGame::render() {
    if (wrappedCrashHandlingRender_) {
        wrappedCrashHandlingRender_();
    }
}

void UncivGame::dispose() {
    // Disallow input events during shutdown to prevent ANRs.
    gdx::Gdx::input().setInputProcessor(nullptr);
    activeInputProcessor_.reset();

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.clearSoundPlayerCache) {
        hooks.clearSoundPlayerCache();
    }

    if (musicController && hooks.gracefulShutdownMusic) {
        hooks.gracefulShutdownMusic(*musicController); // Allow fade-out.
    }

    // Stop the in-game multiplayer updater so multiple updaters are never active.
    if (onlineMultiplayer && hooks.cancelMultiplayerGameUpdater) {
        hooks.cancelMultiplayerGameUpdater(*onlineMultiplayer);
    }

    // Persist any desktop window resize performed since settings were last saved.
    if (settingsInitialized_) {
        const auto savedWindowState = settings.windowState;
        settings.refreshWindowSize();
        if (settings.windowState != savedWindowState) {
            settings.save();
        }
    }

    // Desktop has no ANR constraint, so wait for any in-flight autosave to complete.
    if (gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop && files &&
        hooks.getAutoSaveJob) {
        const utils::Job autoSaveJob = hooks.getAutoSaveJob(*files);
        if (autoSaveJob.isValid() && autoSaveJob.isActive()) {
            utils::Concurrency::runBlocking([autoSaveJob]() {
                autoSaveJob.join();
            });
        }
    }

    utils::Concurrency::stopThreadPools(); // Stops new tasks, not currently running ones.
    logRunningThreads();

    // Do not call std::exit(0) here so Gdx/platform cleanup runs cleanly.
}

void UncivGame::logRunningThreads() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (!hooks.enumerateRunningThreadNames) {
        return;
    }
    const std::string selfName = utils::currentThreadName();
    for (const std::string& threadName : hooks.enumerateRunningThreadNames()) {
        if (threadName != selfName && threadName != "DestroyJavaVM") {
            utils::debug("Thread %s still running in UncivGame.dispose().", threadName);
        }
    }
}

// ============================================================================
// Game loading & resource initialization
// ============================================================================

std::shared_ptr<ui::screens::worldscreen::WorldScreen> UncivGame::loadGame(
    std::shared_ptr<logic::GameInfo> newGameInfo,
    std::shared_ptr<ui::screens::worldscreen::unit::AutoPlay> autoPlay,
    bool callFromLoadScreen,
    bool skipPlayerReadyScreen) {
    if (!newGameInfo) {
        throw std::invalid_argument("UncivGame::loadGame requires a non-null GameInfo");
    }

    return utils::withThreadPoolContext([this,
                                         newGameInfo = std::move(newGameInfo),
                                         autoPlay = std::move(autoPlay),
                                         callFromLoadScreen,
                                         skipPlayerReadyScreen]() mutable
                                            -> std::shared_ptr<ui::screens::worldscreen::WorldScreen> {
        const RuntimeHooks hooks = getRuntimeHooks();

        const models::metadata::GameParameters* newParams =
            hooks.getGameInfoParameters ? hooks.getGameInfoParameters(*newGameInfo) : nullptr;

        if (newParams != nullptr && newParams->isOnlineMultiplayer &&
            !supportsOnlineMultiplayer()) {
            throw logic::UncivShowableException(
                "Online multiplayer is unavailable in this browser preview.");
        }

        const std::shared_ptr<logic::GameInfo> prevGameInfo = gameInfo;
        gameInfo = newGameInfo;

        if (newParams != nullptr && newParams->isOnlineMultiplayer &&
            !newParams->anyoneCanSpectate && hooks.hasPlayerWithId &&
            !hooks.hasPlayerWithId(*gameInfo, settings.multiplayer.getUserId())) {
            throw logic::UncivShowableException("You are not allowed to spectate!");
        }

        initializeResources(*newGameInfo);

        const std::shared_ptr<logic::civilization::Civilization> viewingCiv =
            hooks.getPlayerToViewAs ? hooks.getPlayerToViewAs(*newGameInfo) : nullptr;

        const bool isLoadingSameGame =
            worldScreen_ != nullptr && prevGameInfo != nullptr && hooks.getGameInfoId &&
            hooks.getGameInfoId(*prevGameInfo) == hooks.getGameInfoId(*newGameInfo);

        // Do not restore when the viewing player changes (hotseat); the old selection
        // would point at the previous player's civilization.
        const bool isSameViewingCiv =
            isLoadingSameGame && viewingCiv != nullptr && hooks.getWorldScreenViewingCivId &&
            hooks.getCivId &&
            hooks.getWorldScreenViewingCivId(*worldScreen_) == hooks.getCivId(*viewingCiv);

        const std::shared_ptr<void> worldScreenRestoreState =
            (!callFromLoadScreen && isSameViewingCiv && hooks.getWorldScreenRestoreState)
                ? hooks.getWorldScreenRestoreState(*worldScreen_)
                : nullptr;

        std::shared_ptr<ui::screens::worldscreen::unit::AutoPlay> resolvedAutoPlay = autoPlay;
        if (!resolvedAutoPlay && hooks.createAutoPlay) {
            resolvedAutoPlay = hooks.createAutoPlay(settings.autoPlay);
        }

        std::shared_ptr<ui::screens::basescreen::BaseScreen> loadingScreen;

        utils::withGLContext([this, &hooks, &loadingScreen]() {
            // Kept separate from the GL block below so the LoadingScreen actually paints
            // instead of freezing the UI for the entire WorldScreen construction duration.
            if (hooks.createLoadingScreen) {
                loadingScreen = hooks.createLoadingScreen(getScreen());
                if (loadingScreen) {
                    setScreen(loadingScreen);
                }
            }
            // setScreen just installed an input processor; clear it to avoid ANRs while loading.
            gdx::Gdx::input().setInputProcessor(nullptr);
            activeInputProcessor_.reset();
        });

        return utils::withGLContext([this,
                                     &hooks,
                                     &newGameInfo,
                                     &resolvedAutoPlay,
                                     &viewingCiv,
                                     &worldScreenRestoreState,
                                     &loadingScreen,
                                     newParams,
                                     skipPlayerReadyScreen]()
                                        -> std::shared_ptr<ui::screens::worldscreen::WorldScreen> {
            for (const auto& screen : screenStack_) {
                disposeScreen(screen);
            }
            screenStack_.clear();

            // Release the old WorldScreen first so memory can be reclaimed before creating the new one.
            worldScreen_.reset();

            std::shared_ptr<ui::screens::worldscreen::WorldScreen> newWorldScreen;
            if (hooks.createWorldScreen) {
                newWorldScreen = hooks.createWorldScreen(
                    newGameInfo, resolvedAutoPlay, viewingCiv, worldScreenRestoreState);
            }
            worldScreen_ = newWorldScreen;

            const int humanPlayers =
                hooks.countHumanPlayers ? hooks.countHumanPlayers(*newGameInfo) : 0;
            const bool moreThanOnePlayer = humanPlayers > 1;
            const bool isSingleplayer = !(newParams != nullptr && newParams->isOnlineMultiplayer);

            std::shared_ptr<ui::screens::basescreen::BaseScreen> screenToShow;
            if (moreThanOnePlayer && isSingleplayer && !skipPlayerReadyScreen &&
                newWorldScreen && hooks.createPlayerReadyScreen) {
                screenToShow = hooks.createPlayerReadyScreen(newWorldScreen);
            } else if (newWorldScreen && hooks.worldScreenToBaseScreen) {
                screenToShow = hooks.worldScreenToBaseScreen(newWorldScreen);
            }

            if (screenToShow) {
                screenStack_.push_back(screenToShow);
                setScreen(screenToShow); // Input processor is re-enabled here.
            }

            if (loadingScreen) {
                disposeScreen(loadingScreen);
            }

            return newWorldScreen;
        });
    });
}

void UncivGame::initializeResources(const logic::GameInfo& newGameInfo) {
    const RuntimeHooks hooks = getRuntimeHooks();
    utils::withGLContext([&hooks, &newGameInfo]() {
        if (hooks.getGameInfoRuleset && hooks.setImageGetterNewRuleset) {
            if (const auto* ruleset = hooks.getGameInfoRuleset(newGameInfo)) {
                hooks.setImageGetterNewRuleset(*ruleset, true);
            }
        }
    });

    if (musicController && hooks.setMusicModList && hooks.getGameInfoParameters) {
        if (const auto* params = hooks.getGameInfoParameters(newGameInfo)) {
            const gdx::OrderedSet<std::string> fullModList = params->getModsAndBaseRuleset();
            hooks.setMusicModList(*musicController, fullModList);
        }
    }
}

void UncivGame::reloadWorldscreen() {
    const std::shared_ptr<ui::screens::worldscreen::WorldScreen> curWorldScreen = worldScreen_;
    const std::shared_ptr<logic::GameInfo> curGameInfo = gameInfo;
    if (!curWorldScreen || !curGameInfo) {
        return;
    }

    loadGame(curGameInfo, nullptr, false, true);
}

// ============================================================================
// Screen stack management
// ============================================================================

void UncivGame::setScreen(std::shared_ptr<gdx::Screen> screen) {
    (void)screen;
    throw std::logic_error("Use pushScreen or replaceCurrentScreen instead");
}

std::shared_ptr<ui::screens::basescreen::BaseScreen> UncivGame::getScreen() const {
    if (currentBaseScreen_) {
        return currentBaseScreen_;
    }
    const std::shared_ptr<gdx::Screen> base = gdx::Game::getScreen();
    if (!base) {
        return nullptr;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.gdxScreenToBaseScreen) {
        return hooks.gdxScreenToBaseScreen(base);
    }
    return nullptr;
}

void UncivGame::setScreen(std::shared_ptr<ui::screens::basescreen::BaseScreen> newScreen) {
    utils::debug(
        "Setting new screen: %s, screenStack: %s", describeScreen(newScreen), describeScreenStack());

    const RuntimeHooks hooks = getRuntimeHooks();
    if (newScreen) {
        if (hooks.onScreenChangedInputProcessor) {
            activeInputProcessor_ = hooks.onScreenChangedInputProcessor(newScreen);
            gdx::Gdx::input().setInputProcessor(activeInputProcessor_.get());
        } else {
            gdx::Stage* stage = hooks.getScreenStage ? hooks.getScreenStage(*newScreen) : nullptr;
            activeInputProcessor_ = screenreader::ScreenReaderController::onScreenChanged(
                stage, describeScreen(newScreen));
            gdx::Gdx::input().setInputProcessor(activeInputProcessor_.get());
        }
    } else {
        activeInputProcessor_.reset();
        gdx::Gdx::input().setInputProcessor(nullptr);
    }

    currentBaseScreen_ = newScreen;

    // gdx::Game::setScreen may invoke show() which can push a picker screen, so inputProcessor
    // must be configured beforehand.
    if (newScreen && hooks.baseScreenToGdxScreen) {
        gdx::Game::setScreen(hooks.baseScreenToGdxScreen(newScreen));
    } else if (!newScreen) {
        gdx::Game::setScreen(nullptr);
    }

    if (const auto ws = asWorldScreenInstance(newScreen)) {
        if (hooks.setWorldScreenShouldUpdate) {
            hooks.setWorldScreenShouldUpdate(*ws, true);
        }
    }

    gdx::Gdx::graphics().requestRendering();
}

void UncivGame::setAsRootScreen(std::shared_ptr<ui::screens::basescreen::BaseScreen> root) {
    for (const auto& screen : screenStack_) {
        disposeScreen(screen);
    }
    screenStack_.clear();
    if (root) {
        screenStack_.push_back(root);
    }
    setScreen(std::move(root));
}

void UncivGame::pushScreen(
    std::function<void(const std::shared_ptr<ui::screens::basescreen::BaseScreen>&)>
        onScreenCreated,
    std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen) {
    disableInputInternal();
    // Return immediately so the current input event never times out (ANR prevention).
    // Screen creation and pushing still execute on the GL thread.
    utils::Concurrency::runOnGLThread(
        [this, onScreenCreated = std::move(onScreenCreated), getScreen = std::move(getScreen)]() {
            if (!getScreen) {
                return;
            }
            std::shared_ptr<ui::screens::basescreen::BaseScreen> newScreen = getScreen();
            if (!newScreen) {
                return;
            }
            screenStack_.push_back(newScreen);
            setScreen(newScreen);
            if (onScreenCreated) {
                onScreenCreated(newScreen);
            }
        });
}

void UncivGame::pushScreen(
    std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen) {
    pushScreen({}, std::move(getScreen));
}

std::shared_ptr<ui::screens::basescreen::BaseScreen> UncivGame::popScreen(bool silentQuit) {
    if (screenStack_.empty()) {
        if (silentQuit) {
            gdx::Gdx::app().exit();
        }
        return nullptr;
    }

    if (screenStack_.size() == 1) {
        if (silentQuit) {
            gdx::Gdx::app().exit();
            return nullptr;
        }

        const RuntimeHooks hooks = getRuntimeHooks();
        if (musicController && hooks.pauseMusic) {
            hooks.pauseMusic(*musicController);
        }
        if (worldScreen_ && hooks.stopWorldScreenAutoPlay) {
            hooks.stopWorldScreenAutoPlay(*worldScreen_);
        }

        if (hooks.showExitConfirmPopup) {
            hooks.showExitConfirmPopup(
                screenStack_.back(),
                "Do you want to exit the game?",
                "Exit",
                [this]() {
                    const RuntimeHooks currentHooks = getRuntimeHooks();
                    if (musicController && currentHooks.resumeMusicFromShutdown) {
                        currentHooks.resumeMusicFromShutdown(*musicController);
                    }
                },
                []() { gdx::Gdx::app().exit(); },
                true);
        }
        return nullptr;
    }

    const std::shared_ptr<ui::screens::basescreen::BaseScreen> oldScreen = screenStack_.back();
    screenStack_.pop_back();
    const std::shared_ptr<ui::screens::basescreen::BaseScreen> newScreen = screenStack_.back();

    setScreen(newScreen);
    resumeScreen(newScreen);

    // Defer disposing the old screen's stage onto the next GL runnable so in-flight
    // input/touch dispatch on the old stage finishes safely without use-after-dispose.
    utils::Concurrency::runOnGLThread([this, oldScreen]() {
        disposeScreen(oldScreen);
    });

    return newScreen;
}

std::shared_ptr<ui::screens::basescreen::BaseScreen> UncivGame::replaceCurrentScreen(
    std::function<std::shared_ptr<ui::screens::basescreen::BaseScreen>()> getScreen) {
    disableInputInternal();
    std::shared_ptr<ui::screens::basescreen::BaseScreen> newScreen =
        getScreen ? getScreen() : nullptr;

    std::shared_ptr<ui::screens::basescreen::BaseScreen> oldScreen;
    if (!screenStack_.empty()) {
        oldScreen = screenStack_.back();
        screenStack_.pop_back();
    }

    if (newScreen) {
        screenStack_.push_back(newScreen);
        setScreen(newScreen);
    } else {
        setScreen(std::shared_ptr<ui::screens::basescreen::BaseScreen>{});
    }

    if (oldScreen) {
        utils::Concurrency::runOnGLThread([this, oldScreen]() {
            disposeScreen(oldScreen);
        });
    }

    return newScreen;
}

std::shared_ptr<ui::screens::worldscreen::WorldScreen> UncivGame::resetToWorldScreen() {
    std::vector<std::shared_ptr<ui::screens::basescreen::BaseScreen>> screensToDispose;
    for (const auto& screen : screenStack_) {
        if (!isWorldScreenInstance(screen)) {
            screensToDispose.push_back(screen);
        }
    }

    utils::Concurrency::runOnGLThread([this, screensToDispose = std::move(screensToDispose)]() {
        for (const auto& screen : screensToDispose) {
            disposeScreen(screen);
        }
    });

    std::erase_if(screenStack_, [this](const auto& screen) {
        return !isWorldScreenInstance(screen);
    });

    if (screenStack_.empty()) {
        throw std::logic_error("No WorldScreen found in UncivGame::screenStack");
    }

    const std::shared_ptr<ui::screens::basescreen::BaseScreen> lastScreen = screenStack_.back();
    const std::shared_ptr<ui::screens::worldscreen::WorldScreen> targetWorldScreen =
        asWorldScreenInstance(lastScreen);
    if (!targetWorldScreen) {
        throw std::logic_error("Top of UncivGame::screenStack is not a WorldScreen");
    }

    // Re-initialize translations and images that may have changed while browsing NewGameScreen.
    const RuntimeHooks hooks = getRuntimeHooks();
    std::shared_ptr<logic::GameInfo> wsGameInfo =
        hooks.getWorldScreenGameInfo ? hooks.getWorldScreenGameInfo(*targetWorldScreen) : gameInfo;
    if (wsGameInfo && hooks.getGameInfoRuleset) {
        if (const auto* ruleset = hooks.getGameInfoRuleset(*wsGameInfo)) {
            translations.translationActiveMods = ruleset->mods;
            if (hooks.setImageGetterNewRuleset) {
                hooks.setImageGetterNewRuleset(*ruleset, true);
            }
        }
    }

    setScreen(lastScreen);
    return targetWorldScreen;
}

std::vector<std::shared_ptr<ui::screens::basescreen::BaseScreen>> UncivGame::getScreensOfType(
    std::type_index typeIndex) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    std::vector<std::shared_ptr<ui::screens::basescreen::BaseScreen>> matching;

    for (const auto& screen : screenStack_) {
        if (!screen) {
            continue;
        }
        if (hooks.getScreenTypeIndex) {
            if (hooks.getScreenTypeIndex(*screen) == typeIndex) {
                matching.push_back(screen);
            }
        } else if (hooks.baseScreenToGdxScreen) {
            if (const auto gdxScreen = hooks.baseScreenToGdxScreen(screen)) {
                const gdx::Screen& ref = *gdxScreen;
                if (std::type_index(typeid(ref)) == typeIndex) {
                    matching.push_back(screen);
                }
            }
        }
    }

    return matching;
}

void UncivGame::removeScreensOfType(std::type_index typeIndex) {
    const auto toRemove = getScreensOfType(typeIndex);
    for (const auto& screen : toRemove) {
        disposeScreen(screen);
    }
    std::erase_if(screenStack_, [&toRemove](const auto& screen) {
        return std::find(toRemove.begin(), toRemove.end(), screen) != toRemove.end();
    });
}

utils::Job UncivGame::tryLoadDeepLinkedGame() {
    return utils::Concurrency::run(
        std::optional<std::string_view>("LoadDeepLinkedGame"),
        [this](utils::CoroutineScope& scope) {
            if (!deepLinkedMultiplayerGame.has_value()) {
                return;
            }
            const std::string targetGameId = *deepLinkedMultiplayerGame;

            struct ClearDeepLinkGuard {
                UncivGame* self;
                ~ClearDeepLinkGuard() { self->deepLinkedMultiplayerGame.reset(); }
            } guard{this};

            utils::launchOnGLThread(scope, [this]() {
                if (screenStack_.empty() || !isGameStartScreenInstance(screenStack_.front())) {
                    const RuntimeHooks hooks = getRuntimeHooks();
                    if (hooks.createLoadingScreen) {
                        if (auto loadingScreen = hooks.createLoadingScreen(getScreen())) {
                            setAsRootScreen(std::move(loadingScreen));
                        }
                    }
                }
            });

            try {
                const RuntimeHooks hooks = getRuntimeHooks();
                if (onlineMultiplayer && hooks.downloadMultiplayerGame) {
                    hooks.downloadMultiplayerGame(*onlineMultiplayer, targetGameId);
                }
            } catch (const std::exception&) {
                const std::exception_ptr captured = std::current_exception();
                utils::launchOnGLThread(scope, [this, captured]() {
                    const RuntimeHooks hooks = getRuntimeHooks();
                    const auto mainMenu = replaceCurrentScreen(
                        [&hooks]() -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                            return hooks.createMainMenuScreen ? hooks.createMainMenuScreen()
                                                              : nullptr;
                        });
                    const std::string message =
                        hooks.getLoadExceptionMessage ? hooks.getLoadExceptionMessage(captured)
                                                      : defaultLoadExceptionMessage(captured);
                    if (mainMenu && hooks.showMessagePopup) {
                        hooks.showMessagePopup(mainMenu, message);
                    }
                });
            }
        });
}

std::shared_ptr<ui::screens::worldscreen::WorldScreen> UncivGame::getWorldScreenIfActive() const {
    if (!worldScreen_) {
        return nullptr;
    }
    const auto activeScreen = getScreen();
    if (!activeScreen) {
        return nullptr;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.worldScreenToBaseScreen) {
        const auto wsAsBase = hooks.worldScreenToBaseScreen(worldScreen_);
        return wsAsBase.get() == activeScreen.get() ? worldScreen_ : nullptr;
    }
    if (hooks.asWorldScreen) {
        const auto activeAsWs = hooks.asWorldScreen(activeScreen);
        return activeAsWs.get() == worldScreen_.get() ? worldScreen_ : nullptr;
    }
    return static_cast<const void*>(activeScreen.get()) ==
                   static_cast<const void*>(worldScreen_.get())
               ? worldScreen_
               : nullptr;
}

void UncivGame::goToMainMenu(
    std::function<void(const std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>&)>
        onScreenCreated) {
    const RuntimeHooks hooks = getRuntimeHooks();
    const std::shared_ptr<logic::GameInfo> curGameInfo = gameInfo;
    if (curGameInfo != nullptr && files != nullptr && hooks.requestAutoSaveUnCloned) {
        // Safe to save gameInfo directly because the user cannot modify it on MainMenuScreen.
        hooks.requestAutoSaveUnCloned(*files, *curGameInfo);
    }

    auto typedHolder =
        std::make_shared<std::shared_ptr<ui::screens::mainmenuscreen::MainMenuScreen>>();

    pushScreen(
        [typedHolder, onScreenCreated = std::move(onScreenCreated)](
            const std::shared_ptr<ui::screens::basescreen::BaseScreen>& createdScreen) {
            if (!onScreenCreated) {
                return;
            }
            if (*typedHolder) {
                onScreenCreated(*typedHolder);
                return;
            }
            const RuntimeHooks currentHooks = getRuntimeHooks();
            if (currentHooks.asMainMenuScreen && createdScreen) {
                if (auto mainMenu = currentHooks.asMainMenuScreen(createdScreen)) {
                    onScreenCreated(mainMenu);
                }
            }
        },
        [typedHolder]() -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
            const RuntimeHooks currentHooks = getRuntimeHooks();
            if (currentHooks.createMainMenuScreenTyped && currentHooks.mainMenuScreenToBaseScreen) {
                *typedHolder = currentHooks.createMainMenuScreenTyped();
                return *typedHolder ? currentHooks.mainMenuScreenToBaseScreen(*typedHolder)
                                    : nullptr;
            }
            if (currentHooks.createMainMenuScreen) {
                return currentHooks.createMainMenuScreen();
            }
            return nullptr;
        });
}

// ============================================================================
// Private screen and file helpers
// ============================================================================

void UncivGame::disableInputInternal() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.disableInput) {
        hooks.disableInput();
    } else {
        gdx::Gdx::input().setInputProcessor(nullptr);
    }
}

void UncivGame::disposeScreen(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.disposeBaseScreen) {
        hooks.disposeBaseScreen(*screen);
    } else if (hooks.baseScreenToGdxScreen) {
        if (auto gdxScreen = hooks.baseScreenToGdxScreen(screen)) {
            gdxScreen->dispose();
        }
    }
}

void UncivGame::resumeScreen(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.resumeBaseScreen) {
        hooks.resumeBaseScreen(*screen);
    } else if (hooks.baseScreenToGdxScreen) {
        if (auto gdxScreen = hooks.baseScreenToGdxScreen(screen)) {
            gdxScreen->resume();
        }
    }
}

bool UncivGame::isWorldScreenInstance(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return false;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.asWorldScreen) {
        return hooks.asWorldScreen(screen) != nullptr;
    }
    if (worldScreen_) {
        if (hooks.worldScreenToBaseScreen) {
            return hooks.worldScreenToBaseScreen(worldScreen_).get() == screen.get();
        }
        return static_cast<const void*>(screen.get()) ==
               static_cast<const void*>(worldScreen_.get());
    }
    return false;
}

std::shared_ptr<ui::screens::worldscreen::WorldScreen> UncivGame::asWorldScreenInstance(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return nullptr;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.asWorldScreen) {
        return hooks.asWorldScreen(screen);
    }
    if (worldScreen_) {
        if (hooks.worldScreenToBaseScreen) {
            return hooks.worldScreenToBaseScreen(worldScreen_).get() == screen.get() ? worldScreen_
                                                                                     : nullptr;
        }
        if (static_cast<const void*>(screen.get()) ==
            static_cast<const void*>(worldScreen_.get())) {
            return worldScreen_;
        }
    }
    return nullptr;
}

bool UncivGame::isGameStartScreenInstance(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return false;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.isGameStartScreen) {
        return hooks.isGameStartScreen(*screen);
    }
    return false;
}

std::string UncivGame::describeScreen(
    const std::shared_ptr<ui::screens::basescreen::BaseScreen>& screen) const {
    if (!screen) {
        return "null";
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.describeBaseScreen) {
        return hooks.describeBaseScreen(*screen);
    }
    if (hooks.baseScreenToGdxScreen) {
        if (const auto gdxScreen = hooks.baseScreenToGdxScreen(screen)) {
            const gdx::Screen& ref = *gdxScreen;
            return typeid(ref).name();
        }
    }
    return "BaseScreen@" + formatPointerAddress(screen.get());
}

std::string UncivGame::describeScreenStack() const {
    std::string out = "[";
    for (std::size_t i = 0; i < screenStack_.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += describeScreen(screenStack_[i]);
    }
    out += "]";
    return out;
}

gdx::FileHandle UncivGame::resolveLocalFile(const std::string& path) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getLocalFile && files) {
        return hooks.getLocalFile(files, path);
    }
    if (customDataDirectory.has_value()) {
        return gdx::Gdx::files().absolute(*customDataDirectory).child(path);
    }
    return gdx::Gdx::files().local(path);
}

} // namespace unciv
