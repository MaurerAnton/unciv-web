#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"

#include <ostream>
#include <stdexcept>

namespace unciv::ui::audio {

gdx::OrderedSet<MusicTrackChooserFlags> MusicTrackChooserFlagSet::toOrderedSet() const {
    gdx::OrderedSet<MusicTrackChooserFlags> result;
    for (MusicTrackChooserFlags flag : *this) {
        result.insert(flag);
    }
    return result;
}

std::vector<MusicTrackChooserFlags> MusicTrackChooserFlagSet::toVector() const {
    std::vector<MusicTrackChooserFlags> result;
    result.reserve(size());
    for (MusicTrackChooserFlags flag : *this) {
        result.push_back(flag);
    }
    return result;
}

std::string MusicTrackChooserFlagSet::toString() const {
    std::string out = "[";
    bool first = true;
    for (MusicTrackChooserFlags flag : *this) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += MusicTrackChooserFlagsUtil::name(flag);
    }
    out += "]";
    return out;
}

const std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT>&
MusicTrackChooserFlagsUtil::entries() {
    static const std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT> kEntries = {
        MusicTrackChooserFlags::PrefixMustMatch,
        MusicTrackChooserFlags::SuffixMustMatch,
        MusicTrackChooserFlags::SlowFade,
        MusicTrackChooserFlags::PlaySingle,
        MusicTrackChooserFlags::PlayDefaultFile
    };
    return kEntries;
}

const std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT>&
MusicTrackChooserFlagsUtil::values() {
    return entries();
}

const std::string& MusicTrackChooserFlagsUtil::name(MusicTrackChooserFlags flag) {
    static const std::string kPrefixMustMatch = "PrefixMustMatch";
    static const std::string kSuffixMustMatch = "SuffixMustMatch";
    static const std::string kSlowFade = "SlowFade";
    static const std::string kPlaySingle = "PlaySingle";
    static const std::string kPlayDefaultFile = "PlayDefaultFile";
    static const std::string kUnknown = "Unknown";

    switch (flag) {
        case MusicTrackChooserFlags::PrefixMustMatch:
            return kPrefixMustMatch;
        case MusicTrackChooserFlags::SuffixMustMatch:
            return kSuffixMustMatch;
        case MusicTrackChooserFlags::SlowFade:
            return kSlowFade;
        case MusicTrackChooserFlags::PlaySingle:
            return kPlaySingle;
        case MusicTrackChooserFlags::PlayDefaultFile:
            return kPlayDefaultFile;
    }
    return kUnknown;
}

int MusicTrackChooserFlagsUtil::ordinal(MusicTrackChooserFlags flag) noexcept {
    return static_cast<int>(flag);
}

MusicTrackChooserFlags MusicTrackChooserFlagsUtil::valueOf(std::string_view flagName) {
    const auto parsed = safeValueOf(flagName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant MusicTrackChooserFlags." + std::string(flagName));
    }
    return *parsed;
}

std::optional<MusicTrackChooserFlags> MusicTrackChooserFlagsUtil::safeValueOf(
    std::string_view flagName) {
    if (flagName == "PrefixMustMatch") return MusicTrackChooserFlags::PrefixMustMatch;
    if (flagName == "SuffixMustMatch") return MusicTrackChooserFlags::SuffixMustMatch;
    if (flagName == "SlowFade") return MusicTrackChooserFlags::SlowFade;
    if (flagName == "PlaySingle") return MusicTrackChooserFlags::PlaySingle;
    if (flagName == "PlayDefaultFile") return MusicTrackChooserFlags::PlayDefaultFile;
    return std::nullopt;
}

std::optional<MusicTrackChooserFlags> MusicTrackChooserFlagsUtil::fromStringIgnoreCase(
    std::string_view flagName) {
    for (MusicTrackChooserFlags flag : entries()) {
        if (gdx::str::equalsIgnoreCase(name(flag), flagName)) {
            return flag;
        }
    }
    return std::nullopt;
}

bool MusicTrackChooserFlagsUtil::isValid(std::string_view flagName) {
    return safeValueOf(flagName).has_value();
}

const gdx::OrderedSet<std::string>& MusicTrackChooserFlagsUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = {
        "PrefixMustMatch",
        "SuffixMustMatch",
        "SlowFade",
        "PlaySingle",
        "PlayDefaultFile"
    };
    return kNames;
}

nlohmann::json MusicTrackChooserFlagsUtil::toJson(MusicTrackChooserFlags flag) {
    return nlohmann::json(name(flag));
}

MusicTrackChooserFlags MusicTrackChooserFlagsUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected string JSON for MusicTrackChooserFlags");
    }
    return valueOf(j.get<std::string>());
}

const std::string& musicTrackChooserFlagsName(MusicTrackChooserFlags flag) {
    return MusicTrackChooserFlagsUtil::name(flag);
}

int musicTrackChooserFlagsOrdinal(MusicTrackChooserFlags flag) noexcept {
    return MusicTrackChooserFlagsUtil::ordinal(flag);
}

MusicTrackChooserFlags musicTrackChooserFlagsValueOf(std::string_view flagName) {
    return MusicTrackChooserFlagsUtil::valueOf(flagName);
}

std::optional<MusicTrackChooserFlags> musicTrackChooserFlagsSafeValueOf(
    std::string_view flagName) {
    return MusicTrackChooserFlagsUtil::safeValueOf(flagName);
}

std::ostream& operator<<(std::ostream& os, MusicTrackChooserFlags flag) {
    return os << MusicTrackChooserFlagsUtil::name(flag);
}

std::ostream& operator<<(std::ostream& os, MusicTrackChooserFlagSet flags) {
    return os << flags.toString();
}

void to_json(nlohmann::json& j, MusicTrackChooserFlags flag) {
    j = MusicTrackChooserFlagsUtil::toJson(flag);
}

void from_json(const nlohmann::json& j, MusicTrackChooserFlags& flag) {
    flag = MusicTrackChooserFlagsUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const MusicTrackChooserFlagSet& flags) {
    nlohmann::json arr = nlohmann::json::array();
    for (MusicTrackChooserFlags flag : flags) {
        arr.push_back(MusicTrackChooserFlagsUtil::name(flag));
    }
    j = std::move(arr);
}

void from_json(const nlohmann::json& j, MusicTrackChooserFlagSet& flags) {
    MusicTrackChooserFlagSet parsed;
    if (j.is_array()) {
        for (const auto& item : j) {
            if (item.is_string()) {
                if (auto flag = MusicTrackChooserFlagsUtil::safeValueOf(item.get<std::string>())) {
                    parsed.insert(*flag);
                }
            }
        }
    }
    flags = parsed;
}

} // namespace unciv::ui::audio
