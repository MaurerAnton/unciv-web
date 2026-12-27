#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/BackwardCompatibility.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/OnlineMultiplayerEvents.hpp"
#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <chrono>
#include <stdexcept>
#include <utility>

namespace unciv::logic::multiplayer {

namespace {

constexpr std::int64_t kDropboxThrottlePeriodSeconds = 8;
constexpr std::int64_t kCustomServerThrottlePeriodSeconds = 1;

std::mutex& previewHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerGamePreview::RuntimeHooks& previewHooksSlot() {
    static MultiplayerGamePreview::RuntimeHooks hooks;
    return hooks;
}

gdx::Duration getUpdateThrottleInterval() {
    const std::int64_t seconds = Multiplayer::usesCustomServer()
        ? kCustomServerThrottlePeriodSeconds
        : kDropboxThrottlePeriodSeconds;
    return std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(seconds));
}

GameInfoPreview defaultLoadPreviewFromFile(const gdx::FileHandle& fileHandle) {
    const std::string raw = fileHandle.readString("UTF-8");
    if (gdx::str::isBlank(raw)) {
        throw json::SerializationException("The file for the game " + fileHandle.name() +
                                           " is empty");
    }
    const std::string decoded = storage::MultiplayerServer::decodeTransparently(raw);
    if (gdx::str::isBlank(decoded)) {
        throw json::SerializationException("The file for the game " + fileHandle.name() +
                                           " is empty");
    }
    GameInfoPreview preview = json::json().fromJson<GameInfoPreview>(decoded);
    BackwardCompatibility::migrateCivID(preview);
    return preview;
}

void defaultSavePreviewToFile(const GameInfoPreview& gamePreview,
                              const gdx::FileHandle& fileHandle) {
    utils::debug("Saving GameInfoPreview %s to %s", gamePreview.gameId, fileHandle.path());
    fileHandle.writeString(json::json().toJson(gamePreview), false, "UTF-8");
}

} // namespace

// ============================================================================
// AtomicOptionalInstant
// ============================================================================

std::optional<gdx::Instant> AtomicOptionalInstant::get() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return value_;
}

void AtomicOptionalInstant::set(std::optional<gdx::Instant> newValue) {
    std::lock_guard<std::mutex> lock(mutex_);
    value_ = newValue;
}

bool AtomicOptionalInstant::compareAndSet(const std::optional<gdx::Instant>& expected,
                                          const std::optional<gdx::Instant>& desired) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (value_ != expected) {
        return false;
    }
    value_ = desired;
    return true;
}

// ============================================================================
// MultiplayerGamePreview
// ============================================================================

MultiplayerGamePreview::MultiplayerGamePreview(gdx::FileHandle handle,
                                               std::optional<GameInfoPreview> initialPreview,
                                               std::optional<gdx::Instant> initialLastOnlineUpdate)
    : fileHandle(std::move(handle)),
      preview(std::move(initialPreview)),
      name(fileHandle.name()),
      error(nullptr),
      lastOnlineUpdate_(initialLastOnlineUpdate) {
    if (!preview.has_value()) {
        try {
            loadPreviewFromFile();
        } catch (...) {
            error = std::current_exception();
        }
    }
}

gdx::Instant MultiplayerGamePreview::getLastUpdate() const {
    const gdx::Instant lastFileUpdateTime(std::chrono::milliseconds(fileHandle.lastModified()));
    const std::optional<gdx::Instant> lastOnlineUpdateTime = lastOnlineUpdate_.get();
    if (!lastOnlineUpdateTime.has_value() || lastFileUpdateTime > *lastOnlineUpdateTime) {
        return lastFileUpdateTime;
    }
    return *lastOnlineUpdateTime;
}

GameInfoPreview MultiplayerGamePreview::loadPreviewFromFile() {
    const RuntimeHooks hooks = getRuntimeHooks();
    GameInfoPreview previewFromFile;
    if (hooks.loadGamePreviewFromFile) {
        previewFromFile = hooks.loadGamePreviewFromFile(fileHandle);
    } else if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        previewFromFile = UncivGame::current().files->loadGamePreviewFromFile(fileHandle);
    } else {
        previewFromFile = defaultLoadPreviewFromFile(fileHandle);
    }
    preview = previewFromFile;
    return previewFromFile;
}

void MultiplayerGamePreview::setNewPreview(const GameInfoPreview& gamePreview) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.saveMultiplayerGamePreview) {
        hooks.saveMultiplayerGamePreview(gamePreview, fileHandle);
    } else if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        UncivGame::current().files->saveMultiplayerGamePreview(gamePreview, fileHandle);
    } else {
        defaultSavePreviewToFile(gamePreview, fileHandle);
    }
    preview = gamePreview;
    error = nullptr;
}

void MultiplayerGamePreview::requestUpdate(bool forceUpdate) {
    auto onUnchanged = [this]() -> GameUpdateResult {
        if (preview.has_value()) {
            return GameUpdateResult(GameUpdateResult::Type::UNCHANGED, *preview);
        }
        return GameUpdateResult(
            std::make_exception_ptr(std::runtime_error("Multiplayer game preview is unavailable")));
    };
    auto onError = [this](std::exception_ptr t) -> GameUpdateResult {
        error = t;
        return GameUpdateResult(std::move(t));
    };

    utils::debug("Starting multiplayer game update for %s with id %s",
                 name,
                 preview.has_value() ? preview->gameId : std::string("null"));
    const std::string gameName = name;
    utils::Concurrency::runOnGLThread([gameName]() {
        event::EventBus::send(MultiplayerGameUpdateStarted(gameName));
    });

    const gdx::Duration throttleInterval =
        forceUpdate ? gdx::Duration(0) : getUpdateThrottleInterval();
    const GameUpdateResult updateResult =
        (forceUpdate || needsUpdate())
            ? attemptAction(lastOnlineUpdate_, onUnchanged, onError, [this]() { return update(); })
            : throttle(lastOnlineUpdate_, throttleInterval, onUnchanged, onError,
                       [this]() { return update(); });

    if (updateResult.type == GameUpdateResult::Type::CHANGED && updateResult.status.has_value()) {
        utils::debug("Game update for %s with id %s had remote change",
                     name,
                     updateResult.status->gameId);
        const GameInfoPreview updatedStatus = *updateResult.status;
        utils::Concurrency::runOnGLThread([gameName, updatedStatus]() {
            event::EventBus::send(MultiplayerGameUpdated(gameName, updatedStatus));
        });
    } else if (updateResult.type == GameUpdateResult::Type::FAILURE &&
               updateResult.error != nullptr) {
        utils::debug("Game update for %s with id %s failed: %s",
                     name,
                     preview.has_value() ? preview->gameId : std::string("null"),
                     updateResult.error);
        const std::exception_ptr updateErr = updateResult.error;
        utils::Concurrency::runOnGLThread([gameName, updateErr]() {
            event::EventBus::send(MultiplayerGameUpdateFailed(gameName, updateErr));
        });
    } else if (updateResult.type == GameUpdateResult::Type::UNCHANGED &&
               updateResult.status.has_value()) {
        utils::debug("Game update for %s with id %s had no changes",
                     name,
                     updateResult.status->gameId);
        error = nullptr;
        const GameInfoPreview unchangedStatus = *updateResult.status;
        utils::Concurrency::runOnGLThread([gameName, unchangedStatus]() {
            event::EventBus::send(MultiplayerGameUpdateUnchanged(gameName, unchangedStatus));
        });
    } else {
        throw std::logic_error("Unknown update event");
    }
}

MultiplayerGamePreview::GameUpdateResult MultiplayerGamePreview::update() {
    const GameInfoPreview curPreview = preview.has_value() ? *preview : loadPreviewFromFile();
    const std::optional<std::string>& serverIdentifier =
        curPreview.gameParameters.multiplayerServerUrl;
    const GameInfoPreview newPreview =
        storage::MultiplayerServer(serverIdentifier).tryDownloadGamePreview(curPreview.gameId);
    if (newPreview.turns == curPreview.turns &&
        newPreview.currentPlayer == curPreview.currentPlayer) {
        return GameUpdateResult(GameUpdateResult::Type::UNCHANGED, newPreview);
    }

    setNewPreview(newPreview);
    return GameUpdateResult(GameUpdateResult::Type::CHANGED, newPreview);
}

void MultiplayerGamePreview::updatePreview(const GameInfoPreview& gameInfo) {
    utils::debug("Doing manual update of game %s", gameInfo.gameId);

    lastOnlineUpdate_.set(std::chrono::system_clock::now());
    setNewPreview(gameInfo);

    const std::string gameName = name;
    utils::withGLContext([this, gameName, gameInfo]() {
        event::EventBus::send(MultiplayerGameUpdated(gameName, gameInfo));
        playMultiplayerTurnNotification(gameInfo);
    });
}

void MultiplayerGamePreview::playMultiplayerTurnNotification(
    const GameInfoPreview& gameInfoPreview) const {
    if (!isUsersTurn(gameInfoPreview)) {
        return;
    }
    if (UncivGame::isDeepLinkedGameLoading()) {
        // Already arrived here through a turn notification; no need to notify again.
        return;
    }

    if (!UncivGame::isCurrentInitialized()) {
        return;
    }

    const auto& mpSettings = UncivGame::current().settings.multiplayer;
    const auto& soundSetting = UncivGame::isCurrentGame(gameInfoPreview.gameId)
        ? mpSettings.currentGameTurnNotificationSound
        : mpSettings.otherGameTurnNotificationSound;

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.playSound) {
        hooks.playSound(models::UncivSound(soundSetting.fileName));
    }
}

void MultiplayerGamePreview::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(previewHooksMutex());
    previewHooksSlot() = std::move(hooks);
}

MultiplayerGamePreview::RuntimeHooks MultiplayerGamePreview::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(previewHooksMutex());
    return previewHooksSlot();
}

void MultiplayerGamePreview::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(previewHooksMutex());
    previewHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::multiplayer
