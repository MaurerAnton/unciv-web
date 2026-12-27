#pragma once

#include "gdx/FilesAndNet.hpp"

#include <cstddef>
#include <functional>
#include <mutex>
#include <optional>
#include <string>

namespace unciv::app::desktop {

/**
 * A plug-in replacement for LibGDX Lwjgl3Clipboard that bypasses GLFW's fixed
 * stack buffer size limitation for large UTF-8 save strings.
 *
 * Uses native OS clipboard APIs (SDL2 clipboard when video is initialized,
 * dynamic Win32 Unicode clipboard on Windows) with an in-memory fallback when
 * running headless, plus optional RuntimeHooks for testing or custom backends.
 *
 * Mirrors `com.unciv.app.desktop.AwtClipboard` 1:1.
 */
class AwtClipboard : public gdx::Clipboard {
public:
    /** Optional hooks overriding platform clipboard operations. */
    struct RuntimeHooks {
        std::function<bool()> hasContents;
        std::function<std::optional<std::string>()> getContents;
        std::function<void(const std::optional<std::string>&)> setContents;
    };

    AwtClipboard() = default;
    ~AwtClipboard() = default;

    AwtClipboard(const AwtClipboard&) = delete;
    AwtClipboard& operator=(const AwtClipboard&) = delete;

    /** Mirrors `override fun hasContents(): Boolean`. */
    bool hasContents() const;

    /** Mirrors `gdx::Clipboard::getContents()` (returns empty string when absent). */
    std::string getContents() const;

    /** Mirrors Kotlin nullable `override fun getContents(): String?`. */
    std::optional<std::string> getContentsOrNull() const;

    /** Mirrors `override fun setContents(content: String?)`. */
    void setContents(const std::string& content);
    void setContents(const char* content);
    void setContents(const std::optional<std::string>& content);
    void setContents(std::nullptr_t);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool queryPlatformHasContents(bool& handled);
    static std::optional<std::string> queryPlatformGetContents(bool& handled);
    static bool applyPlatformSetContents(const std::optional<std::string>& content);

    mutable std::mutex mutex_;
    std::optional<std::string> fallbackContents_;
};

} // namespace unciv::app::desktop
