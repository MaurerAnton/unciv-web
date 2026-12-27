#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Display.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::app::desktop {

/** Mirrors `com.badlogic.gdx.graphics.glutils.HdpiMode`. */
enum class HdpiMode {
    Logical,
    Pixels
};

/** Mirrors `com.badlogic.gdx.Graphics.Monitor`. */
struct Monitor {
    int virtualX = 0;
    int virtualY = 0;
    std::string name = "Primary";
    int displayIndex = 0;
};

/** Mirrors `java.awt.Insets` for desktop taskbar/dock safe-area computation. */
struct ScreenInsets {
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
};

/**
 * Mirrors the AWT `GraphicsDevice` + `GraphicsConfiguration` + `Toolkit.getScreenInsets`
 * tuple inspected by `DesktopScreenMode::getMaximumWindowBounds`.
 */
struct DisplayDeviceInfo {
    int displayModeWidth = 1280;
    int displayModeHeight = 720;
    models::metadata::GameSettings::WindowBounds configBounds{0, 0, 1280, 720};
    ScreenInsets screenInsets{0, 0, 0, 0};
};

/**
 * Cross-platform handle to the active desktop window mirroring `Lwjgl3Window`.
 */
class DesktopWindow {
public:
    virtual ~DesktopWindow() = default;

    virtual void maximizeWindow() = 0;
    virtual void restoreWindow() = 0;
    virtual void setUndecorated(bool undecorated) = 0;
    virtual void setWindowedMode(int width, int height) = 0;
    virtual void flash() = 0;
    virtual std::uintptr_t nativeWindowHandle() const noexcept { return 0; }
};

/**
 * Abstract desktop window listener interface mirroring `Lwjgl3WindowListener` / `Lwjgl3WindowAdapter`,
 * extended with `turnStarted()` for multiplayer turn notifications.
 */
class DesktopWindowListener {
public:
    virtual ~DesktopWindowListener() = default;

    virtual void created(std::shared_ptr<DesktopWindow> window) { (void)window; }
    virtual void iconified(bool isIconified) { (void)isIconified; }
    virtual void maximized(bool isMaximized) { (void)isMaximized; }
    virtual void focusLost() {}
    virtual void focusGained() {}
    virtual bool closeRequested() { return true; }
    virtual void filesDropped(const std::vector<std::string>& files) { (void)files; }
    virtual void refreshRequested() {}

    /** Asks the operating system to request the player's attention on their turn. */
    virtual void turnStarted() {}
};

/**
 * Desktop application launch configuration mirroring `Lwjgl3ApplicationConfiguration`.
 */
class DesktopApplicationConfig {
public:
    std::string title = "Unciv";
    int windowWidth = 640;
    int windowHeight = 480;
    int windowMinWidth = -1;
    int windowMinHeight = -1;
    int windowMaxWidth = -1;
    int windowMaxHeight = -1;
    HdpiMode hdpiMode = HdpiMode::Logical;
    std::vector<std::string> windowIconPaths;
    gdx::Color initialBackgroundColor = gdx::Color::BLACK;
    bool allowSoftwareOpenGL = false;
    std::shared_ptr<DesktopWindowListener> windowListener;

    void setTitle(std::string newTitle) { title = std::move(newTitle); }
    void setWindowIcon(std::vector<std::string> paths) { windowIconPaths = std::move(paths); }
    void setWindowIcon(const std::string& icon1, const std::string& icon2) {
        windowIconPaths = {icon1, icon2};
    }
    void setHdpiMode(HdpiMode mode) noexcept { hdpiMode = mode; }
    void setWindowSizeLimits(int minW, int minH, int maxW, int maxH) noexcept {
        windowMinWidth = minW;
        windowMinHeight = minH;
        windowMaxWidth = maxW;
        windowMaxHeight = maxH;
    }
    void setWindowedMode(int width, int height) noexcept {
        windowWidth = width;
        windowHeight = height;
    }
    void setInitialBackgroundColor(const gdx::Color& color) noexcept {
        initialBackgroundColor = color;
    }
    void setWindowListener(std::shared_ptr<DesktopWindowListener> listener) {
        windowListener = std::move(listener);
    }

    static Monitor getPrimaryMonitor();
    static gdx::Graphics::DisplayMode getDisplayMode(const Monitor& monitor);
};

using Lwjgl3ApplicationConfiguration = DesktopApplicationConfig;

/**
 * Desktop screen mode identifiers preserving OptionsPopup order.
 */
enum class DesktopScreenModeId : int {
    Windowed = 0,
    Fullscreen = 1,
    Borderless = 2
};

/**
 * Desktop display modes (`Windowed`, `Fullscreen`, `Borderless`) implementing `utils::ScreenMode`.
 *
 * Mirrors `com.unciv.app.desktop.DesktopScreenMode` 1:1.
 */
class DesktopScreenMode : public utils::ScreenMode {
public:
    static constexpr std::size_t ENTRY_COUNT = 3;

    /** Optional hooks for native windowing / monitor queries and test overrides. */
    struct RuntimeHooks {
        std::function<Monitor()> getPrimaryMonitor;
        std::function<gdx::Graphics::DisplayMode(const Monitor&)> getDisplayMode;
        std::function<std::vector<DisplayDeviceInfo>()> getScreenDevices;
        std::function<std::optional<models::metadata::GameSettings::WindowBounds>(const Monitor&)>
            getMaximumWindowBoundsOverride;
        std::function<std::shared_ptr<DesktopWindow>()> getWindow;
        std::function<void(bool undecorated)> setUndecorated;
        std::function<void(int width, int height)> updateConfigWindowedMode;
        std::function<void(const gdx::Graphics::DisplayMode& mode)> applyFullscreenMode;
    };

    explicit constexpr DesktopScreenMode(DesktopScreenModeId id) noexcept : id_(id) {}

    DesktopScreenModeId modeId() const noexcept { return id_; }
    int getId() const override { return static_cast<int>(id_); }
    std::string name() const;
    std::string toString() const override;
    bool hasUserSelectableSize() const override;

    void activate(models::metadata::GameSettings& settings) const;

    /**
     * Sizes the window within maximum usable desktop bounds.
     * @return `true` if window fills entire desktop (within 30px tolerance).
     */
    bool setWindowedMode(models::metadata::GameSettings& settings) const;

    bool operator==(const DesktopScreenMode& other) const noexcept { return id_ == other.id_; }
    bool operator!=(const DesktopScreenMode& other) const noexcept { return id_ != other.id_; }

    static const DesktopScreenMode& Windowed();
    static const DesktopScreenMode& Fullscreen();
    static const DesktopScreenMode& Borderless();

    static const std::array<std::shared_ptr<DesktopScreenMode>, ENTRY_COUNT>& entries();
    static const DesktopScreenMode& get(int id);
    static const DesktopScreenMode& fromId(DesktopScreenModeId id);

    /** Registers the active desktop window and config managed by HardenGdxAudio. */
    static void setActiveWindow(std::shared_ptr<DesktopWindow> window,
                                DesktopApplicationConfig* activeConfig);
    static void clearActiveWindow();

    /** Replacement for buggy `GraphicsEnvironment.maximumWindowBounds`. */
    static models::metadata::GameSettings::WindowBounds getMaximumWindowBounds();
    static models::metadata::GameSettings::WindowBounds getMaximumWindowBounds(
        const Monitor& monitor);

    /** Computes unscaled usable desktop bounds from device mode, config bounds, and insets. */
    static models::metadata::GameSettings::WindowBounds computeMaximumWindowBounds(
        const DisplayDeviceInfo& device);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::shared_ptr<DesktopWindow> getWindow();
    static void applyUndecorated(bool undecorated);

    DesktopScreenModeId id_ = DesktopScreenModeId::Windowed;
};

/**
 * Desktop implementation of `utils::PlatformDisplay`.
 *
 * Mirrors `com.unciv.app.desktop.DesktopDisplay` 1:1.
 */
class DesktopDisplay : public utils::PlatformDisplay {
public:
    DesktopDisplay() = default;
    ~DesktopDisplay() override = default;

    gdx::OrderedMap<int, std::shared_ptr<utils::ScreenMode>> getScreenModes() const override;
    void setScreenMode(int id, models::metadata::GameSettings& settings) override;
    bool hasUserSelectableSize(int id) const override;
};

} // namespace unciv::app::desktop
