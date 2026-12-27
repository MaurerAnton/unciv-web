#pragma once

#include "unciv/logic/files/PlatformSaverLoader.hpp"

#include <exception>
#include <functional>
#include <optional>
#include <string>

namespace unciv::app::desktop {

/**
 * Desktop file picker implementation of `logic::files::PlatformSaverLoader`.
 *
 * Mirrors `com.unciv.app.desktop.DesktopSaverLoader` 1:1, opening a native OS save/load
 * file dialog asynchronously (Win32 `comdlg32` on Windows, `osascript` on macOS,
 * `zenity`/`kdialog` on Linux desktop sessions) or invoking optional RuntimeHooks.
 */
class DesktopSaverLoader : public logic::files::PlatformSaverLoader {
public:
    enum class DialogMode {
        Save,
        Open
    };

    /** Optional hooks replacing native OS file chooser dialogs and async dispatch. */
    struct RuntimeHooks {
        /**
         * Shows a file dialog and returns the selected path, or `std::nullopt` if cancelled.
         */
        std::function<std::optional<std::string>(DialogMode mode,
                                                 const std::string& initialDirectory,
                                                 const std::string& suggestedLocation)>
            showFileDialog;

        /**
         * Dispatches the dialog workflow (mirrors `EventQueue.invokeLater`).
         * Defaults to executing via `Concurrency::runOnNonDaemonThreadPool` (or directly on
         * single-threaded platforms).
         */
        std::function<void(std::function<void()> task)> dispatchDialog;
    };

    DesktopSaverLoader() = default;
    ~DesktopSaverLoader() override = default;

    void requestSaveLocation(const std::string& suggestedLocation,
                             const std::string& mimeType,
                             SaveLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override;

    void requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::optional<std::string> showNativeFileDialog(
        DialogMode mode,
        const std::string& initialDirectory,
        const std::string& suggestedLocation);

    static void dispatchTask(std::function<void()> task);
    static std::string resolveDefaultDirectory();

    template <typename StreamFactory, typename OnSuccess>
    void pickFile(OnSuccess onSuccess,
                  ErrorCallback onError,
                  DialogMode mode,
                  StreamFactory createStream,
                  std::optional<std::string> suggestedLocation = std::nullopt);
};

} // namespace unciv::app::desktop
