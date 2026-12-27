#include "unciv/ui/screens/worldscreen/unit/AutoPlay.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/Timers.hpp"

#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::ui::screens::worldscreen::unit {

namespace {

std::mutex& autoPlayHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AutoPlay::RuntimeHooks& autoPlayHooksSlot() {
    static AutoPlay::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void AutoPlay::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(autoPlayHooksMutex());
    autoPlayHooksSlot() = std::move(hooks);
}

AutoPlay::RuntimeHooks AutoPlay::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(autoPlayHooksMutex());
    return autoPlayHooksSlot();
}

void AutoPlay::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(autoPlayHooksMutex());
    autoPlayHooksSlot() = RuntimeHooks{};
}

void AutoPlay::registerRuntimeHooks() {
    UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.createAutoPlay) {
        gameHooks.createAutoPlay =
            [](const models::metadata::GameSettings::GameSettingsAutoPlay& settings)
            -> std::shared_ptr<AutoPlay> {
            if (UncivGame::isCurrentInitialized() &&
                &settings == &UncivGame::current().settings.autoPlay) {
                return std::make_shared<AutoPlay>(UncivGame::current().settings.autoPlay);
            }
            return std::make_shared<AutoPlay>(settings);
        };
        UncivGame::setRuntimeHooks(std::move(gameHooks));
    }
}

AutoPlay::AutoPlay(models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings)
    : autoPlaySettingsRef_(&autoPlaySettings) {}

AutoPlay::AutoPlay(const models::metadata::GameSettings::GameSettingsAutoPlay& autoPlaySettings)
    : autoPlaySettingsRef_(nullptr),
      ownedAutoPlaySettings_(autoPlaySettings) {}

const models::metadata::GameSettings::GameSettingsAutoPlay& AutoPlay::activeSettings() const noexcept {
    return autoPlaySettingsRef_ != nullptr ? *autoPlaySettingsRef_ : ownedAutoPlaySettings_;
}

void AutoPlay::setWorldScreenPlayersTurn(WorldScreen& worldScreen, bool isPlayersTurn) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setWorldScreenIsPlayersTurn) {
        hooks.setWorldScreenIsPlayersTurn(worldScreen, isPlayersTurn);
    }
}

void AutoPlay::startMultiturnAutoPlay() {
    logic::automation::Timers::getSingleton().startTiming();
    autoPlayTurnInProgress.store(false);
    turnsToAutoPlay = activeSettings().autoPlayMaxTurns;
}

void AutoPlay::endTurnMultiturnAutoPlay() {
    if (!activeSettings().autoPlayUntilEnd && turnsToAutoPlay > 0) {
        --turnsToAutoPlay;
    }
}

void AutoPlay::stopAutoPlay() {
    turnsToAutoPlay = 0;
    autoPlayTurnInProgress.store(false);
    logic::automation::Timers::getSingleton().endTiming();
}

void AutoPlay::runAutoPlayJobInNewThread(const std::string& jobName,
                                         WorldScreen& worldScreen,
                                         bool setPlayerTurnAfterEnd,
                                         std::function<void()> job) {
    if (autoPlayTurnInProgress.load()) {
        throw std::logic_error(
            "Trying to start an AutoPlay job while a job is currently running");
    }
    autoPlayTurnInProgress.store(true);
    setWorldScreenPlayersTurn(worldScreen, false);
    autoPlayJob = utils::Concurrency::runOnNonDaemonThreadPool(
        std::optional<std::string_view>(jobName),
        [this, &worldScreen, setPlayerTurnAfterEnd, job = std::move(job)]() {
            if (job) {
                job();
            }
            autoPlayTurnInProgress.store(false);
            if (setPlayerTurnAfterEnd) {
                setWorldScreenPlayersTurn(worldScreen, true);
            }
        });
}

void AutoPlay::runAutoPlayJobInNewThread(const std::string& jobName,
                                         WorldScreen& worldScreen,
                                         std::function<void()> job) {
    runAutoPlayJobInNewThread(jobName, worldScreen, true, std::move(job));
}

bool AutoPlay::isAutoPlaying() const noexcept {
    return turnsToAutoPlay > 0 || autoPlayTurnInProgress.load();
}

bool AutoPlay::isAutoPlayingAndFullAutoPlayAI() const noexcept {
    return isAutoPlaying() && activeSettings().fullAutoPlayAI;
}

bool AutoPlay::shouldContinueAutoPlaying() const noexcept {
    return !autoPlayTurnInProgress.load() && turnsToAutoPlay > 0;
}

} // namespace unciv::ui::screens::worldscreen::unit
