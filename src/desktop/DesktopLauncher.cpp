#include "desktop/DesktopLauncher.hpp"

#include "desktop/ConsoleLauncher.hpp"
#include "desktop/CreateGameFromSettings.hpp"
#include "desktop/DesktopDisplay.hpp"
#include "desktop/DesktopFont.hpp"
#include "desktop/DesktopGame.hpp"
#include "desktop/DesktopLogBackend.hpp"
#include "desktop/DesktopSaverLoader.hpp"
#include "desktop/HardenGdxAudio.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/models/ruleset/validation/UniqueAutoUpdater.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/utils/Display.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::app::desktop {

namespace {

std::mutex& launcherHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DesktopLauncher::RuntimeHooks& launcherHooksSlot() {
    static DesktopLauncher::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void DesktopLauncher::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(launcherHooksMutex());
    launcherHooksSlot() = std::move(hooks);
}

DesktopLauncher::RuntimeHooks DesktopLauncher::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(launcherHooksMutex());
    return launcherHooksSlot();
}

void DesktopLauncher::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(launcherHooksMutex());
    launcherHooksSlot() = RuntimeHooks{};
}

void DesktopLauncher::registerCoreRuntimeHooks() {
    logic::GameInfo::registerRuntimeHooks();
    logic::map::MapParameters::registerIntegrationHooks();
    logic::files::UncivFiles::registerRuntimeHooks();
    models::ruleset::validation::RulesetValidator::registerRuntimeHooks();
    ui::screens::basescreen::BaseScreen::registerRuntimeHooks();
}

void DesktopLauncher::main(const std::vector<std::string>& args) {
    const int code = launch(args);
    if (code != 0) {
        std::exit(code);
    }
}

int DesktopLauncher::launch(const std::vector<std::string>& args) {
    registerCoreRuntimeHooks();
    const RuntimeHooks hooks = getRuntimeHooks();

    // Dispatch headless console simulation mode (replaces standalone ConsoleLauncher main).
    for (const std::string& arg : args) {
        if (arg == "--console" || arg == "--simulation") {
            ConsoleLauncher::run(args);
            return 0;
        }
    }

    // Find the "--creategame=" parameter.
    for (const std::string& arg : args) {
        if (gdx::str::startsWith(arg, "--creategame=")) {
            const std::string settingsPath = gdx::str::substringAfter(arg, "=");
            gdx::Gdx::initialize(true);
            UncivGame game(true);
            UncivGame::setCurrent(game);
            UncivGame::current().setSettings(models::metadata::GameSettings());
            models::ruleset::RulesetCache::instance().loadRulesets(true, false);
            (void)CreateGameFromSettings::startGame(settingsPath);
            return 0;
        }
    }

    // The uniques checker requires the file system to be set up before validation.
    if (!args.empty() && args[0] == "mod-ci") {
        gdx::Gdx::initialize(true);
        if (hooks.packImagesPerMod) {
            hooks.packImagesPerMod(".", ".");
        }
        models::ruleset::Ruleset ruleset;
        ruleset.folderLocation = gdx::FileHandle(".");
        const gdx::FileHandle jsonsFolder("jsons");
        if (jsonsFolder.exists()) {
            // Load vanilla ruleset in case the mod requires parts of it.
            models::ruleset::RulesetCache::instance().loadRulesets(true, true);
            // Load the actual ruleset here.
            ruleset.load(jsonsFolder);
        }
        models::ruleset::validation::UniqueAutoUpdater::autoupdateUniques(ruleset);
        const auto validator =
            models::ruleset::validation::RulesetValidator::create(ruleset, true);
        const models::ruleset::validation::RulesetErrorList errors = validator->getErrorList();
        std::cout << errors.getErrorText(true) << "\n";

        const bool hasFatalError = std::any_of(
            errors.begin(),
            errors.end(),
            [](const models::ruleset::validation::RulesetError& err) {
                return err.errorSeverityToReport ==
                       models::ruleset::validation::RulesetErrorSeverity::Error;
            });
        return hasFatalError ? 1 : 0;
    }

    if (!args.empty() && args[0] == "--version") {
        std::cout << UncivGame::version().text << "\n";
        return 0;
    }

#if defined(__APPLE__)
    // Mirrors macOS GLFW async & GraphicsEnvironment pre-initialization before primary monitor query.
    if (hooks.initMacOsGraphicsEnvironment) {
        hooks.initMacOsGraphicsEnvironment();
    }
#endif

    constexpr const char* customDataDirPrefix = "--data-dir=";
    std::optional<std::string> customDataDir;
    for (const std::string& arg : args) {
        if (gdx::str::startsWith(arg, customDataDirPrefix)) {
            customDataDir = gdx::str::removePrefix(arg, customDataDirPrefix);
            break;
        }
    }

    // Setup Desktop logging.
    utils::Log::setBackend(std::make_shared<DesktopLogBackend>());

    // Setup Desktop display.
    utils::Display::setPlatform(std::make_shared<DesktopDisplay>());

    // Setup Desktop font.
    ui::components::fonts::Fonts::setFontImplementation(std::make_shared<DesktopFont>());

    // Setup Desktop saver-loader.
    if (hooks.isLinuxX11SaverLoaderRequired && hooks.isLinuxX11SaverLoaderRequired() &&
        hooks.createLinuxX11SaverLoader) {
        logic::files::UncivFiles::saverLoader = hooks.createLinuxX11SaverLoader();
    } else {
        logic::files::UncivFiles::saverLoader = std::make_shared<DesktopSaverLoader>();
    }
    logic::files::UncivFiles::preferExternalStorage = false;

    const std::string dataDirectory = customDataDir.value_or(".");

    const bool isRunFromJAR = utils::isRunFromJar();
    if (hooks.packImages) {
        hooks.packImages(isRunFromJAR, dataDirectory);
    }

    DesktopApplicationConfig config;
    // Mirrors org.lwjgl.opengl.Display.allowSoftwareOpenGL = true.
    config.allowSoftwareOpenGL = true;
    config.setWindowIcon("ExtraImages/Icons/Unciv32.png", "ExtraImages/Icons/Unciv128.png");
#if defined(__APPLE__)
    updateDockIconForMacOs("ExtraImages/Icons/Unciv128.png");
#endif
    config.setTitle("Unciv");
    config.setHdpiMode(HdpiMode::Logical);
    config.setWindowSizeLimits(
        models::metadata::GameSettings::WindowState::minimumWidth,
        models::metadata::GameSettings::WindowState::minimumHeight,
        -1,
        -1);

    // Gdx not yet configured: query usable bounds for the primary monitor.
    const models::metadata::GameSettings::WindowBounds maximumWindowBounds =
        DesktopScreenMode::getMaximumWindowBounds();

    models::metadata::GameSettings settings =
        logic::files::UncivFiles::getSettingsForPlatformLaunchers(dataDirectory);
    if (settings.isFreshlyCreated) {
        // By default assume Desktops have larger screens.
        settings.screenSize = models::metadata::GameSettings::ScreenSize::Large;
        settings.windowState = models::metadata::GameSettings::WindowState(maximumWindowBounds);

        const std::string settingsFilePath =
            (std::filesystem::path(dataDirectory) / logic::files::SETTINGS_FILE_NAME).string();
        gdx::FileHandle(settingsFilePath)
            .writeString(unciv::json::json().toJson(settings), false, "UTF-8");
    }

    // Ensure initial config dimensions match coerced saved window state (instead of 640x480 default).
    const models::metadata::GameSettings::WindowState coerced =
        settings.windowState.coerceIn(maximumWindowBounds);
    config.setWindowedMode(coerced.width, coerced.height);

    config.setInitialBackgroundColor(ui::screens::basescreen::BaseScreen::clearColor);

    if (!isRunFromJAR) {
        if (hooks.writeUniqueDocs) {
            hooks.writeUniqueDocs();
        }
        if (hooks.writeUiElementDocs) {
            hooks.writeUiElementDocs();
        }
    }

    DesktopGame game(config, customDataDir);
    if (hooks.runApplication) {
        return hooks.runApplication(game, config);
    }

    // HardenGdxAudio runs synchronously until the game exits.
    HardenGdxAudio app(game, config);
    return app.exitCode();
}

void DesktopLauncher::updateDockIconForMacOs(const std::string& fileName) {
    try {
        const gdx::FileHandle iconHandle(fileName);
        if (!iconHandle.exists()) {
            return;
        }
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.updateMacOsDockIcon) {
            hooks.updateMacOsDockIcon(iconHandle.resolvedPath().string());
        }
    } catch (...) {
        // Mirrors upstream catch (_: Throwable) { }.
    }
}

} // namespace unciv::app::desktop

int main(int argc, char* argv[]) {
    std::vector<std::string> args;
    if (argc > 1) {
        args.reserve(static_cast<std::size_t>(argc - 1));
        for (int i = 1; i < argc; ++i) {
            args.emplace_back(argv[i] != nullptr ? argv[i] : "");
        }
    }
    return unciv::app::desktop::DesktopLauncher::launch(args);
}
