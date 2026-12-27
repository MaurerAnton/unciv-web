#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::stats {

/**
 * A mutable container for the seven basic currencies ([Stat]) in Unciv,
 * allowing easy merging of sources and applying bonuses.
 *
 * Mirrors `com.unciv.models.stats.Stats`.
 * Range-based iteration (`for (const auto& [stat, value] : stats)`) automatically
 * skips zero values, matching Kotlin's `Iterable<Stats.StatValuePair>`.
 *
 * Use `sum()`, `min()`, and `max()` for fast aggregates.
 */
class Stats {
public:
    /** Aggregate initializer struct mirroring Kotlin named constructor parameters. */
    struct Values {
        float production = 0.0f;
        float food = 0.0f;
        float gold = 0.0f;
        float science = 0.0f;
        float culture = 0.0f;
        float happiness = 0.0f;
        float faith = 0.0f;
    };

    /** Represents one key ([Stat]) / value (`float`) pair yielded during iteration. */
    struct StatValuePair {
        Stat key;
        float value;

        bool operator==(const StatValuePair& other) const {
            return key == other.key && value == other.value;
        }
        bool operator!=(const StatValuePair& other) const {
            return !(*this == other);
        }
    };

    /** Zero-allocation forward iterator over non-zero [StatValuePair] entries. */
    class ConstIterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type = StatValuePair;
        using difference_type = std::ptrdiff_t;
        using pointer = const StatValuePair*;
        using reference = const StatValuePair&;

        ConstIterator() = default;
        ConstIterator(const Stats* stats, std::size_t startIndex);

        reference operator*() const { return current_; }
        pointer operator->() const { return &current_; }

        ConstIterator& operator++();
        ConstIterator operator++(int);

        bool operator==(const ConstIterator& other) const {
            return stats_ == other.stats_ && index_ == other.index_;
        }
        bool operator!=(const ConstIterator& other) const {
            return !(*this == other);
        }

    private:
        void advanceToNonZero();

        const Stats* stats_ = nullptr;
        std::size_t index_ = STAT_COUNT;
        StatValuePair current_{Stat::Production, 0.0f};
    };

    /** Optional callbacks registered by `Translations` so `Stats` stays dependency-free. */
    using StatNameTranslator = std::function<std::string(const std::string& statName, bool hideStats)>;
    using IntNumberTranslator = std::function<std::string(int value)>;

    float production = 0.0f;
    float food = 0.0f;
    float gold = 0.0f;
    float science = 0.0f;
    float culture = 0.0f;
    float happiness = 0.0f;
    float faith = 0.0f;

    Stats() = default;
    explicit Stats(float production);
    Stats(float production,
          float food,
          float gold = 0.0f,
          float science = 0.0f,
          float culture = 0.0f,
          float happiness = 0.0f,
          float faith = 0.0f);
    explicit Stats(const Values& values);

    Stats(const Stats&) = default;
    Stats& operator=(const Stats&) = default;
    Stats(Stats&&) noexcept = default;
    Stats& operator=(Stats&&) noexcept = default;
    virtual ~Stats() = default;

    /** Indexed read of a value for a given [Stat], e.g. `this->gold == (*this)[Stat::Gold]`. */
    float get(Stat stat) const;

    /** Indexed write of a value for a given [Stat]. */
    void set(Stat stat, float value);

    /** Indexed mutable reference access, e.g. `stats[Stat::Gold] += 1.0f`. */
    float& operator[](Stat stat);

    /** Indexed const read access. */
    float operator[](Stat stat) const;

    /** Compares all seven stat fields for exact equality. */
    bool equals(const Stats& otherStats) const;
    bool operator==(const Stats& other) const { return equals(other); }
    bool operator!=(const Stats& other) const { return !equals(other); }

    /** Non-mutating copy returning a new [Stats] instance with the same values. */
    Stats clone() const;

    /** Returns `true` if all seven stat values are zero. */
    bool isEmpty() const;

    /** Resets all seven stat values to zero in place. */
    void clear();

    /**
     * Mutating function (does not mutate [other]):
     * Adds each value of [other] to this instance in place.
     * @return `*this` for chaining.
     */
    Stats& add(const Stats& other);

    /**
     * Mutating function:
     * Adds [value] to the field specified by [stat] in place.
     * @return `*this` for chaining.
     */
    Stats& add(Stat stat, float value);

    /** Non-mutating addition returning a new [Stats] instance. */
    Stats plus(const Stats& other) const;
    Stats operator+(const Stats& other) const { return plus(other); }
    Stats& operator+=(const Stats& other) { return add(other); }

    /** Non-mutating subtraction returning a new [Stats] instance. */
    Stats minus(const Stats& other) const;
    Stats operator-(const Stats& other) const { return minus(other); }
    Stats& operator-=(const Stats& other);
    Stats operator-() const;

    /** Non-mutating scalar multiplication returning a new [Stats] instance. */
    Stats times(float number) const;
    Stats operator*(float number) const { return times(number); }

    /** Mutating scalar multiplication in place. */
    void timesInPlace(float number);
    Stats& operator*=(float number);

    /** Non-mutating scalar division (`times(1.0f / number)`) returning a new [Stats] instance. */
    Stats div(float number) const;
    Stats operator/(float number) const { return div(number); }
    Stats& operator/=(float number);

    /** Mutating function: applies weighting for Production Ranking. */
    void applyRankingWeights();

    /** Returns an insertion-ordered map of all seven stats to their float values. */
    gdx::OrderedMap<Stat, float> toHashMap() const;

    /**
     * Not only a debug helper: returns a formatted, translated string representing
     * non-zero stat entries (e.g. `"+1 Production, -1 Food"` with stat icons).
     */
    virtual std::string toString() const;

    /** Untranslated English representation without icons, suitable for saved notifications. */
    std::string toStringForNotifications() const;

    /** Same as `toString()`, without leading [Stat] icon characters. */
    std::string toStringWithoutIcons() const;

    /** Returns a string of signed/unsigned values and [Stat] icon symbols only. */
    std::string toStringOnlyIcons(bool addPlusSign = true) const;

    /** Returns all non-zero [StatValuePair] entries in canonical [Stat] order. */
    std::vector<StatValuePair> asSequence() const;

    /** Fast aggregate: sum over all seven stats. */
    float sum() const;

    /** Fast aggregate: minimum of all seven stats. */
    float min() const;

    /** Fast aggregate: maximum of all seven stats. */
    float max() const;

    ConstIterator begin() const { return ConstIterator(this, 0); }
    ConstIterator end() const { return ConstIterator(this, STAT_COUNT); }
    ConstIterator cbegin() const { return begin(); }
    ConstIterator cend() const { return end(); }

    /** Serializes non-zero stat fields into a JSON object matching Unciv's JSON format. */
    virtual nlohmann::json toJson() const;

    /** Writes non-zero stat fields into an existing JSON object (used by subclasses). */
    virtual void writeToJson(nlohmann::json& j) const;

    /** Loads stat fields from a JSON object (or stats string), resetting missing fields to 0. */
    virtual void loadFromJson(const nlohmann::json& j);

    /** Deserializes a [Stats] instance from JSON. */
    static Stats fromJson(const nlohmann::json& j);

    /**
     * Tests whether [input] is a valid string representation of [Stats]:
     * - Values must carry an explicit `'+'` or `'-'` sign (`"1 Gold"` is false, `"+1 Gold"` is true).
     * - Separator is exact `", "` (comma followed by single space).
     * - Stat names must be untranslated English names with exact case.
     */
    static bool isStats(std::string_view input);

    /**
     * Parses a valid stats string (as validated by `isStats`) into a [Stats] instance.
     * Throws `std::invalid_argument` if [input] does not match the grammar.
     */
    static Stats parse(std::string_view input);

    /** Registers optional runtime translation callbacks used by `toString()`. */
    static void setTranslationHooks(StatNameTranslator nameTranslator,
                                    IntNumberTranslator numberTranslator);

    /** Resets translation callbacks to default untranslated English formatting. */
    static void clearTranslationHooks();

    static const Stats ZERO;
    static const Stats DefaultCityCenterMinimum;

    /** Static-init-safe accessors for companion constants. */
    static const Stats& zero();
    static const Stats& defaultCityCenterMinimum();

private:
    std::string stringify(bool showSign = true,
                          bool showName = true,
                          bool showIcon = true,
                          bool translate = true) const;
};

Stats operator*(float number, const Stats& stats);
std::ostream& operator<<(std::ostream& os, const Stats& stats);

// nlohmann::json ADL serialization hooks for Stats.
void to_json(nlohmann::json& j, const Stats& stats);
void from_json(const nlohmann::json& j, Stats& stats);

/**
 * Insertion-order-preserving map from stat source labels to [Stats],
 * cloning values on initial insert so shared/unique [Stats] instances are never mutated.
 *
 * Mirrors `com.unciv.models.stats.StatMap : LinkedHashMap<String, Stats>()`.
 */
class StatMap : public gdx::OrderedMap<std::string, Stats> {
public:
    using gdx::OrderedMap<std::string, Stats>::OrderedMap;

    /** Adds [stats] under [source], cloning on first insertion to avoid aliasing mutable stats. */
    void add(const std::string& source, const Stats& stats);

    bool containsKey(const std::string& key) const { return contains(key); }
    bool isEmpty() const { return empty(); }
    Stats* get(const std::string& key) { return getPtr(key); }
    const Stats* get(const std::string& key) const { return getPtr(key); }
    bool remove(const std::string& key) { return erase(key); }

    /** Computes the aggregate sum of all [Stats] entries in this map. */
    Stats totalStats() const;

    nlohmann::json toJson() const;
    static StatMap fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks for StatMap.
void to_json(nlohmann::json& j, const StatMap& statMap);
void from_json(const nlohmann::json& j, StatMap& statMap);

} // namespace unciv::models::stats
