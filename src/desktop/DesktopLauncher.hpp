#pragma once

#include "desktop/DesktopDisplay.hpp"
#include "unciv/logic/files/PlatformSaverLoader.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::app::desktop {

class DesktopGame;

/**
 * Main desktop launcher entry point handling CLI flags (`--console`, `--simulation`,
 * `--creategame=...`, `mod-ci`, `--version`, `--data-dir=...`), initializing platform
 * subsystems (`DesktopLogBackend`, `DesktopDisplay`, `DesktopFont`, `DesktopSaverLoader`),
 * packing images / generating docs when running from source, configuring the desktop
 * window, and running `HardenGdxAudio(DesktopGame(...), config)`.
 *
 * Mirrors `com.unciv.app.desktop.DesktopLauncher` 1:1.
 */
class DesktopLauncher {
public:
    /**
     * Optional runtime callbacks decoupling `DesktopLauncher` from sibling desktop classes
     * translated in other batches (`ImagePacker`, `LinuxX11SaverLoader`, `UniqueDocsWriter`,
     * `UiElementDocsWriter`) and macOS dock icon / GUI loop overrides.
     */
    struct RuntimeHooks {
        /** Mirrors `ImagePacker.packImagesPerMod(input, output)`. */
        std::function<void(const std::string& input, const std::string& output)> packImagesPerMod;

        /** Mirrors `ImagePacker.packImages(isRunFromJAR, dataDirectory)`. */
        std::function<void(bool isRunFromJar, const std::string& dataDirectory)> packImages;

        /** Mirrors `LinuxX11SaverLoader.isRequired()`. */
        std::function<bool()> isLinuxX11SaverLoaderRequired;

        /** Mirrors `LinuxX11SaverLoader()`. */
        std::function<std::shared_ptr<logic::files::PlatformSaverLoader>()>
            createLinuxX11SaverLoader;

        /** Mirrors `UniqueDocsWriter().write()`. */
        std::function<void()> writeUniqueDocs;

        /** Mirrors `UiElementDocsWriter().write()`. */
        std::function<void()> writeUiElementDocs;

        /** Optional native macOS dock icon hook mirroring `Taskbar.getTaskbar().iconImage`. */
        std::function<void(const std::string& fileName)> updateMacOsDockIcon;

        /** Optional macOS graphics environment pre-init hook. */
        std::function<void()> initMacOsGraphicsEnvironment;

        /**
         * Optional override for executing the GUI application host (defaults to
         * `HardenGdxAudio(game, config)`).
         */
        std::function<int(DesktopGame& game, DesktopApplicationConfig& config)> runApplication;
    };

    /**
     * Runs desktop launch logic with command-line arguments (excluding argv[0])
     * and returns the process exit code (0 on success, non-zero on error).
     */
    static int launch(const std::vector<std::string>& args);

    /** Alias matching upstream `DesktopLauncher.main(arg: Array<String>)`. */
    static void main(const std::vector<std::string>& args);

    /** Sets the macOS dock icon from [fileName] if available, ignoring failures. */
    static void updateDockIconForMacOs(const std::string& fileName);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void registerCoreRuntimeHooks();
};

} // namespace unciv::app::desktop
