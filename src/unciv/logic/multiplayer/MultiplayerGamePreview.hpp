#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/UncivSound.hpp"

#include <cstddef>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <string>

namespace unciv::logic::multiplayer {

/**
 * Thread-safe atomic optional timestamp mirroring Java's `AtomicReference<Instant?>`.
 * Portable across all C++20 standard libraries without requiring trivially-copyable `std::optional`.
 */
class AtomicOptionalInstant {
public:
    AtomicOptionalInstant() = default;
    explicit AtomicOptionalInstant(std::optional<gdx::Instant> initialValue)
        : value_(initialValue) {}

    AtomicOptionalInstant(const AtomicOptionalInstant&) = delete;
    AtomicOptionalInstant& operator=(const AtomicOptionalInstant&) = delete;

    std::optional<gdx::Instant> get() const;
    void set(std::optional<gdx::Instant> newValue);
    bool compareAndSet(const std::optional<gdx::Instant>& expected,
                       const std::optional<gdx::Instant>& desired);

private:
    mutable std::mutex mutex_;
    std::optional<gdx::Instant> value_ = std::nullopt;
};

/** Equality functor for `gdx::FileHandle` mirroring LibGDX `FileHandle.equals`. */
struct FileHandleEqual {
    bool operator()(const gdx::FileHandle& lhs, const gdx::FileHandle& rhs) const noexcept {
        return lhs.type() == rhs.type() && lhs.path() == rhs.path();
    }
};

/** Hash functor for `gdx::FileHandle` mirroring LibGDX `FileHandle.hashCode`. */
struct FileHandleHash {
    std::size_t operator()(const gdx::FileHandle& handle) const noexcept {
        std::size_t hash = 1u;
        hash = hash * 37u + static_cast<std::size_t>(handle.type());
        hash = hash * 67u + std::hash<std::string>{}(handle.path());
        return hash;
    }
};

/**
 * Represents an in-memory and disk-backed preview of an online multiplayer game.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGamePreview` 1:1.
 */
class MultiplayerGamePreview {
public:
    /**
     * Runtime hooks decoupling `MultiplayerGamePreview` from not-yet-translated modules
     * (`UncivFiles`, `SoundPlayer`). Complete built-in file I/O fallbacks are used when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `UncivGame.Current.files.loadGamePreviewFromFile(fileHandle)`. */
        std::function<GameInfoPreview(const gdx::FileHandle& fileHandle)> loadGamePreviewFromFile;

        /** Mirrors `UncivGame.Current.files.saveMultiplayerGamePreview(gamePreview, fileHandle)`. */
        std::function<void(const GameInfoPreview& gamePreview, const gdx::FileHandle& fileHandle)>
            saveMultiplayerGamePreview;

        /** Mirrors `SoundPlayer.play(sound)`. */
        std::function<void(const models::UncivSound& sound)> playSound;
    };

    gdx::FileHandle fileHandle;
    std::optional<GameInfoPreview> preview;
    std::string name;
    std::exception_ptr error;

    explicit MultiplayerGamePreview(
        gdx::FileHandle handle,
        std::optional<GameInfoPreview> initialPreview = std::nullopt,
        std::optional<gdx::Instant> initialLastOnlineUpdate = std::nullopt);

    MultiplayerGamePreview(const MultiplayerGamePreview&) = delete;
    MultiplayerGamePreview& operator=(const MultiplayerGamePreview&) = delete;

    /** Returns the more recent of the local file modification time and last online update. */
    gdx::Instant getLastUpdate() const;

    /**
     * Requests a remote preview update from the server with automatic throttling
     * unless [forceUpdate] is true.
     *
     * Fires `MultiplayerGameUpdateStarted` followed by `MultiplayerGameUpdated`,
     * `MultiplayerGameUpdateUnchanged`, or `MultiplayerGameUpdateFailed` on the GL thread.
     */
    void requestUpdate(bool forceUpdate = false);

    /**
     * Manually updates the local preview on disk and in memory, dispatches
     * `MultiplayerGameUpdated`, and plays the turn notification sound if applicable.
     */
    void updatePreview(const GameInfoPreview& gameInfo);

    bool operator==(const MultiplayerGamePreview& other) const noexcept {
        return FileHandleEqual{}(fileHandle, other.fileHandle);
    }
    bool operator!=(const MultiplayerGamePreview& other) const noexcept {
        return !(*this == other);
    }

    std::size_t hashCode() const noexcept {
        return FileHandleHash{}(fileHandle);
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct GameUpdateResult {
        enum class Type { CHANGED, UNCHANGED, FAILURE };

        Type type = Type::FAILURE;
        std::optional<GameInfoPreview> status = std::nullopt;
        std::exception_ptr error = nullptr;

        GameUpdateResult(Type resultType, GameInfoPreview resultStatus)
            : type(resultType), status(std::move(resultStatus)), error(nullptr) {}

        explicit GameUpdateResult(std::exception_ptr resultError)
            : type(Type::FAILURE), status(std::nullopt), error(std::move(resultError)) {}
    };

    GameInfoPreview loadPreviewFromFile();
    void setNewPreview(const GameInfoPreview& gamePreview);
    bool needsUpdate() const noexcept { return !preview.has_value() || error != nullptr; }
    GameUpdateResult update();
    void playMultiplayerTurnNotification(const GameInfoPreview& gameInfoPreview) const;

    AtomicOptionalInstant lastOnlineUpdate_;
};

} // namespace unciv::logic::multiplayer
