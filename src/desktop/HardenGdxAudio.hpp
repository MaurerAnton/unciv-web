#pragma once

#include "desktop/AwtClipboard.hpp"
#include "desktop/DesktopDisplay.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace unciv::app::desktop {

class OpenALLwjgl3Audio;

/**
 * Desktop OpenAL-backed music stream mirroring `com.badlogic.gdx.backends.lwjgl3.audio.OpenALMusic`.
 *
 * Calls back into its owning `OpenALLwjgl3Audio` when stopped or disposed so the active
 * music list stays synchronized during `HardenedGdxAudio::update()`.
 */
class OpenALMusic : public gdx::Music {
public:
    OpenALMusic(OpenALLwjgl3Audio* audio, std::string path = "");
    virtual ~OpenALMusic() = default;

    /** Advances audio buffer streaming for this track; may throw on codec/device errors. */
    virtual void update();

    void stop();
    void dispose();

    /** Optional hook invoked by `update()` for codec/streaming implementations or tests. */
    void setUpdateHandler(std::function<void()> handler);

private:
    OpenALLwjgl3Audio* audio_ = nullptr;
    std::function<void()> updateHandler_;
};

/**
 * Desktop OpenAL audio backend mirroring `com.badlogic.gdx.backends.lwjgl3.audio.OpenALLwjgl3Audio`.
 */
class OpenALLwjgl3Audio : public gdx::Audio {
public:
    OpenALLwjgl3Audio() = default;
    virtual ~OpenALLwjgl3Audio() = default;

    std::shared_ptr<OpenALMusic> newOpenALMusic(const gdx::FileHandle& file);
    void addMusic(const std::shared_ptr<OpenALMusic>& item);
    void removeMusic(const OpenALMusic* item);

    virtual void update();
    virtual void dispose();

    bool isNoDevice() const noexcept { return noDevice_; }
    void setNoDevice(bool noDevice) noexcept { noDevice_ = noDevice; }

    const std::vector<std::shared_ptr<OpenALMusic>>& musicList() const noexcept { return music_; }

protected:
    bool noDevice_ = false;
    std::vector<std::shared_ptr<OpenALMusic>> music_;
};

/**
 * Desktop application host wrapping the desktop event/render loop, redirecting
 * clipboard access to `AwtClipboard`, and hardening `OpenALLwjgl3Audio::update()`
 * against mid-stream decoder exceptions so `MusicController` can recover gracefully.
 *
 * Mirrors `com.unciv.app.desktop.HardenGdxAudio` 1:1.
 */
class HardenGdxAudio {
public:
    using UpdateCallback = std::function<void()>;
    using ExceptionHandler = std::function<void(std::exception_ptr, std::shared_ptr<gdx::Music>)>;

    /**
     * Desktop Audio implementation catching all exceptions during `update()` and forwarding
     * them to the registered `MusicController` handler.
     *
     * Mirrors `HardenGdxAudio.HardenedGdxAudio` 1:1.
     */
    class HardenedGdxAudio : public OpenALLwjgl3Audio {
    public:
        explicit HardenedGdxAudio(HardenGdxAudio& outer);
        ~HardenedGdxAudio() override = default;

        void update() override;

    private:
        HardenGdxAudio& outer_;
    };

    /**
     * Constructs the hardened desktop application host.
     * When `autoRun` is true (default, matching `Lwjgl3Application` constructor semantics),
     * the desktop main loop runs synchronously inside the constructor until the game exits.
     */
    HardenGdxAudio(gdx::ApplicationListener& game,
                   DesktopApplicationConfig config,
                   bool autoRun = true);
    ~HardenGdxAudio();

    HardenGdxAudio(const HardenGdxAudio&) = delete;
    HardenGdxAudio& operator=(const HardenGdxAudio&) = delete;

    /** Hooks part 1: installs `HardenedGdxAudio` for this desktop application. */
    virtual std::unique_ptr<HardenedGdxAudio> createAudio(const DesktopApplicationConfig* config);

    /**
     * Hooks part 2: installs callbacks from `MusicController` to handle decoder exceptions
     * and drive `MusicController` ticks on the audio update thread.
     */
    void installHooks(UpdateCallback updateCallback, ExceptionHandler exceptionHandler);

    /** Redirects desktop clipboard access to `AwtClipboard`. */
    AwtClipboard& getClipboard();

    HardenedGdxAudio* getAudio() noexcept { return audio_.get(); }
    const HardenedGdxAudio* getAudio() const noexcept { return audio_.get(); }

    DesktopApplicationConfig& getConfig() noexcept { return config_; }
    const DesktopApplicationConfig& getConfig() const noexcept { return config_; }

    /** Executes the desktop loop if `autoRun` was false; returns exit status code. */
    int run();
    int exitCode() const noexcept { return exitCode_; }

    /** Active `HardenGdxAudio` instance (mirrors `(Gdx.app as HardenGdxAudio)`). */
    static HardenGdxAudio* current() noexcept;

private:
    UpdateCallback getUpdateCallback() const;
    ExceptionHandler getExceptionHandler() const;

    gdx::ApplicationListener& game_;
    DesktopApplicationConfig config_;
    std::unique_ptr<HardenedGdxAudio> audio_;

    mutable std::mutex hooksMutex_;
    UpdateCallback updateCallback_;
    ExceptionHandler exceptionHandler_;

    std::unique_ptr<AwtClipboard> awtClipboard_;
    bool hasRun_ = false;
    int exitCode_ = 0;
};

} // namespace unciv::app::desktop
