#pragma once

#include "desktop/DesktopDisplay.hpp"
#include "desktop/DiscordUpdater.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/utils/PlatformScreenReader.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::app::desktop {

/**
 * Desktop specialization of `UncivGame` wiring Discord Rich Presence updates,
 * desktop window turn notifications, Windows screen reader integration,
 * `HardenGdxAudio` music callbacks, and OS localized system error messages.
 *
 * Mirrors `com.unciv.app.desktop.DesktopGame` 1:1.
 */
class DesktopGame : public UncivGame {
public:
    /**
     * Optional callbacks decoupling `DesktopGame` from sibling desktop classes
     * translated in other batches (`UncivWindowListener`, `WindowsScreenReader`).
     */
    struct RuntimeHooks {
        /** Mirrors `UncivWindowListener()`. */
        std::function<std::shared_ptr<DesktopWindowListener>()> createWindowListener;

        /** Mirrors `WindowsScreenReader()` on Windows platforms. */
        std::function<std::shared_ptr<utils::PlatformScreenReader>()> createWindowsScreenReader;
    };

    explicit DesktopGame(DesktopApplicationConfig& config,
                         std::optional<std::string> customDataDir = std::nullopt);
    ~DesktopGame() override;

    DesktopGame(const DesktopGame&) = delete;
    DesktopGame& operator=(const DesktopGame&) = delete;

    utils::PlatformScreenReader& getScreenReader() override;
    const utils::PlatformScreenReader& getScreenReader() const override;

    void installAudioHooks() override;
    void notifyTurnStarted() override;
    void dispose() override;
    std::optional<std::string> getSystemErrorMessage(int errorCode) const override;

    DiscordUpdater& getDiscordUpdater() noexcept { return discordUpdater_; }
    const std::shared_ptr<DesktopWindowListener>& getWindowListener() const noexcept {
        return windowListener_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    DiscordUpdater discordUpdater_;
    std::shared_ptr<DesktopWindowListener> windowListener_;
    std::shared_ptr<utils::PlatformScreenReader> screenReader_;
};

} // namespace unciv::app::desktop
