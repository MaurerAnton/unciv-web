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

namespace unciv::models::ruleset::unique {

/**
 * Flags modifying behavior or visibility of a [UniqueType].
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueFlag`.
 * Declaration order matches `UniqueFlag.entries` in upstream Kotlin.
 */
enum class UniqueFlag {
    HiddenToUsers,
    NoConditionals,
    AcceptsSpeedModifier,
    AcceptsGameProgressModifier
};

inline constexpr std::size_t UNIQUE_FLAG_COUNT = 4;

/**
 * Compact bitset mirroring `java.util.EnumSet<UniqueFlag>`.
 * Iterates flags in canonical declaration order and supports constexpr construction.
 */
class UniqueFlagSet {
public:
    static constexpr std::array<UniqueFlag, UNIQUE_FLAG_COUNT> kAllFlags = {
        UniqueFlag::HiddenToUsers,
        UniqueFlag::NoConditionals,
        UniqueFlag::AcceptsSpeedModifier,
        UniqueFlag::AcceptsGameProgressModifier
    };

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = UniqueFlag;
        using difference_type = std::ptrdiff_t;
        using pointer = const UniqueFlag*;
        using reference = const UniqueFlag&;

        constexpr Iterator() noexcept = default;
        constexpr Iterator(std::uint8_t mask, std::size_t index) noexcept
            : mask_(mask), index_(index) {
            advanceToSetBit();
        }

        constexpr const UniqueFlag& operator*() const noexcept {
            return kAllFlags[index_];
        }

        constexpr const UniqueFlag* operator->() const noexcept {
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
            while (index_ < UNIQUE_FLAG_COUNT &&
                   ((mask_ & static_cast<std::uint8_t>(1u << index_)) == 0u)) {
                ++index_;
            }
        }

        std::uint8_t mask_ = 0u;
        std::size_t index_ = UNIQUE_FLAG_COUNT;
    };

    using iterator = Iterator;
    using const_iterator = Iterator;

    constexpr UniqueFlagSet() noexcept = default;

    constexpr explicit UniqueFlagSet(UniqueFlag flag) noexcept
        : mask_(bitOf(flag)) {}

    constexpr UniqueFlagSet(std::initializer_list<UniqueFlag> flags) noexcept {
        for (UniqueFlag flag : flags) {
            mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        }
    }

    template <typename... Flags>
    static constexpr UniqueFlagSet of(Flags... flags) noexcept {
        UniqueFlagSet set;
        ((set.mask_ = static_cast<std::uint8_t>(set.mask_ | bitOf(flags))), ...);
        return set;
    }

    static constexpr UniqueFlagSet noneOf() noexcept {
        return UniqueFlagSet{};
    }

    static constexpr UniqueFlagSet allOf() noexcept {
        UniqueFlagSet set;
        set.mask_ = static_cast<std::uint8_t>((1u << UNIQUE_FLAG_COUNT) - 1u);
        return set;
    }

    constexpr bool contains(UniqueFlag flag) const noexcept {
        return (mask_ & bitOf(flag)) != 0u;
    }

    constexpr bool has(UniqueFlag flag) const noexcept {
        return contains(flag);
    }

    constexpr std::size_t count(UniqueFlag flag) const noexcept {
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
        for (std::size_t i = 0; i < UNIQUE_FLAG_COUNT; ++i) {
            if ((mask_ & static_cast<std::uint8_t>(1u << i)) != 0u) {
                ++total;
            }
        }
        return total;
    }

    constexpr bool insert(UniqueFlag flag) noexcept {
        const std::uint8_t bit = bitOf(flag);
        if (bit == 0u || (mask_ & bit) != 0u) {
            return false;
        }
        mask_ = static_cast<std::uint8_t>(mask_ | bit);
        return true;
    }

    constexpr bool add(UniqueFlag flag) noexcept {
        return insert(flag);
    }

    constexpr bool erase(UniqueFlag flag) noexcept {
        const std::uint8_t bit = bitOf(flag);
        if (bit == 0u || (mask_ & bit) == 0u) {
            return false;
        }
        mask_ = static_cast<std::uint8_t>(mask_ & static_cast<std::uint8_t>(~bit));
        return true;
    }

    constexpr bool remove(UniqueFlag flag) noexcept {
        return erase(flag);
    }

    constexpr void clear() noexcept {
        mask_ = 0u;
    }

    constexpr std::uint8_t mask() const noexcept {
        return mask_;
    }

    constexpr UniqueFlagSet operator|(UniqueFlagSet other) const noexcept {
        UniqueFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ | other.mask_);
        return result;
    }

    constexpr UniqueFlagSet operator|(UniqueFlag flag) const noexcept {
        UniqueFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        return result;
    }

    constexpr UniqueFlagSet operator&(UniqueFlagSet other) const noexcept {
        UniqueFlagSet result;
        result.mask_ = static_cast<std::uint8_t>(mask_ & other.mask_);
        return result;
    }

    constexpr UniqueFlagSet& operator|=(UniqueFlagSet other) noexcept {
        mask_ = static_cast<std::uint8_t>(mask_ | other.mask_);
        return *this;
    }

    constexpr UniqueFlagSet& operator|=(UniqueFlag flag) noexcept {
        mask_ = static_cast<std::uint8_t>(mask_ | bitOf(flag));
        return *this;
    }

    constexpr bool operator==(const UniqueFlagSet& other) const noexcept = default;

    constexpr Iterator begin() const noexcept {
        return Iterator(mask_, 0u);
    }

    constexpr Iterator end() const noexcept {
        return Iterator(mask_, UNIQUE_FLAG_COUNT);
    }

    constexpr Iterator cbegin() const noexcept {
        return begin();
    }

    constexpr Iterator cend() const noexcept {
        return end();
    }

    gdx::OrderedSet<UniqueFlag> toOrderedSet() const;
    std::vector<UniqueFlag> toVector() const;

private:
    static constexpr std::uint8_t bitOf(UniqueFlag flag) noexcept {
        const auto idx = static_cast<unsigned>(flag);
        return idx < UNIQUE_FLAG_COUNT ? static_cast<std::uint8_t>(1u << idx) : 0u;
    }

    std::uint8_t mask_ = 0u;
};

// Prebuilt constexpr flag sets mirroring UniqueFlag.Companion EnumSet constants.
inline constexpr UniqueFlagSet kSetOfHiddenToUsers =
    UniqueFlagSet::of(UniqueFlag::HiddenToUsers);
inline constexpr UniqueFlagSet kSetOfNoConditionals =
    UniqueFlagSet::of(UniqueFlag::NoConditionals);
inline constexpr UniqueFlagSet kSetOfHiddenNoConditionals =
    UniqueFlagSet::of(UniqueFlag::HiddenToUsers, UniqueFlag::NoConditionals);

/**
 * Companion utilities for [UniqueFlag].
 * Mirrors `UniqueFlag.Companion` plus standard Kotlin enum helpers.
 */
class UniqueFlagUtil {
public:
    /** All [UniqueFlag] entries in canonical declaration order (`UniqueFlag.entries`). */
    static const std::array<UniqueFlag, UNIQUE_FLAG_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<UniqueFlag, UNIQUE_FLAG_COUNT>& values();

    /** Canonical Kotlin enum constant name (e.g. "HiddenToUsers"). */
    static const std::string& name(UniqueFlag flag);

    /** Exact lookup by enum constant name; throws `std::invalid_argument` if invalid. */
    static UniqueFlag valueOf(std::string_view flagName);

    /** Safe lookup by enum constant name, returning `std::nullopt` if absent. */
    static std::optional<UniqueFlag> safeValueOf(std::string_view flagName);

    /** Returns true iff [flagName] matches a canonical [UniqueFlag] constant name. */
    static bool isValid(std::string_view flagName);

    /** Set of all canonical flag names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Mirrors `UniqueFlag.setOfHiddenToUsers`. */
    static const UniqueFlagSet& setOfHiddenToUsers();

    /** Mirrors `UniqueFlag.setOfNoConditionals`. */
    static const UniqueFlagSet& setOfNoConditionals();

    /** Mirrors `UniqueFlag.setOfHiddenNoConditionals`. */
    static const UniqueFlagSet& setOfHiddenNoConditionals();

    /** Empty [UniqueFlagSet] singleton. */
    static const UniqueFlagSet& emptySet();

    static nlohmann::json toJson(UniqueFlag flag);
    static UniqueFlag fromJson(const nlohmann::json& j);
    static nlohmann::json toJson(const UniqueFlagSet& flags);
    static UniqueFlagSet flagSetFromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::unique` for ergonomic ADL access.
const std::string& uniqueFlagName(UniqueFlag flag);
std::string toString(UniqueFlag flag);
UniqueFlag uniqueFlagValueOf(std::string_view flagName);
std::optional<UniqueFlag> uniqueFlagSafeValueOf(std::string_view flagName);

std::ostream& operator<<(std::ostream& os, UniqueFlag flag);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, UniqueFlag flag);
void from_json(const nlohmann::json& j, UniqueFlag& flag);
void to_json(nlohmann::json& j, const UniqueFlagSet& flags);
void from_json(const nlohmann::json& j, UniqueFlagSet& flags);

} // namespace unciv::models::ruleset::unique
