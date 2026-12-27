#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::files {

/**
 * Encapsulates how media files (sounds, music, voices, extra images) are located and
 * enumerated across active game mods, permanent audiovisual mods, and built-in assets.
 *
 * Mirrors `com.unciv.logic.files.IMediaFinder` 1:1.
 */
class IMediaFinder {
public:
    class Sounds;
    class Music;
    class Voices;
    class Images;
    class LabeledSounds;

    virtual ~IMediaFinder() = default;

    // --- Control ---

    /**
     * Set of supported extensions including the leading dot (e.g. `{".mp3", ".ogg", ".wav"}`).
     * Supplying `{""}` matches exact full names without guessing extensions.
     */
    virtual const gdx::OrderedSet<std::string>& supportedMediaExtensions() const = 0;

    /** Name of the assets subfolder under a Mod folder or internal assets directory. */
    virtual std::string mediaSubFolderName() const = 0;

    /**
     * Access the current Ruleset; defaults to `UncivGame::getGameInfoOrNull()->ruleset`.
     * Returns `nullptr` if no game is loaded.
     */
    virtual const models::ruleset::Ruleset* getRuleset() const;

    /**
     * Supplies possible file names for the built-in folder when running from a packaged jar.
     * Throws `std::logic_error` unless overridden by a specialization.
     */
    virtual std::vector<std::string> getInternalMediaNames(const gdx::FileHandle& folder) const;

    // --- API ---

    /** Finds a specific asset by base [name] across [listMediaFolders] and [supportedMediaExtensions]. */
    virtual std::optional<gdx::FileHandle> findMedia(const std::string& name) const;

    /** Enumerates all existing candidate media folders across game mods, visual mods, and built-ins. */
    virtual std::vector<gdx::FileHandle> listMediaFolders() const;

    /** Enumerates all existing media files across all candidate folders. */
    virtual std::vector<gdx::FileHandle> listMediaFiles() const;

    // --- Internal helpers ---

    gdx::FileHandle getModMediaFolder(const std::string& modName) const;

    static const gdx::OrderedSet<std::string>& supportedAudioExtensions();
    static const gdx::OrderedSet<std::string>& supportedImageExtensions();
    static bool isRunFromJar();

protected:
    static bool directoryExists(const gdx::FileHandle& handle);
    std::vector<gdx::FileHandle> listModFolders() const;
};

/** Media finder specialization for sound effects (`sounds/`). */
class IMediaFinder::Sounds : public IMediaFinder {
public:
    ~Sounds() override = default;

    std::string mediaSubFolderName() const override { return "sounds"; }
    const gdx::OrderedSet<std::string>& supportedMediaExtensions() const override {
        return supportedAudioExtensions();
    }

    std::vector<std::string> getInternalMediaNames(const gdx::FileHandle& folder) const override;

protected:
    static std::vector<std::string> uncivSoundNames();
    static std::vector<std::pair<const models::ruleset::unit::BaseUnit*, std::string>>
    unitAttackSounds();

private:
    mutable std::optional<std::vector<std::string>> uncivSoundNamesCache_;
    mutable std::optional<std::vector<std::string>> unitAttackSoundsCache_;
};

/** Media finder specialization for background music (`music/`). */
class IMediaFinder::Music : public IMediaFinder {
public:
    std::vector<std::string> names = {"Thatched Villagers - Ambient"};

    ~Music() override = default;

    std::string mediaSubFolderName() const override { return "music"; }
    const gdx::OrderedSet<std::string>& supportedMediaExtensions() const override {
        return supportedAudioExtensions();
    }

    std::vector<std::string> getInternalMediaNames(const gdx::FileHandle& folder) const override;
};

/** Media finder specialization for leader voices (`voices/`). */
class IMediaFinder::Voices : public IMediaFinder {
public:
    ~Voices() override = default;

    std::string mediaSubFolderName() const override { return "voices"; }
    const gdx::OrderedSet<std::string>& supportedMediaExtensions() const override {
        return supportedAudioExtensions();
    }
};

/** Media finder specialization for external images (`ExtraImages/`). */
class IMediaFinder::Images : public IMediaFinder {
public:
    ~Images() override = default;

    std::string mediaSubFolderName() const override { return "ExtraImages"; }
    const gdx::OrderedSet<std::string>& supportedMediaExtensions() const override {
        return supportedImageExtensions();
    }
};

/**
 * Specialized subclass providing all accessible sounds paired with human-readable labels.
 * Use [getLabeledSounds] only; [listMediaFolders] throws `std::logic_error`.
 */
class IMediaFinder::LabeledSounds : public IMediaFinder::Sounds {
public:
    ~LabeledSounds() override = default;

    std::vector<std::pair<std::string, std::string>> getLabeledSounds();
    const gdx::OrderedMap<std::string, std::string>& getLabeledSoundsMap();

    std::vector<gdx::FileHandle> listMediaFolders() const override;

private:
    static const gdx::OrderedMap<std::string, std::string>& prettifyUncivSoundNames();
    static const gdx::OrderedSet<std::string>& exclusions();

    void fillCache();
    void cacheBuiltins();
    void cacheMods();

    gdx::OrderedMap<std::string, std::string> cache_;
};

} // namespace unciv::logic::files
