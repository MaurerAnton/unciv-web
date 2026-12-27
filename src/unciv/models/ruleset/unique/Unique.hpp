#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/DeprecatedUniques.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueFlag.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Parsed representation of a single Unciv unique string, including its placeholder key,
 * positional parameters, matched [UniqueType] or [DeprecatedUniqueType], modifier/conditional
 * clauses, lazy [Stats] extraction, conditional evaluation, and multiplier expansion.
 *
 * Mirrors `com.unciv.models.ruleset.unique.Unique` 1:1.
 */
class Unique {
public:
    /**
     * Optional runtime callbacks decoupling `Unique` from higher-layer logic types
     * (`Conditionals`, `Countables`, `Tile`, `Civilization`, `GlobalUniques`,
     * `UniqueValidator`, `Timers`) to avoid circular header dependencies.
     */
    struct RuntimeHooks {
        /** Mirrors `Conditionals.conditionalApplies(unique, conditional, state)`. */
        std::function<bool(const Unique* unique, const Unique& conditional, const GameContext& state)>
            conditionalApplies;

        /** Mirrors `Countables.getCountableAmount(parameter, gameContext)`. */
        std::function<std::optional<int>(std::string_view parameter, const GameContext& gameContext)>
            getCountableAmount;

        /** Mirrors `tile.neighbors.count { it.matchesFilter(filter) }`. */
        std::function<int(const logic::map::tile::Tile& tile, const std::string& filter)>
            countAdjacentTilesMatchingFilter;

        /**
         * Returns `max(techComplete, policyComplete)` in `[0, 1]` for a `Civilization`.
         * Mirrors `Unique.getGameProgressModifier(civ)` progress computation.
         */
        std::function<std::optional<float>(const logic::civilization::Civilization& civ)>
            getCivGameProgress;

        /** Optional override mirroring `GlobalUniques.getUniqueSourceDescription(unique)`. */
        std::function<std::string(const Unique& unique)> getGlobalUniqueSourceDescription;

        /** Mirrors `UniqueValidator(ruleset).checkUnique(unique, null).isEmpty()`. */
        std::function<bool(const Ruleset& ruleset, const Unique& unique)> hasNoValidationErrors;

        /** Optional profiling hook mirroring `Timers.timeThis(name, block)`. */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
    };

    /**
     * Mirrors `Unique.EndlessSequenceOf<T>` (lazy infinite repetition sequence with `take(n)`).
     */
    template <typename T>
    class EndlessSequenceOf {
    public:
        class Iterator {
        public:
            using iterator_category = std::forward_iterator_tag;
            using value_type = T;
            using difference_type = std::ptrdiff_t;
            using pointer = const T*;
            using reference = const T&;

            constexpr Iterator(const T* value, std::size_t remaining) noexcept
                : value_(value), remaining_(remaining) {}

            reference operator*() const noexcept { return *value_; }
            pointer operator->() const noexcept { return value_; }

            Iterator& operator++() noexcept {
                if (remaining_ > 0) {
                    --remaining_;
                }
                return *this;
            }

            Iterator operator++(int) noexcept {
                Iterator copy = *this;
                ++(*this);
                return copy;
            }

            bool hasNext() const noexcept { return remaining_ > 0; }
            reference next() noexcept {
                if (remaining_ > 0) {
                    --remaining_;
                }
                return *value_;
            }

            bool operator==(const Iterator& other) const noexcept {
                return remaining_ == other.remaining_;
            }
            bool operator!=(const Iterator& other) const noexcept {
                return !(*this == other);
            }

        private:
            const T* value_ = nullptr;
            std::size_t remaining_ = 0;
        };

        class BoundedView {
        public:
            BoundedView(T value, std::size_t count) : value_(std::move(value)), count_(count) {}

            Iterator begin() const noexcept { return Iterator(&value_, count_); }
            Iterator end() const noexcept { return Iterator(&value_, 0); }
            std::size_t size() const noexcept { return count_; }
            bool empty() const noexcept { return count_ == 0; }

            std::vector<T> toVector() const { return std::vector<T>(count_, value_); }

        private:
            T value_;
            std::size_t count_ = 0;
        };

        explicit EndlessSequenceOf(T value) : value_(std::move(value)) {}

        BoundedView take(int count) const {
            return BoundedView(value_, count > 0 ? static_cast<std::size_t>(count) : 0u);
        }

        const T& value() const noexcept { return value_; }

    private:
        T value_;
    };

    // Primary constructor properties mirroring Unique.kt
    std::string text;
    std::optional<UniqueTarget> sourceObjectType;
    std::optional<std::string> sourceObjectName;

    /**
     * Heavy bracket/regex-based parsing is performed once on construction rather than per query.
     * Mirrors `val placeholderText = text.getPlaceholderText()`.
     */
    std::string placeholderText;

    /** Positional `[...]` placeholder parameters (does not include conditional params). */
    std::vector<std::string> params;

    /** Matched current [UniqueType], or `std::nullopt` if untyped or fully deprecated. */
    std::optional<UniqueType> type;

    /** Matched [DeprecatedUniqueType] when [type] is unset, otherwise `std::nullopt`. */
    std::optional<DeprecatedUniqueType> deprecatedType;

    /** Parsed `<...>` modifier/conditional clauses (`val modifiers: List<Unique>`). */
    std::vector<Unique> modifiers;

    /** True iff this unique carries a `UniqueType::ConditionalTimedUnique` modifier. */
    bool isTimedTriggerable = false;

    /** True iff this unique's type accepts Triggerable/UnitTriggerable or is timed-triggerable. */
    bool isTriggerable = false;

    /** Positional parameters combined with all modifier parameters (`params + modifiers.flatMap { it.params }`). */
    std::vector<std::string> allParams;

    /** True iff `"in this city"` is in [params] or `UniqueType::ConditionalInThisCity` is present. */
    bool isLocalEffect = false;

    /** True iff any target type of [type] has `ModifierType::Other`. */
    bool isOtherModifierType = false;

    Unique();
    explicit Unique(std::string textValue,
                    std::optional<UniqueTarget> sourceType = std::nullopt,
                    std::optional<std::string> sourceName = std::nullopt);

    Unique(const Unique& other);
    Unique& operator=(const Unique& other);
    Unique(Unique&& other) noexcept;
    Unique& operator=(Unique&& other) noexcept;
    ~Unique();

    /**
     * Lazily parsed [stats::Stats] from the first parameter in [params] satisfying `Stats::isStats`.
     * Returns empty `Stats()` if none match so badly-defined uniques do not crash.
     * Mirrors `val stats: Stats by lazy`.
     */
    const stats::Stats& stats() const;
    const stats::Stats& getStats() const { return stats(); }

    /** Mirrors `fun hasFlag(flag: UniqueFlag)`. */
    bool hasFlag(UniqueFlag flag) const;

    /** Mirrors `fun isHiddenToUsers()`. */
    bool isHiddenToUsers() const;

    /** Mirrors `fun getModifiers(type: UniqueType) = modifiersMap[type] ?: emptyList()`. */
    const std::vector<Unique>& getModifiers(UniqueType modifierType) const;

    /** Mirrors `val modifiersMap: Map<UniqueType, List<Unique>>`. */
    const gdx::OrderedMap<UniqueType, std::vector<Unique>>& getModifiersMap() const;

    /** Mirrors `fun hasModifier(type: UniqueType) = modifiersMap.containsKey(type)`. */
    bool hasModifier(UniqueType modifierType) const;

    /** Mirrors `fun isModifiedByGameSpeed()`. */
    bool isModifiedByGameSpeed() const;

    /** Mirrors `fun isModifiedByGameProgress()`. */
    bool isModifiedByGameProgress() const;

    /**
     * Computes multiplicative scaling from all `UniqueType::ModifiedByGameProgress` modifiers.
     * Mirrors `fun getGameProgressModifier(civ: Civilization): Float`.
     */
    float getGameProgressModifier(const logic::civilization::Civilization& civ) const;

    /** Standalone overload computing game-progress scaling from a precomputed progress in `[0, 1]`. */
    float getGameProgressModifier(float gameProgress) const;

    /** Standalone overload computing game-progress scaling from researched tech and adopted policy counts. */
    float getGameProgressModifier(std::size_t researchedTechCount,
                                  std::size_t totalTechCount,
                                  std::size_t adoptedPolicyCount,
                                  std::size_t totalPolicyCount) const;

    /** Mirrors `fun hasTriggerConditional(): Boolean`. */
    bool hasTriggerConditional() const;

    /** Mirrors `fun conditionalsApply(state: GameContext): Boolean`. */
    bool conditionalsApply(const GameContext& state = GameContext::emptyState()) const;

    /**
     * Evaluates a single conditional modifier using registered `RuntimeHooks::conditionalApplies`,
     * falling back to `conditional.isOtherModifierType` when no hook is registered.
     */
    static bool evaluateConditional(const Unique* unique,
                                    const Unique& conditional,
                                    const GameContext& state);

    /** Mirrors `fun getUniqueMultiplier(gameContext: GameContext): Int`. */
    int getUniqueMultiplier(const GameContext& gameContext) const;

    /**
     * Multiplies this unique according to its multiplication conditionals.
     * Returns non-owning pointers to `this` repeated `getUniqueMultiplier(gameContext)` times.
     * Mirrors `fun getMultiplied(gameContext: GameContext): Sequence<Unique>`.
     */
    std::vector<const Unique*> getMultiplied(const GameContext& gameContext) const;

    /**
     * Invokes [op] with `*this` `getUniqueMultiplier(gameContext)` times with zero allocations.
     * Mirrors `fun forEachMultiplied(gameContext: GameContext, op: (Unique) -> Unit)`.
     */
    template <typename Op>
    void forEachMultiplied(const GameContext& gameContext, Op&& op) const {
        const int multiplier = getUniqueMultiplier(gameContext);
        for (int j = 0; j < multiplier; ++j) {
            op(*this);
        }
    }

    /** Mirrors `fun getDeprecationAnnotation(): Deprecated?`. */
    std::optional<DeprecationAnnotation> getDeprecationAnnotation() const;

    /** Mirrors `fun getSourceNameForUser(): String`. */
    std::string getSourceNameForUser() const;

    /**
     * Generates the auto-updated replacement unique text from this unique's deprecation annotation.
     * Mirrors `fun getReplacementText(ruleset: Ruleset): String`.
     */
    std::string getReplacementText(const Ruleset& ruleset) const;

    /** Standalone overload allowing a custom candidate-validation predicate instead of `Ruleset`. */
    std::string getReplacementText(
        const std::function<bool(const Unique&)>& isValidUnique) const;

    /** Mirrors `override fun toString() = if (type == null) "\"$text\"" else "$type (\"$text\")"`. */
    std::string toString() const;

    /** Mirrors `fun getDisplayText(): String`. */
    std::string getDisplayText() const;

    bool operator==(const Unique& other) const;
    bool operator!=(const Unique& other) const { return !(*this == other); }

    /** Deterministic hash code matching `text`, `sourceObjectType`, and `sourceObjectName`. */
    std::int32_t hashCode() const;

    nlohmann::json toJson() const;
    static Unique fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct ModifiersMapStorage;

    void initializeFromText();

    /** Zero-based occurrence index helper mirroring `private fun getNthIndex`. */
    static int getNthIndex(std::string_view target, const std::vector<std::string>& list, int n);

    mutable std::optional<stats::Stats> statsCache_;
    std::shared_ptr<const ModifiersMapStorage> modifiersMapStorage_;
};

std::ostream& operator<<(std::ostream& os, const Unique& unique);

// nlohmann::json ADL serialization hooks for Unique.
void to_json(nlohmann::json& j, const Unique& unique);
void from_json(const nlohmann::json& j, Unique& unique);

} // namespace unciv::models::ruleset::unique

namespace std {
template <>
struct hash<unciv::models::ruleset::unique::Unique> {
    std::size_t operator()(const unciv::models::ruleset::unique::Unique& unique) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(unique.hashCode()));
    }
};
} // namespace std
