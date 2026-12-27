#include "unciv/logic/files/IMediaFinder.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <cctype>
#include <stdexcept>
#include <unordered_set>

namespace unciv::logic::files {

namespace {

std::string replaceFirstCharTitlecase(const std::string& input) {
    if (input.empty()) return input;
    std::string out = input;
    const unsigned char first = static_cast<unsigned char>(out[0]);
    if (first < 0x80U) {
        out[0] = static_cast<char>(std::toupper(first));
    }
    return out;
}

std::string takeUtf8Codepoints(const std::string& input, std::size_t maxCodepoints) {
    std::size_t idx = 0;
    std::size_t count = 0;
    while (idx < input.size() && count < maxCodepoints) {
        const unsigned char c = static_cast<unsigned char>(input[idx]);
        std::size_t len = 1;
        if ((c & 0xE0U) == 0xC0U) len = 2;
        else if ((c & 0xF0U) == 0xE0U) len = 3;
        else if ((c & 0xF8U) == 0xF0U) len = 4;
        if (idx + len > input.size()) break;
        idx += len;
        ++count;
    }
    return input.substr(0, idx);
}

} // namespace

// ============================================================================
// IMediaFinder base methods & companion helpers
// ============================================================================

const models::ruleset::Ruleset* IMediaFinder::getRuleset() const {
    const auto gameInfo = UncivGame::getGameInfoOrNull();
    return gameInfo ? &gameInfo->ruleset : nullptr;
}

std::vector<std::string> IMediaFinder::getInternalMediaNames(const gdx::FileHandle&) const {
    throw std::logic_error(
        "Using IMediaFinder.listMediaFiles from a jar requires overriding getInternalMediaNames");
}

std::optional<gdx::FileHandle> IMediaFinder::findMedia(const std::string& name) const {
    const auto folders = listMediaFolders();
    const auto& extensions = supportedMediaExtensions();
    for (const auto& folder : folders) {
        for (const auto& ext : extensions) {
            const gdx::FileHandle candidate = folder.child(name + ext);
            if (candidate.exists()) {
                return candidate;
            }
        }
    }
    return std::nullopt;
}

std::vector<gdx::FileHandle> IMediaFinder::listMediaFolders() const {
    std::vector<gdx::FileHandle> candidates = listModFolders();
    candidates.push_back(gdx::Gdx::files().internal(mediaSubFolderName()));

    std::vector<gdx::FileHandle> existing;
    existing.reserve(candidates.size());
    for (auto& folder : candidates) {
        if (directoryExists(folder)) {
            existing.push_back(std::move(folder));
        }
    }
    return existing;
}

std::vector<gdx::FileHandle> IMediaFinder::listMediaFiles() const {
    std::vector<gdx::FileHandle> result;
    const auto folders = listMediaFolders();
    const auto& extensions = supportedMediaExtensions();

    for (const auto& folder : folders) {
        if (folder.type() == gdx::FileType::Internal && isRunFromJar()) {
            const auto names = getInternalMediaNames(folder);
            for (const auto& name : names) {
                for (const auto& ext : extensions) {
                    const gdx::FileHandle child = folder.child(name + ext);
                    if (child.exists()) {
                        result.push_back(child);
                    }
                }
            }
        } else {
            auto listed = folder.list();
            result.insert(result.end(),
                          std::make_move_iterator(listed.begin()),
                          std::make_move_iterator(listed.end()));
        }
    }
    return result;
}

gdx::FileHandle IMediaFinder::getModMediaFolder(const std::string& modName) const {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getModFolder(modName).child(mediaSubFolderName());
    }
    return gdx::Gdx::files().local("mods").child(modName).child(mediaSubFolderName());
}

const gdx::OrderedSet<std::string>& IMediaFinder::supportedAudioExtensions() {
    static const gdx::OrderedSet<std::string> kExts = {".mp3", ".ogg", ".wav"};
    return kExts;
}

const gdx::OrderedSet<std::string>& IMediaFinder::supportedImageExtensions() {
    static const gdx::OrderedSet<std::string> kExts = {".png", ".jpg", ".jpeg"};
    return kExts;
}

bool IMediaFinder::isRunFromJar() {
    return gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop && utils::isRunFromJar();
}

bool IMediaFinder::directoryExists(const gdx::FileHandle& handle) {
    if (handle.type() != gdx::FileType::Internal) {
        return handle.exists() && handle.isDirectory();
    }
    if (gdx::Gdx::app().getType() == gdx::ApplicationType::Android) {
        return handle.isDirectory();
    }
    if (isRunFromJar()) {
        return handle.exists();
    }
    return handle.exists() && handle.isDirectory();
}

std::vector<gdx::FileHandle> IMediaFinder::listModFolders() const {
    std::vector<gdx::FileHandle> folders;

    // Mods chosen in the running game go first (including BaseRuleset).
    if (const models::ruleset::Ruleset* ruleset = getRuleset(); ruleset != nullptr) {
        for (const auto& modName : ruleset->mods) {
            folders.push_back(getModMediaFolder(modName));
        }
    }

    // Permanent audiovisual mods next.
    if (UncivGame::isCurrentInitialized()) {
        for (const auto& modName : UncivGame::current().settings.visualMods) {
            folders.push_back(getModMediaFolder(modName));
        }
    }

    return folders;
}

// ============================================================================
// IMediaFinder::Sounds
// ============================================================================

std::vector<std::string> IMediaFinder::Sounds::getInternalMediaNames(
    const gdx::FileHandle&) const {
    if (!uncivSoundNamesCache_.has_value()) {
        uncivSoundNamesCache_ = uncivSoundNames();
    }
    if (!unitAttackSoundsCache_.has_value()) {
        std::vector<std::string> attacks;
        for (const auto& entry : unitAttackSounds()) {
            attacks.push_back(entry.second);
        }
        unitAttackSoundsCache_ = std::move(attacks);
    }

    std::vector<std::string> combined;
    combined.reserve(uncivSoundNamesCache_->size() + unitAttackSoundsCache_->size());
    combined.insert(combined.end(), uncivSoundNamesCache_->begin(), uncivSoundNamesCache_->end());
    combined.insert(combined.end(), unitAttackSoundsCache_->begin(), unitAttackSoundsCache_->end());
    return combined;
}

std::vector<std::string> IMediaFinder::Sounds::uncivSoundNames() {
    std::vector<std::string> result;
    const auto& builtIns = models::UncivSound::getBuiltInSounds();
    result.reserve(builtIns.size());
    for (const auto& sound : builtIns) {
        result.push_back(sound.fileName);
    }
    return result;
}

std::vector<std::pair<const models::ruleset::unit::BaseUnit*, std::string>>
IMediaFinder::Sounds::unitAttackSounds() {
    std::vector<std::pair<const models::ruleset::unit::BaseUnit*, std::string>> result;
    const models::ruleset::Ruleset* ruleset = models::ruleset::RulesetCache::instance().get(
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK));
    if (ruleset == nullptr) {
        return result;
    }

    std::unordered_set<std::string> seen;
    for (const auto& [unitName, unit] : ruleset->units) {
        (void)unitName;
        if (!unit.attackSound.has_value()) {
            continue;
        }
        if (seen.insert(*unit.attackSound).second) {
            result.emplace_back(&unit, *unit.attackSound);
        }
    }
    return result;
}

// ============================================================================
// IMediaFinder::Music
// ============================================================================

std::vector<std::string> IMediaFinder::Music::getInternalMediaNames(
    const gdx::FileHandle&) const {
    return names;
}

// ============================================================================
// IMediaFinder::LabeledSounds
// ============================================================================

const gdx::OrderedMap<std::string, std::string>&
IMediaFinder::LabeledSounds::prettifyUncivSoundNames() {
    static const gdx::OrderedMap<std::string, std::string> kMap = {
        {"", "None"},
        {"notification1", "Notification [1]"},
        {"notification2", "Notification [2]"},
        {"coin", "Buy"},
        {"construction", "Create"},
        {"paper", "Pick a tech"},
        {"policy", "Adopt policy"},
        {"setup", "Set up"},
        {"swap", "Swap units"},
    };
    return kMap;
}

const gdx::OrderedSet<std::string>& IMediaFinder::LabeledSounds::exclusions() {
    static const gdx::OrderedSet<std::string> kExclusions = {"nuke", "fire", "slider"};
    return kExclusions;
}

std::vector<std::pair<std::string, std::string>> IMediaFinder::LabeledSounds::getLabeledSounds() {
    fillCache();
    std::vector<std::pair<std::string, std::string>> entries;
    entries.reserve(cache_.size());
    for (const auto& kv : cache_) {
        entries.emplace_back(kv.first, kv.second);
    }
    return entries;
}

const gdx::OrderedMap<std::string, std::string>&
IMediaFinder::LabeledSounds::getLabeledSoundsMap() {
    fillCache();
    return cache_;
}

std::vector<gdx::FileHandle> IMediaFinder::LabeledSounds::listMediaFolders() const {
    throw std::logic_error("LabeledSounds does not support the normal IMediaFinder API");
}

void IMediaFinder::LabeledSounds::fillCache() {
    if (!cache_.empty()) return;
    cacheBuiltins();
    cacheMods();
    for (const auto& sound : exclusions()) {
        cache_.erase(sound);
    }
}

void IMediaFinder::LabeledSounds::cacheBuiltins() {
    for (const auto& [key, val] : prettifyUncivSoundNames()) {
        cache_.insertOrAssign(key, val);
    }
    for (const auto& sound : uncivSoundNames()) {
        if (!cache_.contains(sound)) {
            cache_.insertOrAssign(sound, replaceFirstCharTitlecase(sound));
        }
    }
    for (const auto& [unitPtr, sound] : unitAttackSounds()) {
        if (unitPtr != nullptr) {
            cache_.insertOrAssign(sound, "[" + unitPtr->name + "] Attack Sound");
        }
    }
}

void IMediaFinder::LabeledSounds::cacheMods() {
    if (!UncivGame::isCurrentInitialized()) return;

    for (const auto& folder : IMediaFinder::Sounds::listMediaFolders()) {
        if (folder.type() == gdx::FileType::Internal) continue;
        const std::string mod = folder.parent().name();
        const std::string modShort = takeUtf8Codepoints(mod, 32);

        if (const models::ruleset::Ruleset* ruleset =
                models::ruleset::RulesetCache::instance().get(mod);
            ruleset != nullptr) {
            for (const auto& [unitName, unit] : ruleset->units) {
                (void)unitName;
                if (!unit.attackSound.has_value()) continue;
                const std::string& sound = *unit.attackSound;
                if (cache_.contains(sound)) continue;
                cache_.insertOrAssign(sound, modShort + ": {[" + unit.name + "] Attack Sound}");
            }
        }

        for (const auto& file : folder.list()) {
            const std::string sound = file.nameWithoutExtension();
            if (cache_.contains(sound)) continue;
            cache_.insertOrAssign(
                sound, modShort + ": " + replaceFirstCharTitlecase(sound) + " {}");
        }
    }
}

} // namespace unciv::logic::files
