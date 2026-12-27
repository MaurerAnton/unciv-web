#pragma once

#include <exception>
#include <functional>
#include <istream>
#include <memory>
#include <ostream>
#include <string>

namespace unciv::logic::files {

/**
 * Contract for platform-specific helper classes to provide streams to arbitrary external
 * locations, chosen interactively by the user.
 *
 * Implementation note: If a location is obtained via [requestLoadLocation] and the same file is
 * later saved with [requestSaveLocation]/[saveGame], the suggestedLocation passed should be the
 * location returned then.
 *
 * Mirrors `com.unciv.logic.files.PlatformSaverLoader` 1:1.
 */
class PlatformSaverLoader {
public:
    using SaveLocationChosenCallback =
        std::function<void(std::ostream& stream, const std::string& location)>;
    using LoadLocationChosenCallback =
        std::function<void(std::istream& stream, const std::string& location)>;
    using SavedCallback = std::function<void(const std::string& location)>;
    using LoadedCallback =
        std::function<void(const std::string& data, const std::string& location)>;
    using ErrorCallback = std::function<void(std::exception_ptr ex)>;

    /**
     * Invisible exception used with onError callbacks to indicate the user cancelled the operation
     * and needs no error message.
     */
    class Cancelled : public std::exception {
    public:
        const char* what() const noexcept override { return "Cancelled"; }
    };

    class NoneImpl;

    static constexpr const char* PLAIN_SAVE_MIME_TYPE = "application/json";
    static constexpr const char* ZIP_SAVE_MIME_TYPE = "application/gzip";

    virtual ~PlatformSaverLoader() = default;

    /**
     * Ask the platform for a place to write to.
     *
     * @param suggestedLocation Suggested filename or previous custom location.
     * @param mimeType Advertised to the platform's file picker.
     * @param onLocationChosen Receives an open, writable stream and the resulting location.
     * @param onError Called only for failures obtaining a location (or user cancellation as [Cancelled]).
     */
    virtual void requestSaveLocation(const std::string& suggestedLocation,
                                     const std::string& mimeType,
                                     SaveLocationChosenCallback onLocationChosen,
                                     ErrorCallback onError = {}) = 0;

    /**
     * Ask the platform for a place to read from.
     *
     * @param onLocationChosen Receives an open, readable stream and the resulting location.
     * @param onError Called only for failures obtaining a location.
     */
    virtual void requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                                     ErrorCallback onError = {}) = 0;

    /**
     * Convenience wrapper around [requestSaveLocation] for saving a game already encoded as String.
     * [isZipped] only affects the advertised mimeType.
     */
    virtual void saveGame(const std::string& data,
                          bool isZipped,
                          const std::string& suggestedLocation,
                          SavedCallback onSaved = {},
                          ErrorCallback onError = {});

    /** Overload mirroring default `isZipped = false`. */
    void saveGame(const std::string& data,
                  const std::string& suggestedLocation,
                  SavedCallback onSaved = {},
                  ErrorCallback onError = {}) {
        saveGame(data, false, suggestedLocation, std::move(onSaved), std::move(onError));
    }

    /**
     * Convenience wrapper around [requestLoadLocation] for loading a String.
     */
    virtual void loadGame(LoadedCallback onLoaded, ErrorCallback onError = {});

    /** Shared no-op implementation mirroring `PlatformSaverLoader.None`. */
    static std::shared_ptr<PlatformSaverLoader> None();
};

/** No-op implementation mirroring `PlatformSaverLoader.Companion.None`. */
class PlatformSaverLoader::NoneImpl final : public PlatformSaverLoader {
public:
    void requestSaveLocation(const std::string& suggestedLocation,
                             const std::string& mimeType,
                             SaveLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override {
        (void)suggestedLocation;
        (void)mimeType;
        (void)onLocationChosen;
        (void)onError;
    }

    void requestLoadLocation(LoadLocationChosenCallback onLocationChosen,
                             ErrorCallback onError = {}) override {
        (void)onLocationChosen;
        (void)onError;
    }
};

} // namespace unciv::logic::files
