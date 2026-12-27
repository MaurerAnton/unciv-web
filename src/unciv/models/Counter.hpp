#pragma once

#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::models {

namespace detail {

template <typename T, typename = void>
struct HasToString : std::false_type {};

template <typename T>
struct HasToString<T, std::void_t<decltype(std::declval<const T&>().toString())>>
    : std::is_convertible<decltype(std::declval<const T&>().toString()), std::string> {};

template <typename T, typename = void>
struct IsOstreamable : std::false_type {};

template <typename T>
struct IsOstreamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<const T&>())>>
    : std::true_type {};

template <typename K>
std::string counterKeyToString(const K& key) {
    if constexpr (std::is_same_v<K, std::string>) {
        return key;
    } else if constexpr (std::is_same_v<K, std::string_view>) {
        return std::string(key);
    } else if constexpr (std::is_convertible_v<K, std::string>) {
        return static_cast<std::string>(key);
    } else if constexpr (std::is_arithmetic_v<K>) {
        return std::to_string(key);
    } else if constexpr (HasToString<K>::value) {
        return static_cast<std::string>(key.toString());
    } else if constexpr (std::is_enum_v<K>) {
        return std::to_string(static_cast<std::underlying_type_t<K>>(key));
    } else if constexpr (IsOstreamable<K>::value) {
        std::ostringstream oss;
        oss << key;
        return oss.str();
    } else {
        return std::string{};
    }
}

int extractCounterJsonInt(const nlohmann::json& elem);

} // namespace detail

/**
 * Implements a specialized insertion-order-preserving Map storing non-zero integers.
 * - All mutating methods remove keys when their value becomes zero.
 * - get() / operator[] on a nonexistent key returns 0 without inserting it.
 * - JSON serialization uses compact {"key": intValue} format and supports reading both
 *   compact values (int, float, numeric string) and legacy LibGDX {"value": int} objects.
 * - Default JSON deserialization works properly only with K == std::string (or integral K);
 *   for other key types, use the fromJson(json, keyParser) overload.
 */
template <typename K>
class Counter {
public:
    using MapType = gdx::OrderedMap<K, int>;
    using Entry = typename MapType::Entry;
    using const_iterator = typename MapType::const_iterator;
    using iterator = const_iterator;

    /**
     * Proxy returned by non-const operator[] so assignments and compound operators
     * (counter[k] = v, counter[k] += d, counter[k] -= d) preserve the non-zero invariant
     * while reads of missing keys return 0 without inserting an entry.
     */
    class ValueProxy {
    public:
        ValueProxy(Counter& parent, K key) : parent_(parent), key_(std::move(key)) {}
        ValueProxy(const ValueProxy&) = default;
        ValueProxy(ValueProxy&&) = default;
        ~ValueProxy() = default;

        operator int() const { return parent_.get(key_); }

        ValueProxy& operator=(int value) {
            parent_.put(key_, value);
            return *this;
        }

        ValueProxy& operator=(const ValueProxy& other) {
            parent_.put(key_, static_cast<int>(other));
            return *this;
        }

        ValueProxy& operator+=(int delta) {
            parent_.add(key_, delta);
            return *this;
        }

        ValueProxy& operator-=(int delta) {
            parent_.add(key_, -delta);
            return *this;
        }

        ValueProxy& operator*=(int factor) {
            parent_.put(key_, parent_.get(key_) * factor);
            return *this;
        }

        ValueProxy& operator++() {
            parent_.add(key_, 1);
            return *this;
        }

        int operator++(int) {
            const int previous = parent_.get(key_);
            parent_.add(key_, 1);
            return previous;
        }

        ValueProxy& operator--() {
            parent_.add(key_, -1);
            return *this;
        }

        int operator--(int) {
            const int previous = parent_.get(key_);
            parent_.add(key_, -1);
            return previous;
        }

    private:
        Counter& parent_;
        K key_;
    };

    Counter() = default;

    explicit Counter(const gdx::OrderedMap<K, int>& fromMap) {
        for (const auto& [key, value] : fromMap) {
            if (value != 0) map_.put(key, value);
        }
    }

    explicit Counter(const std::unordered_map<K, int>& fromMap) {
        for (const auto& [key, value] : fromMap) {
            if (value != 0) map_.put(key, value);
        }
    }

    explicit Counter(const std::map<K, int>& fromMap) {
        for (const auto& [key, value] : fromMap) {
            if (value != 0) map_.put(key, value);
        }
    }

    Counter(std::initializer_list<std::pair<K, int>> init) {
        for (const auto& [key, value] : init) {
            if (value != 0) map_.put(key, value);
        }
    }

    Counter(const Counter& other) : map_(other.map_), readOnly_(false) {}

    Counter& operator=(const Counter& other) {
        ensureMutable();
        if (this != &other) {
            map_ = other.map_;
        }
        return *this;
    }

    Counter(Counter&& other) noexcept : map_(std::move(other.map_)), readOnly_(false) {}

    Counter& operator=(Counter&& other) {
        ensureMutable();
        if (this != &other) {
            map_ = std::move(other.map_);
        }
        return *this;
    }

    virtual ~Counter() = default;

    int get(const K& key) const {
        const int* ptr = map_.getPtr(key);
        return ptr ? *ptr : 0;
    }

    int operator[](const K& key) const {
        return get(key);
    }

    ValueProxy operator[](const K& key) {
        return ValueProxy(*this, key);
    }

    virtual std::optional<int> put(const K& key, int value) {
        ensureMutable();
        if (value == 0) {
            return remove(key);
        }
        std::optional<int> previous;
        if (const int* ptr = map_.getPtr(key)) {
            previous = *ptr;
        }
        map_.put(key, value);
        return previous;
    }

    void set(const K& key, int value) {
        put(key, value);
    }

    void putAll(const Counter<K>& other) {
        if (this == &other) return;
        for (const auto& [key, value] : other.map_) {
            put(key, value);
        }
    }

    void putAll(const gdx::OrderedMap<K, int>& other) {
        for (const auto& [key, value] : other) {
            put(key, value);
        }
    }

    std::optional<int> remove(const K& key) {
        ensureMutable();
        const int* ptr = map_.getPtr(key);
        if (!ptr) return std::nullopt;
        const int previous = *ptr;
        map_.erase(key);
        return previous;
    }

    bool erase(const K& key) {
        return remove(key).has_value();
    }

    void add(const K& key, int value) {
        put(key, get(key) + value);
    }

    void add(const Counter<K>& other) {
        if (this == &other) {
            if (map_.empty()) return;
            const gdx::OrderedMap<K, int> snapshot = map_;
            for (const auto& [key, value] : snapshot) {
                add(key, value);
            }
            return;
        }
        for (const auto& [key, value] : other.map_) {
            add(key, value);
        }
    }

    Counter& operator+=(const Counter<K>& other) {
        add(other);
        return *this;
    }

    void remove(const Counter<K>& other) {
        if (this == &other) {
            if (!map_.empty()) {
                clear();
            }
            return;
        }
        for (const auto& [key, value] : other.map_) {
            add(key, -value);
        }
    }

    Counter& operator-=(const Counter<K>& other) {
        remove(other);
        return *this;
    }

    /** Creates a new Counter with every value multiplied by amount (does not modify this). */
    Counter<K> times(int amount) const {
        Counter<K> newCounter;
        for (const auto& [key, value] : map_) {
            newCounter.put(key, value * amount);
        }
        return newCounter;
    }

    Counter<K> operator*(int amount) const {
        return times(amount);
    }

    friend Counter<K> operator*(int amount, const Counter<K>& counter) {
        return counter.times(amount);
    }

    /** Creates a new Counter holding the sum of this and other (does not modify this). */
    Counter<K> plus(const Counter<K>& other) const {
        Counter<K> copy = clone();
        copy.add(other);
        return copy;
    }

    Counter<K> operator+(const Counter<K>& other) const {
        return plus(other);
    }

    /** Creates a new Counter holding this minus other (does not modify this). */
    Counter<K> minus(const Counter<K>& other) const {
        Counter<K> copy = clone();
        copy.remove(other);
        return copy;
    }

    Counter<K> operator-(const Counter<K>& other) const {
        return minus(other);
    }

    int sumValues() const {
        int sum = 0;
        for (const auto& [key, value] : map_) {
            (void)key;
            sum += value;
        }
        return sum;
    }

    Counter<K> clone() const {
        return Counter<K>(map_);
    }

    void clear() {
        ensureMutable();
        map_.clear();
    }

    bool isEmpty() const { return map_.empty(); }
    bool empty() const { return map_.empty(); }
    bool isNotEmpty() const { return !map_.empty(); }
    std::size_t size() const { return map_.size(); }

    bool containsKey(const K& key) const { return map_.contains(key); }
    bool contains(const K& key) const { return map_.contains(key); }

    bool containsValue(int value) const {
        for (const auto& [key, v] : map_) {
            (void)key;
            if (v == value) return true;
        }
        return false;
    }

    std::vector<K> keys() const { return map_.keys(); }
    std::vector<int> values() const { return map_.values(); }
    const gdx::OrderedMap<K, int>& entries() const { return map_; }
    const gdx::OrderedMap<K, int>& asMap() const { return map_; }

    const_iterator begin() const { return map_.cbegin(); }
    const_iterator end() const { return map_.cend(); }
    const_iterator cbegin() const { return map_.cbegin(); }
    const_iterator cend() const { return map_.cend(); }

    bool isReadOnly() const { return readOnly_; }

    bool operator==(const Counter<K>& other) const { return map_ == other.map_; }
    bool operator!=(const Counter<K>& other) const { return map_ != other.map_; }

    std::string toString() const {
        std::ostringstream oss;
        oss << '{';
        bool first = true;
        for (const auto& [key, value] : map_) {
            if (!first) oss << ", ";
            first = false;
            oss << detail::counterKeyToString(key) << '=' << value;
        }
        oss << '}';
        return oss.str();
    }

    nlohmann::json toJson() const {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [key, value] : map_) {
            obj[detail::counterKeyToString(key)] = value;
        }
        return obj;
    }

    void readFromJson(const nlohmann::json& j) {
        ensureMutable();
        if (!j.is_object()) return;
        for (auto it = j.begin(); it != j.end(); ++it) {
            const int value = detail::extractCounterJsonInt(it.value());
            if constexpr (std::is_same_v<K, std::string>) {
                put(it.key(), value);
            } else if constexpr (std::is_integral_v<K> && !std::is_same_v<K, bool>) {
                if (auto parsed = gdx::str::toLongOrNull(it.key())) {
                    put(static_cast<K>(*parsed), value);
                }
            } else {
                throw std::logic_error(
                    "Counter::fromJson requires K = std::string or an explicit key parser");
            }
        }
    }

    template <typename KeyParser>
    void readFromJson(const nlohmann::json& j, KeyParser&& parseKey) {
        ensureMutable();
        if (!j.is_object()) return;
        for (auto it = j.begin(); it != j.end(); ++it) {
            const int value = detail::extractCounterJsonInt(it.value());
            put(parseKey(it.key()), value);
        }
    }

    static Counter<K> fromJson(const nlohmann::json& j) {
        Counter<K> result;
        result.readFromJson(j);
        return result;
    }

    template <typename KeyParser>
    static Counter<K> fromJson(const nlohmann::json& j, KeyParser&& parseKey) {
        Counter<K> result;
        result.readFromJson(j, std::forward<KeyParser>(parseKey));
        return result;
    }

    /** Immutable empty Counter sentinel mirroring Kotlin's Counter.ZERO. */
    static const Counter<K> ZERO;

    /** SIOF-safe accessor returning the immutable empty Counter sentinel. */
    static const Counter<K>& zero() {
        static const Counter<K> instance = createReadOnlyZero();
        return instance;
    }

private:
    struct ReadOnlyTag {};

    explicit Counter(ReadOnlyTag) : readOnly_(true) {}

    static Counter<K> createReadOnlyZero() {
        return Counter<K>(ReadOnlyTag{});
    }

    void ensureMutable() const {
        if (readOnly_) {
            throw std::logic_error("Do not modify Counter.ZERO");
        }
    }

    gdx::OrderedMap<K, int> map_;
    bool readOnly_ = false;
};

template <typename K>
const Counter<K> Counter<K>::ZERO = Counter<K>::createReadOnlyZero();

template <typename K>
void to_json(nlohmann::json& j, const Counter<K>& counter) {
    j = counter.toJson();
}

template <typename K>
void from_json(const nlohmann::json& j, Counter<K>& counter) {
    counter = Counter<K>::fromJson(j);
}

} // namespace unciv::models
