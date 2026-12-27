#pragma once

#include "desktop/DesktopDisplay.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::app::desktop {

/**
 * Window listener serving the following purposes:
 * - Catch and store our desktop window handle
 * - Track whether the window currently has focus
 * - "Flash" the window to alert "your turn" in multiplayer
 *
 * Implements [DesktopWindowListener] (mirroring `Lwjgl3WindowAdapter`) so it plugs directly
 * into `DesktopApplicationConfig::setWindowListener` and `DesktopGame`.
 *
 * Mirrors `com.unciv.app.desktop.UncivWindowListener` 1:1.
 */
class UncivWindowListener : public DesktopWindowListener {
public:
    /**
     * Standalone cross-platform window handle interface for callers/tests that do not construct
     * a full [DesktopWindow].
     */
    class WindowHandle {
    public:
        virtual ~WindowHandle() = default;

        /** Returns the opaque native/backend window handle (0 if unavailable). */
        virtual std::uintptr_t getWindowHandle() const = 0;

        /** Returns the native Win32 `HWND` pointer when running on Windows, or `nullptr`. */
        virtual void* getNativeWin32Handle() const { return nullptr; }

        /** Cross-platform attention request fallback (mirrors `Lwjgl3Window.flash()`). */
        virtual void flash() = 0;
    };

    UncivWindowListener() = default;
    ~UncivWindowListener() override = default;

    // Lifecycle overrides mirroring `Lwjgl3WindowAdapter` / `DesktopWindowListener`
    void created(std::shared_ptr<DesktopWindow> window) override;
    void created(WindowHandle* window);
    void created(std::shared_ptr<WindowHandle> ownedWindow);
    void createdWithNativeHandle(std::uintptr_t nativeHandle,
                                 std::function<void()> flashCallback = {});

    void iconified(bool isIconified) override;
    void maximized(bool isMaximized) override;
    void focusLost() override;
    void focusGained() override;
    bool closeRequested() override;
    void filesDropped(const std::vector<std::string>& files) override;
    void refreshRequested() override;

    /** Asks the operating system to request the player's attention. */
    void turnStarted() override;

    bool hasWindowFocus() const noexcept { return hasFocus_; }
    const std::shared_ptr<DesktopWindow>& getDesktopWindow() const noexcept {
        return desktopWindow_;
    }
    WindowHandle* getWindow() const noexcept { return window_; }

    /**
     * Wraps an `SDL_Window*` (passed as opaque `void*` to avoid leaking SDL headers) into a
     * [WindowHandle] supporting `SDL_FlashWindow` and Win32 `HWND` extraction when SDL2 is enabled.
     */
    static std::shared_ptr<WindowHandle> fromSdlWindow(void* sdlWindowPtr);

    /** Registers `UncivWindowListener` factory into `DesktopGame::RuntimeHooks`. */
    static void registerDesktopGameHook();

private:
    /**
     * Requests user attention when the window is unfocused.
     * Uses Win32 `FlashWindowEx` (`FLASHW_ALL`, `uCount = 3`) directly on Windows when a valid
     * native `HWND` is available, and falls back to `DesktopWindow::flash()` / `WindowHandle::flash()`
     * on other platforms.
     */
    void flashWindow();

    std::shared_ptr<DesktopWindow> desktopWindow_;
    WindowHandle* window_ = nullptr;
    std::shared_ptr<WindowHandle> ownedWindow_;
    bool hasFocus_ = true;
};

} // namespace unciv::app::desktop
