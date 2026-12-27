#pragma once

#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/PlatformScreenReader.hpp"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace unciv::app::desktop {

/**
 * Speaks through the NVDA screen reader while it is running, using its official
 * controller client (`nvdaControllerClient64.dll`), and through the voice built into
 * Windows (`SAPI.SpVoice` COM object) otherwise.
 *
 * Mirrors `com.unciv.app.desktop.WindowsScreenReader` 1:1.
 */
class WindowsScreenReader : public utils::PlatformScreenReader {
public:
    /** Native library interface matching NVDA's `nvdaControllerClient64.dll` exports. */
    class NvdaController {
    public:
        virtual ~NvdaController() = default;
        virtual int nvdaController_testIfRunning() = 0;
        virtual int nvdaController_speakText(const std::wstring& text) = 0;
        virtual int nvdaController_cancelSpeech() = 0;
    };

    /** COM voice interface matching `SAPI.SpVoice` (`Speak(text, flags)`). */
    class SpVoice {
    public:
        virtual ~SpVoice() = default;
        virtual int speak(const std::string& text, int flags) = 0;
    };

    static constexpr const char* nvdaLibrary = "nvdaControllerClient64";
    // SpeechVoiceSpeakFlags
    static constexpr int speakAsync = 1;
    static constexpr int purgeBeforeSpeak = 2;

    WindowsScreenReader();

    /** Dependency-injection constructor allowing custom/mock NVDA and SAPI backends in tests. */
    WindowsScreenReader(std::shared_ptr<NvdaController> customNvda,
                        std::shared_ptr<SpVoice> customVoice);

    ~WindowsScreenReader() override;

    WindowsScreenReader(const WindowsScreenReader&) = delete;
    WindowsScreenReader& operator=(const WindowsScreenReader&) = delete;
    WindowsScreenReader(WindowsScreenReader&&) = delete;
    WindowsScreenReader& operator=(WindowsScreenReader&&) = delete;

    bool isScreenReaderRunning() const override;

    void say(const std::string& text, bool interrupt) override;

    /** Closes the announcement channel and waits for any active speech worker to exit cleanly. */
    void close();

    /** Registers `WindowsScreenReader` factory into `DesktopGame::RuntimeHooks`. */
    static void registerDesktopGameHook();

private:
    struct Announcement {
        std::string text;
        bool interrupt = false;
    };

    /** Shared channel state mirroring Kotlin `Channel<Announcement>(Channel.UNLIMITED)`. */
    struct ChannelState {
        std::mutex mutex;
        std::condition_variable cv;
        std::deque<Announcement> announcements;
        bool isStarted = false;
        bool closed = false;
    };

    std::shared_ptr<NvdaController> getNvda() const;
    std::shared_ptr<SpVoice> getWindowsVoice() const;

    void speak(const Announcement& announcement) const;
    static std::shared_ptr<NvdaController> loadNvda();
    static std::shared_ptr<SpVoice> createWindowsVoice();

    std::shared_ptr<ChannelState> channelState_;
    std::mutex speechJobMutex_;
    utils::Job speechJob_;

    mutable std::once_flag nvdaInitOnce_;
    mutable std::shared_ptr<NvdaController> nvda_;
    mutable std::once_flag voiceInitOnce_;
    mutable std::shared_ptr<SpVoice> windowsVoice_;
    bool hasInjectedNvda_ = false;
    bool hasInjectedVoice_ = false;
};

} // namespace unciv::app::desktop
