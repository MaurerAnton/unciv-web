#include "desktop/LinuxX11SaverLoader.hpp"

#include "desktop/DesktopLauncher.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/FileChooser.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace unciv::app::desktop {

void LinuxX11SaverLoader::requestSaveLocation(const std::string& suggestedLocation,
                                              const std::string& mimeType,
                                              SaveLocationChosenCallback onLocationChosen,
                                              ErrorCallback onError) {
    (void)mimeType; // unused: Gdx FileChooser has no MIME-type concept

    utils::Concurrency::runOnGLThread(
        [this, suggestedLocation, onLocationChosen = std::move(onLocationChosen),
         onError = std::move(onError)]() mutable {
            const char separator = static_cast<char>(std::filesystem::path::preferred_separator);
            const bool startsWithSeparator =
                !suggestedLocation.empty() &&
                (suggestedLocation.front() == separator || suggestedLocation.front() == '/');

            gdx::FileHandle startLocation;
            if (startsWithSeparator) {
                startLocation = gdx::Gdx::files().absolute(suggestedLocation);
            } else if (gdx::Gdx::files().external(suggestedLocation).parent().exists()) {
                startLocation = gdx::Gdx::files().external(suggestedLocation);
            } else if (UncivGame::isCurrentInitialized() &&
                       UncivGame::current().files != nullptr) {
                startLocation = UncivGame::current().files->getLocalFile(suggestedLocation);
            } else {
                startLocation = gdx::Gdx::files().local(suggestedLocation);
            }

            auto dialog = logic::files::FileChooser::createSaveDialog(
                stage(),
                std::string("Save game"),
                startLocation,
                [onLocationChosen = std::move(onLocationChosen),
                 onError = std::move(onError)](bool success, const gdx::FileHandle& file) {
                    if (!success) {
                        if (onError) {
                            onError(std::make_exception_ptr(
                                logic::files::PlatformSaverLoader::Cancelled()));
                        }
                        return;
                    }
                    try {
                        const std::filesystem::path targetPath = file.resolvedPath();
                        if (targetPath.has_parent_path()) {
                            std::error_code ec;
                            std::filesystem::create_directories(targetPath.parent_path(), ec);
                        }
                        std::ofstream out(targetPath, std::ios::binary | std::ios::trunc);
                        if (!out.is_open()) {
                            throw std::runtime_error("Could not open save file for writing: " +
                                                     file.path());
                        }
                        if (onLocationChosen) {
                            onLocationChosen(out, file.path());
                        }
                    } catch (...) {
                        if (onError) {
                            onError(std::current_exception());
                        }
                    }
                });
            if (dialog) {
                dialog->open(true);
            }
        });
}

void LinuxX11SaverLoader::requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                                              ErrorCallback onError) {
    utils::Concurrency::runOnGLThread(
        [this, onLocationChosen = std::move(onLocationChosen),
         onError = std::move(onError)]() mutable {
            auto dialog = logic::files::FileChooser::createLoadDialog(
                stage(),
                std::string("Load game"),
                std::nullopt,
                [onLocationChosen = std::move(onLocationChosen),
                 onError = std::move(onError)](bool success, const gdx::FileHandle& file) {
                    if (!success) {
                        if (onError) {
                            onError(std::make_exception_ptr(
                                logic::files::PlatformSaverLoader::Cancelled()));
                        }
                        return;
                    }
                    try {
                        std::ifstream in(file.resolvedPath(), std::ios::binary);
                        if (!in.is_open()) {
                            throw std::runtime_error("Could not open save file for reading: " +
                                                     file.path());
                        }
                        if (onLocationChosen) {
                            onLocationChosen(in, file.path());
                        }
                    } catch (...) {
                        if (onError) {
                            onError(std::current_exception());
                        }
                    }
                });
            if (dialog) {
                dialog->open(true);
            }
        });
}

ui::screens::basescreen::UncivStage& LinuxX11SaverLoader::stage() const {
    const auto screen = UncivGame::current().getScreen();
    if (!screen || !screen->stage) {
        throw std::runtime_error("Active screen or stage is not initialized");
    }
    return *screen->stage;
}

bool LinuxX11SaverLoader::isRequired() {
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
    // Prefer XDG_SESSION_TYPE when present; fall back to DISPLAY / WAYLAND_DISPLAY detection.
    if (const char* sessionType = std::getenv("XDG_SESSION_TYPE");
        sessionType != nullptr && sessionType[0] != '\0') {
        return gdx::str::equalsIgnoreCase(sessionType, "x11");
    }
    if (const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
        waylandDisplay != nullptr && waylandDisplay[0] != '\0') {
        return false;
    }
    const char* display = std::getenv("DISPLAY");
    return display != nullptr && display[0] != '\0';
#else
    return false;
#endif
}

void LinuxX11SaverLoader::registerDesktopLauncherHooks() {
    auto hooks = DesktopLauncher::getRuntimeHooks();
    if (!hooks.isLinuxX11SaverLoaderRequired) {
        hooks.isLinuxX11SaverLoaderRequired = &LinuxX11SaverLoader::isRequired;
    }
    if (!hooks.createLinuxX11SaverLoader) {
        hooks.createLinuxX11SaverLoader = []() -> std::shared_ptr<logic::files::PlatformSaverLoader> {
            return std::make_shared<LinuxX11SaverLoader>();
        };
    }
    DesktopLauncher::setRuntimeHooks(std::move(hooks));
}

namespace {
struct LinuxX11SaverLoaderHookRegistrar {
    LinuxX11SaverLoaderHookRegistrar() { LinuxX11SaverLoader::registerDesktopLauncherHooks(); }
};
const LinuxX11SaverLoaderHookRegistrar kLinuxX11SaverLoaderHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
