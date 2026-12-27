#include "unciv/ui/audio/MusicController.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Math.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/storage/DropBox.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <istream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace unciv::ui::audio {

namespace {

int roundToInt(float value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    const double shifted = std::floor(static_cast<double>(value) + 0.5);
    if (shifted >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (shifted <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(shifted);
}

gdx::FileHandle getLocalFileSafe(const std::string& path) {
    if (UncivGame::isCurrentInitialized()) {
        UncivGame& game = UncivGame::current();
        if (game.files != nullptr) {
            return game.files->getLocalFile(path);
        }
        if (game.customDataDirectory.has_value()) {
            return gdx::Gdx::files().absolute(*game.customDataDirectory).child(path);
        }
    }
    return gdx::Gdx::files().local(path);
}

const models::metadata::GameSettings& fallbackDefaultSettings() {
    static const models::metadata::GameSettings kDefaultSettings;
    return kDefaultSettings;
}

bool isExternalStorageAvailableSafe() {
    return !gdx::Gdx::files().getExternalStoragePath().empty();
}

} // namespace

// ============================================================================
// Companion statics
// ============================================================================

const std::vector<std::string> MusicController::gdxSupportedFileExtensions = {
    "mp3", "ogg", "wav"
};

const std::vector<std::string>& MusicController::supportedFileExtensions() {
    static const std::vector<std::string> kExtensions = {"mp3", "ogg", "wav"};
    return kExtensions;
}

bool MusicController::needOwnTimer_ = true;
float MusicController::ticksPerSecond_ = MusicController::ticksPerSecondOwn_;
float MusicController::defaultFadingStep = MusicController::defaultFadingStepOwn_;

gdx::FileHandle MusicController::getFile(const std::string& path) {
    if (musicLocation_ == gdx::FileType::External && isExternalStorageAvailableSafe()) {
        return gdx::Gdx::files().external(path);
    }
    return getLocalFileSafe(path);
}

// ============================================================================
// MusicController::MusicTrackInfo
// ============================================================================

std::string MusicController::MusicTrackInfo::toString() const {
    if (track.empty()) {
        // Using em-dash U+2014 (UTF-8: 0xE2 0x80 0x94)
        return "\xE2\x80\x94Paused\xE2\x80\x94";
    }
    if (mod.empty()) {
        return track;
    }
    return mod + ": " + track;
}

MusicController::MusicTrackInfo MusicController::MusicTrackInfo::parse(
    const std::string& fileName) {
    if (fileName.empty()) {
        return MusicTrackInfo("", "", "");
    }
    const std::vector<std::string> fileNameParts = gdx::str::split(fileName, '/');
    const std::string modName =
        (fileNameParts.size() > 1 && fileNameParts[0] == modPath_) ? fileNameParts[1] : "";

    std::size_t trackIndex = 1;
    if (fileNameParts.size() > 3 && fileNameParts[2] == musicPath_) {
        trackIndex = 3;
    } else if (fileNameParts.size() <= 1) {
        trackIndex = 0;
    }
    std::string trackName = fileNameParts[trackIndex];

    std::string type;
    for (const std::string& ext : supportedFileExtensions()) {
        if (gdx::str::endsWith(trackName, "." + ext)) {
            type = ext;
            break;
        }
    }
    trackName = gdx::str::removeSuffix(trackName, "." + type);
    return MusicTrackInfo(modName, trackName, type);
}

// ============================================================================
// Construction & destruction
// ============================================================================

MusicController::MusicController()
    : baseVolume_(settings().musicVolume),
      silenceLengthInTicks_(
          roundToInt(static_cast<float>(settings().pauseBetweenTracks) * ticksPerSecond_)) {
    const std::string oldFallbackPath =
        gdx::str::removePrefix(musicFallbackLocation_, "/");
    const gdx::FileHandle oldFallbackFile = getLocalFileSafe(oldFallbackPath);
    if (oldFallbackFile.exists()) {
        const gdx::FileHandle newFallbackFile = getLocalFileSafe(musicFallbackLocalName_);
        if (!newFallbackFile.exists()) {
            oldFallbackFile.moveTo(newFallbackFile);
        }
    }
}

MusicController::~MusicController() {
    alive_->store(false, std::memory_order_release);
    stopTimer();
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    clearNext();
    clearCurrent();
    clearOverlay();
}

// ============================================================================
// Properties & Pure functions
// ============================================================================

float MusicController::getSilenceLength() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    return static_cast<float>(silenceLengthInTicks_) / ticksPerSecond_;
}

void MusicController::setSilenceLength(float value) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    silenceLengthInTicks_ = static_cast<int>(ticksPerSecond_ * value);
}

std::function<void()> MusicController::getAudioLoopCallback() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    needOwnTimer_ = false;
    ticksPerSecond_ = ticksPerSecondGdx_;
    defaultFadingStep = defaultFadingStepGdx_;
    auto aliveToken = alive_;
    return [this, aliveToken]() {
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        musicTimerTask();
    };
}

std::function<void(std::exception_ptr, std::shared_ptr<gdx::Music>)>
MusicController::getAudioExceptionHandler() {
    auto aliveToken = alive_;
    return [this, aliveToken](std::exception_ptr ex, std::shared_ptr<gdx::Music> music) {
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        audioExceptionHandler(std::move(ex), music);
    };
}

std::string MusicController::currentlyPlaying() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    if (stateShowTrack(state_)) {
        return musicHistory_.empty() ? "" : musicHistory_.back();
    }
    return "";
}

void MusicController::onChange(std::function<void(const MusicTrackInfo&)> listener) {
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (!listener) {
            onTrackChangeListeners_.clear();
        } else {
            onTrackChangeListeners_.push_back(std::move(listener));
        }
    }
    fireOnChange();
}

void MusicController::onChange(std::nullptr_t) {
    onChange(std::function<void(const MusicTrackInfo&)>{});
}

bool MusicController::isMusicAvailable() const {
    return !getAllMusicFiles().empty();
}

bool MusicController::isPlaying() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    return current_ != nullptr && current_->isPlaying();
}

std::vector<MusicController::MusicTrackInfo> MusicController::getHistory() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    std::vector<MusicTrackInfo> result;
    result.reserve(musicHistory_.size());
    for (const std::string& path : musicHistory_) {
        result.push_back(MusicTrackInfo::parse(path));
    }
    return result;
}

std::vector<MusicController::MusicTrackInfo> MusicController::getAllMusicFileInfo() const {
    const std::vector<gdx::FileHandle> files = getAllMusicFiles();
    std::vector<MusicTrackInfo> result;
    result.reserve(files.size());
    for (const gdx::FileHandle& file : files) {
        result.push_back(MusicTrackInfo::parse(file.path()));
    }
    return result;
}

// ============================================================================
// Internal helpers
// ============================================================================

const models::metadata::GameSettings& MusicController::settings() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings;
    }
    return fallbackDefaultSettings();
}

void MusicController::clearCurrent() {
    if (current_ != nullptr) {
        current_->clear();
        current_.reset();
    }
}

void MusicController::clearNext() {
    if (next_ != nullptr) {
        next_->clear();
        next_.reset();
    }
}

void MusicController::startTimer() {
    if (!needOwnTimer_ || musicTimer_ != nullptr) {
        return;
    }
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    // Single-threaded WASM environments cannot spawn background timer threads;
    // ticks are driven externally via getAudioLoopCallback().
    return;
#else
    // Start background TimerTask which manages track changes and fades -
    // on desktop, we get callbacks from the app.loop instead.
    const long long timerPeriodMs =
        std::max<long long>(1LL, static_cast<long long>(roundToInt(1000.0f / ticksPerSecond_)));
    auto timerState = std::make_shared<TimerState>();
    musicTimer_ = timerState;
    auto aliveToken = alive_;
    timerState->thread = std::thread([this, timerState, aliveToken, timerPeriodMs]() {
        utils::setCurrentThreadName("MusicTimer");
        while (true) {
            {
                std::unique_lock<std::mutex> lock(timerState->mutex);
                const bool stopped = timerState->cv.wait_for(
                    lock,
                    std::chrono::milliseconds(timerPeriodMs),
                    [&timerState]() { return timerState->stop; });
                if (stopped) {
                    return;
                }
            }
            if (!aliveToken->load(std::memory_order_acquire)) {
                return;
            }
            try {
                musicTimerTask();
            } catch (...) {
                utils::Concurrency::handleUncaughtThrowable(std::current_exception());
            }
        }
    });
#endif
}

void MusicController::stopTimer() {
    std::shared_ptr<TimerState> timerToStop;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (musicTimer_ == nullptr) {
            return;
        }
        timerToStop = std::move(musicTimer_);
    }
    {
        std::lock_guard<std::mutex> lock(timerToStop->mutex);
        timerToStop->stop = true;
    }
    timerToStop->cv.notify_all();
    if (timerToStop->thread.joinable()) {
        if (timerToStop->thread.get_id() == std::this_thread::get_id()) {
            timerToStop->thread.detach();
        } else {
            timerToStop->thread.join();
        }
    }
}

void MusicController::musicTimerTask() {
    // This ticks [ticksPerSecond] times per second. Runs on Gdx main thread in desktop only.
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);

    if (overlay_ != nullptr) {
        overlayTick(*overlay_);
    }

    switch (state_) {
        case ControllerState::Idle:
            return;

        case ControllerState::Playing:
        case ControllerState::PlaySingle:
            if (current_ == nullptr) {
                if (next_ == nullptr) {
                    // No music to play - begin silence or shut down.
                    ticksOfSilence_ = 0;
                    state_ = (state_ == ControllerState::PlaySingle)
                                 ? ControllerState::Shutdown
                                 : ControllerState::Silence;
                    fireOnChange();
                } else if (MusicTrackController::canPlay(next_->state())) {
                    // Next track -
                    // if top slot empty and a next exists, move it to top and start.
                    current_ = std::move(next_);
                    next_.reset();
                    if (!current_->play()) {
                        // Retry another track if playback start fails, after an extended pause.
                        ticksOfSilence_ = -silenceLengthInTicks_ - 1000;
                        state_ = ControllerState::Silence;
                    } else {
                        fireOnChange();
                    }
                }
                // Else wait for the thread of next.load() to finish.
            } else if (!current_->isPlaying()) {
                // Normal end of track - or the OS stopped the playback (Android pause).
                clearCurrent();
                // Rest handled next tick.
            } else {
                if (current_->timerTick() == MusicTrackController::State::Idle) {
                    clearCurrent();
                }
                if (next_ != nullptr) {
                    next_->timerTick();
                }
            }
            break;

        case ControllerState::Silence:
            if (++ticksOfSilence_ > silenceLengthInTicks_) {
                ticksOfSilence_ = 0;
                chooseTrack();
            }
            break;

        case ControllerState::Shutdown:
            // Fade out first, when all queue entries are idle set up for real shutdown.
            if ((current_ == nullptr || current_->shutdownTick()) &&
                (next_ == nullptr || next_->shutdownTick())) {
                state_ = ControllerState::Cleanup;
            }
            break;

        case ControllerState::Cleanup:
            shutdown(); // stops timer/sets Idle so this will not repeat
            break;

        case ControllerState::Pause:
        case ControllerState::PauseOnShutdown:
            if (current_ != nullptr) {
                current_->timerTick();
            }
            break;
    }
}

void MusicController::shutdown() {
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        state_ = ControllerState::Idle;
        fireOnChange();
        // keep onTrackChangeListeners! OptionsPopup will want to know when we start up again
        clearNext();
        clearCurrent();
        clearOverlay();
        musicHistory_.clear();
        utils::Log::debug("MusicController shut down.");
    }
    stopTimer();
}

void MusicController::audioExceptionHandler(std::exception_ptr ex,
                                            const std::shared_ptr<gdx::Music>& music) {
    // Should run only in exceptional cases when the Gdx codecs actually have trouble with a
    // file. Most playback problems are caught by the similar handler in MusicTrackController.

    // Gdx will try to read more data from file in Lwjgl3Application.loop even for
    // Music instances that already have thrown an exception.
    // Disposing as quickly as possible is a feeble attempt to prevent that.
    if (music != nullptr) {
        music->dispose();
    }
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (next_ != nullptr && music == next_->music()) {
            clearNext();
        }
        if (current_ != nullptr && music == current_->music()) {
            clearCurrent();
        }
        if (overlay_ != nullptr && music == overlay_->music()) {
            clearOverlay();
        }
    }

    if (ex) {
        utils::Log::error("Error playing music", ex);
    } else {
        utils::Log::error("Error playing music");
    }

    // Since this is a rare emergency, go a simple way to reboot music later.
    auto aliveToken = alive_;
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    gdx::Gdx::app().postRunnable([this, aliveToken]() {
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        this->chooseTrack();
    });
#else
    std::thread([this, aliveToken]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(2000));
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        gdx::Gdx::app().postRunnable([this, aliveToken]() {
            if (!aliveToken->load(std::memory_order_acquire)) {
                return;
            }
            this->chooseTrack();
        });
    }).detach();
#endif
}

std::vector<gdx::FileHandle> MusicController::getMusicFolders(
    const std::string& folder,
    const std::function<gdx::FileHandle()>& getDefault) const {
    std::vector<std::string> combinedMods;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        const auto& visualMods = settings().visualMods;
        gdx::OrderedSet<std::string> uniqueMods;
        for (const std::string& mod : visualMods) {
            uniqueMods.insert(mod);
        }
        for (const std::string& mod : mods_) {
            uniqueMods.insert(mod);
        }
        combinedMods = uniqueMods.toVector();
    }

    std::vector<gdx::FileHandle> folders;
    const gdx::FileHandle modsRoot = getFile(modPath_);
    for (const std::string& mod : combinedMods) {
        const gdx::FileHandle candidate = modsRoot.child(mod).child(folder);
        if (candidate.exists() && candidate.isDirectory()) {
            folders.push_back(candidate);
        }
    }

    const gdx::FileHandle defaultFolder = getDefault ? getDefault() : getFile(folder);
    if (defaultFolder.exists() && defaultFolder.isDirectory()) {
        folders.push_back(defaultFolder);
    }
    return folders;
}

std::vector<gdx::FileHandle> MusicController::getAllMusicFiles() const {
    std::vector<gdx::FileHandle> files;
    const auto& extensions = supportedFileExtensions();
    for (const gdx::FileHandle& folder : getMusicFolders()) {
        for (const gdx::FileHandle& entry : folder.list()) {
            if (entry.exists() && !entry.isDirectory() &&
                gdx::contains(extensions, entry.extension())) {
                files.push_back(entry);
            }
        }
    }
    return files;
}

std::optional<gdx::FileHandle> MusicController::chooseFile(
    const std::string& prefix,
    const std::string& suffix,
    MusicTrackChooserFlagSet flags) const {
    if (flags.contains(MusicTrackChooserFlags::PlayDefaultFile)) {
        const gdx::FileHandle defaultFile = getFile(musicFallbackLocalName_);
        // Test so if someone never downloaded Thatched Villagers,
        // their volume slider will still play music.
        if (defaultFile.exists()) {
            return defaultFile;
        }
    }

    // Scan whole music folder and mods to find best match for desired prefix and/or suffix.
    const bool prefixMustMatch = flags.contains(MusicTrackChooserFlags::PrefixMustMatch);
    const bool suffixMustMatch = flags.contains(MusicTrackChooserFlags::SuffixMustMatch);

    std::vector<gdx::FileHandle> candidates;
    for (const gdx::FileHandle& file : getAllMusicFiles()) {
        const std::string stem = file.nameWithoutExtension();
        if ((!prefixMustMatch || gdx::str::startsWith(stem, prefix)) &&
            (!suffixMustMatch || gdx::str::endsWith(stem, suffix))) {
            candidates.push_back(file);
        }
    }

    if (candidates.empty()) {
        return std::nullopt;
    }

    // Randomize before stable sort so ties are uniformly shuffled without violating strict weak ordering.
    gdx::Random::Default().shuffle(candidates);

    std::deque<std::string> historySnapshot;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        historySnapshot = musicHistory_;
    }

    auto scoreKey = [&prefix, &suffix, &historySnapshot](const gdx::FileHandle& file) {
        const std::string stem = file.nameWithoutExtension();
        const int prefixScore = gdx::str::startsWith(stem, prefix) ? 0 : 1;
        const int suffixScore = gdx::str::endsWith(stem, suffix) ? 0 : 1;
        const int historyScore = gdx::contains(historySnapshot, file.path()) ? 1 : 0;
        return std::tuple<int, int, int>(prefixScore, suffixScore, historyScore);
    };

    // Sort by prefix match / suffix match / not last played, preserving shuffle order on ties.
    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&scoreKey](const gdx::FileHandle& a, const gdx::FileHandle& b) {
            return scoreKey(a) < scoreKey(b);
        });

    return candidates.front();
}

void MusicController::fireOnChange() {
    std::string playingPath;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (onTrackChangeListeners_.empty()) {
            return;
        }
        playingPath = currentlyPlaying();
    }
    auto aliveToken = alive_;
    utils::Concurrency::runOnGLThread([this, aliveToken, playingPath]() {
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        fireOnChange(MusicTrackInfo::parse(playingPath));
    });
}

void MusicController::fireOnChange(const MusicTrackInfo& trackInfo) {
    std::vector<std::function<void(const MusicTrackInfo&)>> listenersSnapshot;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        listenersSnapshot = onTrackChangeListeners_;
    }
    try {
        for (const auto& listener : listenersSnapshot) {
            if (listener) {
                listener(trackInfo);
            }
        }
    } catch (const std::exception& ex) {
        utils::Log::debug("onTrackChange event invoke failed", ex);
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        onTrackChangeListeners_.clear();
    } catch (...) {
        utils::Log::debug("onTrackChange event invoke failed", std::current_exception());
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        onTrackChangeListeners_.clear();
    }
}

// ============================================================================
// State changing methods
// ============================================================================

void MusicController::setModList(const std::unordered_set<std::string>& newMods) {
    // This is hooked in most places where ImageGetter.setNewRuleset is called.
    // Changes in permanent audiovisual mods are effective without this notification.
    // Only the map editor isn't hooked, so if we wish to play mod-nation-specific tunes in the
    // editor when e.g. a starting location is picked, that will have to be added.
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    mods_ = newMods;
}

void MusicController::setModList(const gdx::OrderedSet<std::string>& newMods) {
    std::unordered_set<std::string> converted;
    converted.reserve(newMods.size());
    for (const std::string& mod : newMods) {
        converted.insert(mod);
    }
    setModList(converted);
}

bool MusicController::chooseTrack(const std::string& prefix,
                                  const std::string& suffix,
                                  MusicTrackChooserFlagSet flags) {
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        if (baseVolume_ == 0.0f) {
            return false;
        }
    }

    const std::optional<gdx::FileHandle> musicFile = chooseFile(prefix, suffix, flags);

    if (!musicFile.has_value()) {
        // MustMatch flags at work or Music folder empty.
        utils::Log::debug("No music found for prefix=%s, suffix=%s, flags=%s",
                          prefix,
                          suffix,
                          flags.toString());
        return false;
    }
    utils::Log::debug("Track chosen: %s for prefix=%s, suffix=%s, flags=%s",
                      musicFile->path(),
                      prefix,
                      suffix,
                      flags.toString());
    return startTrack(*musicFile, flags);
}

bool MusicController::startTrack(const gdx::FileHandle& musicFile,
                                 MusicTrackChooserFlagSet flags) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);

    if (musicFile.path() == currentlyPlaying()) {
        return true; // picked file already playing
    }
    if (!musicFile.exists()) {
        return false; // Safety check - nothing to play found?
    }

    clearNext();
    next_ = std::make_shared<MusicTrackController>(baseVolume_ * maxVolume_);

    next_->load(
        musicFile,
        [this](MusicTrackController&) {
            std::lock_guard<std::recursive_mutex> innerLock(stateMutex_);
            ticksOfSilence_ = 0;
            state_ = ControllerState::Silence; // will retry after one silence period
            next_.reset();
        },
        [this, musicFile, flags](MusicTrackController& track) {
            std::lock_guard<std::recursive_mutex> innerLock(stateMutex_);
            utils::Log::debug("Music queued: %s", musicFile.path());

            if (musicHistory_.size() >= musicHistorySize_) {
                musicHistory_.pop_front();
            }
            musicHistory_.push_back(musicFile.path());

            // This is what makes a track change fade over:
            // current fading out and next fading in at the same time.
            track.play();

            const float fadingStep = defaultFadingStep /
                                     (flags.contains(MusicTrackChooserFlags::SlowFade) ? 5.0f : 1.0f);
            track.startFade(MusicTrackController::State::FadeIn, fadingStep);

            switch (state_) {
                case ControllerState::Playing:
                case ControllerState::PlaySingle:
                    if (current_ != nullptr) {
                        current_->startFade(MusicTrackController::State::FadeOut, fadingStep);
                    }
                    break;
                case ControllerState::Pause:
                    if (current_ != nullptr &&
                        current_->state() == MusicTrackController::State::Idle) {
                        clearCurrent();
                    }
                    break;
                default:
                    break;
            }
        });

    // Yes while the loader is doing its thing we wait for it in a Playing state.
    if (next_ != nullptr) {
        state_ = flags.contains(MusicTrackChooserFlags::PlaySingle)
                     ? ControllerState::PlaySingle
                     : ControllerState::Playing;
    }
    startTimer();
    return true;
}

bool MusicController::chooseTrack(const std::string& prefix,
                                  const std::vector<std::string>& suffixes,
                                  MusicTrackChooserFlagSet flags) {
    for (const std::string& suffix : suffixes) {
        if (chooseTrack(prefix, suffix, flags)) {
            return true;
        }
    }
    return false;
}

bool MusicController::chooseTrack(const std::vector<std::string>& suffixes,
                                  MusicTrackChooserFlagSet flags) {
    return chooseTrack("", suffixes, flags);
}

bool MusicController::startTrack(const MusicTrackInfo& trackInfo) {
    if (trackInfo.track.empty()) {
        return false;
    }
    const std::string path = trackInfo.mod.empty()
                                 ? (std::string(musicPath_) + "/" + trackInfo.track + "." + trackInfo.type)
                                 : ("mods/" + trackInfo.mod + "/" + musicPath_ + "/" +
                                    trackInfo.track + "." + trackInfo.type);
    return startTrack(getFile(path));
}

void MusicController::pause(float speedFactor, bool onShutdown) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    utils::Log::debug("MusicTrackController.pause called");

    if (!stateCanPause(state_)) {
        return; // for example, we're already in "pause" and we activated "pause on shutdown"
    }
    state_ = onShutdown ? ControllerState::PauseOnShutdown : ControllerState::Pause;

    const float fadingStep = defaultFadingStep * gdx::MathUtils::clamp(speedFactor, 0.001f, 1000.0f);
    if (current_ != nullptr) {
        current_->startFade(MusicTrackController::State::FadeOut, fadingStep);
    }
    if (next_ != nullptr && next_->state() == MusicTrackController::State::FadeIn) {
        next_->startFade(MusicTrackController::State::FadeOut);
    }

    pauseOverlay();
}

void MusicController::resumeFromShutdown() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    if (state_ == ControllerState::PauseOnShutdown) {
        resume();
    }
}

void MusicController::resume(float speedFactor) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    utils::Log::debug("MusicTrackController.resume called");
    if ((state_ == ControllerState::Pause || state_ == ControllerState::PauseOnShutdown) &&
        current_ != nullptr && MusicTrackController::canPlay(current_->state()) &&
        current_->music() != nullptr) {
        const float fadingStep =
            defaultFadingStep * gdx::MathUtils::clamp(speedFactor, 0.001f, 1000.0f);
        current_->startFade(MusicTrackController::State::FadeIn, fadingStep);
        // This may circumvent a PlaySingle, but -
        // currently only the main menu resumes, and then it's perfect:
        state_ = ControllerState::Playing;
        current_->play();
    } else if (state_ == ControllerState::Cleanup || state_ == ControllerState::Pause) {
        chooseTrack();
    }

    resumeOverlay();
}

void MusicController::fadeoutToSilence(float duration) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    const float fadingStep = 1.0f / ticksPerSecond_ / duration;
    if (current_ != nullptr) {
        current_->startFade(MusicTrackController::State::FadeOut, fadingStep);
    }
    if (next_ != nullptr) {
        next_->startFade(MusicTrackController::State::FadeOut, fadingStep);
    }
    if (overlay_ != nullptr) {
        overlay_->startFade(MusicTrackController::State::FadeOut, fadingStep);
    }
    state_ = ControllerState::Shutdown;
}

void MusicController::setVolume(float volume) {
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        baseVolume_ = volume;
        if (volume < 0.01f) {
            // Release lock before shutdown stops the timer thread.
        } else {
            if (isPlaying() && current_ != nullptr) {
                current_->setVolume(baseVolume_ * maxVolume_);
            }
            return;
        }
    }
    shutdown();
}

void MusicController::gracefulShutdown() {
    ControllerState currentState = ControllerState::Idle;
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex_);
        currentState = state_;
    }
    if (currentState == ControllerState::Cleanup) {
        shutdown();
    } else {
        fadeoutToSilence(defaultFadeDuration_);
    }
}

void MusicController::downloadDefaultFile() {
    std::unique_ptr<std::istream> fileStream =
        logic::multiplayer::storage::DropBox::instance().downloadFile(musicFallbackLocation_);
    if (!fileStream) {
        throw std::runtime_error("Failed to download default music file from DropBox");
    }
    const std::string rawData((std::istreambuf_iterator<char>(*fileStream)),
                              std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> bytes(rawData.begin(), rawData.end());
    getFile(musicFallbackLocalName_).writeBytes(bytes, false);
}

bool MusicController::isDefaultFileAvailable() const {
    return getFile(musicFallbackLocalName_).exists();
}

// ============================================================================
// Overlay track
// ============================================================================

std::vector<gdx::FileHandle> MusicController::getMatchingFiles(const std::string& folder,
                                                               const std::string& name) const {
    std::vector<gdx::FileHandle> matches;
    const auto& extensions = supportedFileExtensions();
    const std::vector<gdx::FileHandle> folders =
        getMusicFolders(folder, [&folder]() { return gdx::Gdx::files().internal(folder); });
    for (const gdx::FileHandle& dir : folders) {
        // Don't list() here - does not work on packaged internal archives.
        for (const std::string& extension : extensions) {
            const gdx::FileHandle candidate = dir.child(name + "." + extension);
            if (candidate.exists() && !candidate.isDirectory()) {
                matches.push_back(candidate);
            }
        }
    }
    return matches;
}

void MusicController::playOverlay(const std::string& name,
                                  const std::string& folder,
                                  float volume,
                                  bool isLooping,
                                  bool fadeIn) {
    auto aliveToken = alive_;
    utils::Concurrency::run([this, aliveToken, name, folder, volume, isLooping, fadeIn]() {
        // No reason for this to run on GL thread.
        if (!aliveToken->load(std::memory_order_acquire)) {
            return;
        }
        const std::vector<gdx::FileHandle> matching = getMatchingFiles(folder, name);
        if (matching.empty()) {
            return;
        }
        playOverlay(matching.front(), volume, isLooping, fadeIn);
    });
}

void MusicController::playOverlay(const std::string& name) {
    playOverlay(name, "sounds", settings().soundEffectsVolume, false, false);
}

void MusicController::playOverlay(const std::string& name,
                                  const std::string& folder,
                                  bool isLooping,
                                  bool fadeIn) {
    playOverlay(name, folder, settings().soundEffectsVolume, isLooping, fadeIn);
}

void MusicController::playOverlay(const std::string& name,
                                  float volume,
                                  bool isLooping,
                                  bool fadeIn) {
    playOverlay(name, "sounds", volume, isLooping, fadeIn);
}

void MusicController::playVoice(const std::string& name) {
    playOverlay(name, "voices", settings().voicesVolume, false, false);
}

bool MusicController::isVoicesAvailable() const {
    return !getMusicFolders("voices").empty();
}

void MusicController::playOverlay(const gdx::FileHandle& file,
                                  float volume,
                                  bool isLooping,
                                  bool fadeIn) {
    // newMusic() is GL-thread-safe (no OpenAL calls), so loading can happen here on any thread.
    // play() and dispose() make OpenAL calls, so those must run on the GL thread.
    auto controller = std::make_shared<MusicTrackController>(volume, fadeIn ? 0.0f : 1.0f);
    auto aliveToken = alive_;
    controller->load(
        file,
        nullptr,
        [this, aliveToken, controller, isLooping](MusicTrackController& newOverlay) {
            if (!aliveToken->load(std::memory_order_acquire)) {
                controller->clear();
                return;
            }
            std::shared_ptr<MusicTrackController> oldOverlay;
            {
                std::lock_guard<std::recursive_mutex> lock(stateMutex_);
                oldOverlay = std::move(overlay_);
                overlay_.reset();
            }
            if (newOverlay.music() != nullptr) {
                newOverlay.music()->setLooping(isLooping);
            }
            utils::Concurrency::runOnGLThread([aliveToken, oldOverlay, controller]() {
                if (oldOverlay != nullptr) {
                    oldOverlay->clear();
                }
                if (!aliveToken->load(std::memory_order_acquire)) {
                    controller->clear();
                    return;
                }
                controller->play();
                // Must be called even when no fade is desired to correctly transition state.
                controller->startFade(MusicTrackController::State::FadeIn);
            });
            {
                std::lock_guard<std::recursive_mutex> lock(stateMutex_);
                overlay_ = controller;
            }
        });
}

void MusicController::stopOverlay() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    overlayPausing_ = false;
    if (overlay_ != nullptr) {
        overlay_->startFade(MusicTrackController::State::FadeOut);
    }
}

void MusicController::pauseOverlay() {
    overlayPausing_ = true;
    if (overlay_ != nullptr) {
        overlay_->startFade(MusicTrackController::State::FadeOut);
    }
}

void MusicController::resumeOverlay() {
    if (overlay_ == nullptr) {
        return;
    }
    const MusicTrackController::State overlayState = overlay_->state();
    if (!MusicTrackController::canPlay(overlayState) ||
        overlayState == MusicTrackController::State::Playing) {
        return;
    }
    overlay_->startFade(MusicTrackController::State::FadeIn);
    overlay_->play();
}

void MusicController::overlayTick(MusicTrackController& trackController) {
    if (!MusicTrackController::canPlay(trackController.timerTick())) {
        return;
    }
    if (!overlayPausing_ && !trackController.isPlaying()) {
        clearOverlay(); // means FadeOut-to-stop finished
    }
}

void MusicController::clearOverlay() {
    if (overlay_ != nullptr) {
        overlay_->clear();
        overlay_.reset();
    }
}

void MusicController::setOverlayVolume(float volume) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex_);
    if (overlay_ != nullptr) {
        overlay_->setVolume(volume);
    }
}

} // namespace unciv::ui::audio
