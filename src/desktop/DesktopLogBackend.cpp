#include "desktop/DesktopLogBackend.hpp"

#include "unciv/utils/StringExtensions.hpp"

#include <cstdlib>
#include <mutex>
#include <sstream>
#include <utility>

namespace unciv::app::desktop {

namespace {

std::mutex& logBackendHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DesktopLogBackend::RuntimeHooks& logBackendHooksSlot() {
    static DesktopLogBackend::RuntimeHooks hooks;
    return hooks;
}

const char* detectOsName() noexcept {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "Mac OS X";
#elif defined(__EMSCRIPTEN__)
    return "WebAssembly";
#elif defined(__linux__)
    return "Linux";
#else
    return "Unknown";
#endif
}

const char* detectArchName() noexcept {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86";
#elif defined(__wasm32__)
    return "wasm32";
#elif defined(__wasm64__)
    return "wasm64";
#else
    return "unknown";
#endif
}

} // namespace

void DesktopLogBackend::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(logBackendHooksMutex());
    logBackendHooksSlot() = std::move(hooks);
}

DesktopLogBackend::RuntimeHooks DesktopLogBackend::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(logBackendHooksMutex());
    return logBackendHooksSlot();
}

void DesktopLogBackend::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(logBackendHooksMutex());
    logBackendHooksSlot() = RuntimeHooks{};
}

bool DesktopLogBackend::hasProperty(const RuntimeHooks& hooks, const char* name) {
    if (hooks.getProperty) {
        return hooks.getProperty(std::string(name)).has_value();
    }
    return std::getenv(name) != nullptr;
}

bool DesktopLogBackend::assertionsDisabled(const RuntimeHooks& hooks) {
    if (hooks.assertionsDisabled) {
        return hooks.assertionsDisabled();
    }
#ifdef NDEBUG
    return true;
#else
    return false;
#endif
}

std::string DesktopLogBackend::buildFallbackSystemInfo() {
    std::ostringstream oss;
    oss << "OS: " << detectOsName() << " (" << detectArchName() << ")\n";
    oss << "\tRunning from: " << (utils::isRunFromJar() ? "dist" : "source") << "\n";
    oss << "System default encoding: UTF-8\n";
    return oss.str();
}

DesktopLogBackend::DesktopLogBackend() {
    const RuntimeHooks hooks = getRuntimeHooks();
    // Mirrors:
    //   System.getProperty("kotlinx.coroutines.debug") == null
    //   && System.getProperty("kotlinx.coroutines.debug.enable.creation.stack.trace") == null
    //   && System.getProperty("noLog") == null
    //   && System.getProperty("onlyLog") == null
    //   && assertionsDisabled()
    release_ = !hasProperty(hooks, "kotlinx.coroutines.debug") &&
               !hasProperty(hooks, "kotlinx.coroutines.debug.enable.creation.stack.trace") &&
               !hasProperty(hooks, "noLog") &&
               !hasProperty(hooks, "onlyLog") &&
               assertionsDisabled(hooks);
}

bool DesktopLogBackend::isRelease() const {
    return release_;
}

std::string DesktopLogBackend::getSystemInfo() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSystemInfo) {
        return hooks.getSystemInfo();
    }
    return buildFallbackSystemInfo();
}

} // namespace unciv::app::desktop
