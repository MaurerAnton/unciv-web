#include "desktop/DiscordUpdater.hpp"

#include "unciv/utils/Log.hpp"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif (defined(__linux__) || defined(__APPLE__)) && !defined(__EMSCRIPTEN__)
#include <dlfcn.h>
#endif

namespace unciv::app::desktop {

namespace {

std::mutex& discordHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DiscordUpdater::RuntimeHooks& discordHooksSlot() {
    static DiscordUpdater::RuntimeHooks hooks;
    return hooks;
}

struct NativeDiscordRpc {
    using InitializeFn = void (*)(const char* applicationId,
                                  DiscordEventHandlers* handlers,
                                  int autoRegister,
                                  const char* optionalSteamId);
    using UpdatePresenceFn = void (*)(const DiscordRichPresence* presence);
    using ShutdownFn = void (*)();

    std::mutex mutex;
    void* libraryHandle = nullptr;
    InitializeFn discordInitialize = nullptr;
    UpdatePresenceFn discordUpdatePresence = nullptr;
    ShutdownFn discordShutdown = nullptr;
    bool shutdownHookRegistered = false;
    bool active = false;

    bool tryLoad() {
        if (discordInitialize && discordUpdatePresence && discordShutdown) {
            return true;
        }
#if defined(_WIN32)
        HMODULE mod = ::LoadLibraryA("discord-rpc.dll");
        if (!mod) {
            return false;
        }
        auto initFn =
            reinterpret_cast<InitializeFn>(::GetProcAddress(mod, "Discord_Initialize"));
        auto updateFn =
            reinterpret_cast<UpdatePresenceFn>(::GetProcAddress(mod, "Discord_UpdatePresence"));
        auto shutdownFn =
            reinterpret_cast<ShutdownFn>(::GetProcAddress(mod, "Discord_Shutdown"));
        if (!initFn || !updateFn || !shutdownFn) {
            ::FreeLibrary(mod);
            return false;
        }
        libraryHandle = static_cast<void*>(mod);
        discordInitialize = initFn;
        discordUpdatePresence = updateFn;
        discordShutdown = shutdownFn;
        return true;
#elif defined(__APPLE__) && !defined(__EMSCRIPTEN__)
        void* handle = ::dlopen("libdiscord-rpc.dylib", RTLD_LAZY);
        if (!handle) {
            handle = ::dlopen("discord-rpc.dylib", RTLD_LAZY);
        }
        if (!handle) {
            return false;
        }
        auto initFn = reinterpret_cast<InitializeFn>(::dlsym(handle, "Discord_Initialize"));
        auto updateFn =
            reinterpret_cast<UpdatePresenceFn>(::dlsym(handle, "Discord_UpdatePresence"));
        auto shutdownFn = reinterpret_cast<ShutdownFn>(::dlsym(handle, "Discord_Shutdown"));
        if (!initFn || !updateFn || !shutdownFn) {
            ::dlclose(handle);
            return false;
        }
        libraryHandle = handle;
        discordInitialize = initFn;
        discordUpdatePresence = updateFn;
        discordShutdown = shutdownFn;
        return true;
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
        void* handle = ::dlopen("libdiscord-rpc.so", RTLD_LAZY);
        if (!handle) {
            handle = ::dlopen("discord-rpc.so", RTLD_LAZY);
        }
        if (!handle) {
            return false;
        }
        auto initFn = reinterpret_cast<InitializeFn>(::dlsym(handle, "Discord_Initialize"));
        auto updateFn =
            reinterpret_cast<UpdatePresenceFn>(::dlsym(handle, "Discord_UpdatePresence"));
        auto shutdownFn = reinterpret_cast<ShutdownFn>(::dlsym(handle, "Discord_Shutdown"));
        if (!initFn || !updateFn || !shutdownFn) {
            ::dlclose(handle);
            return false;
        }
        libraryHandle = handle;
        discordInitialize = initFn;
        discordUpdatePresence = updateFn;
        discordShutdown = shutdownFn;
        return true;
#else
        return false;
#endif
    }
};

NativeDiscordRpc& nativeDiscordRpc() {
    static NativeDiscordRpc instance;
    return instance;
}

void atExitDiscordShutdown() {
    NativeDiscordRpc& rpc = nativeDiscordRpc();
    if (rpc.active && rpc.discordShutdown) {
        try {
            rpc.discordShutdown();
        } catch (...) {
            // Suppress exceptions during process exit.
        }
        rpc.active = false;
    }
}

} // namespace

void DiscordUpdater::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(discordHooksMutex());
    discordHooksSlot() = std::move(hooks);
}

DiscordUpdater::RuntimeHooks DiscordUpdater::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(discordHooksMutex());
    return discordHooksSlot();
}

void DiscordUpdater::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(discordHooksMutex());
    discordHooksSlot() = RuntimeHooks{};
}

DiscordUpdater::DiscordUpdater() = default;

DiscordUpdater::~DiscordUpdater() {
    stopUpdates();
}

void DiscordUpdater::setOnUpdate(UpdateCallback callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    onUpdate_ = std::move(callback);
}

void DiscordUpdater::startUpdates() {
    stopUpdates();

    try {
        const RuntimeHooks hooks = getRuntimeHooks();
        bool initialized = false;

        if (hooks.initialize) {
            initialized = hooks.initialize(DISCORD_APPLICATION_ID, true);
        } else {
            NativeDiscordRpc& rpc = nativeDiscordRpc();
            std::lock_guard<std::mutex> lock(rpc.mutex);
            if (rpc.tryLoad()) {
                DiscordEventHandlers handlers{};
                rpc.discordInitialize(DISCORD_APPLICATION_ID, &handlers, 1, nullptr);
                rpc.active = true;
                if (!rpc.shutdownHookRegistered) {
                    std::atexit(&atExitDiscordShutdown);
                    rpc.shutdownHookRegistered = true;
                }
                initialized = true;
            }
        }

        if (!initialized) {
            utils::debug("Could not initialize Discord");
            return;
        }

        initializedRpc_.store(true, std::memory_order_release);
        running_.store(true, std::memory_order_release);

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        // Single-threaded WASM environments cannot spawn background timer threads;
        // callers may invoke updateRpcOnce() periodically.
        updateRpcOnce();
#else
        auto timerState = std::make_shared<TimerState>();
        {
            std::lock_guard<std::mutex> lock(timerMutex_);
            updateTimer_ = timerState;
        }
        timerState->thread = std::thread([this, timerState]() {
            utils::setCurrentThreadName("Discord");
            while (true) {
                try {
                    updateRpc();
                } catch (const std::exception& ex) {
                    utils::debug("Exception while updating Discord Rich Presence", ex);
                } catch (...) {
                    utils::debug("Exception while updating Discord Rich Presence");
                }

                std::unique_lock<std::mutex> lock(timerState->mutex);
                const bool stopped = timerState->cv.wait_for(
                    lock,
                    std::chrono::milliseconds(UPDATE_PERIOD_MS),
                    [&timerState]() { return timerState->stop; });
                if (stopped) {
                    return;
                }
            }
        });
#endif
    } catch (...) {
        // Mirrors catching Throwable (including UnsatisfiedLinkError) when discord-rpc is absent.
        utils::debug("Could not initialize Discord");
    }
}

void DiscordUpdater::stopUpdates() {
    running_.store(false, std::memory_order_release);

    std::shared_ptr<TimerState> timerState;
    {
        std::lock_guard<std::mutex> lock(timerMutex_);
        timerState = std::move(updateTimer_);
    }

    if (timerState) {
        {
            std::lock_guard<std::mutex> lock(timerState->mutex);
            timerState->stop = true;
        }
        timerState->cv.notify_all();
        if (timerState->thread.joinable()) {
            if (timerState->thread.get_id() == std::this_thread::get_id()) {
                timerState->thread.detach();
            } else {
                timerState->thread.join();
            }
        }
    }

    if (initializedRpc_.exchange(false, std::memory_order_acq_rel)) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.shutdown) {
            try {
                hooks.shutdown();
            } catch (...) {
                // Ignore shutdown failures.
            }
        }
    }
}

void DiscordUpdater::updateRpcOnce() {
    try {
        updateRpc();
    } catch (const std::exception& ex) {
        utils::debug("Exception while updating Discord Rich Presence", ex);
    } catch (...) {
        utils::debug("Exception while updating Discord Rich Presence");
    }
}

bool DiscordUpdater::isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

void DiscordUpdater::updateRpc() {
    UpdateCallback callback;
    {
        std::lock_guard<std::mutex> lock(callbackMutex_);
        callback = onUpdate_;
    }

    if (!callback) {
        return;
    }

    const std::optional<DiscordGameInfo> info = callback();
    if (!info.has_value()) {
        return;
    }

    DiscordPresenceSnapshot snapshot;
    snapshot.largeImageKey = LARGE_IMAGE_KEY;

    if (!info->gameLeader.empty() && !info->gameNation.empty()) {
        snapshot.details = info->gameLeader + " of " + info->gameNation;
        snapshot.state = "Turn " + std::to_string(info->gameTurn);
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.updatePresence) {
        hooks.updatePresence(snapshot);
        return;
    }

    NativeDiscordRpc& rpc = nativeDiscordRpc();
    std::lock_guard<std::mutex> lock(rpc.mutex);
    if (rpc.active && rpc.discordUpdatePresence) {
        DiscordRichPresence presence{};
        presence.largeImageKey = snapshot.largeImageKey.c_str();
        if (!snapshot.details.empty()) {
            presence.details = snapshot.details.c_str();
        }
        if (!snapshot.state.empty()) {
            presence.state = snapshot.state.c_str();
        }
        rpc.discordUpdatePresence(&presence);
    }
}

} // namespace unciv::app::desktop
