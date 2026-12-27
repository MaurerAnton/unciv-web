#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iosfwd>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Whether a UniqueType is allowed in the `<conditional or trigger>` part - or not.
 * `None` ensures use *only* as leading Unique, `Conditional` / `Other` disallow use as leading Unique.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueTarget.ModifierType`.
 */
enum class ModifierType {
    None,
    Conditional,
    Other
};

inline constexpr std::size_t MODIFIER_TYPE_COUNT = 3;

/**
 * Expresses which RulesetObject types a UniqueType is applicable to.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueTarget`.
 * Underlying type intentionally remains default `int` to match `ForwardDecls.hpp`.
 * Declaration order matches `UniqueTarget.entries` in upstream Kotlin.
 */
enum class UniqueTarget {
    /** Only includes uniques that have immediate effects, caused by UniqueTriggerActivation */
    Triggerable,
    UnitTriggerable,
    Global,

    // Civilization-specific
    Nation,
    Personality,
    Era,
    Tech,
    Policy,
    FounderBelief,
    FollowerBelief,

    // City-specific
    Building,
    Wonder,
    InternationalProject,

    // Unit-specific
    UnitAction,
    Unit,
    UnitType,
    Promotion,

    // Tile-specific
    Terrain,
    Improvement,
    Resource,
    Ruins,

    // Other
    GlobalUniques,
    Speed,
    Difficulty,
    Tutorial,
    CityState,
    ModOptions,
    Event,
    EventChoice,
    Victory,

    // Modifiers
    Conditional,
    TriggerCondition,
    UnitTriggerCondition,
    UnitActionModifier,
    MetaModifier
};

inline constexpr std::size_t UNIQUE_TARGET_COUNT = 35;

/** Static metadata describing a [UniqueTarget] enumerator. */
struct UniqueTargetMetadata {
    UniqueTarget target;
    std::string name;
    std::string documentationString;
    std::optional<UniqueTarget> inheritsFrom;
    ModifierType modifierType;
};

/**
 * Compact 64-bit bitset representing a set of [UniqueTarget] values.
 * Iterates targets in canonical declaration order and supports constexpr construction.
 */
class UniqueTargetSet {
public:
    static constexpr std::array<UniqueTarget, UNIQUE_TARGET_COUNT> kAllTargets = {
        UniqueTarget::Triggerable,
        UniqueTarget::UnitTriggerable,
        UniqueTarget::Global,
        UniqueTarget::Nation,
        UniqueTarget::Personality,
        UniqueTarget::Era,
        UniqueTarget::Tech,
        UniqueTarget::Policy,
        UniqueTarget::FounderBelief,
        UniqueTarget::FollowerBelief,
        UniqueTarget::Building,
        UniqueTarget::Wonder,
        UniqueTarget::InternationalProject,
        UniqueTarget::UnitAction,
        UniqueTarget::Unit,
        UniqueTarget::UnitType,
        UniqueTarget::Promotion,
        UniqueTarget::Terrain,
        UniqueTarget::Improvement,
        UniqueTarget::Resource,
        UniqueTarget::Ruins,
        UniqueTarget::GlobalUniques,
        UniqueTarget::Speed,
        UniqueTarget::Difficulty,
        UniqueTarget::Tutorial,
        UniqueTarget::CityState,
        UniqueTarget::ModOptions,
        UniqueTarget::Event,
        UniqueTarget::EventChoice,
        UniqueTarget::Victory,
        UniqueTarget::Conditional,
        UniqueTarget::TriggerCondition,
        UniqueTarget::UnitTriggerCondition,
        UniqueTarget::UnitActionModifier,
        UniqueTarget::MetaModifier
    };

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = UniqueTarget;
        using difference_type = std::ptrdiff_t;
        using pointer = const UniqueTarget*;
        using reference = const UniqueTarget&;

        constexpr Iterator() noexcept = default;
        constexpr Iterator(std::uint64_t mask, std::size_t index) noexcept
            : mask_(mask), index_(index) {
            advanceToSetBit();
        }

        constexpr const UniqueTarget& operator*() const noexcept {
            return kAllTargets[index_];
        }

        constexpr const UniqueTarget* operator->() const noexcept {
            return &kAllTargets[index_];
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
            while (index_ < UNIQUE_TARGET_COUNT &&
                   ((mask_ & (std::uint64_t{1} << index_)) == 0u)) {
                ++index_;
            }
        }

        std::uint64_t mask_ = 0u;
        std::size_t index_ = UNIQUE_TARGET_COUNT;
    };

    using iterator = Iterator;
    using const_iterator = Iterator;

    constexpr UniqueTargetSet() noexcept = default;

    constexpr explicit UniqueTargetSet(UniqueTarget target) noexcept
        : mask_(bitOf(target)) {}

    constexpr UniqueTargetSet(std::initializer_list<UniqueTarget> targets) noexcept {
        for (UniqueTarget target : targets) {
            mask_ |= bitOf(target);
        }
    }

    template <std::size_t N>
    constexpr explicit UniqueTargetSet(const std::array<UniqueTarget, N>& targets) noexcept {
        for (UniqueTarget target : targets) {
            mask_ |= bitOf(target);
        }
    }

    template <typename... Targets>
    static constexpr UniqueTargetSet of(Targets... targets) noexcept {
        UniqueTargetSet set;
        ((set.mask_ |= bitOf(targets)), ...);
        return set;
    }

    constexpr bool contains(UniqueTarget target) const noexcept {
        return (mask_ & bitOf(target)) != 0u;
    }

    constexpr bool has(UniqueTarget target) const noexcept {
        return contains(target);
    }

    constexpr std::size_t count(UniqueTarget target) const noexcept {
        return contains(target) ? 1u : 0u;
    }

    constexpr bool empty() const noexcept {
        return mask_ == 0u;
    }

    constexpr bool isEmpty() const noexcept {
        return empty();
    }

    constexpr std::size_t size() const noexcept {
        std::size_t total = 0;
        for (std::size_t i = 0; i < UNIQUE_TARGET_COUNT; ++i) {
            if ((mask_ & (std::uint64_t{1} << i)) != 0u) {
                ++total;
            }
        }
        return total;
    }

    constexpr bool insert(UniqueTarget target) noexcept {
        const std::uint64_t bit = bitOf(target);
        if (bit == 0u || (mask_ & bit) != 0u) {
            return false;
        }
        mask_ |= bit;
        return true;
    }

    constexpr bool add(UniqueTarget target) noexcept {
        return insert(target);
    }

    constexpr bool erase(UniqueTarget target) noexcept {
        const std::uint64_t bit = bitOf(target);
        if (bit == 0u || (mask_ & bit) == 0u) {
            return false;
        }
        mask_ &= ~bit;
        return true;
    }

    constexpr bool remove(UniqueTarget target) noexcept {
        return erase(target);
    }

    constexpr void clear() noexcept {
        mask_ = 0u;
    }

    constexpr std::uint64_t mask() const noexcept {
        return mask_;
    }

    constexpr UniqueTargetSet operator|(UniqueTargetSet other) const noexcept {
        UniqueTargetSet result;
        result.mask_ = mask_ | other.mask_;
        return result;
    }

    constexpr UniqueTargetSet operator|(UniqueTarget target) const noexcept {
        UniqueTargetSet result;
        result.mask_ = mask_ | bitOf(target);
        return result;
    }

    constexpr UniqueTargetSet operator&(UniqueTargetSet other) const noexcept {
        UniqueTargetSet result;
        result.mask_ = mask_ & other.mask_;
        return result;
    }

    constexpr UniqueTargetSet& operator|=(UniqueTargetSet other) noexcept {
        mask_ |= other.mask_;
        return *this;
    }

    constexpr UniqueTargetSet& operator|=(UniqueTarget target) noexcept {
        mask_ |= bitOf(target);
        return *this;
    }

    constexpr bool operator==(const UniqueTargetSet& other) const noexcept = default;

    constexpr Iterator begin() const noexcept {
        return Iterator(mask_, 0u);
    }

    constexpr Iterator end() const noexcept {
        return Iterator(mask_, UNIQUE_TARGET_COUNT);
    }

    constexpr Iterator cbegin() const noexcept {
        return begin();
    }

    constexpr Iterator cend() const noexcept {
        return end();
    }

    gdx::OrderedSet<UniqueTarget> toOrderedSet() const;
    std::unordered_set<UniqueTarget> toUnorderedSet() const;
    std::vector<UniqueTarget> toVector() const;

private:
    static constexpr std::uint64_t bitOf(UniqueTarget target) noexcept {
        const auto idx = static_cast<unsigned>(target);
        return idx < UNIQUE_TARGET_COUNT ? (std::uint64_t{1} << idx) : 0u;
    }

    std::uint64_t mask_ = 0u;
};

/**
 * Companion utilities and behavior for [UniqueTarget].
 * Mirrors `UniqueTarget` methods and `UniqueTarget.Companion`.
 */
class UniqueTargetUtil {
public:
    using ModifierType = unciv::models::ruleset::unique::ModifierType;

    static constexpr std::size_t DISPLAYABLE_COUNT = 16;
    static constexpr std::size_t CAN_INCLUDE_SUPPRESSION_COUNT = 5;

    /** All [UniqueTarget] entries in canonical declaration order (`UniqueTarget.entries`). */
    static const std::array<UniqueTarget, UNIQUE_TARGET_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<UniqueTarget, UNIQUE_TARGET_COUNT>& values();

    /** Returns full metadata for [target]. */
    static const UniqueTargetMetadata& metadata(UniqueTarget target);

    /** Canonical Kotlin enum constant name (e.g. "Global", "UnitTriggerable"). */
    static const std::string& name(UniqueTarget target);

    /** Documentation string copied to uniques.md by `UniqueDocsWriter`. */
    static const std::string& documentationString(UniqueTarget target);

    /** Parent target whose uniques are also accepted by [target], or `std::nullopt`. */
    static std::optional<UniqueTarget> inheritsFrom(UniqueTarget target);

    /** Whether [target] is a leading target (`None`), `Conditional`, or `Other` modifier. */
    static ModifierType modifierType(UniqueTarget target);

    /**
     * Checks whether a specific UniqueTarget `self` (as given by `IHasUniques.getUniqueTarget`)
     * works with `uniqueTarget` (as declared in `UniqueType`).
     * `canAcceptUniqueTarget(Building, Global) == true`
     * `canAcceptUniqueTarget(Global, Building) == false`
     */
    static bool canAcceptUniqueTarget(UniqueTarget self, UniqueTarget uniqueTarget);

    /**
     * Checks whether `modifierTarget` is an acceptable modifier for a unique described by
     * its triggerability, optional source object type, and optional `UniqueType`.
     * Mirrors `UniqueTarget.isAcceptableModifierFor(unique: Unique)`.
     */
    static bool isAcceptableModifierFor(
        UniqueTarget modifierTarget,
        bool uniqueIsTriggerable,
        std::optional<UniqueTarget> uniqueSourceObjectType,
        std::optional<UniqueType> uniqueType);

    /**
     * Overload accepting a pointer to the unique's declared `UniqueTargetSet` directly
     * (`nullptr` corresponds to `unique.type == null`).
     */
    static bool isAcceptableModifierFor(
        UniqueTarget modifierTarget,
        bool uniqueIsTriggerable,
        std::optional<UniqueTarget> uniqueSourceObjectType,
        const UniqueTargetSet* uniqueTargetTypes);

    /**
     * Template overload mirroring `UniqueTarget.isAcceptableModifierFor(unique: Unique)`.
     * Requires `Unique.hpp` to be included at the call site when instantiated.
     */
    template <typename UniqueT = Unique>
    static bool isAcceptableModifierFor(UniqueTarget modifierTarget, const UniqueT& unique) {
        bool triggerable = false;
        if constexpr (requires { unique.isTriggerable(); }) {
            triggerable = unique.isTriggerable();
        } else {
            triggerable = unique.isTriggerable;
        }

        std::optional<UniqueTarget> sourceType;
        if constexpr (requires { unique.sourceObjectType(); }) {
            sourceType = unique.sourceObjectType();
        } else {
            sourceType = unique.sourceObjectType;
        }

        std::optional<UniqueType> uType;
        if constexpr (requires { unique.type(); }) {
            uType = unique.type();
        } else {
            uType = unique.type;
        }

        return isAcceptableModifierFor(modifierTarget, triggerable, sourceType, uType);
    }

    /** All targets that can display their Uniques (`UniqueTarget.Displayable`). */
    static const std::array<UniqueTarget, DISPLAYABLE_COUNT>& displayable();

    /** Targets that can host warning suppression uniques (`UniqueTarget.CanIncludeSuppression`). */
    static const std::array<UniqueTarget, CAN_INCLUDE_SUPPRESSION_COUNT>& canIncludeSuppression();

    /** Constexpr [UniqueTargetSet] equivalent of `UniqueTarget.Displayable`. */
    static constexpr UniqueTargetSet displayableSet() noexcept {
        return UniqueTargetSet{
            UniqueTarget::Building,
            UniqueTarget::Unit,
            UniqueTarget::UnitType,
            UniqueTarget::Improvement,
            UniqueTarget::Tech,
            UniqueTarget::FollowerBelief,
            UniqueTarget::FounderBelief,
            UniqueTarget::Terrain,
            UniqueTarget::Resource,
            UniqueTarget::Policy,
            UniqueTarget::Promotion,
            UniqueTarget::Nation,
            UniqueTarget::Ruins,
            UniqueTarget::Speed,
            UniqueTarget::EventChoice,
            UniqueTarget::Difficulty
        };
    }

    /** Constexpr [UniqueTargetSet] equivalent of `UniqueTarget.CanIncludeSuppression`. */
    static constexpr UniqueTargetSet canIncludeSuppressionSet() noexcept {
        return UniqueTargetSet{
            UniqueTarget::Triggerable,
            UniqueTarget::Terrain,
            UniqueTarget::Speed,
            UniqueTarget::ModOptions,
            UniqueTarget::MetaModifier
        };
    }

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static UniqueTarget valueOf(std::string_view targetName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<UniqueTarget> safeValueOf(std::string_view targetName);

    /** Returns true iff [targetName] matches a canonical [UniqueTarget] name. */
    static bool isValid(std::string_view targetName);

    /** Set of all canonical target names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Canonical name of a [ModifierType] value. */
    static const std::string& modifierTypeName(ModifierType type);
    static ModifierType modifierTypeValueOf(std::string_view name);
    static std::optional<ModifierType> modifierTypeSafeValueOf(std::string_view name);

    static nlohmann::json toJson(UniqueTarget target);
    static UniqueTarget fromJson(const nlohmann::json& j);
    static nlohmann::json toJson(const UniqueTargetSet& targets);
    static UniqueTargetSet targetSetFromJson(const nlohmann::json& j);
    static nlohmann::json toJson(ModifierType type);
    static ModifierType modifierTypeFromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::unique` for ergonomic ADL access.
const UniqueTargetMetadata& uniqueTargetMetadata(UniqueTarget target);
const std::string& uniqueTargetName(UniqueTarget target);
const std::string& uniqueTargetDocumentationString(UniqueTarget target);
std::optional<UniqueTarget> uniqueTargetInheritsFrom(UniqueTarget target);
ModifierType uniqueTargetModifierType(UniqueTarget target);
bool canAcceptUniqueTarget(UniqueTarget self, UniqueTarget uniqueTarget);

bool isAcceptableModifierFor(
    UniqueTarget modifierTarget,
    bool uniqueIsTriggerable,
    std::optional<UniqueTarget> uniqueSourceObjectType,
    std::optional<UniqueType> uniqueType);

template <typename UniqueT = Unique>
inline bool isAcceptableModifierFor(UniqueTarget modifierTarget, const UniqueT& unique) {
    return UniqueTargetUtil::isAcceptableModifierFor(modifierTarget, unique);
}

UniqueTarget uniqueTargetValueOf(std::string_view targetName);
std::optional<UniqueTarget> uniqueTargetSafeValueOf(std::string_view targetName);
std::string toString(UniqueTarget target);

const std::string& modifierTypeName(ModifierType type);
std::string toString(ModifierType type);
ModifierType modifierTypeValueOf(std::string_view name);
std::optional<ModifierType> modifierTypeSafeValueOf(std::string_view name);

std::ostream& operator<<(std::ostream& os, UniqueTarget target);
std::ostream& operator<<(std::ostream& os, ModifierType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, UniqueTarget target);
void from_json(const nlohmann::json& j, UniqueTarget& target);
void to_json(nlohmann::json& j, const UniqueTargetSet& targets);
void from_json(const nlohmann::json& j, UniqueTargetSet& targets);
void to_json(nlohmann::json& j, ModifierType type);
void from_json(const nlohmann::json& j, ModifierType& type);

} // namespace unciv::models::ruleset::unique
