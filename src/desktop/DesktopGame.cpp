#include "desktop/DesktopGame.hpp"

#include "desktop/HardenGdxAudio.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/utils/Log.hpp"

#include <cstddef>
#include <exception>
#include <mutex>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace unciv::app::desktop {

namespace {

std::mutex& desktopGameHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DesktopGame::RuntimeHooks& desktopGameHooksSlot() {
    static DesktopGame::RuntimeHooks hooks;
    return hooks;
}

// Built-in fallback mirroring UncivWindowListener when no custom hook is registered.
class DefaultDesktopWindowListener final : public DesktopWindowListener {
public:
    void created(std::shared_ptr<DesktopWindow> window) override {
        window_ = std::move(window);
    }

    void focusLost() override { hasFocus_ = false; }
    void focusGained() override { hasFocus_ = true; }

    void turnStarted() override {
        try {
            if (!window_ || hasFocus_) {
                return;
            }
            window_->flash();
        } catch (const std::exception& ex) {
            utils::Log::error("Error while notifying the user of their turn", ex);
        } catch (...) {
            utils::Log::error("Error while notifying the user of their turn");
        }
    }

private:
    std::shared_ptr<DesktopWindow> window_;
    bool hasFocus_ = true;
};

} // namespace

void DesktopGame::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(desktopGameHooksMutex());
    desktopGameHooksSlot() = std::move(hooks);
}

DesktopGame::RuntimeHooks DesktopGame::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(desktopGameHooksMutex());
    return desktopGameHooksSlot();
}

void DesktopGame::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(desktopGameHooksMutex());
    desktopGameHooksSlot() = RuntimeHooks{};
}

DesktopGame::DesktopGame(DesktopApplicationConfig& config,
                         std::optional<std::string> customDataDir)
    : UncivGame(false) {
    customDataDirectory = std::move(customDataDir);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createWindowListener) {
        windowListener_ = hooks.createWindowListener();
    }
    if (!windowListener_) {
        windowListener_ = std::make_shared<DefaultDesktopWindowListener>();
    }

#if defined(_WIN32)
    if (hooks.createWindowsScreenReader) {
        screenReader_ = hooks.createWindowsScreenReader();
    }
#endif
    if (!screenReader_) {
        screenReader_ = utils::PlatformScreenReader::noneShared();
    }

    config.setWindowListener(windowListener_);

    discordUpdater_.setOnUpdate([this]() -> std::optional<DiscordGameInfo> {
        if (!isInitialized()) {
            return std::nullopt;
        }

        DiscordGameInfo info;
        const std::shared_ptr<logic::GameInfo> game = gameInfo;
        if (game != nullptr) {
            info.gameTurn = game->turns;
            const logic::civilization::Civilization& currentCiv =
                game->getCurrentPlayerCivilization();
            if (currentCiv.isNationInitialized()) {
                info.gameLeader = currentCiv.nation().leaderName;
                info.gameNation = currentCiv.nation().name;
            }
        }
        return info;
    });

    discordUpdater_.startUpdates();
}

DesktopGame::~DesktopGame() {
    discordUpdater_.stopUpdates();
}

utils::PlatformScreenReader& DesktopGame::getScreenReader() {
    return screenReader_ ? *screenReader_ : utils::PlatformScreenReader::none();
}

const utils::PlatformScreenReader& DesktopGame::getScreenReader() const {
    return screenReader_ ? *screenReader_ : utils::PlatformScreenReader::none();
}

void DesktopGame::installAudioHooks() {
    HardenGdxAudio* hardenedApp = HardenGdxAudio::current();
    if (hardenedApp != nullptr && musicController != nullptr) {
        hardenedApp->installHooks(
            musicController->getAudioLoopCallback(),
            musicController->getAudioExceptionHandler());
    }
}

void DesktopGame::notifyTurnStarted() {
    if (windowListener_) {
        windowListener_->turnStarted();
    }
}

void DesktopGame::dispose() {
    discordUpdater_.stopUpdates();
    UncivGame::dispose();
}

std::optional<std::string> DesktopGame::getSystemErrorMessage(int errorCode) const {
    try {
#if defined(_WIN32)
        LPSTR buffer = nullptr;
        const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER |
                            FORMAT_MESSAGE_FROM_SYSTEM |
                            FORMAT_MESSAGE_IGNORE_INSERTS;
        const DWORD length = ::FormatMessageA(
            flags,
            nullptr,
            static_cast<DWORD>(errorCode),
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            reinterpret_cast<LPSTR>(&buffer),
            0,
            nullptr);
        if (length == 0 || buffer == nullptr) {
            return std::nullopt;
        }
        std::string message(buffer, static_cast<std::size_t>(length));
        ::LocalFree(buffer);
        while (!message.empty() && (message.back() == '\r' || message.back() == '\n')) {
            message.pop_back();
        }
        return message;
#else
        (void)errorCode;
        return std::nullopt;
#endif
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace unciv::app::desktop
