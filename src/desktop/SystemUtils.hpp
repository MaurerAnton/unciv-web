#pragma once

#include <string>
#include <string_view>

namespace unciv::app::desktop {

/**
 * Helper for CrashScreen, desktop only.
 * Provides OS, release, runtime, packaging, memory, and default encoding diagnostics.
 *
 * Mirrors `com.unciv.app.desktop.SystemUtils` 1:1.
 */
class SystemUtils {
public:
    /** Desktop implementation for `unciv::utils::LogBackend::getSystemInfo`. */
    static std::string getSystemInfo();

    /** Registers `SystemUtils::getSystemInfo` into `DesktopLogBackend::RuntimeHooks`. */
    static void registerDesktopLogBackendHook();

private:
    /**
     * Reads Windows version info (`ProductName`, `DisplayVersion`/`ReleaseId`, `CurrentBuild`)
     * from `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion`.
     */
    static std::string getWinVer();

    /**
     * Reads Linux distribution info out of `/etc/os-release` (ini-style).
     * Safely silent on systems without that file.
     */
    static std::string getLinuxDistro();

    /** Parses `reg query` output into a formatted Windows version string. */
    static std::string parseWinVerRegQueryOutput(std::string_view output);

    /** Parses `/etc/os-release` text into a formatted distribution string. */
    static std::string parseLinuxOsRelease(std::string_view content);
};

} // namespace unciv::app::desktop
