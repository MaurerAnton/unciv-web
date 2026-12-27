#pragma once

#include "unciv/utils/Log.hpp"

#include <functional>
#include <optional>
#include <string>

namespace unciv::app::desktop {

/**
 * Desktop logging backend mirroring `com.unciv.app.desktop.DesktopLogBackend`.
 *
 * Determines release mode from debug/logging properties and assertion status,
 * and delegates system diagnostics to `SystemUtils::getSystemInfo()` via
 * RuntimeHooks (with a complete cross-platform built-in fallback).
 */
class DesktopLogBackend : public utils::DefaultLogBackend {
public:
    /**
     * Optional callbacks decoupling `DesktopLogBackend` from `SystemUtils` and
     * allowing tests to inject property/assertion probes.
     */
    struct RuntimeHooks {
        /** Mirrors `SystemUtils.getSystemInfo()`. */
        std::function<std::string()> getSystemInfo;

        /** Mirrors `System.getProperty(name)` (falls back to `std::getenv`). */
        std::function<std::optional<std::string>(const std::string& name)> getProperty;

        /** Mirrors `assertionsDisabled()`. */
        std::function<bool()> assertionsDisabled;
    };

    DesktopLogBackend();
    ~DesktopLogBackend() override = default;

    bool isRelease() const override;
    std::string getSystemInfo() const override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool assertionsDisabled(const RuntimeHooks& hooks);
    static bool hasProperty(const RuntimeHooks& hooks, const char* name);
    static std::string buildFallbackSystemInfo();

    bool release_ = true;
};

} // namespace unciv::app::desktop
