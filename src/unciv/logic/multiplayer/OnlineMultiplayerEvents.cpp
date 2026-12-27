#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"

#include <utility>

namespace unciv::logic::multiplayer {

HasMultiplayerGameName::~HasMultiplayerGameName() = default;

MultiplayerGameUpdateEnded::~MultiplayerGameUpdateEnded() = default;

MultiplayerGameUpdateSucceeded::~MultiplayerGameUpdateSucceeded() = default;

MultiplayerGameUpdated::MultiplayerGameUpdated(std::string gameName, GameInfoPreview gamePreview)
    : name(std::move(gameName)), preview(std::move(gamePreview)) {}

MultiplayerGameUpdated::~MultiplayerGameUpdated() = default;

MultiplayerGameUpdateFailed::MultiplayerGameUpdateFailed(std::string gameName,
                                                         std::exception_ptr updateError)
    : name(std::move(gameName)), error(std::move(updateError)) {}

MultiplayerGameUpdateFailed::~MultiplayerGameUpdateFailed() = default;

std::string MultiplayerGameUpdateFailed::errorMessage() const {
    if (!error) {
        return {};
    }
    try {
        std::rethrow_exception(error);
    } catch (const std::exception& ex) {
        return ex.what() ? std::string(ex.what()) : std::string();
    } catch (...) {
        return "Unknown error";
    }
}

MultiplayerGameUpdateUnchanged::MultiplayerGameUpdateUnchanged(std::string gameName,
                                                               GameInfoPreview gamePreview)
    : name(std::move(gameName)), preview(std::move(gamePreview)) {}

MultiplayerGameUpdateUnchanged::~MultiplayerGameUpdateUnchanged() = default;

MultiplayerGameUpdateStarted::MultiplayerGameUpdateStarted(std::string gameName)
    : name(std::move(gameName)) {}

MultiplayerGameUpdateStarted::~MultiplayerGameUpdateStarted() = default;

MultiplayerGameNameChanged::MultiplayerGameNameChanged(std::string oldName, std::string updatedName)
    : name(std::move(oldName)), newName(std::move(updatedName)) {}

MultiplayerGameNameChanged::~MultiplayerGameNameChanged() = default;

} // namespace unciv::logic::multiplayer
