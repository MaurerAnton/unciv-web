#pragma once

#include "unciv/utils/PlatformScreenReader.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::utils {

/**
 * Lightweight cross-platform locale representation mirroring java.util.Locale
 * for language/country resolution and BCP-47 tag parsing.
 */
struct PlatformLocale {
    std::string language;
    std::string country;
    std::string script;
    std::string variant;

    PlatformLocale() = default;
    PlatformLocale(std::string lang, std::string ctry = "", std::string scr = "", std::string var = "");

    std::string toLanguageTag() const;
    bool softEquals(const PlatformLocale& other) const noexcept;

    bool operator==(const PlatformLocale& other) const noexcept;
    bool operator!=(const PlatformLocale& other) const noexcept;

    static PlatformLocale forLanguageTag(std::string_view tag);
    static PlatformLocale getDefault();
};

using Locale = PlatformLocale;

class PlatformSpecific {
public:
    using CurrentProviderFn = std::function<PlatformSpecific*()>;

    virtual ~PlatformSpecific() = default;

    /** Whether online multiplayer transport features are available on this platform. */
    virtual bool supportsOnlineMultiplayer() const { return true; }

    /** Notifies player that their multiplayer turn started. */
    virtual void notifyTurnStarted() {}

    /** Install system audio hooks. */
    virtual void installAudioHooks() {}

    /** If not empty, this is the path to the directory in which to store the local files - mods, saves, maps, etc. */
    virtual std::optional<std::string> getCustomDataDirectory() const { return std::nullopt; }
    virtual void setCustomDataDirectory(const std::optional<std::string>& path) { (void)path; }

    /** If the OS localizes all error messages, this should provide a lookup. */
    virtual std::optional<std::string> getSystemErrorMessage(int errorCode) const {
        (void)errorCode;
        return std::nullopt;
    }

    /** Completed garbage collections, or std::nullopt when the platform does not expose this metric. */
    virtual std::optional<int> getGcCount() const { return std::nullopt; }

    /** Get system locale, on Android 13+ app-specific locale. */
    virtual PlatformLocale getDefaultLocale() const { return PlatformLocale::getDefault(); }

    /** Direct native filesystem operations (rename, canonical paths) are available. */
    virtual bool hasJavaFileAccess() const { return true; }

    /** Arbitrary HTTP downloads work (browsers are limited by CORS). */
    virtual bool canDownloadFromUrl() const { return true; }

    /** Connection to the screen reader, for blind players. */
    virtual PlatformScreenReader& getScreenReader() { return PlatformScreenReader::none(); }
    virtual const PlatformScreenReader& getScreenReader() const { return PlatformScreenReader::none(); }

    /** Default no-op platform implementation mirroring PlatformSpecific.noPlatform. */
    class NoPlatform;

    /** Returns the lazily initialized fallback no-op PlatformSpecific instance. */
    static PlatformSpecific& noPlatform();

    /** Returns the active PlatformSpecific implementation, or noPlatform() if none is registered. */
    static PlatformSpecific& current();

    /** Registers or clears the active PlatformSpecific instance (non-owning pointer). */
    static void setCurrent(PlatformSpecific* platform);
    static void clearCurrent();

    /** Registers a callback (e.g. from UncivGame) that resolves the active PlatformSpecific instance. */
    static void setCurrentProvider(CurrentProviderFn provider);
};

class PlatformSpecific::NoPlatform final : public PlatformSpecific {
public:
    std::optional<std::string> getCustomDataDirectory() const override { return std::nullopt; }
    void setCustomDataDirectory(const std::optional<std::string>& path) override { (void)path; }
    std::optional<int> getGcCount() const override { return std::nullopt; }
};

} // namespace unciv::utils
