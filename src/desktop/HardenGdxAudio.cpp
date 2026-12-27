#include "desktop/HardenGdxAudio.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>
#endif

namespace unciv::app::desktop {

namespace {

std::atomic<HardenGdxAudio*> gCurrentHardenGdxAudio{nullptr};

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)

class SdlDesktopWindow final : public DesktopWindow {
public:
    explicit SdlDesktopWindow(SDL_Window* window) noexcept : window_(window) {}

    void maximizeWindow() override {
        if (window_) {
            SDL_MaximizeWindow(window_);
        }
    }

    void restoreWindow() override {
        if (window_) {
            SDL_RestoreWindow(window_);
        }
    }

    void setUndecorated(bool undecorated) override {
        if (window_) {
            SDL_SetWindowBordered(window_, undecorated ? SDL_FALSE : SDL_TRUE);
        }
    }

    void setWindowedMode(int width, int height) override {
        if (window_) {
            SDL_SetWindowFullscreen(window_, 0);
            SDL_SetWindowSize(window_, std::max(1, width), std::max(1, height));
        }
    }

    void flash() override {
#if SDL_VERSION_ATLEAST(2, 0, 16)
        if (window_) {
            SDL_FlashWindow(window_, SDL_FLASH_BRIEFLY);
        }
#endif
    }

    std::uintptr_t nativeWindowHandle() const noexcept override {
        return reinterpret_cast<std::uintptr_t>(window_);
    }

    void invalidate() noexcept { window_ = nullptr; }

private:
    SDL_Window* window_ = nullptr;
};

#endif

class HeadlessDesktopWindow final : public DesktopWindow {
public:
    void maximizeWindow() override { maximized_ = true; }
    void restoreWindow() override { maximized_ = false; }
    void setUndecorated(bool undecorated) override { undecorated_ = undecorated; }
    void setWindowedMode(int width, int height) override {
        width_ = std::max(1, width);
        height_ = std::max(1, height);
    }
    void flash() override {}

    bool isMaximized() const noexcept { return maximized_; }
    bool isUndecorated() const noexcept { return undecorated_; }
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }

private:
    bool maximized_ = false;
    bool undecorated_ = false;
    int width_ = 1280;
    int height_ = 720;
};

} // namespace

// ============================================================================
// OpenALMusic
// ============================================================================

OpenALMusic::OpenALMusic(OpenALLwjgl3Audio* audio, std::string path)
    : gdx::Music(std::move(path)), audio_(audio) {}

void OpenALMusic::update() {
    if (updateHandler_) {
        updateHandler_();
    }
}

void OpenALMusic::stop() {
    gdx::Music::stop();
    if (audio_ != nullptr) {
        audio_->removeMusic(this);
    }
}

void OpenALMusic::dispose() {
    stop();
    gdx::Music::dispose();
}

void OpenALMusic::setUpdateHandler(std::function<void()> handler) {
    updateHandler_ = std::move(handler);
}

// ============================================================================
// OpenALLwjgl3Audio
// ============================================================================

std::shared_ptr<OpenALMusic> OpenALLwjgl3Audio::newOpenALMusic(const gdx::FileHandle& file) {
    auto item = std::make_shared<OpenALMusic>(this, file.path());
    if (!noDevice_) {
        music_.push_back(item);
    }
    return item;
}

void OpenALLwjgl3Audio::addMusic(const std::shared_ptr<OpenALMusic>& item) {
    if (!item || noDevice_) {
        return;
    }
    if (std::find(music_.begin(), music_.end(), item) == music_.end()) {
        music_.push_back(item);
    }
}

void OpenALLwjgl3Audio::removeMusic(const OpenALMusic* item) {
    if (!item) {
        return;
    }
    auto it = std::remove_if(
        music_.begin(),
        music_.end(),
        [item](const std::shared_ptr<OpenALMusic>& entry) { return entry.get() == item; });
    music_.erase(it, music_.end());
}

void OpenALLwjgl3Audio::update() {
    if (noDevice_) {
        return;
    }
    for (std::size_t i = 0; i < music_.size(); ++i) {
        if (music_[i]) {
            music_[i]->update();
        }
    }
}

void OpenALLwjgl3Audio::dispose() {
    std::vector<std::shared_ptr<OpenALMusic>> copy = music_;
    for (const auto& item : copy) {
        if (item) {
            item->dispose();
        }
    }
    music_.clear();
}

// ============================================================================
// HardenGdxAudio::HardenedGdxAudio
// ============================================================================

HardenGdxAudio::HardenedGdxAudio::HardenedGdxAudio(HardenGdxAudio& outer) : outer_(outer) {}

void HardenGdxAudio::HardenedGdxAudio::update() {
    if (noDevice_) {
        return;
    }
    // Preserve upstream loop semantics: test against current `music_.size()` on every iteration
    // because `item->dispose()` calls `stop()` which removes the item from `music_`.
    std::size_t i = 0;
    while (i < music_.size()) {
        std::shared_ptr<OpenALMusic> item = music_[i];
        try {
            if (item) {
                item->update();
            }
        } catch (...) {
            const std::exception_ptr ex = std::current_exception();
            if (item) {
                item->dispose(); // Calls stop() which removes item from music_
            }
            const ExceptionHandler handler = outer_.getExceptionHandler();
            if (handler) {
                handler(ex, item);
            }
        }
        ++i;
    }

    const UpdateCallback callback = outer_.getUpdateCallback();
    if (callback) {
        callback();
    }
}

// ============================================================================
// HardenGdxAudio
// ============================================================================

HardenGdxAudio::HardenGdxAudio(gdx::ApplicationListener& game,
                               DesktopApplicationConfig config,
                               bool autoRun)
    : game_(game), config_(std::move(config)) {
    audio_ = createAudio(&config_);
    if (autoRun) {
        exitCode_ = run();
    }
}

HardenGdxAudio::~HardenGdxAudio() {
    HardenGdxAudio* expected = this;
    gCurrentHardenGdxAudio.compare_exchange_strong(expected, nullptr, std::memory_order_acq_rel);
    if (audio_) {
        audio_->dispose();
    }
}

std::unique_ptr<HardenGdxAudio::HardenedGdxAudio> HardenGdxAudio::createAudio(
    const DesktopApplicationConfig* config) {
    (void)config;
    return std::make_unique<HardenedGdxAudio>(*this);
}

void HardenGdxAudio::installHooks(UpdateCallback updateCallback,
                                  ExceptionHandler exceptionHandler) {
    std::lock_guard<std::mutex> lock(hooksMutex_);
    updateCallback_ = std::move(updateCallback);
    exceptionHandler_ = std::move(exceptionHandler);
}

AwtClipboard& HardenGdxAudio::getClipboard() {
    if (!awtClipboard_) {
        awtClipboard_ = std::make_unique<AwtClipboard>();
    }
    return *awtClipboard_;
}

HardenGdxAudio* HardenGdxAudio::current() noexcept {
    return gCurrentHardenGdxAudio.load(std::memory_order_acquire);
}

HardenGdxAudio::UpdateCallback HardenGdxAudio::getUpdateCallback() const {
    std::lock_guard<std::mutex> lock(hooksMutex_);
    return updateCallback_;
}

HardenGdxAudio::ExceptionHandler HardenGdxAudio::getExceptionHandler() const {
    std::lock_guard<std::mutex> lock(hooksMutex_);
    return exceptionHandler_;
}

int HardenGdxAudio::run() {
    if (hasRun_) {
        return exitCode_;
    }
    hasRun_ = true;

    struct ActiveAppGuard {
        HardenGdxAudio* previous = nullptr;
        explicit ActiveAppGuard(HardenGdxAudio* self) {
            previous = gCurrentHardenGdxAudio.exchange(self, std::memory_order_acq_rel);
        }
        ~ActiveAppGuard() {
            DesktopScreenMode::clearActiveWindow();
            gCurrentHardenGdxAudio.store(previous, std::memory_order_release);
        }
    } activeGuard(this);

    const int initWidth = std::max(1, config_.windowWidth);
    const int initHeight = std::max(1, config_.windowHeight);

    gdx::Gdx::initialize(false);
    gdx::Gdx::graphics().setTitle(config_.title);
    gdx::Gdx::graphics().setWindowedMode(initWidth, initHeight);

#if defined(UNCIV_USE_SDL2) && !defined(UNCIV_HEADLESS)
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) == 0) {
        SDL_Window* window = SDL_CreateWindow(
            config_.title.c_str(),
            SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED,
            initWidth,
            initHeight,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);

        if (window) {
            if (config_.windowMinWidth > 0 && config_.windowMinHeight > 0) {
                SDL_SetWindowMinimumSize(window, config_.windowMinWidth, config_.windowMinHeight);
            }
            if (config_.windowMaxWidth > 0 && config_.windowMaxHeight > 0) {
                SDL_SetWindowMaximumSize(window, config_.windowMaxWidth, config_.windowMaxHeight);
            }

            auto desktopWin = std::make_shared<SdlDesktopWindow>(window);
            DesktopScreenMode::setActiveWindow(desktopWin, &config_);
            if (config_.windowListener) {
                config_.windowListener->created(desktopWin);
            }

            SDL_Renderer* renderer = SDL_CreateRenderer(
                window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

            game_.create();
            game_.resize(initWidth, initHeight);

            std::uint64_t lastTicks = SDL_GetPerformanceCounter();
            const double freq = static_cast<double>(SDL_GetPerformanceFrequency());

            const auto toByte = [](float c) -> std::uint8_t {
                return static_cast<std::uint8_t>(
                    gdx::MathUtils::clamp(static_cast<int>(std::lround(c * 255.0f)), 0, 255));
            };

            while (!gdx::Gdx::app().shouldExit()) {
                SDL_Event ev;
                while (SDL_PollEvent(&ev)) {
                    if (ev.type == SDL_QUIT) {
                        if (!config_.windowListener || config_.windowListener->closeRequested()) {
                            gdx::Gdx::app().exit();
                        }
                    } else if (ev.type == SDL_WINDOWEVENT) {
                        switch (ev.window.event) {
                            case SDL_WINDOWEVENT_SIZE_CHANGED:
                                gdx::Gdx::graphics().setWindowedMode(
                                    ev.window.data1, ev.window.data2);
                                game_.resize(ev.window.data1, ev.window.data2);
                                break;
                            case SDL_WINDOWEVENT_FOCUS_GAINED:
                                if (config_.windowListener) {
                                    config_.windowListener->focusGained();
                                }
                                break;
                            case SDL_WINDOWEVENT_FOCUS_LOST:
                                if (config_.windowListener) {
                                    config_.windowListener->focusLost();
                                }
                                break;
                            case SDL_WINDOWEVENT_MINIMIZED:
                                if (config_.windowListener) {
                                    config_.windowListener->iconified(true);
                                }
                                break;
                            case SDL_WINDOWEVENT_RESTORED:
                                if (config_.windowListener) {
                                    config_.windowListener->iconified(false);
                                    config_.windowListener->maximized(false);
                                }
                                break;
                            case SDL_WINDOWEVENT_MAXIMIZED:
                                if (config_.windowListener) {
                                    config_.windowListener->maximized(true);
                                }
                                break;
                            case SDL_WINDOWEVENT_EXPOSED:
                                if (config_.windowListener) {
                                    config_.windowListener->refreshRequested();
                                }
                                break;
                            default:
                                break;
                        }
                    } else if (ev.type == SDL_DROPFILE && ev.drop.file != nullptr) {
                        if (config_.windowListener) {
                            config_.windowListener->filesDropped({std::string(ev.drop.file)});
                        }
                        SDL_free(ev.drop.file);
                    } else if (ev.type == SDL_MOUSEBUTTONDOWN) {
                        gdx::Gdx::input().onTouchDown(
                            ev.button.x, ev.button.y, 0, ev.button.button - 1);
                    } else if (ev.type == SDL_MOUSEBUTTONUP) {
                        gdx::Gdx::input().onTouchUp(
                            ev.button.x, ev.button.y, 0, ev.button.button - 1);
                    } else if (ev.type == SDL_MOUSEMOTION) {
                        gdx::Gdx::input().onMouseMoved(ev.motion.x, ev.motion.y);
                    } else if (ev.type == SDL_MOUSEWHEEL) {
                        gdx::Gdx::input().onScrolled(
                            static_cast<float>(ev.wheel.x), static_cast<float>(ev.wheel.y));
                    }
                }

                const std::uint64_t now = SDL_GetPerformanceCounter();
                const float dt = freq > 0.0 ? static_cast<float>((now - lastTicks) / freq) : (1.0f / 60.0f);
                lastTicks = now;

                gdx::Gdx::graphics().updateFrameTiming(dt);
                if (audio_) {
                    audio_->update();
                }
                gdx::Gdx::app().drainRunnables();

                if (renderer) {
                    const gdx::Color& bg = config_.initialBackgroundColor;
                    SDL_SetRenderDrawColor(
                        renderer, toByte(bg.r), toByte(bg.g), toByte(bg.b), toByte(bg.a));
                    SDL_RenderClear(renderer);
                }
                game_.render();
                if (renderer) {
                    SDL_RenderPresent(renderer);
                }
                gdx::Gdx::input().endFrame();
            }

            game_.dispose();
            if (audio_) {
                audio_->dispose();
            }
            desktopWin->invalidate();
            if (renderer) {
                SDL_DestroyRenderer(renderer);
            }
            SDL_DestroyWindow(window);
            SDL_Quit();
            gdx::Gdx::shutdown();
            exitCode_ = 0;
            return exitCode_;
        }
        SDL_Quit();
    }
#endif

    // Headless / Emscripten single-pass lifecycle fallback when no native SDL2 window is created.
    auto headlessWin = std::make_shared<HeadlessDesktopWindow>();
    headlessWin->setWindowedMode(initWidth, initHeight);
    DesktopScreenMode::setActiveWindow(headlessWin, &config_);
    if (config_.windowListener) {
        config_.windowListener->created(headlessWin);
    }

    game_.create();
    game_.resize(initWidth, initHeight);
    if (audio_) {
        audio_->update();
    }
    gdx::Gdx::app().drainRunnables();
    game_.render();
    game_.dispose();
    if (audio_) {
        audio_->dispose();
    }
    gdx::Gdx::shutdown();
    exitCode_ = 0;
    return exitCode_;
}

} // namespace unciv::app::desktop
