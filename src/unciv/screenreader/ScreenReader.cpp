#include "unciv/screenreader/ScreenReader.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <atomic>
#include <cstdlib>
#include <mutex>
#include <utility>

#if !defined(__EMSCRIPTEN__)
#include <thread>
#endif

namespace unciv::screenreader {

bool ScreenReaderPlatform::isScreenReaderRunning() {
    return false;
}

void ScreenReaderPlatform::say(const std::string& text, bool interrupt) {
    (void)text;
    (void)interrupt;
}

void ScreenReaderPlatform::onFocus(const ScreenReaderNode& node, const std::string& spokenText) {
    (void)node;
    say(spokenText, true);
}

ScreenReaderPlatform& ScreenReaderPlatform::none() {
    static ScreenReaderPlatform instance;
    return instance;
}

namespace {

struct ScreenReaderState {
    std::atomic<bool> enabled{false};
    bool forced = (std::getenv("UNCIV_SCREEN_READER") != nullptr);

    std::mutex configMutex;
    ScreenReaderPlatformHooks platformHooks;
    ScreenReader::PlatformProviderFn platformProvider;
    ScreenReader::AsyncRunnerFn asyncRunner;
    ScreenReader::GlThreadRunnerFn glThreadRunner;

    std::mutex checkMutex;
    std::int64_t lastCheckMillis = 0;

    std::mutex repeatMutex;
    std::string lastText;
    std::int64_t lastSpokenMillis = 0;

#if !defined(__EMSCRIPTEN__)
    std::mutex workerMutex;
    std::thread workerThread;
    std::atomic<bool> workerBusy{false};
#endif

    ~ScreenReaderState() {
#if !defined(__EMSCRIPTEN__)
        std::lock_guard<std::mutex> lock(workerMutex);
        if (workerThread.joinable()) {
            workerThread.join();
        }
#endif
    }
};

ScreenReaderState& state() {
    static ScreenReaderState instance;
    return instance;
}

void runOnGlThread(std::function<void()> task) {
    ScreenReader::GlThreadRunnerFn customGlRunner;
    {
        std::lock_guard<std::mutex> lock(state().configMutex);
        customGlRunner = state().glThreadRunner;
    }
    if (customGlRunner) {
        customGlRunner(std::move(task));
    } else {
        gdx::Gdx::app().postRunnable(std::move(task));
    }
}

void runAsyncCheck(const std::string& name, std::function<void()> task) {
    ScreenReader::AsyncRunnerFn customAsyncRunner;
    {
        std::lock_guard<std::mutex> lock(state().configMutex);
        customAsyncRunner = state().asyncRunner;
    }
    if (customAsyncRunner) {
        customAsyncRunner(name, std::move(task));
        return;
    }

#if defined(__EMSCRIPTEN__)
    (void)name;
    if (task) task();
#else
    (void)name;
    auto& st = state();
    if (st.workerBusy.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    std::lock_guard<std::mutex> lock(st.workerMutex);
    if (st.workerThread.joinable()) {
        st.workerThread.join();
    }
    st.workerThread = std::thread([&st, fn = std::move(task)]() {
        try {
            if (fn) fn();
        } catch (...) {
            // Mirror Concurrency.run: prevent unhandled background exceptions from terminating the process.
        }
        st.workerBusy.store(false, std::memory_order_release);
    });
#endif
}

} // namespace

bool ScreenReader::isEnabled() {
    return state().enabled.load(std::memory_order_acquire);
}

bool ScreenReader::isForced() {
    return state().forced;
}

ScreenReaderPlatformHooks ScreenReader::resolvePlatform() {
    std::lock_guard<std::mutex> lock(state().configMutex);
    if (state().platformProvider) {
        return state().platformProvider();
    }
    return state().platformHooks;
}

void ScreenReader::setPlatform(ScreenReaderPlatform* platform) {
    if (!platform || platform == &ScreenReaderPlatform::none()) {
        clearPlatform();
        return;
    }
    ScreenReaderPlatformHooks hooks;
    hooks.isNone = false;
    hooks.isScreenReaderRunning = [platform]() {
        return platform->isScreenReaderRunning();
    };
    hooks.say = [platform](const std::string& text, bool interrupt) {
        platform->say(text, interrupt);
    };
    hooks.onFocus = [platform](const ScreenReaderNode& node, const std::string& spokenText) {
        platform->onFocus(node, spokenText);
    };
    setPlatformHooks(std::move(hooks));
}

void ScreenReader::setPlatformHooks(ScreenReaderPlatformHooks hooks) {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().platformHooks = std::move(hooks);
}

void ScreenReader::setPlatformProvider(PlatformProviderFn provider) {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().platformProvider = std::move(provider);
}

void ScreenReader::clearPlatform() {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().platformHooks = ScreenReaderPlatformHooks{};
    state().platformProvider = nullptr;
}

void ScreenReader::setAsyncRunner(AsyncRunnerFn runner) {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().asyncRunner = std::move(runner);
}

void ScreenReader::setGlThreadRunner(GlThreadRunnerFn runner) {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().glThreadRunner = std::move(runner);
}

void ScreenReader::clearRunners() {
    std::lock_guard<std::mutex> lock(state().configMutex);
    state().asyncRunner = nullptr;
    state().glThreadRunner = nullptr;
}

void ScreenReader::reset() {
#if !defined(__EMSCRIPTEN__)
    {
        std::lock_guard<std::mutex> lock(state().workerMutex);
        if (state().workerThread.joinable()) {
            state().workerThread.join();
        }
        state().workerBusy.store(false, std::memory_order_release);
    }
#endif
    state().enabled.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(state().checkMutex);
        state().lastCheckMillis = 0;
    }
    {
        std::lock_guard<std::mutex> lock(state().repeatMutex);
        state().lastText.clear();
        state().lastSpokenMillis = 0;
    }
}

void ScreenReader::checkScreenReader(std::function<void()> onEnabled) {
    const std::int64_t now = gdx::currentTimeMillis();
    {
        std::lock_guard<std::mutex> lock(state().checkMutex);
        if (now - state().lastCheckMillis < checkInterval) return;
        state().lastCheckMillis = now;
    }

    const ScreenReaderPlatformHooks platform = resolvePlatform();
    if (platform.isNone) return;

    runAsyncCheck("Screen reader check", [platform, onEnabled = std::move(onEnabled)]() mutable {
        const bool running = state().forced ||
                             (platform.isScreenReaderRunning ? platform.isScreenReaderRunning() : false);
        if (running == state().enabled.load(std::memory_order_acquire)) return;

        runOnGlThread([running, onEnabled = std::move(onEnabled)]() {
            if (running == state().enabled.load(std::memory_order_acquire)) return;
            state().enabled.store(running, std::memory_order_release);
            if (running && onEnabled) {
                onEnabled();
            }
        });
    });
}

void ScreenReader::say(const std::string& text, bool interrupt) {
    const std::int64_t now = gdx::currentTimeMillis();
    {
        std::lock_guard<std::mutex> lock(state().repeatMutex);
        if (text == state().lastText && now - state().lastSpokenMillis < repeatInterval) {
            return;
        }
        state().lastText = text;
        state().lastSpokenMillis = now;
    }
    cleanAndSend(text, [interrupt](const std::string& spoken) {
        const ScreenReaderPlatformHooks platform = resolvePlatform();
        if (!platform.isNone && platform.say) {
            platform.say(spoken, interrupt);
        }
    });
}

void ScreenReader::focus(const ScreenReaderNode& node, const std::string& context) {
    cleanAndSend(context + node.spokenText(), [&node](const std::string& spoken) {
        const ScreenReaderPlatformHooks platform = resolvePlatform();
        if (platform.isNone) return;
        if (platform.onFocus) {
            platform.onFocus(node, spoken);
        } else if (platform.say) {
            platform.say(spoken, true);
        }
    });
}

void ScreenReader::cleanAndSend(const std::string& text,
                                const std::function<void(const std::string&)>& send) {
    if (!isEnabled()) return;
    const std::string spoken = SpokenText::clean(text);
    if (spoken.empty()) return;
    gdx::Gdx::app().debug("ScreenReader", "Screen reader: " + spoken);
    if (send) {
        send(spoken);
    }
}

} // namespace unciv::screenreader
