#include "desktop/DesktopDisplay.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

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

struct DesktopDisplayState {
    std::mutex mutex;
    DesktopScreenMode::RuntimeHooks hooks;
    std::shared_ptr<DesktopWindow> activeWindow;
    DesktopApplicationConfig* activeConfig = nullptr;
};

DesktopDisplayState& displayState() {
    static DesktopDisplayState state;
    return state;
}

#if defined(_WIN32)
std::optional<models::metadata::GameSettings::WindowBounds> queryWin32WorkArea() {
    HMODULE user32 = ::LoadLibraryA("user32.dll");
    if (!user32) {
        return std::nullopt;
    }
    using SystemParametersInfoAFn = BOOL(WINAPI*)(UINT, UINT, PVOID, UINT);
    auto spi = reinterpret_cast<SystemParametersInfoAFn>(
        ::GetProcAddress(user32, "SystemParametersInfoA"));
    if (!spi) {
        return std::nullopt;
    }
    RECT rc{};
    if (spi(SPI_GETWORKAREA, 0, &rc, 0) == FALSE) {
        return std::nullopt;
    }
    const int width = static_cast<int>(rc.right - rc.left);
    const int height = static_cast<int>(rc.bottom - rc.top);
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }
    return models::metadata::GameSettings::WindowBounds{
        static_cast<int>(rc.left),
        static_cast<int>(rc.top),
        width,
        height
    };
}
#endif

} // namespace

// ============================================================================
// DesktopApplicationConfig
// ============================================================================

Monitor DesktopApplicationConfig::getPrimaryMonitor() {
    const DesktopScreenMode::RuntimeHooks hooks = DesktopScreenMode::getRuntimeHooks();
    if (hooks.getPrimaryMonitor) {
        return hooks.getPrimaryMonitor();
    }

    Monitor mon;
    mon.displayIndex = 0;
    mon.virtualX = 0;
    mon.virtualY = 0;
    mon.name = "Primary";

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0 && SDL_GetNumVideoDisplays() > 0) {
        SDL_Rect bounds{};
        if (SDL_GetDisplayBounds(0, &bounds) == 0) {
            mon.virtualX = bounds.x;
            mon.virtualY = bounds.y;
        }
        if (const char* dispName = SDL_GetDisplayName(0)) {
            mon.name = dispName;
        }
    }
#endif

    return mon;
}

gdx::Graphics::DisplayMode DesktopApplicationConfig::getDisplayMode(const Monitor& monitor) {
    const DesktopScreenMode::RuntimeHooks hooks = DesktopScreenMode::getRuntimeHooks();
    if (hooks.getDisplayMode) {
        return hooks.getDisplayMode(monitor);
    }

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0 &&
        monitor.displayIndex >= 0 &&
        monitor.displayIndex < SDL_GetNumVideoDisplays()) {
        SDL_DisplayMode sdlMode{};
        if (SDL_GetDesktopDisplayMode(monitor.displayIndex, &sdlMode) == 0 &&
            sdlMode.w > 0 && sdlMode.h > 0) {
            gdx::Graphics::DisplayMode mode;
            mode.width = sdlMode.w;
            mode.height = sdlMode.h;
            mode.refreshRate = sdlMode.refresh_rate > 0 ? sdlMode.refresh_rate : 60;
            mode.bitsPerPixel = 32;
            return mode;
        }
    }
#endif

#if defined(_WIN32)
    if (const auto workArea = queryWin32WorkArea()) {
        gdx::Graphics::DisplayMode mode;
        mode.width = workArea->width;
        mode.height = workArea->height;
        mode.refreshRate = 60;
        mode.bitsPerPixel = 32;
        return mode;
    }
#endif

    return gdx::Gdx::graphics().getDisplayMode();
}

// ============================================================================
// DesktopScreenMode
// ============================================================================

void DesktopScreenMode::setRuntimeHooks(RuntimeHooks hooks) {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.hooks = std::move(hooks);
}

DesktopScreenMode::RuntimeHooks DesktopScreenMode::getRuntimeHooks() {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.hooks;
}

void DesktopScreenMode::resetRuntimeHooks() {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.hooks = RuntimeHooks{};
}

void DesktopScreenMode::setActiveWindow(std::shared_ptr<DesktopWindow> window,
                                        DesktopApplicationConfig* activeConfig) {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.activeWindow = std::move(window);
    st.activeConfig = activeConfig;
}

void DesktopScreenMode::clearActiveWindow() {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.activeWindow.reset();
    st.activeConfig = nullptr;
}

std::shared_ptr<DesktopWindow> DesktopScreenMode::getWindow() {
    auto& st = displayState();
    std::lock_guard<std::mutex> lock(st.mutex);
    if (st.hooks.getWindow) {
        return st.hooks.getWindow();
    }
    return st.activeWindow;
}

void DesktopScreenMode::applyUndecorated(bool undecorated) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setUndecorated) {
        hooks.setUndecorated(undecorated);
    }
    if (const auto win = getWindow()) {
        win->setUndecorated(undecorated);
    }
}

std::string DesktopScreenMode::name() const {
    switch (id_) {
        case DesktopScreenModeId::Windowed:
            return "Windowed";
        case DesktopScreenModeId::Fullscreen:
            return "Fullscreen";
        case DesktopScreenModeId::Borderless:
            return "Borderless";
    }
    return "Windowed";
}

std::string DesktopScreenMode::toString() const {
    return models::translations::tr(name());
}

bool DesktopScreenMode::hasUserSelectableSize() const {
    switch (id_) {
        case DesktopScreenModeId::Windowed:
        case DesktopScreenModeId::Borderless:
            return true;
        case DesktopScreenModeId::Fullscreen:
            return false;
    }
    return true;
}

void DesktopScreenMode::activate(models::metadata::GameSettings& settings) const {
    switch (id_) {
        case DesktopScreenModeId::Windowed: {
            applyUndecorated(false);
            const bool isFillingDesktop = setWindowedMode(settings);
            if (isFillingDesktop) {
                if (const auto win = getWindow()) {
                    win->maximizeWindow();
                }
            }
            break;
        }
        case DesktopScreenModeId::Fullscreen: {
            const gdx::Graphics::DisplayMode mode = gdx::Gdx::graphics().getDisplayMode();
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.applyFullscreenMode) {
                hooks.applyFullscreenMode(mode);
            }
            gdx::Gdx::graphics().setFullscreenMode(mode);
            break;
        }
        case DesktopScreenModeId::Borderless: {
            if (const auto win = getWindow()) {
                win->restoreWindow();
            }
            applyUndecorated(true);
            (void)setWindowedMode(settings);
            break;
        }
    }
}

bool DesktopScreenMode::setWindowedMode(models::metadata::GameSettings& settings) const {
    const models::metadata::GameSettings::WindowBounds maximumWindowBounds =
        getMaximumWindowBounds();

    // Make sure an inappropriate saved size does not make the window unusable.
    const models::metadata::GameSettings::WindowState coerced =
        settings.windowState.coerceIn(maximumWindowBounds);
    const int width = coerced.width;
    const int height = coerced.height;

    // Synchronize the active launch configuration (mirrors DesktopDisplay.kt's Lwjgl3Application
    // config update kludge so moving/minimizing the window does not revert its dimensions).
    {
        auto& st = displayState();
        std::lock_guard<std::mutex> lock(st.mutex);
        if (st.activeConfig != nullptr) {
            st.activeConfig->setWindowedMode(width, height);
        }
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.updateConfigWindowedMode) {
        hooks.updateConfigWindowedMode(width, height);
    }

    if (const auto win = getWindow()) {
        win->setWindowedMode(width, height);
    }
    gdx::Gdx::graphics().setWindowedMode(width, height);

    const int widthDiff = maximumWindowBounds.width - width;
    const int heightDiff = maximumWindowBounds.height - height;
    constexpr int tolerance = 30;
    return widthDiff <= tolerance && heightDiff <= tolerance;
}

const DesktopScreenMode& DesktopScreenMode::Windowed() {
    static const DesktopScreenMode instance(DesktopScreenModeId::Windowed);
    return instance;
}

const DesktopScreenMode& DesktopScreenMode::Fullscreen() {
    static const DesktopScreenMode instance(DesktopScreenModeId::Fullscreen);
    return instance;
}

const DesktopScreenMode& DesktopScreenMode::Borderless() {
    static const DesktopScreenMode instance(DesktopScreenModeId::Borderless);
    return instance;
}

const std::array<std::shared_ptr<DesktopScreenMode>, DesktopScreenMode::ENTRY_COUNT>&
DesktopScreenMode::entries() {
    static const std::array<std::shared_ptr<DesktopScreenMode>, ENTRY_COUNT> list = {
        std::make_shared<DesktopScreenMode>(DesktopScreenModeId::Windowed),
        std::make_shared<DesktopScreenMode>(DesktopScreenModeId::Fullscreen),
        std::make_shared<DesktopScreenMode>(DesktopScreenModeId::Borderless)
    };
    return list;
}

const DesktopScreenMode& DesktopScreenMode::get(int id) {
    const auto& list = entries();
    if (id < 0 || static_cast<std::size_t>(id) >= list.size()) {
        throw std::out_of_range("Invalid DesktopScreenMode id: " + std::to_string(id));
    }
    return *list[static_cast<std::size_t>(id)];
}

const DesktopScreenMode& DesktopScreenMode::fromId(DesktopScreenModeId id) {
    return get(static_cast<int>(id));
}

models::metadata::GameSettings::WindowBounds DesktopScreenMode::getMaximumWindowBounds() {
    return getMaximumWindowBounds(DesktopApplicationConfig::getPrimaryMonitor());
}

models::metadata::GameSettings::WindowBounds DesktopScreenMode::getMaximumWindowBounds(
    const Monitor& monitor) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getMaximumWindowBoundsOverride) {
        if (const auto overridden = hooks.getMaximumWindowBoundsOverride(monitor)) {
            return *overridden;
        }
    }

    // Identify matching graphics device configuration when screen devices are supplied.
    if (hooks.getScreenDevices) {
        const std::vector<DisplayDeviceInfo> devices = hooks.getScreenDevices();
        for (const DisplayDeviceInfo& device : devices) {
            if (device.configBounds.x == monitor.virtualX &&
                device.configBounds.y == monitor.virtualY) {
                return computeMaximumWindowBounds(device);
            }
        }
    }

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0 &&
        monitor.displayIndex >= 0 &&
        monitor.displayIndex < SDL_GetNumVideoDisplays()) {
        SDL_Rect usable{};
        if (SDL_GetDisplayUsableBounds(monitor.displayIndex, &usable) == 0 &&
            usable.w > 0 && usable.h > 0) {
            return models::metadata::GameSettings::WindowBounds{
                usable.x, usable.y, usable.w, usable.h};
        }
        SDL_Rect full{};
        if (SDL_GetDisplayBounds(monitor.displayIndex, &full) == 0 &&
            full.w > 0 && full.h > 0) {
            return models::metadata::GameSettings::WindowBounds{
                full.x, full.y, full.w, full.h};
        }
    }
#endif

#if defined(_WIN32)
    if (monitor.displayIndex == 0) {
        if (const auto workArea = queryWin32WorkArea()) {
            return *workArea;
        }
    }
#endif

    // Fallback should that fail (without insets).
    const gdx::Graphics::DisplayMode mode = DesktopApplicationConfig::getDisplayMode(monitor);
    return models::metadata::GameSettings::WindowBounds{
        monitor.virtualX, monitor.virtualY, mode.width, mode.height};
}

models::metadata::GameSettings::WindowBounds DesktopScreenMode::computeMaximumWindowBounds(
    const DisplayDeviceInfo& device) {
    const int displayWidth = device.displayModeWidth;
    const int displayHeight = device.displayModeHeight;
    const auto& bounds = device.configBounds;

    const double scalePercent = (bounds.width > 0)
        ? (std::round(static_cast<double>(displayWidth) /
                      static_cast<double>(bounds.width) * 100.0) * 0.01)
        : 1.0;

    const int unscaledInsetLeft =
        static_cast<int>(std::lround(static_cast<double>(device.screenInsets.left) * scalePercent));
    const int unscaledInsetRight =
        static_cast<int>(std::lround(static_cast<double>(device.screenInsets.right) * scalePercent));
    const int unscaledInsetTop =
        static_cast<int>(std::lround(static_cast<double>(device.screenInsets.top) * scalePercent));
    const int unscaledInsetBottom =
        static_cast<int>(std::lround(static_cast<double>(device.screenInsets.bottom) * scalePercent));

    return models::metadata::GameSettings::WindowBounds{
        bounds.x + unscaledInsetLeft,
        bounds.y + unscaledInsetTop,
        displayWidth - unscaledInsetLeft - unscaledInsetRight,
        displayHeight - unscaledInsetTop - unscaledInsetBottom
    };
}

// ============================================================================
// DesktopDisplay
// ============================================================================

gdx::OrderedMap<int, std::shared_ptr<utils::ScreenMode>> DesktopDisplay::getScreenModes() const {
    gdx::OrderedMap<int, std::shared_ptr<utils::ScreenMode>> result;
    for (const auto& entry : DesktopScreenMode::entries()) {
        result.insertOrAssign(entry->getId(), entry);
    }
    return result;
}

void DesktopDisplay::setScreenMode(int id, models::metadata::GameSettings& settings) {
    DesktopScreenMode::get(id).activate(settings);
}

bool DesktopDisplay::hasUserSelectableSize(int id) const {
    return DesktopScreenMode::get(id).hasUserSelectableSize();
}

} // namespace unciv::app::desktop
