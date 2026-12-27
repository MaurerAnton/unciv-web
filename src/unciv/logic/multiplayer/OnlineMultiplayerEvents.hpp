#pragma once

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/event/Event.hpp"

#include <concepts>
#include <exception>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::logic::multiplayer {

/**
 * Common interface for online multiplayer events carrying a game name.
 *
 * Mirrors `com.unciv.logic.multiplayer.HasMultiplayerGameName` 1:1.
 */
class HasMultiplayerGameName {
public:
    virtual ~HasMultiplayerGameName();
    virtual const std::string& getName() const noexcept = 0;
};

/**
 * Marker interface for events dispatched when a multiplayer game update finishes
 * (whether updated, unchanged, or failed).
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdateEnded` 1:1.
 */
class MultiplayerGameUpdateEnded : public virtual event::Event,
                                   public virtual HasMultiplayerGameName {
public:
    ~MultiplayerGameUpdateEnded() override;
};

/**
 * Interface for events dispatched when a multiplayer game update completes successfully.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdateSucceeded` 1:1.
 */
class MultiplayerGameUpdateSucceeded : public virtual event::Event,
                                       public virtual HasMultiplayerGameName {
public:
    ~MultiplayerGameUpdateSucceeded() override;
    virtual const GameInfoPreview& getPreview() const noexcept = 0;
};

/**
 * Sent when a multiplayer game successfully updated with remote changes.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdated` 1:1.
 */
class MultiplayerGameUpdated : public MultiplayerGameUpdateEnded,
                               public MultiplayerGameUpdateSucceeded {
public:
    std::string name;
    GameInfoPreview preview;

    MultiplayerGameUpdated(std::string gameName, GameInfoPreview gamePreview);
    ~MultiplayerGameUpdated() override;

    const std::string& getName() const noexcept override { return name; }
    const GameInfoPreview& getPreview() const noexcept override { return preview; }
};

/**
 * Sent when a multiplayer game encountered an error while updating.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdateFailed` 1:1.
 */
class MultiplayerGameUpdateFailed : public MultiplayerGameUpdateEnded {
public:
    std::string name;
    std::exception_ptr error;

    MultiplayerGameUpdateFailed(std::string gameName, std::exception_ptr updateError);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception>
    MultiplayerGameUpdateFailed(std::string gameName, const ExceptionT& updateError)
        : MultiplayerGameUpdateFailed(std::move(gameName), std::make_exception_ptr(updateError)) {}

    ~MultiplayerGameUpdateFailed() override;

    const std::string& getName() const noexcept override { return name; }

    /** Extracts a human-readable message from [error], or an empty string if null. */
    std::string errorMessage() const;
};

/**
 * Sent when a multiplayer game update succeeded with no remote state changes.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdateUnchanged` 1:1.
 */
class MultiplayerGameUpdateUnchanged : public MultiplayerGameUpdateEnded,
                                       public MultiplayerGameUpdateSucceeded {
public:
    std::string name;
    GameInfoPreview preview;

    MultiplayerGameUpdateUnchanged(std::string gameName, GameInfoPreview gamePreview);
    ~MultiplayerGameUpdateUnchanged() override;

    const std::string& getName() const noexcept override { return name; }
    const GameInfoPreview& getPreview() const noexcept override { return preview; }
};

/**
 * Sent when a multiplayer game begins an update check.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameUpdateStarted` 1:1.
 */
class MultiplayerGameUpdateStarted : public virtual event::Event,
                                     public virtual HasMultiplayerGameName {
public:
    std::string name;

    explicit MultiplayerGameUpdateStarted(std::string gameName);
    ~MultiplayerGameUpdateStarted() override;

    const std::string& getName() const noexcept override { return name; }
};

/**
 * Sent when a multiplayer game's local save name is changed.
 *
 * Mirrors `com.unciv.logic.multiplayer.MultiplayerGameNameChanged` 1:1.
 */
class MultiplayerGameNameChanged : public virtual event::Event,
                                   public virtual HasMultiplayerGameName {
public:
    std::string name;
    std::string newName;

    MultiplayerGameNameChanged(std::string oldName, std::string updatedName);
    ~MultiplayerGameNameChanged() override;

    const std::string& getName() const noexcept override { return name; }
};

} // namespace unciv::logic::multiplayer
