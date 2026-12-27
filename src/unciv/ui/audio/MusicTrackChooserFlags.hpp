#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iosfwd>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::audio {

/**
 * Flags controlling how [MusicController] selects and plays music tracks.
 *
 * Mirrors `com.unciv.ui.audio.MusicTrackChooserFlags` 1:1.
 */
enum class MusicTrackChooserFlags {
    /** Makes prefix parameter a mandatory match. */
    PrefixMustMatch = 0,
    /** Makes suffix parameter a mandatory match. */
    SuffixMustMatch = 1,
    /** Extends fade duration by factor 5. */
    SlowFade = 2,
    /** Lets music controller shut down after track ends instead of choosing a random next track. */
    PlaySingle = 3,
    /** Directly choose the 'fallback' file for playback. */
    PlayDefaultFile = 4
};

inline constexpr std::size_t MUSIC_TRACK_CHOOSER_FLAGS_COUNT = 5;

/**
 * Compact bitset mirroring `java.util.EnumSet<MusicTrackChooserFlags>`.
 * Iterates flags in canonical declaration order and supports constexpr construction.
 */
class MusicTrackChooserFlagSet {
public:
    static constexpr std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT>
        kAllFlags = {
            MusicTrackChooserFlags::PrefixMustMatch,
            MusicTrackChooserFlags::SuffixMustMatch,
            MusicTrackChooserFlags::SlowFade,
            MusicTrackChooserFlags::PlaySingle,
            MusicTrackChooserFlags::PlayDefaultFile
        };

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = MusicTrackChooserFlags;
        using difference_type = std::ptrdiff_t;
        using pointer = const MusicTrackChooserFlags*;
        using reference = const MusicTrackChooserFlags&;

        constexpr Iterator() noexcept = default;
        constexpr Iterator(std::uint8_t mask, std::size_t index) noexcept
            : mask_(mask), index_(index) {
            advanceToSetBit();
        }

        constexpr const MusicTrackChooserFlags& operator*() const noexcept {
            return kAllFlags[index_];
        }

        constexpr const MusicTrackChooserFlags* operator->() const noexcept {
            return &kAllFlags[index_];
        }

        constexpr Iterator& operator++() noexcept {
            ++index_;
            advanceToSetBit();
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator copy = *this;
            ++(*this);
            return copy;
        }

        constexpr bool operator==(const Iterator& other) const noexcept {
            return index_ == other.index_ && mask_ == other.mask_;
        }

        constexpr bool operator!=(const Iterator& other) const noexcept {
            return !(*this == other);
        }

    private:
        constexpr void advanceToSetBit() noexcept {
            while (index_ < MUSIC_TRACK_CHOOSER_FLAGS_COUNT &&
                   ((mask_ & static_cast<std::uint8_t>(1u << index_)) == 0u)) {
                ++index_;
            }
        }

        std::uint8_t mask_ = 0u;
        std::size_t index_ = MUSIC_TRACK_CHOOSER_FLAGS_COUNT;
    };

    using iterator = Iterator;
    using const_iterator = Iterator;

    constexpr MusicTrackChooserFlagSet() noexcept = default;

    constexpr explicit MusicTrackChooserFlagSet(MusicTrackChooserFlags flag) noexcept
        : mask_(bitOf(flag)) {}

    constexpr MusicTrackChooserFlagSet(
        std::initializer_list<MusicTrackChooserFlags> flags) noexcept {
        for (MusicTrackChooserFlags flag : flags) {
            mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        }
    }

    template <typename... Flags>
    static constexpr MusicTrackChooserFlagSet of(Flags... flags) noexcept {
        MusicTrackChooserFlagSet set;
        ((set.mask_ = static_cast<std::uint8_t>(set.mask_ | bitOf(flags))), ...);
        return set;
    }

    static constexpr MusicTrackChooserFlagSet noneOf() noexcept {
        return MusicTrackChooserFlagSet{};
    }

    static constexpr MusicTrackChooserFlagSet allOf() noexcept {
        MusicTrackChooserFlagSet set;
        set.mask_ = static_cast<std::uint8_t>((1u << MUSIC_TRACK_CHOOSER_FLAGS_COUNT) - 1u);
        return set;
    }

    constexpr bool contains(MusicTrackChooserFlags flag) const noexcept {
        return (mask_ & bitOf(flag)) != 0u;
    }

    constexpr bool has(MusicTrackChooserFlags flag) const noexcept {
        return contains(flag);
    }

    constexpr std::size_t count(MusicTrackChooserFlags flag) const noexcept {
        return contains(flag) ? 1u : 0u;
    }

    constexpr bool empty() const noexcept {
        return mask_ == 0u;
    }

    constexpr bool isEmpty() const noexcept {
        return empty();
    }

    constexpr std::size_t size() const noexcept {
        std::size_t total = 0;
        for (std::size_t i = 0; i < MUSIC_TRACK_CHOOSER_FLAGS_COUNT; ++i) {
            if ((mask_ & static_cast<std::uint8_t>(1u << i)) != 0u) {
                ++total;
            }
        }
        return total;
    }

    constexpr bool insert(MusicTrackChooserFlags flag) noexcept {
        const std::uint8_t bit = bitOf(flag);
        if (bit == 0u || (mask_ & bit) != 0u) {
            return false;
        }
        mask_ = static_cast<std::uint8_t>(mask_ | bit);
        return true;
    }

    constexpr bool add(MusicTrackChooserFlags flag) noexcept {
        return insert(flag);
    }

    constexpr bool erase(MusicTrackChooserFlags flag) noexcept {
        const std::uint8_t bit = bitOf(flag);
        if (bit == 0u || (mask_ & bit) == 0u) {
            return false;
        }
        mask_ = static_cast<std::uint8_t>(mask_ & static_cast<std::uint8_t>(~bit));
        return true;
    }

    constexpr bool remove(MusicTrackChooserFlags flag) noexcept {
        return erase(flag);
    }

    constexpr void clear() noexcept {
        mask_ = 0u;
    }

    constexpr std::uint8_t mask() const noexcept {
        return mask_;
    }

    constexpr MusicTrackChooserFlagSet operator|(MusicTrackChooserFlagSet other) const noexcept {
        MusicTrackChooserFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ | other.mask_);
        return result;
    }

    constexpr MusicTrackChooserFlagSet operator|(MusicTrackChooserFlags flag) const noexcept {
        MusicTrackChooserFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        return result;
    }

    constexpr MusicTrackChooserFlagSet operator&(MusicTrackChooserFlagSet other) const noexcept {
        MusicTrackChooserFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ & other.mask_);
        return result;
    }

    constexpr MusicTrackChooserFlagSet& operator|=(MusicTrackChooserFlagSet other) noexcept {
        mask_ = static_cast<std::uint8_t>(mask_ | other.mask_);
        return *this;
    }

    constexpr MusicTrackChooserFlagSet& operator|=(MusicTrackChooserFlags flag) noexcept {
        mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        return *this;
    }

    constexpr bool operator==(const MusicTrackChooserFlagSet& other) const noexcept = default;

    constexpr Iterator begin() const noexcept {
        return Iterator(mask_, 0u);
    }

    constexpr Iterator end() const noexcept {
        return Iterator(mask_, MUSIC_TRACK_CHOOSER_FLAGS_COUNT);
    }

    constexpr Iterator cbegin() const noexcept {
        return begin();
    }

    constexpr Iterator cend() const noexcept {
        return end();
    }

    gdx::OrderedSet<MusicTrackChooserFlags> toOrderedSet() const;
    std::vector<MusicTrackChooserFlags> toVector() const;

    /** Formats matching Java `EnumSet.toString()`, e.g. `"[PrefixMustMatch, SlowFade]"`. */
    std::string toString() const;

private:
    static constexpr std::uint8_t bitOf(MusicTrackChooserFlags flag) noexcept {
        const auto idx = static_cast<unsigned>(flag);
        return idx < MUSIC_TRACK_CHOOSER_FLAGS_COUNT
                   ? static_cast<std::uint8_t>(1u << idx)
                   : 0u;
    }

    std::uint8_t mask_ = 0u;
};

// Prebuilt constexpr flag sets mirroring MusicTrackChooserFlags.Companion EnumSet factories.
inline constexpr MusicTrackChooserFlagSet kDefaultMusicTrackChooserFlags =
    MusicTrackChooserFlagSet::of(MusicTrackChooserFlags::SuffixMustMatch);

inline constexpr MusicTrackChooserFlagSet kSetPlayDefaultFlags =
    MusicTrackChooserFlagSet::of(MusicTrackChooserFlags::PlayDefaultFile,
                                 MusicTrackChooserFlags::PlaySingle);

inline constexpr MusicTrackChooserFlagSet kSetSelectNationFlags =
    MusicTrackChooserFlagSet::of(MusicTrackChooserFlags::PrefixMustMatch);

inline constexpr MusicTrackChooserFlagSet kSetSpecificFlags =
    MusicTrackChooserFlagSet::of(MusicTrackChooserFlags::PrefixMustMatch,
                                 MusicTrackChooserFlags::SuffixMustMatch);

inline constexpr MusicTrackChooserFlagSet kSetNextTurnFlags =
    MusicTrackChooserFlagSet::of(MusicTrackChooserFlags::PrefixMustMatch,
                                 MusicTrackChooserFlags::SlowFade);

inline constexpr MusicTrackChooserFlagSet kNoneMusicTrackChooserFlags =
    MusicTrackChooserFlagSet::noneOf();

/**
 * Companion utilities and prebuilt flag sets mirroring `MusicTrackChooserFlags.Companion` 1:1.
 */
class MusicTrackChooserFlagsUtil {
public:
    MusicTrackChooserFlagsUtil() = delete;

    /** All [MusicTrackChooserFlags] entries in canonical declaration order. */
    static const std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<MusicTrackChooserFlags, MUSIC_TRACK_CHOOSER_FLAGS_COUNT>& values();

    /** Canonical Kotlin enum constant name (e.g. `"PrefixMustMatch"`). */
    static const std::string& name(MusicTrackChooserFlags flag);

    /** Zero-based declaration ordinal matching Kotlin `ordinal`. */
    static int ordinal(MusicTrackChooserFlags flag) noexcept;

    /** Exact lookup by enum constant name; throws `std::invalid_argument` if invalid. */
    static MusicTrackChooserFlags valueOf(std::string_view flagName);

    /** Safe lookup by enum constant name, returning `std::nullopt` if absent. */
    static std::optional<MusicTrackChooserFlags> safeValueOf(std::string_view flagName);

    /** Case-insensitive lookup by enum constant name. */
    static std::optional<MusicTrackChooserFlags> fromStringIgnoreCase(std::string_view flagName);

    /** Returns `true` iff [flagName] matches a canonical enum constant name. */
    static bool isValid(std::string_view flagName);

    /** Ordered set of all canonical enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Mirrors `MusicTrackChooserFlags.default` (`EnumSet.of(SuffixMustMatch)`). */
    static constexpr MusicTrackChooserFlagSet defaultFlags() noexcept {
        return kDefaultMusicTrackChooserFlags;
    }

    /** Mirrors `MusicTrackChooserFlags.setPlayDefault` (`EnumSet.of(PlayDefaultFile, PlaySingle)`). */
    static constexpr MusicTrackChooserFlagSet setPlayDefault() noexcept {
        return kSetPlayDefaultFlags;
    }

    /** Mirrors `MusicTrackChooserFlags.setSelectNation` (`EnumSet.of(PrefixMustMatch)`). */
    static constexpr MusicTrackChooserFlagSet setSelectNation() noexcept {
        return kSetSelectNationFlags;
    }

    /** Mirrors `MusicTrackChooserFlags.setSpecific` (`EnumSet.of(PrefixMustMatch, SuffixMustMatch)`). */
    static constexpr MusicTrackChooserFlagSet setSpecific() noexcept {
        return kSetSpecificFlags;
    }

    /** Mirrors `MusicTrackChooserFlags.setNextTurn` (`EnumSet.of(PrefixMustMatch, SlowFade)`). */
    static constexpr MusicTrackChooserFlagSet setNextTurn() noexcept {
        return kSetNextTurnFlags;
    }

    /** Mirrors `MusicTrackChooserFlags.none` (`EnumSet.noneOf(...)`). */
    static constexpr MusicTrackChooserFlagSet none() noexcept {
        return kNoneMusicTrackChooserFlags;
    }

    static nlohmann::json toJson(MusicTrackChooserFlags flag);
    static MusicTrackChooserFlags fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::ui::audio` for ergonomic ADL access.
const std::string& musicTrackChooserFlagsName(MusicTrackChooserFlags flag);
int musicTrackChooserFlagsOrdinal(MusicTrackChooserFlags flag) noexcept;
MusicTrackChooserFlags musicTrackChooserFlagsValueOf(std::string_view flagName);
std::optional<MusicTrackChooserFlags> musicTrackChooserFlagsSafeValueOf(std::string_view flagName);

std::ostream& operator<<(std::ostream& os, MusicTrackChooserFlags flag);
std::ostream& operator<<(std::ostream& os, MusicTrackChooserFlagSet flags);

void to_json(nlohmann::json& j, MusicTrackChooserFlags flag);
void from_json(const nlohmann::json& j, MusicTrackChooserFlags& flag);
void to_json(nlohmann::json& j, const MusicTrackChooserFlagSet& flags);
void from_json(const nlohmann::json& j, MusicTrackChooserFlagSet& flags);

} // namespace unciv::ui::audio

namespace std {

template <>
struct hash<unciv::ui::audio::MusicTrackChooserFlags> {
    std::size_t operator()(unciv::ui::audio::MusicTrackChooserFlags flag) const noexcept {
        return std::hash<int>{}(static_cast<int>(flag));
    }
};

template <>
struct hash<unciv::ui::audio::MusicTrackChooserFlagSet> {
    std::size_t operator()(const unciv::ui::audio::MusicTrackChooserFlagSet& set) const noexcept {
        return std::hash<std::uint8_t>{}(set.mask());
    }
};

} // namespace std
