#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <vector>

namespace gdx {

enum class ApplicationType { Desktop, Android, iOS, WebGL, HeadlessDesktop };

class Application {
public:
    ApplicationType getType() const { return type_; }
    void setType(ApplicationType t) { type_ = t; }
    void postRunnable(std::function<void()> runnable);
    void drainRunnables();
    void exit() { shouldExit_ = true; }
    void resetExit() { shouldExit_ = false; }
    bool shouldExit() const { return shouldExit_; }
    Clipboard& getClipboard() { return clipboard_; }
    Preferences& getPreferences(const std::string& name);
    void log(const std::string& tag, const std::string& message);
    void error(const std::string& tag, const std::string& message);
    void debug(const std::string& tag, const std::string& message);

private:
    ApplicationType type_ = ApplicationType::Desktop;
    bool shouldExit_ = false;
    Clipboard clipboard_;
    std::unordered_map<std::string, std::unique_ptr<Preferences>> prefs_;
    std::mutex runnableMutex_;
    std::queue<std::function<void()>> runnables_;
};

class Graphics {
public:
    struct DisplayMode {
        int width = 1280;
        int height = 720;
        int refreshRate = 60;
        int bitsPerPixel = 32;
    };

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }
    float getDeltaTime() const { return deltaTime_; }
    int getFramesPerSecond() const { return fps_; }
    float getDensity() const { return density_; }
    bool isFullscreen() const { return fullscreen_; }
    void setTitle(const std::string& title) { title_ = title; }
    const std::string& getTitle() const { return title_; }
    bool setWindowedMode(int width, int height);
    bool setFullscreenMode(const DisplayMode& mode);
    DisplayMode getDisplayMode() const { return {width_, height_, 60, 32}; }
    std::vector<DisplayMode> getDisplayModes() const { return {getDisplayMode()}; }
    void setContinuousRendering(bool continuous) { continuous_ = continuous; }
    bool isContinuousRendering() const { return continuous_; }
    void requestRendering() { renderRequested_ = true; }
    void setVSync(bool vsync) { vsync_ = vsync; }
    void updateFrameTiming(float dt);

private:
    int width_ = 1280;
    int height_ = 720;
    float deltaTime_ = 1.0f / 60.0f;
    int fps_ = 60;
    float density_ = 1.0f;
    bool fullscreen_ = false;
    bool continuous_ = true;
    bool renderRequested_ = true;
    bool vsync_ = true;
    std::string title_ = "Unciv";
};

class Screen {
public:
    virtual ~Screen() = default;
    virtual void show() {}
    virtual void render(float delta) { (void)delta; }
    virtual void resize(int width, int height) { (void)width; (void)height; }
    virtual void pause() {}
    virtual void resume() {}
    virtual void hide() {}
    virtual void dispose() {}
};

class ApplicationListener {
public:
    virtual ~ApplicationListener() = default;
    virtual void create() {}
    virtual void resize(int width, int height) { (void)width; (void)height; }
    virtual void render() {}
    virtual void pause() {}
    virtual void resume() {}
    virtual void dispose() {}
};

class Game : public ApplicationListener {
public:
    void setScreen(std::shared_ptr<Screen> screen);
    std::shared_ptr<Screen> getScreen() const { return screen_; }
    void render() override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void dispose() override;

protected:
    std::shared_ptr<Screen> screen_;
};

// Global facade mirroring com.badlogic.gdx.Gdx.
class Gdx {
public:
    static Application& app();
    static Graphics& graphics();
    static Files& files();
    static Input& input();
    static Audio& audio();
    static Net& net();

    static bool isInitialized();
    static void initialize(bool headless = false);
    static void shutdown();
    static int runMainLoop(ApplicationListener& listener, int width = 1280, int height = 720,
                           const std::string& title = "Unciv");
};

} // namespace gdx
