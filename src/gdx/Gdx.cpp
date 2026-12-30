#include "gdx/Gdx.hpp"

#include <iostream>

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
#include <SDL.h>
#endif

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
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
    static auto* instance = new GdxContext();
    return *instance;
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
#if defined(__EMSCRIPTEN__)
    c.app.setType(headless ? ApplicationType::HeadlessDesktop : ApplicationType::WebGL);
#else
    c.app.setType(headless ? ApplicationType::HeadlessDesktop : ApplicationType::Desktop);
#endif
    c.app.resetExit();
    c.initialized = true;
}

void Gdx::shutdown() {
    SpriteBatch::setActiveSdlRenderer(nullptr);
    ctx().initialized = false;
}

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
namespace {
int mapSdlKeyToGdx(SDL_Keycode sym) {
    using K = Input::Keys;
    if (sym >= SDLK_a && sym <= SDLK_z) return K::A + static_cast<int>(sym - SDLK_a);
    if (sym >= SDLK_0 && sym <= SDLK_9) return K::NUM_0 + static_cast<int>(sym - SDLK_0);
    if (sym >= SDLK_F1 && sym <= SDLK_F12) return K::F1 + static_cast<int>(sym - SDLK_F1);
    switch (sym) {
        case SDLK_UP: return K::UP;
        case SDLK_DOWN: return K::DOWN;
        case SDLK_LEFT: return K::LEFT;
        case SDLK_RIGHT: return K::RIGHT;
        case SDLK_SPACE: return K::SPACE;
        case SDLK_RETURN: return K::ENTER;
        case SDLK_KP_ENTER: return K::NUMPAD_ENTER;
        case SDLK_ESCAPE: return K::ESCAPE;
        case SDLK_TAB: return K::TAB;
        case SDLK_BACKSPACE: return K::BACKSPACE;
        case SDLK_DELETE: return K::FORWARD_DEL;
        case SDLK_LSHIFT: return K::SHIFT_LEFT;
        case SDLK_RSHIFT: return K::SHIFT_RIGHT;
        case SDLK_LCTRL: return K::CONTROL_LEFT;
        case SDLK_RCTRL: return K::CONTROL_RIGHT;
        case SDLK_LALT: return K::ALT_LEFT;
        case SDLK_RALT: return K::ALT_RIGHT;
        case SDLK_HOME: return K::HOME;
        case SDLK_END: return K::END;
        case SDLK_PAGEUP: return K::PAGE_UP;
        case SDLK_PAGEDOWN: return K::PAGE_DOWN;
        case SDLK_COMMA: return K::COMMA;
        case SDLK_PERIOD: return K::PERIOD;
        case SDLK_SLASH: return K::SLASH;
        case SDLK_BACKSLASH: return K::BACKSLASH;
        case SDLK_SEMICOLON: return K::SEMICOLON;
        case SDLK_QUOTE: return K::APOSTROPHE;
        case SDLK_LEFTBRACKET: return K::LEFT_BRACKET;
        case SDLK_RIGHTBRACKET: return K::RIGHT_BRACKET;
        case SDLK_MINUS: return K::MINUS;
        case SDLK_EQUALS: return K::EQUALS;
        case SDLK_PLUS: return K::PLUS;
        case SDLK_BACKQUOTE: return K::GRAVE;
        case SDLK_KP_0: return K::NUMPAD_0;
        case SDLK_KP_1: return K::NUMPAD_1;
        case SDLK_KP_2: return K::NUMPAD_2;
        case SDLK_KP_3: return K::NUMPAD_3;
        case SDLK_KP_4: return K::NUMPAD_4;
        case SDLK_KP_5: return K::NUMPAD_5;
        case SDLK_KP_6: return K::NUMPAD_6;
        case SDLK_KP_7: return K::NUMPAD_7;
        case SDLK_KP_8: return K::NUMPAD_8;
        case SDLK_KP_9: return K::NUMPAD_9;
        case SDLK_KP_PLUS: return K::NUMPAD_ADD;
        case SDLK_KP_MINUS: return K::NUMPAD_SUBTRACT;
        default: return K::UNKNOWN;
    }
}

int mapSdlButtonToGdx(std::uint8_t button) {
    switch (button) {
        case SDL_BUTTON_LEFT: return Input::Buttons::LEFT;
        case SDL_BUTTON_RIGHT: return Input::Buttons::RIGHT;
        case SDL_BUTTON_MIDDLE: return Input::Buttons::MIDDLE;
        case SDL_BUTTON_X1: return Input::Buttons::BACK;
        case SDL_BUTTON_X2: return Input::Buttons::FORWARD;
        default: return Input::Buttons::LEFT;
    }
}
} // namespace
#endif

#if defined(__EMSCRIPTEN__) && !(defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS))
namespace {
struct EmscriptenLoopState {
    ApplicationListener* listener = nullptr;
};

void emscriptenTick(void* arg) {
    auto* state = static_cast<EmscriptenLoopState*>(arg);
    if (!state || !state->listener) return;
    if (Gdx::app().shouldExit()) {
        emscripten_cancel_main_loop();
        state->listener->dispose();
        Gdx::shutdown();
        return;
    }
    Gdx::graphics().updateFrameTiming(1.0f / 60.0f);
    Gdx::app().drainRunnables();
    state->listener->render();
    Gdx::input().endFrame();
}
} // namespace
#endif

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
    SpriteBatch::setActiveSdlRenderer(renderer);
    SDL_StartTextInput();

    listener.create();
    listener.resize(width, height);

    std::uint64_t lastTicks = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

    while (!app().shouldExit()) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                app().exit();
            } else if (ev.type == SDL_WINDOWEVENT) {
                if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    graphics().setWindowedMode(ev.window.data1, ev.window.data2);
                    listener.resize(ev.window.data1, ev.window.data2);
                } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    listener.pause();
                } else if (ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    listener.resume();
                }
            } else if (ev.type == SDL_KEYDOWN) {
                const int code = mapSdlKeyToGdx(ev.key.keysym.sym);
                if (code != Input::Keys::UNKNOWN) input().onKeyDown(code);
                if (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) {
                    input().onKeyTyped('\n');
                } else if (ev.key.keysym.sym == SDLK_BACKSPACE) {
                    input().onKeyTyped('\b');
                } else if (ev.key.keysym.sym == SDLK_TAB) {
                    input().onKeyTyped('\t');
                }
            } else if (ev.type == SDL_KEYUP) {
                const int code = mapSdlKeyToGdx(ev.key.keysym.sym);
                if (code != Input::Keys::UNKNOWN) input().onKeyUp(code);
            } else if (ev.type == SDL_TEXTINPUT) {
                for (const char* p = ev.text.text; *p != '\0'; ++p) {
                    input().onKeyTyped(*p);
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                input().onTouchDown(ev.button.x, ev.button.y, 0,
                                    mapSdlButtonToGdx(ev.button.button));
            } else if (ev.type == SDL_MOUSEBUTTONUP) {
                input().onTouchUp(ev.button.x, ev.button.y, 0,
                                  mapSdlButtonToGdx(ev.button.button));
            } else if (ev.type == SDL_MOUSEMOTION) {
                if (input().isTouched()) {
                    input().onTouchDragged(ev.motion.x, ev.motion.y, 0);
                } else {
                    input().onMouseMoved(ev.motion.x, ev.motion.y);
                }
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

    SDL_StopTextInput();
    listener.dispose();
    SpriteBatch::setActiveSdlRenderer(nullptr);
    if (renderer) SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    shutdown();
    return 0;
#elif defined(__EMSCRIPTEN__)
    listener.create();
    listener.resize(width, height);
    static EmscriptenLoopState loopState;
    loopState.listener = &listener;
    emscripten_set_main_loop_arg(emscriptenTick, &loopState, 0, 1);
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
