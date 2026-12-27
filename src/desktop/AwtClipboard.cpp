#include "desktop/AwtClipboard.hpp"

#include <cstring>
#include <utility>
#include <vector>

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#endif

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

std::mutex& clipboardHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AwtClipboard::RuntimeHooks& clipboardHooksSlot() {
    static AwtClipboard::RuntimeHooks hooks;
    return hooks;
}

#if defined(_WIN32)

struct Win32ClipboardApi {
    using OpenClipboardFn = BOOL(WINAPI*)(HWND);
    using CloseClipboardFn = BOOL(WINAPI*)();
    using EmptyClipboardFn = BOOL(WINAPI*)();
    using IsClipboardFormatAvailableFn = BOOL(WINAPI*)(UINT);
    using GetClipboardDataFn = HANDLE(WINAPI*)(UINT);
    using SetClipboardDataFn = HANDLE(WINAPI*)(UINT, HANDLE);

    HMODULE user32 = nullptr;
    OpenClipboardFn openClipboard = nullptr;
    CloseClipboardFn closeClipboard = nullptr;
    EmptyClipboardFn emptyClipboard = nullptr;
    IsClipboardFormatAvailableFn isClipboardFormatAvailable = nullptr;
    GetClipboardDataFn getClipboardData = nullptr;
    SetClipboardDataFn setClipboardData = nullptr;

    Win32ClipboardApi() {
        user32 = ::LoadLibraryA("user32.dll");
        if (!user32) {
            return;
        }
        openClipboard =
            reinterpret_cast<OpenClipboardFn>(::GetProcAddress(user32, "OpenClipboard"));
        closeClipboard =
            reinterpret_cast<CloseClipboardFn>(::GetProcAddress(user32, "CloseClipboard"));
        emptyClipboard =
            reinterpret_cast<EmptyClipboardFn>(::GetProcAddress(user32, "EmptyClipboard"));
        isClipboardFormatAvailable = reinterpret_cast<IsClipboardFormatAvailableFn>(
            ::GetProcAddress(user32, "IsClipboardFormatAvailable"));
        getClipboardData =
            reinterpret_cast<GetClipboardDataFn>(::GetProcAddress(user32, "GetClipboardData"));
        setClipboardData =
            reinterpret_cast<SetClipboardDataFn>(::GetProcAddress(user32, "SetClipboardData"));
    }

    bool isAvailable() const noexcept {
        return openClipboard && closeClipboard && emptyClipboard &&
               isClipboardFormatAvailable && getClipboardData && setClipboardData;
    }
};

const Win32ClipboardApi& win32ClipboardApi() {
    static const Win32ClipboardApi api;
    return api;
}

std::string utf16ToUtf8(const wchar_t* wide) {
    if (!wide || *wide == L'\0') {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring utf8ToUtf16(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

#endif

} // namespace

void AwtClipboard::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(clipboardHooksMutex());
    clipboardHooksSlot() = std::move(hooks);
}

AwtClipboard::RuntimeHooks AwtClipboard::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(clipboardHooksMutex());
    return clipboardHooksSlot();
}

void AwtClipboard::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(clipboardHooksMutex());
    clipboardHooksSlot() = RuntimeHooks{};
}

bool AwtClipboard::queryPlatformHasContents(bool& handled) {
    handled = false;

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0) {
        handled = true;
        return SDL_HasClipboardText() == SDL_TRUE;
    }
#endif

#if defined(_WIN32)
    const Win32ClipboardApi& api = win32ClipboardApi();
    if (api.isAvailable()) {
        handled = true;
        return api.isClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
    }
#endif

    return false;
}

std::optional<std::string> AwtClipboard::queryPlatformGetContents(bool& handled) {
    handled = false;

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0) {
        handled = true;
        if (SDL_HasClipboardText() != SDL_TRUE) {
            return std::nullopt;
        }
        char* raw = SDL_GetClipboardText();
        if (!raw) {
            return std::nullopt;
        }
        std::string result(raw);
        SDL_free(raw);
        return result;
    }
#endif

#if defined(_WIN32)
    const Win32ClipboardApi& api = win32ClipboardApi();
    if (api.isAvailable() && api.openClipboard(nullptr) != FALSE) {
        handled = true;
        std::optional<std::string> result;
        if (api.isClipboardFormatAvailable(CF_UNICODETEXT) != FALSE) {
            HANDLE data = api.getClipboardData(CF_UNICODETEXT);
            if (data) {
                const auto* wide = static_cast<const wchar_t*>(::GlobalLock(data));
                if (wide) {
                    result = utf16ToUtf8(wide);
                    ::GlobalUnlock(data);
                }
            }
        }
        api.closeClipboard();
        return result;
    }
#endif

    return std::nullopt;
}

bool AwtClipboard::applyPlatformSetContents(const std::optional<std::string>& content) {
#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0) {
        const std::string text = content.value_or("");
        return SDL_SetClipboardText(text.c_str()) == 0;
    }
#endif

#if defined(_WIN32)
    const Win32ClipboardApi& api = win32ClipboardApi();
    if (api.isAvailable() && api.openClipboard(nullptr) != FALSE) {
        api.emptyClipboard();
        bool ok = true;
        if (content.has_value()) {
            const std::wstring wide = utf8ToUtf16(*content);
            const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
            HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (mem) {
                void* dst = ::GlobalLock(mem);
                if (dst) {
                    std::memcpy(dst, wide.c_str(), bytes);
                    ::GlobalUnlock(mem);
                    if (!api.setClipboardData(CF_UNICODETEXT, mem)) {
                        ::GlobalFree(mem);
                        ok = false;
                    }
                } else {
                    ::GlobalFree(mem);
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        api.closeClipboard();
        return ok;
    }
#endif

    (void)content;
    return false;
}

bool AwtClipboard::hasContents() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.hasContents) {
        return hooks.hasContents();
    }

    bool handled = false;
    const bool platformHas = queryPlatformHasContents(handled);
    if (handled) {
        return platformHas;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    return fallbackContents_.has_value();
}

std::optional<std::string> AwtClipboard::getContentsOrNull() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getContents) {
        return hooks.getContents();
    }

    bool handled = false;
    std::optional<std::string> platformText = queryPlatformGetContents(handled);
    if (handled) {
        return platformText;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    return fallbackContents_;
}

std::string AwtClipboard::getContents() const {
    return getContentsOrNull().value_or("");
}

void AwtClipboard::setContents(const std::string& content) {
    setContents(std::optional<std::string>(content));
}

void AwtClipboard::setContents(const char* content) {
    if (content == nullptr) {
        setContents(std::optional<std::string>(std::nullopt));
    } else {
        setContents(std::optional<std::string>(std::string(content)));
    }
}

void AwtClipboard::setContents(const std::optional<std::string>& content) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        fallbackContents_ = content;
        gdx::Clipboard::setContents(content.value_or(""));
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setContents) {
        hooks.setContents(content);
        return;
    }

    (void)applyPlatformSetContents(content);
}

void AwtClipboard::setContents(std::nullptr_t) {
    setContents(std::optional<std::string>(std::nullopt));
}

} // namespace unciv::app::desktop
