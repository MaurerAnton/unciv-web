#include "gdx/Gdx.hpp"

#include <iostream>

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
#include <SDL.h>
#endif

namespace gdx {

void Application::postRunnable(std::function<void()> runnable) {
    if (!runnable) return;
    std::lock_guard<std::mutex> lock(runnableMutex_);
    runnables_.push(std::move(runnable));
}

void Application::drainRunnables() {
    std::queue<std::function<void()>> local;
    {
        std::lock_guard<std::mutex> lock(runnableMutex_);
        std::swap(local, runnables_);
    }
    while (!local.empty()) {
        auto fn = std::move(local.front());
        local.pop();
        if (fn) fn();
    }
}

Preferences& Application::getPreferences(const std::string& name) {
    auto it = prefs_.find(name);
    if (it == prefs_.end()) {
        it = prefs_.emplace(name, std::make_unique<Preferences>(name)).first;
    }
    return *it->second;
}

void Application::log(const std::string& tag, const std::string& message) {
    std::cout << "[" << tag << "] " << message << "\n";
}

void Application::error(const std::string& tag, const std::string& message) {
    std::cerr << "[ERROR][" << tag << "] " << message << "\n";
}

void Application::debug(const std::string& tag, const std::string& message) {
    std::cout << "[DEBUG][" << tag << "] " << message << "\n";
}

bool Graphics::setWindowedMode(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    fullscreen_ = false;
    return true;
}

bool Graphics::setFullscreenMode(const DisplayMode& mode) {
    width_ = std::max(1, mode.width);
    height_ = std::max(1, mode.height);
    fullscreen_ = true;
    return true;
}

void Graphics::updateFrameTiming(float dt) {
    deltaTime_ = std::max(0.0001f, dt);
    fps_ = static_cast<int>(1.0f / deltaTime_);
}

void Game::setScreen(std::shared_ptr<Screen> screen) {
    if (screen_) screen_->hide();
    screen_ = std::move(screen);
    if (screen_) {
        screen_->show();
        screen_->resize(Gdx::graphics().getWidth(), Gdx::graphics().getHeight());
    }
}

void Game::render() {
    if (screen_) screen_->render(Gdx::graphics().getDeltaTime());
}

void Game::resize(int width, int height) {
    if (screen_) screen_->resize(width, height);
}

void Game::pause() {
    if (screen_) screen_->pause();
}

void Game::resume() {
    if (screen_) screen_->resume();
}

void Game::dispose() {
    if (screen_) {
        screen_->hide();
        screen_->dispose();
        screen_.reset();
    }
}

namespace {
struct GdxContext {
    Application app;
    Graphics graphics;
    Files files;
    Input input;
    Audio audio;
    Net net;
    bool initialized = false;
};

GdxContext& ctx() {
    static GdxContext instance;
    return instance;
}
} // namespace

Application& Gdx::app() { return ctx().app; }
Graphics& Gdx::graphics() { return ctx().graphics; }
Files& Gdx::files() { return ctx().files; }
Input& Gdx::input() { return ctx().input; }
Audio& Gdx::audio() { return ctx().audio; }
Net& Gdx::net() { return ctx().net; }
bool Gdx::isInitialized() { return ctx().initialized; }

void Gdx::initialize(bool headless) {
    auto& c = ctx();
    c.app.setType(headless ? ApplicationType::HeadlessDesktop : ApplicationType::Desktop);
    c.initialized = true;
}

void Gdx::shutdown() {
    ctx().initialized = false;
}

int Gdx::runMainLoop(ApplicationListener& listener, int width, int height, const std::string& title) {
    initialize(false);
    graphics().setTitle(title);
    graphics().setWindowedMode(width, height);

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        app().error("Gdx", std::string("SDL_Init failed: ") + SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow(
        title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        width, height, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!window) {
        SDL_Quit();
        return 1;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    listener.create();
    listener.resize(width, height);

    std::uint64_t lastTicks = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (!app().shouldExit()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                app().exit();
            } else if (ev.type == SDL_WINDOWEVENT &&
                       ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                graphics().setWindowedMode(ev.window.data1, ev.window.data2);
                listener.resize(ev.window.data1, ev.window.data2);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                input().onTouchDown(ev.button.x, ev.button.y, 0, ev.button.button - 1);
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                input().onTouchUp(ev.button.x, ev.button.y, 0, ev.button.button - 1);
            } else if (ev.type == SDL_MOUSEMOTION) {
                input().onMouseMoved(ev.motion.x, ev.motion.y);
            } else if (ev.type == SDL_MOUSEWHEEL) {
                input().onScrolled(static_cast<float>(ev.wheel.x), static_cast<float>(ev.wheel.y));
            }
        }
        const std::uint64_t now = SDL_GetPerformanceCounter();
        const float dt = static_cast<float>((now - lastTicks) / freq);
        lastTicks = now;
        graphics().updateFrameTiming(dt);
        app().drainRunnables();

        if (renderer) {
            SDL_SetRenderDrawColor(renderer, 16, 24, 38, 255);
            SDL_RenderClear(renderer);
        }
        listener.render();
        if (renderer) SDL_RenderPresent(renderer);
        input().endFrame();
    }

    listener.dispose();
    if (renderer) SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    shutdown();
    return 0;
#else
    listener.create();
    listener.resize(width, height);
    app().drainRunnables();
    listener.render();
    listener.dispose();
    shutdown();
    return 0;
#endif
}

} // namespace gdx
