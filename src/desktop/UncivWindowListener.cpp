#include "desktop/UncivWindowListener.hpp"

#include "desktop/DesktopGame.hpp"
#include "unciv/utils/Log.hpp"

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
#endif

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#if defined(_WIN32)
#include <SDL_syswm.h>
#endif
#endif

namespace unciv::app::desktop {

namespace {

class CallbackWindowHandle final : public UncivWindowListener::WindowHandle {
public:
    CallbackWindowHandle(std::uintptr_t handle, std::function<void()> flashCb)
        : handle_(handle), flashCb_(std::move(flashCb)) {}

    std::uintptr_t getWindowHandle() const override { return handle_; }

    void* getNativeWin32Handle() const override {
#if defined(_WIN32)
        return reinterpret_cast<void*>(handle_);
#else
        return nullptr;
#endif
    }

    void flash() override {
        if (flashCb_) {
            flashCb_();
        }
    }

private:
    std::uintptr_t handle_ = 0;
    std::function<void()> flashCb_;
};

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
class SdlWindowHandle final : public UncivWindowListener::WindowHandle {
public:
    explicit SdlWindowHandle(SDL_Window* sdlWindow) : sdlWindow_(sdlWindow) {}

    std::uintptr_t getWindowHandle() const override {
        return reinterpret_cast<std::uintptr_t>(sdlWindow_);
    }

    void* getNativeWin32Handle() const override {
#if defined(_WIN32)
        if (!sdlWindow_) return nullptr;
        SDL_SysWMinfo wmInfo{};
        SDL_VERSION(&wmInfo.version);
        if (SDL_GetWindowWMInfo(sdlWindow_, &wmInfo) == SDL_TRUE &&
            wmInfo.subsystem == SDL_SYSWM_WINDOWS) {
            return static_cast<void*>(wmInfo.info.win.window);
        }
#endif
        return nullptr;
    }

    void flash() override {
        if (!sdlWindow_) return;
#if SDL_VERSION_ATLEAST(2, 0, 16)
        SDL_FlashWindow(sdlWindow_, SDL_FLASH_BRIEFLY);
#endif
    }

private:
    SDL_Window* sdlWindow_ = nullptr;
};
#endif

#if defined(_WIN32)
using FlashWindowExFn = BOOL(WINAPI*)(PFLASHWINFO);
using IsWindowFn = BOOL(WINAPI*)(HWND);

struct User32Api {
    HMODULE module = nullptr;
    FlashWindowExFn flashWindowEx = nullptr;
    IsWindowFn isWindow = nullptr;

    User32Api() {
        module = LoadLibraryA("user32.dll");
        if (module == nullptr) {
            utils::Log::error("Error while initializing turn notifier: failed to load user32.dll");
            return;
        }
        FARPROC rawFlash = GetProcAddress(module, "FlashWindowEx");
        FARPROC rawIsWindow = GetProcAddress(module, "IsWindow");
        if (rawFlash == nullptr) {
            utils::Log::error(
                "Error while initializing turn notifier: FlashWindowEx not found in user32.dll");
            return;
        }
        flashWindowEx = reinterpret_cast<FlashWindowExFn>(reinterpret_cast<void*>(rawFlash));
        if (rawIsWindow != nullptr) {
            isWindow = reinterpret_cast<IsWindowFn>(reinterpret_cast<void*>(rawIsWindow));
        }
    }

    ~User32Api() {
        if (module != nullptr) {
            FreeLibrary(module);
            module = nullptr;
        }
    }

    User32Api(const User32Api&) = delete;
    User32Api& operator=(const User32Api&) = delete;
};

const User32Api& getUser32Api() {
    static User32Api api;
    return api;
}
#endif

} // namespace

void UncivWindowListener::created(std::shared_ptr<DesktopWindow> window) {
    desktopWindow_ = std::move(window);
    ownedWindow_.reset();
    window_ = nullptr;
}

void UncivWindowListener::created(WindowHandle* window) {
    desktopWindow_.reset();
    ownedWindow_.reset();
    window_ = window;
}

void UncivWindowListener::created(std::shared_ptr<WindowHandle> ownedWindow) {
    desktopWindow_.reset();
    ownedWindow_ = std::move(ownedWindow);
    window_ = ownedWindow_.get();
}

void UncivWindowListener::createdWithNativeHandle(std::uintptr_t nativeHandle,
                                                  std::function<void()> flashCallback) {
    created(std::make_shared<CallbackWindowHandle>(nativeHandle, std::move(flashCallback)));
}

void UncivWindowListener::iconified(bool isIconified) {
    (void)isIconified;
}

void UncivWindowListener::maximized(bool isMaximized) {
    (void)isMaximized;
}

void UncivWindowListener::focusLost() {
    hasFocus_ = false;
}

void UncivWindowListener::focusGained() {
    hasFocus_ = true;
}

bool UncivWindowListener::closeRequested() {
    return true;
}

void UncivWindowListener::filesDropped(const std::vector<std::string>& files) {
    (void)files;
}

void UncivWindowListener::refreshRequested() {}

void UncivWindowListener::turnStarted() {
    flashWindow();
}

std::shared_ptr<UncivWindowListener::WindowHandle> UncivWindowListener::fromSdlWindow(
    void* sdlWindowPtr) {
    if (sdlWindowPtr == nullptr) {
        return nullptr;
    }
#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    return std::make_shared<SdlWindowHandle>(static_cast<SDL_Window*>(sdlWindowPtr));
#else
    return std::make_shared<CallbackWindowHandle>(
        reinterpret_cast<std::uintptr_t>(sdlWindowPtr), std::function<void()>{});
#endif
}

void UncivWindowListener::flashWindow() {
    try {
        if ((!desktopWindow_ && window_ == nullptr) || hasFocus_) {
            return;
        }

#if defined(_WIN32)
        const User32Api& user32 = getUser32Api();
        void* nativeHwnd = nullptr;
        if (window_ != nullptr) {
            nativeHwnd = window_->getNativeWin32Handle();
            if (nativeHwnd == nullptr && window_->getWindowHandle() != 0) {
                nativeHwnd = reinterpret_cast<void*>(window_->getWindowHandle());
            }
        } else if (desktopWindow_ != nullptr && desktopWindow_->nativeWindowHandle() != 0) {
            nativeHwnd = reinterpret_cast<void*>(desktopWindow_->nativeWindowHandle());
        }

        if (user32.flashWindowEx != nullptr && nativeHwnd != nullptr) {
            HWND candidateHwnd = static_cast<HWND>(nativeHwnd);
            // Guard against non-HWND backend pointers (e.g. SDL_Window*) before calling Win32 API.
            if (user32.isWindow == nullptr || user32.isWindow(candidateHwnd) != FALSE) {
                FLASHWINFO flashwinfo{};
                flashwinfo.cbSize = sizeof(FLASHWINFO);
                flashwinfo.hwnd = candidateHwnd;
                flashwinfo.dwFlags = 3; // FLASHW_ALL
                flashwinfo.uCount = 3;
                flashwinfo.dwTimeout = 0;
                user32.flashWindowEx(&flashwinfo);
                return;
            }
        }
#endif

        // Cross-platform fallback
        if (desktopWindow_ != nullptr) {
            desktopWindow_->flash();
        } else if (window_ != nullptr) {
            window_->flash();
        }
    } catch (const std::exception& e) {
        // Ignore errors during turn notification, just log them.
        utils::Log::error("Error while notifying the user of their turn", e);
    } catch (...) {
        utils::Log::error("Error while notifying the user of their turn");
    }
}

void UncivWindowListener::registerDesktopGameHook() {
    auto hooks = DesktopGame::getRuntimeHooks();
    if (!hooks.createWindowListener) {
        hooks.createWindowListener = []() -> std::shared_ptr<DesktopWindowListener> {
            return std::make_shared<UncivWindowListener>();
        };
    }
    DesktopGame::setRuntimeHooks(std::move(hooks));
}

namespace {
struct UncivWindowListenerHookRegistrar {
    UncivWindowListenerHookRegistrar() { UncivWindowListener::registerDesktopGameHook(); }
};
const UncivWindowListenerHookRegistrar kUncivWindowListenerHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
