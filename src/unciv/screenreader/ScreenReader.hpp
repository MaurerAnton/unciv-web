#pragma once

#include "unciv/screenreader/ScreenReaderNode.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::screenreader {

/// Platform screen reader interface mirroring com.unciv.utils.PlatformScreenReader.
/// Concrete platform backends (or unciv::utils::PlatformScreenReader via the template adapter)
/// can be connected to ScreenReader at runtime.
class ScreenReaderPlatform {
public:
    virtual ~ScreenReaderPlatform() = default;

    /// Whether a screen reader is running right now. Called off the GL thread.
    virtual bool isScreenReaderRunning();

    /// Speak already-translated text.
    virtual void say(const std::string& text, bool interrupt);

    /// The player moved focus to node; spokenText is its description with optional context.
    virtual void onFocus(const ScreenReaderNode& node, const std::string& spokenText);

    /// No-op sentinel backend corresponding to PlatformScreenReader.None.
    static ScreenReaderPlatform& none();
};

/// Callback bundle used internally to connect any PlatformScreenReader implementation
/// without hard header coupling across packages.
struct ScreenReaderPlatformHooks {
    std::function<bool()> isScreenReaderRunning;
    std::function<void(const std::string& text, bool interrupt)> say;
    std::function<void(const ScreenReaderNode& node, const std::string& spokenText)> onFocus;
    bool isNone = true;
};

/// Screen reader support: makes Unciv playable without seeing the screen.
///
/// - ScreenReaderUi collects the controls on screen as ScreenReaderNodes,
///   and ScreenReaderController moves between them.
/// - Each platform passes announcements to its screen reader through ScreenReaderPlatform /
///   unciv::utils::PlatformScreenReader.
class ScreenReader {
public:
    using PlatformProviderFn = std::function<ScreenReaderPlatformHooks()>;
    using AsyncRunnerFn = std::function<void(const std::string& name, std::function<void()> task)>;
    using GlThreadRunnerFn = std::function<void(std::function<void()> task)>;

    static constexpr std::int64_t checkInterval = 2000;
    /// The same announcement again within this time is a double trigger. Moving the focus always speaks.
    static constexpr std::int64_t repeatInterval = 500;

    /// Whether screen reader support is on: only while a screen reader is running, or when forced
    /// by setting the environment variable UNCIV_SCREEN_READER.
    /// While off, the game is unchanged: no speech, and Tab or Enter do what they always do.
    static bool isEnabled();

    /// Whether UNCIV_SCREEN_READER environment variable was present at startup.
    static bool isForced();

    /// Screen readers can be started or stopped any time. Cheap enough to be called every frame.
    /// onEnabled is called on the GL thread after isEnabled() changes to true.
    static void checkScreenReader(std::function<void()> onEnabled);

    /// Speak text, which must already be translated.
    /// If interrupt is true, stop whatever is being said; otherwise wait for it to finish.
    static void say(const std::string& text, bool interrupt = true);

    /// Announces focus moving to node, with optional context spoken before the node itself.
    static void focus(const ScreenReaderNode& node, const std::string& context = "");

    /// Connects a ScreenReaderPlatform instance (passing nullptr or &ScreenReaderPlatform::none() clears it).
    static void setPlatform(ScreenReaderPlatform* platform);

    /// Connects any PlatformScreenReader-compatible backend (including unciv::utils::PlatformScreenReader).
    template <typename PlatformT>
    static void setPlatform(PlatformT* platform, bool isNone = false) {
        if (!platform || isNone) {
            clearPlatform();
            return;
        }
        if constexpr (std::is_base_of_v<ScreenReaderPlatform, PlatformT>) {
            if (platform == &ScreenReaderPlatform::none()) {
                clearPlatform();
                return;
            }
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

    static void setPlatformHooks(ScreenReaderPlatformHooks hooks);
    static void setPlatformProvider(PlatformProviderFn provider);
    static void clearPlatform();

    /// Optional hooks for Concurrency / GL thread scheduling.
    static void setAsyncRunner(AsyncRunnerFn runner);
    static void setGlThreadRunner(GlThreadRunnerFn runner);
    static void clearRunners();

    /// Resets runtime state (enabled flag, rate-limit timestamps, last spoken text) and joins pending checks.
    static void reset();

private:
    static ScreenReaderPlatformHooks resolvePlatform();
    static void cleanAndSend(const std::string& text, const std::function<void(const std::string&)>& send);
};

} // namespace unciv::screenreader
