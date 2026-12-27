#include "desktop/DesktopSaverLoader.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#endif

namespace unciv::app::desktop {

namespace {

namespace fs = std::filesystem;

std::mutex& saverLoaderHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DesktopSaverLoader::RuntimeHooks& saverLoaderHooksSlot() {
    static DesktopSaverLoader::RuntimeHooks hooks;
    return hooks;
}

#if defined(_WIN32)

std::wstring utf8ToUtf16(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
}

std::string utf16ToUtf8(const wchar_t* wide) {
    if (!wide || *wide == L'\0') {
        return {};
    }
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed - 1), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

#elif (defined(__APPLE__) || defined(__linux__)) && !defined(__EMSCRIPTEN__)

std::string shellSingleQuote(const std::string& input) {
    std::string out = "'";
    for (char ch : input) {
        if (ch == '\'') {
            out += "'\\''";
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('\'');
    return out;
}

std::optional<std::string> runCommandForSingleLine(const std::string& cmd) {
    FILE* pipe = ::popen(cmd.c_str(), "r");
    if (!pipe) {
        return std::nullopt;
    }
    std::string output;
    char buffer[512];
    while (std::fgets(buffer, static_cast<int>(sizeof(buffer)), pipe) != nullptr) {
        output += buffer;
    }
    const int status = ::pclose(pipe);
    if (status != 0) {
        return std::nullopt;
    }
    while (!output.empty() && (output.back() == '\n' || output.back() == '\r')) {
        output.pop_back();
    }
    if (output.empty()) {
        return std::nullopt;
    }
    return output;
}

#endif

} // namespace

void DesktopSaverLoader::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(saverLoaderHooksMutex());
    saverLoaderHooksSlot() = std::move(hooks);
}

DesktopSaverLoader::RuntimeHooks DesktopSaverLoader::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(saverLoaderHooksMutex());
    return saverLoaderHooksSlot();
}

void DesktopSaverLoader::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(saverLoaderHooksMutex());
    saverLoaderHooksSlot() = RuntimeHooks{};
}

std::string DesktopSaverLoader::resolveDefaultDirectory() {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getDataFolder().resolvedPath().string();
    }
    return gdx::Gdx::files().getLocalStoragePath();
}

void DesktopSaverLoader::dispatchTask(std::function<void()> task) {
    if (!task) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.dispatchDialog) {
        hooks.dispatchDialog(std::move(task));
        return;
    }
    if (utils::Concurrency::isSingleThreadedPlatform()) {
        task();
    } else {
        utils::Concurrency::runOnNonDaemonThreadPool("DesktopFileChooser", std::move(task));
    }
}

std::optional<std::string> DesktopSaverLoader::showNativeFileDialog(
    DialogMode mode,
    const std::string& initialDirectory,
    const std::string& suggestedLocation) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showFileDialog) {
        return hooks.showFileDialog(mode, initialDirectory, suggestedLocation);
    }

#if defined(_WIN32)
    HMODULE comdlg = ::LoadLibraryA("comdlg32.dll");
    if (!comdlg) {
        return std::nullopt;
    }
    using DialogFn = BOOL(WINAPI*)(LPOPENFILENAMEW);
    auto fn = reinterpret_cast<DialogFn>(::GetProcAddress(
        comdlg, mode == DialogMode::Save ? "GetSaveFileNameW" : "GetOpenFileNameW"));
    if (!fn) {
        return std::nullopt;
    }

    std::vector<wchar_t> fileBuffer(4096, L'\0');
    if (!suggestedLocation.empty()) {
        const std::wstring suggestedWide = utf8ToUtf16(suggestedLocation);
        const std::size_t copyLen = std::min(suggestedWide.size(), fileBuffer.size() - 1);
        for (std::size_t i = 0; i < copyLen; ++i) {
            fileBuffer[i] = suggestedWide[i];
        }
    }

    const std::wstring initialDirWide = utf8ToUtf16(initialDirectory);

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.lpstrFile = fileBuffer.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuffer.size());
    ofn.lpstrFilter = L"All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrInitialDir = initialDirWide.empty() ? nullptr : initialDirWide.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                (mode == DialogMode::Save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);

    if (fn(&ofn) == FALSE) {
        return std::nullopt;
    }
    return utf16ToUtf8(fileBuffer.data());

#elif defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    std::string script;
    if (mode == DialogMode::Save) {
        script = "POSIX path of (choose file name";
        if (!suggestedLocation.empty()) {
            const fs::path p(suggestedLocation);
            const std::string fname = p.filename().string();
            if (!fname.empty()) {
                script += " default name \"" + gdx::str::replaceAll(fname, "\"", "\\\"") + "\"";
            }
        }
        script += ")";
    } else {
        script = "POSIX path of (choose file)";
    }
    return runCommandForSingleLine("osascript -e " + shellSingleQuote(script) + " 2>/dev/null");

#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    if (std::getenv("DISPLAY") == nullptr && std::getenv("WAYLAND_DISPLAY") == nullptr) {
        return std::nullopt;
    }
    const std::string targetPath =
        !suggestedLocation.empty() ? suggestedLocation : initialDirectory;
    std::string zenityCmd = "zenity --file-selection";
    if (mode == DialogMode::Save) {
        zenityCmd += " --save --confirm-overwrite";
    }
    if (!targetPath.empty()) {
        zenityCmd += " --filename=" + shellSingleQuote(targetPath);
    }
    zenityCmd += " 2>/dev/null";
    if (auto chosen = runCommandForSingleLine(zenityCmd)) {
        return chosen;
    }

    std::string kdialogCmd =
        (mode == DialogMode::Save) ? "kdialog --getsavefilename " : "kdialog --getopenfilename ";
    kdialogCmd += shellSingleQuote(targetPath.empty() ? "." : targetPath) + " 2>/dev/null";
    return runCommandForSingleLine(kdialogCmd);

#else
    (void)mode;
    (void)initialDirectory;
    (void)suggestedLocation;
    return std::nullopt;
#endif
}

template <typename StreamFactory, typename OnSuccess>
void DesktopSaverLoader::pickFile(OnSuccess onSuccess,
                                  ErrorCallback onError,
                                  DialogMode mode,
                                  StreamFactory createStream,
                                  std::optional<std::string> suggestedLocation) {
    dispatchTask([onSuccess = std::move(onSuccess),
                  onError = std::move(onError),
                  mode,
                  createStream = std::move(createStream),
                  suggestedLocation = std::move(suggestedLocation)]() mutable {
        try {
            const std::string initialDir =
                suggestedLocation.has_value() ? std::string() : resolveDefaultDirectory();
            const std::string suggested = suggestedLocation.value_or("");

            const std::optional<std::string> chosen =
                showNativeFileDialog(mode, initialDir, suggested);
            if (!chosen.has_value()) {
                if (onError) {
                    onError(std::make_exception_ptr(PlatformSaverLoader::Cancelled()));
                }
                return;
            }

            std::error_code ec;
            fs::path resolved = fs::absolute(fs::path(*chosen), ec);
            const std::string absolutePath = ec ? *chosen : resolved.string();

            auto stream = createStream(absolutePath);
            if (!stream || !(*stream)) {
                throw std::runtime_error("Failed to open file: " + absolutePath);
            }
            if (onSuccess) {
                onSuccess(*stream, absolutePath);
            }
        } catch (...) {
            if (onError) {
                onError(std::current_exception());
            }
        }
    });
}

void DesktopSaverLoader::requestSaveLocation(const std::string& suggestedLocation,
                                             const std::string& mimeType,
                                             SaveLocationChosenCallback onLocationChosen,
                                             ErrorCallback onError) {
    (void)mimeType; // unused: native desktop file picker has no MIME-type concept
    pickFile(
        std::move(onLocationChosen),
        std::move(onError),
        DialogMode::Save,
        [](const std::string& filePath) {
            std::error_code ec;
            const fs::path p(filePath);
            if (p.has_parent_path()) {
                fs::create_directories(p.parent_path(), ec);
            }
            return std::make_unique<std::ofstream>(p, std::ios::binary | std::ios::trunc);
        },
        suggestedLocation);
}

void DesktopSaverLoader::requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                                             ErrorCallback onError) {
    pickFile(
        std::move(onLocationChosen),
        std::move(onError),
        DialogMode::Open,
        [](const std::string& filePath) {
            return std::make_unique<std::ifstream>(fs::path(filePath), std::ios::binary);
        },
        std::nullopt);
}

} // namespace unciv::app::desktop
