#include "desktop/SystemUtils.hpp"

#include "desktop/DesktopLogBackend.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <sstream>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if defined(_MSC_VER)
#pragma comment(lib, "advapi32.lib")
#endif
#elif defined(__APPLE__)
#include <langinfo.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#elif defined(__EMSCRIPTEN__)
#if defined(__has_include)
#if __has_include(<emscripten/version.h>)
#include <emscripten/version.h>
#endif
#endif
#else
#include <langinfo.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace unciv::app::desktop {

namespace {

struct OsBasicInfo {
    std::string name;
    std::optional<std::string> arch;
    std::optional<std::string> version;
    bool isWindows = false;
};

OsBasicInfo detectOsBasicInfo() {
    OsBasicInfo info;
#if defined(_WIN32)
    info.name = "Windows";
    info.isWindows = true;
#if defined(_M_ARM64) || defined(__aarch64__)
    info.arch = "aarch64";
#elif defined(_M_X64) || defined(__x86_64__)
    info.arch = "amd64";
#elif defined(_M_IX86) || defined(__i386__)
    info.arch = "x86";
#endif
#elif defined(__APPLE__)
    info.name = "Mac OS X";
    struct utsname uts {};
    if (::uname(&uts) == 0) {
        if (uts.machine[0] != '\0') info.arch = uts.machine;
        if (uts.release[0] != '\0') info.version = uts.release;
    }
#elif defined(__EMSCRIPTEN__)
    info.name = "Emscripten";
    info.arch = "wasm32";
#if defined(__EMSCRIPTEN_major__) && defined(__EMSCRIPTEN_minor__) && defined(__EMSCRIPTEN_tiny__)
    info.version = std::to_string(__EMSCRIPTEN_major__) + "." +
                   std::to_string(__EMSCRIPTEN_minor__) + "." +
                   std::to_string(__EMSCRIPTEN_tiny__);
#endif
#else
    struct utsname uts {};
    if (::uname(&uts) == 0) {
        info.name = (uts.sysname[0] != '\0') ? std::string(uts.sysname) : std::string("Linux");
        if (uts.machine[0] != '\0') info.arch = uts.machine;
        if (uts.release[0] != '\0') info.version = uts.release;
    } else {
        info.name = "Unknown";
    }
    info.isWindows = gdx::str::startsWith(info.name, "Windows", true);
#endif
    return info;
}

std::string detectCompilerRuntimeLine() {
    std::string vendor;
    std::string detailVersion;

#if defined(__EMSCRIPTEN__)
    vendor = "Emscripten Clang";
    detailVersion = __VERSION__;
#elif defined(__clang__)
    vendor = "Clang";
    detailVersion = std::to_string(__clang_major__) + "." +
                    std::to_string(__clang_minor__) + "." +
                    std::to_string(__clang_patchlevel__);
#elif defined(_MSC_VER)
    vendor = "MSVC";
    detailVersion = std::to_string(_MSC_FULL_VER);
#elif defined(__GNUC__)
    vendor = "GCC";
    detailVersion = std::to_string(__GNUC__) + "." +
                    std::to_string(__GNUC_MINOR__) + "." +
                    std::to_string(__GNUC_PATCHLEVEL__);
#else
    vendor = "C++";
    detailVersion = "unknown";
#endif

    return "Runtime: " + vendor + " C++20 (" + detailVersion + ")";
}

std::int64_t detectMaxMemoryMb() {
    try {
#if defined(_WIN32)
        MEMORYSTATUSEX status{};
        status.dwLength = sizeof(status);
        if (GlobalMemoryStatusEx(&status)) {
            return static_cast<std::int64_t>(status.ullTotalPhys / 1024ULL / 1024ULL);
        }
        return -1;
#elif defined(__APPLE__)
        std::uint64_t memBytes = 0;
        std::size_t len = sizeof(memBytes);
        if (::sysctlbyname("hw.memsize", &memBytes, &len, nullptr, 0) == 0) {
            return static_cast<std::int64_t>(memBytes / 1024ULL / 1024ULL);
        }
        return -1;
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
        const long pages = ::sysconf(_SC_PHYS_PAGES);
        const long pageSize = ::sysconf(_SC_PAGE_SIZE);
        if (pages > 0 && pageSize > 0) {
            const std::uint64_t bytes =
                static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(pageSize);
            return static_cast<std::int64_t>(bytes / 1024ULL / 1024ULL);
        }
        return -1;
#else
        return -1;
#endif
    } catch (...) {
        return -1;
    }
}

std::string detectDefaultEncoding() {
#if defined(_WIN32)
    const UINT cp = GetACP();
    if (cp == CP_UTF8) return "UTF-8";
    return "windows-" + std::to_string(cp);
#elif defined(__EMSCRIPTEN__)
    return "UTF-8";
#else
    const char* codeset = ::nl_langinfo(CODESET);
    if (codeset != nullptr && codeset[0] != '\0') {
        return std::string(codeset);
    }
    return "UTF-8";
#endif
}

std::string formatWinVerEntries(const std::map<std::string, std::string>& entries) {
    const auto prodIt = entries.find("ProductName");
    if (prodIt == entries.end()) {
        return "";
    }

    std::string out = prodIt->second;
    const auto dispIt = entries.find("DisplayVersion");
    const auto relIt = entries.find("ReleaseId");
    if (dispIt != entries.end() && !dispIt->second.empty()) {
        out += " Version " + dispIt->second;
    } else if (relIt != entries.end() && !relIt->second.empty()) {
        out += " Version " + relIt->second;
    }

    const auto buildIt = entries.find("CurrentBuild");
    if (buildIt != entries.end() && !buildIt->second.empty()) {
        out += " (Build " + buildIt->second + ")";
    }
    return out;
}

#if defined(_WIN32)
std::optional<std::string> queryRegistryStringValue(HKEY key, const char* valueName) {
    DWORD type = 0;
    DWORD byteSize = 0;
    if (RegQueryValueExA(key, valueName, nullptr, &type, nullptr, &byteSize) != ERROR_SUCCESS ||
        type != REG_SZ || byteSize == 0) {
        return std::nullopt;
    }
    std::string buffer(byteSize, '\0');
    if (RegQueryValueExA(key, valueName, nullptr, &type,
                         reinterpret_cast<LPBYTE>(buffer.data()), &byteSize) != ERROR_SUCCESS) {
        return std::nullopt;
    }
    while (!buffer.empty() && buffer.back() == '\0') {
        buffer.pop_back();
    }
    return buffer;
}
#endif

} // namespace

std::string SystemUtils::getSystemInfo() {
    std::string out;
    out.reserve(256);

    // Operating system
    const OsBasicInfo osInfo = detectOsBasicInfo();
    out.append("OS: ").append(osInfo.name);
    if (!osInfo.isWindows) {
        if (osInfo.arch.has_value() || osInfo.version.has_value()) {
            out.append(" (");
            if (osInfo.arch.has_value()) out.append(*osInfo.arch);
            if (osInfo.arch.has_value() && osInfo.version.has_value()) out.append(", ");
            if (osInfo.version.has_value()) out.append(*osInfo.version);
            out.push_back(')');
        }
    }
    out.push_back('\n');

    // Specific release info
    const std::string osRelease = osInfo.isWindows ? getWinVer() : getLinuxDistro();
    if (!osRelease.empty()) {
        out.push_back('\t');
        out.append(osRelease);
        out.push_back('\n');
    }

    // Native C++ runtime / compiler version (mirrors Java runtime version section)
    out.append(detectCompilerRuntimeLine());
    out.push_back('\n');

    // Packaging type
    std::string packageType;
    try {
        if (!utils::isRunFromJar()) {
            packageType = "source";
        } else if (std::getenv("UNCIV_PACKR") != nullptr) {
            packageType = "packr";
        } else {
            packageType = "jar";
        }
    } catch (...) {
        packageType = "unknown";
    }
    out.append("\tRunning from: ").append(packageType).push_back('\n');

    // Available memory limit
    const std::int64_t maxMemory = detectMaxMemoryMb();
    if (maxMemory > 0) {
        out.append("\tMax Memory: ").append(std::to_string(maxMemory)).append(" MB\n");
    }

    // Default system encoding
    out.append("System default encoding: ").append(detectDefaultEncoding()).push_back('\n');

    return out;
}

std::string SystemUtils::getWinVer() {
#if defined(_WIN32)
    try {
        HKEY key = nullptr;
        const LONG status = RegOpenKeyExA(
            HKEY_LOCAL_MACHINE,
            "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
            0,
            KEY_READ | KEY_WOW64_64KEY,
            &key);
        if (status != ERROR_SUCCESS || key == nullptr) {
            return "";
        }

        std::map<std::string, std::string> entries;
        for (const char* name : {"ProductName", "ReleaseId", "CurrentBuild", "DisplayVersion"}) {
            if (auto value = queryRegistryStringValue(key, name); value.has_value()) {
                entries.emplace(name, gdx::str::trim(*value));
            }
        }
        RegCloseKey(key);
        return formatWinVerEntries(entries);
    } catch (...) {
        return "";
    }
#else
    return "";
#endif
}

std::string SystemUtils::parseWinVerRegQueryOutput(std::string_view output) {
    std::map<std::string, std::string> entries;
    for (const std::string& rawLine : gdx::str::split(output, '\n')) {
        const std::string line = gdx::str::removeSuffix(rawLine, "\r");
        if (!gdx::str::startsWith(line, "    ") && !gdx::str::startsWith(line, "\t")) {
            continue;
        }
        const std::string trimmedLine = gdx::str::trim(line);
        const std::vector<std::string> parts = gdx::str::split(trimmedLine, "REG_SZ");
        if (parts.size() == 2) {
            entries[gdx::str::trim(parts[0])] = gdx::str::trim(parts[1]);
        }
    }
    return formatWinVerEntries(entries);
}

std::string SystemUtils::getLinuxDistro() {
    try {
        const gdx::FileHandle file("/etc/os-release", gdx::FileType::Absolute);
        if (!file.exists()) {
            return "";
        }
        return parseLinuxOsRelease(file.readString());
    } catch (...) {
        return "";
    }
}

std::string SystemUtils::parseLinuxOsRelease(std::string_view content) {
    std::map<std::string, std::string> osRelease;
    for (const std::string& rawLine : gdx::str::split(content, '\n')) {
        const std::string line = gdx::str::removeSuffix(rawLine, "\r");
        const std::vector<std::string> parts = gdx::str::split(line, '=');
        if (parts.size() != 2) {
            continue;
        }
        std::string value = gdx::str::removeSuffix(parts[1], "\"");
        value = gdx::str::removePrefix(value, "\"");
        osRelease[parts[0]] = std::move(value);
    }

    const auto nameIt = osRelease.find("NAME");
    if (nameIt == osRelease.end()) {
        return "";
    }
    if (const auto prettyIt = osRelease.find("PRETTY_NAME"); prettyIt != osRelease.end()) {
        return prettyIt->second;
    }
    const auto versionIt = osRelease.find("VERSION");
    const std::string versionStr =
        (versionIt != osRelease.end()) ? versionIt->second : std::string("null");
    return nameIt->second + " " + versionStr;
}

void SystemUtils::registerDesktopLogBackendHook() {
    auto hooks = DesktopLogBackend::getRuntimeHooks();
    if (!hooks.getSystemInfo) {
        hooks.getSystemInfo = &SystemUtils::getSystemInfo;
    }
    DesktopLogBackend::setRuntimeHooks(std::move(hooks));
}

namespace {
struct SystemUtilsHookRegistrar {
    SystemUtilsHookRegistrar() { SystemUtils::registerDesktopLogBackendHook(); }
};
const SystemUtilsHookRegistrar kSystemUtilsHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
