#include "desktop/WindowsScreenReader.hpp"

#include "desktop/DesktopGame.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <future>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#if defined(_MSC_VER)
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#endif
namespace fs = std::filesystem;
#endif

namespace unciv::app::desktop {

namespace {

std::wstring utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
#if defined(_WIN32)
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
#else
    std::wstring wide;
    wide.reserve(utf8.size());
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        std::uint32_t cp = 0;
        if (c < 0x80u) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0u) == 0xC0u && i + 1 < utf8.size()) {
            cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu);
            i += 2;
        } else if ((c & 0xF0u) == 0xE0u && i + 2 < utf8.size()) {
            cp = ((c & 0x0Fu) << 12) |
                 ((static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3Fu);
            i += 3;
        } else if ((c & 0xF8u) == 0xF0u && i + 3 < utf8.size()) {
            cp = ((c & 0x07u) << 18) |
                 ((static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<unsigned char>(utf8[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3Fu);
            i += 4;
        } else {
            cp = 0xFFFDu;
            i += 1;
        }
        wide.push_back(static_cast<wchar_t>(cp));
    }
    return wide;
#endif
}

#if defined(_WIN32)

std::string formatWin32ErrorMessage(DWORD errCode) {
    LPSTR msgBuf = nullptr;
    const DWORD size = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        errCode,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&msgBuf),
        0,
        nullptr);
    if (size == 0 || msgBuf == nullptr) {
        return "Win32 error " + std::to_string(errCode);
    }
    std::string msg(msgBuf, size);
    LocalFree(msgBuf);
    while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) {
        msg.pop_back();
    }
    return msg;
}

class NativeNvdaController final : public WindowsScreenReader::NvdaController {
public:
    using TestIfRunningFn = int(WINAPI*)();
    using SpeakTextFn = int(WINAPI*)(const wchar_t*);
    using CancelSpeechFn = int(WINAPI*)();

    NativeNvdaController(HMODULE module,
                         TestIfRunningFn testFn,
                         SpeakTextFn speakFn,
                         CancelSpeechFn cancelFn)
        : module_(module), testFn_(testFn), speakFn_(speakFn), cancelFn_(cancelFn) {}

    ~NativeNvdaController() override {
        if (module_ != nullptr) {
            FreeLibrary(module_);
            module_ = nullptr;
        }
    }

    int nvdaController_testIfRunning() override {
        return testFn_ ? testFn_() : -1;
    }

    int nvdaController_speakText(const std::wstring& text) override {
        return speakFn_ ? speakFn_(text.c_str()) : -1;
    }

    int nvdaController_cancelSpeech() override {
        return cancelFn_ ? cancelFn_() : -1;
    }

private:
    HMODULE module_ = nullptr;
    TestIfRunningFn testFn_ = nullptr;
    SpeakTextFn speakFn_ = nullptr;
    CancelSpeechFn cancelFn_ = nullptr;
};

/**
 * Marshals all COM calls to `SAPI.SpVoice` onto a dedicated STA thread, mirroring
 * JNA `com.sun.jna.platform.win32.COM.util.Factory`.
 */
class ComSpVoice final : public WindowsScreenReader::SpVoice {
public:
    ComSpVoice() {
        comThread_ = std::thread([this]() { runComThread(); });
    }

    ~ComSpVoice() override {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        cv_.notify_all();
        if (comThread_.joinable()) {
            comThread_.join();
        }
    }

    int speak(const std::string& text, int flags) override {
        auto promise = std::make_shared<std::promise<int>>();
        std::future<int> future = promise->get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) {
                return 0;
            }
            requests_.push_back(SpeakRequest{text, flags, promise});
        }
        cv_.notify_one();
        return future.get();
    }

private:
    struct SpeakRequest {
        std::string text;
        int flags = 0;
        std::shared_ptr<std::promise<int>> promise;
    };

    void runComThread() {
        const HRESULT coInitHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const bool comInitialized = SUCCEEDED(coInitHr);

        IDispatch* dispatch = nullptr;
        DISPID speakDispid = DISPID_UNKNOWN;
        std::string initError;

        if (!comInitialized && coInitHr != RPC_E_CHANGED_MODE) {
            initError = "CoInitializeEx failed";
        } else {
            CLSID clsid{};
            HRESULT hr = CLSIDFromProgID(L"SAPI.SpVoice", &clsid);
            if (FAILED(hr)) {
                initError = "CLSIDFromProgID(SAPI.SpVoice) failed";
            } else {
                hr = CoCreateInstance(clsid, nullptr, CLSCTX_ALL, IID_IDispatch,
                                      reinterpret_cast<void**>(&dispatch));
                if (FAILED(hr) || dispatch == nullptr) {
                    initError = "CoCreateInstance(SAPI.SpVoice) failed";
                } else {
                    OLECHAR* methodName = const_cast<OLECHAR*>(L"Speak");
                    hr = dispatch->GetIDsOfNames(IID_NULL, &methodName, 1, LOCALE_USER_DEFAULT,
                                                 &speakDispid);
                    if (FAILED(hr)) {
                        initError = "GetIDsOfNames(Speak) failed";
                        dispatch->Release();
                        dispatch = nullptr;
                    }
                }
            }
        }

        while (true) {
            SpeakRequest req;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this]() { return stopping_ || !requests_.empty(); });
                if (requests_.empty()) {
                    if (stopping_) break;
                    continue;
                }
                req = std::move(requests_.front());
                requests_.pop_front();
            }

            try {
                if (dispatch == nullptr) {
                    throw std::runtime_error(initError.empty() ? "SAPI.SpVoice unavailable"
                                                               : initError);
                }

                const std::wstring wideText = utf8ToWide(req.text);
                BSTR bstrText =
                    SysAllocStringLen(wideText.data(), static_cast<UINT>(wideText.size()));
                if (bstrText == nullptr) {
                    throw std::runtime_error("SysAllocStringLen failed");
                }

                // IDispatch arguments are passed in reverse parameter order: (flags, text).
                VARIANTARG args[2];
                VariantInit(&args[0]);
                args[0].vt = VT_I4;
                args[0].lVal = static_cast<LONG>(req.flags);

                VariantInit(&args[1]);
                args[1].vt = VT_BSTR;
                args[1].bstrVal = bstrText;

                DISPPARAMS params{};
                params.rgvarg = args;
                params.cArgs = 2;
                params.rgdispidNamedArgs = nullptr;
                params.cNamedArgs = 0;

                VARIANT result{};
                VariantInit(&result);

                const HRESULT hr = dispatch->Invoke(
                    speakDispid, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD,
                    &params, &result, nullptr, nullptr);

                VariantClear(&args[1]);
                VariantClear(&args[0]);

                int streamNumber = 0;
                if (SUCCEEDED(hr) && result.vt == VT_I4) {
                    streamNumber = static_cast<int>(result.lVal);
                }
                VariantClear(&result);

                if (FAILED(hr)) {
                    std::ostringstream oss;
                    oss << "SAPI.SpVoice::Speak failed with HRESULT 0x" << std::hex
                        << static_cast<unsigned long>(hr);
                    throw std::runtime_error(oss.str());
                }

                if (req.promise) {
                    req.promise->set_value(streamNumber);
                }
            } catch (...) {
                if (req.promise) {
                    req.promise->set_exception(std::current_exception());
                }
            }
        }

        if (dispatch != nullptr) {
            dispatch->Release();
            dispatch = nullptr;
        }
        if (comInitialized) {
            CoUninitialize();
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<SpeakRequest> requests_;
    bool stopping_ = false;
    std::thread comThread_;
};

#else

class UnavailableSpVoice final : public WindowsScreenReader::SpVoice {
public:
    int speak(const std::string& text, int flags) override {
        (void)text;
        (void)flags;
        return 0;
    }
};

#endif

} // namespace

WindowsScreenReader::WindowsScreenReader()
    : channelState_(std::make_shared<ChannelState>()) {}

WindowsScreenReader::WindowsScreenReader(std::shared_ptr<NvdaController> customNvda,
                                         std::shared_ptr<SpVoice> customVoice)
    : channelState_(std::make_shared<ChannelState>()),
      nvda_(std::move(customNvda)),
      windowsVoice_(std::move(customVoice)),
      hasInjectedNvda_(true),
      hasInjectedVoice_(true) {}

WindowsScreenReader::~WindowsScreenReader() {
    close();
}

void WindowsScreenReader::close() {
    if (channelState_) {
        {
            std::lock_guard<std::mutex> lock(channelState_->mutex);
            channelState_->closed = true;
        }
        channelState_->cv.notify_all();
    }
    utils::Job jobToJoin;
    {
        std::lock_guard<std::mutex> lock(speechJobMutex_);
        jobToJoin = std::move(speechJob_);
        speechJob_ = utils::Job();
    }
    if (jobToJoin.isValid()) {
        jobToJoin.join();
    }
}

std::shared_ptr<WindowsScreenReader::NvdaController> WindowsScreenReader::getNvda() const {
    if (!hasInjectedNvda_) {
        std::call_once(nvdaInitOnce_, [this]() { nvda_ = loadNvda(); });
    }
    return nvda_;
}

std::shared_ptr<WindowsScreenReader::SpVoice> WindowsScreenReader::getWindowsVoice() const {
    if (!hasInjectedVoice_) {
        std::call_once(voiceInitOnce_, [this]() { windowsVoice_ = createWindowsVoice(); });
    }
    return windowsVoice_;
}

bool WindowsScreenReader::isScreenReaderRunning() const {
    const auto controller = getNvda();
    return controller != nullptr && controller->nvdaController_testIfRunning() == 0;
}

void WindowsScreenReader::say(const std::string& text, bool interrupt) {
    bool shouldLaunch = false;
    {
        std::lock_guard<std::mutex> lock(channelState_->mutex);
        if (channelState_->closed) {
            return;
        }
        channelState_->announcements.push_back(Announcement{text, interrupt});
        if (!channelState_->isStarted) {
            channelState_->isStarted = true;
            shouldLaunch = true;
        }
    }
    channelState_->cv.notify_one();

    if (!shouldLaunch) {
        return;
    }

    auto state = channelState_;
    utils::Job launched = utils::Concurrency::run(
        std::optional<std::string_view>("Screen reader speech"),
        [this, state]() {
        while (true) {
            Announcement next;
            {
                std::unique_lock<std::mutex> lock(state->mutex);
                if (state->announcements.empty()) {
                    if (state->closed || utils::Concurrency::isSingleThreadedPlatform() ||
                        utils::Dispatcher::isStopped()) {
                        state->isStarted = false;
                        return;
                    }
                    state->cv.wait_for(lock, std::chrono::milliseconds(100), [&state]() {
                        return state->closed || !state->announcements.empty() ||
                               utils::Dispatcher::isStopped();
                    });
                    if (state->announcements.empty()) {
                        if (state->closed || utils::Dispatcher::isStopped()) {
                            state->isStarted = false;
                            return;
                        }
                        continue;
                    }
                }
                next = std::move(state->announcements.front());
                state->announcements.pop_front();
            }
            speak(next);
        }
    });
    {
        std::lock_guard<std::mutex> lock(speechJobMutex_);
        speechJob_ = std::move(launched);
    }
}

void WindowsScreenReader::speak(const Announcement& announcement) const {
    const auto controller = getNvda();
    try {
        if (controller != nullptr && controller->nvdaController_testIfRunning() == 0) {
            if (announcement.interrupt) {
                controller->nvdaController_cancelSpeech();
            }
            controller->nvdaController_speakText(utf8ToWide(announcement.text));
        } else {
            const auto voice = getWindowsVoice();
            if (voice != nullptr) {
                const int flags = announcement.interrupt ? (speakAsync | purgeBeforeSpeak)
                                                         : speakAsync;
                voice->speak(announcement.text, flags);
            }
        }
    } catch (const std::exception& ex) {
        utils::Log::error("Speech failed", ex);
    } catch (...) {
        utils::Log::error("Speech failed");
    }
}

std::shared_ptr<WindowsScreenReader::NvdaController> WindowsScreenReader::loadNvda() {
#if defined(_WIN32)
    // Packed in distribution builds like Discord libraries; when running from source,
    // the working directory is android/assets.
    std::error_code ec;
    const fs::path sourceFile =
        fs::path("../../desktop/screen_reader/win32-x86-64") / (std::string(nvdaLibrary) + ".dll");
    const std::string path =
        fs::exists(sourceFile, ec) ? fs::absolute(sourceFile, ec).string() : std::string(nvdaLibrary);

    HMODULE module = LoadLibraryA(path.c_str());
    if (module == nullptr) {
        const std::string errMsg = formatWin32ErrorMessage(GetLastError());
        utils::Log::debug("NVDA controller client not available: %s", errMsg);
        return nullptr;
    }

    FARPROC rawTest = GetProcAddress(module, "nvdaController_testIfRunning");
    FARPROC rawSpeak = GetProcAddress(module, "nvdaController_speakText");
    FARPROC rawCancel = GetProcAddress(module, "nvdaController_cancelSpeech");
    if (rawTest == nullptr || rawSpeak == nullptr || rawCancel == nullptr) {
        const std::string errMsg = formatWin32ErrorMessage(GetLastError());
        FreeLibrary(module);
        utils::Log::debug("NVDA controller client not available: %s", errMsg);
        return nullptr;
    }

    return std::make_shared<NativeNvdaController>(
        module,
        reinterpret_cast<NativeNvdaController::TestIfRunningFn>(reinterpret_cast<void*>(rawTest)),
        reinterpret_cast<NativeNvdaController::SpeakTextFn>(reinterpret_cast<void*>(rawSpeak)),
        reinterpret_cast<NativeNvdaController::CancelSpeechFn>(reinterpret_cast<void*>(rawCancel)));
#else
    utils::Log::debug("NVDA controller client not available: %s", "non-Windows platform");
    return nullptr;
#endif
}

std::shared_ptr<WindowsScreenReader::SpVoice> WindowsScreenReader::createWindowsVoice() {
#if defined(_WIN32)
    return std::make_shared<ComSpVoice>();
#else
    return std::make_shared<UnavailableSpVoice>();
#endif
}

void WindowsScreenReader::registerDesktopGameHook() {
    auto hooks = DesktopGame::getRuntimeHooks();
    if (!hooks.createWindowsScreenReader) {
        hooks.createWindowsScreenReader = []() -> std::shared_ptr<utils::PlatformScreenReader> {
            return std::make_shared<WindowsScreenReader>();
        };
    }
    DesktopGame::setRuntimeHooks(std::move(hooks));
}

namespace {
struct WindowsScreenReaderHookRegistrar {
    WindowsScreenReaderHookRegistrar() { WindowsScreenReader::registerDesktopGameHook(); }
};
const WindowsScreenReaderHookRegistrar kWindowsScreenReaderHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
