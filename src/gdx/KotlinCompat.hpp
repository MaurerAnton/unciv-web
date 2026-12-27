#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gdx {

// Insertion-order-preserving associative map mirroring Kotlin's LinkedHashMap.
template <typename K, typename V>
class OrderedMap {
public:
    using Entry = std::pair<K, V>;
    using ListType = std::list<Entry>;
    using key_type = K;
    using mapped_type = V;
    using value_type = Entry;
    using iterator = typename ListType::iterator;
    using const_iterator = typename ListType::const_iterator;

    OrderedMap() = default;
    OrderedMap(std::initializer_list<Entry> init) {
        for (const auto& kv : init) insertOrAssign(kv.first, kv.second);
    }
    OrderedMap(const OrderedMap& other) {
        for (const auto& kv : other.entries_) insertOrAssign(kv.first, kv.second);
    }
    OrderedMap& operator=(const OrderedMap& other) {
        if (this == &other) return *this;
        clear();
        for (const auto& kv : other.entries_) insertOrAssign(kv.first, kv.second);
        return *this;
    }
    OrderedMap(OrderedMap&&) noexcept = default;
    OrderedMap& operator=(OrderedMap&&) noexcept = default;

    V& operator[](const K& key) {
        auto it = index_.find(key);
        if (it != index_.end()) return it->second->second;
        entries_.emplace_back(key, V{});
        auto lit = std::prev(entries_.end());
        index_[key] = lit;
        return lit->second;
    }

    V& at(const K& key) {
        auto it = index_.find(key);
        if (it == index_.end()) throw std::out_of_range("OrderedMap::at key not found");
        return it->second->second;
    }

    const V& at(const K& key) const {
        auto it = index_.find(key);
        if (it == index_.end()) throw std::out_of_range("OrderedMap::at key not found");
        return it->second->second;
    }

    void insertOrAssign(const K& key, V value) {
        auto it = index_.find(key);
        if (it != index_.end()) {
            it->second->second = std::move(value);
            return;
        }
        entries_.emplace_back(key, std::move(value));
        index_[key] = std::prev(entries_.end());
    }

    void put(const K& key, V value) { insertOrAssign(key, std::move(value)); }

    // std::map-compatible spelling so generic (de)serialization code can use either type.
    void insert_or_assign(const K& key, V value) { insertOrAssign(key, std::move(value)); }

    bool contains(const K& key) const { return index_.find(key) != index_.end(); }
    std::size_t count(const K& key) const { return contains(key) ? 1 : 0; }

    iterator find(const K& key) {
        auto it = index_.find(key);
        return it == index_.end() ? entries_.end() : it->second;
    }

    const_iterator find(const K& key) const {
        auto it = index_.find(key);
        return it == index_.end() ? entries_.cend() : const_iterator(it->second);
    }

    V* getPtr(const K& key) {
        auto it = index_.find(key);
        return it == index_.end() ? nullptr : &it->second->second;
    }

    const V* getPtr(const K& key) const {
        auto it = index_.find(key);
        return it == index_.end() ? nullptr : &it->second->second;
    }

    V getOrDefault(const K& key, const V& fallback) const {
        auto it = index_.find(key);
        return it == index_.end() ? fallback : it->second->second;
    }

    bool erase(const K& key) {
        auto it = index_.find(key);
        if (it == index_.end()) return false;
        entries_.erase(it->second);
        index_.erase(it);
        return true;
    }

    void clear() {
        entries_.clear();
        index_.clear();
    }

    bool empty() const { return entries_.empty(); }
    std::size_t size() const { return entries_.size(); }

    iterator begin() { return entries_.begin(); }
    iterator end() { return entries_.end(); }
    const_iterator begin() const { return entries_.begin(); }
    const_iterator end() const { return entries_.end(); }
    const_iterator cbegin() const { return entries_.cbegin(); }
    const_iterator cend() const { return entries_.cend(); }

    std::vector<K> keys() const {
        std::vector<K> out;
        out.reserve(entries_.size());
        for (const auto& kv : entries_) out.push_back(kv.first);
        return out;
    }

    std::vector<V> values() const {
        std::vector<V> out;
        out.reserve(entries_.size());
        for (const auto& kv : entries_) out.push_back(kv.second);
        return out;
    }

    bool operator==(const OrderedMap& other) const {
        if (size() != other.size()) return false;
        for (const auto& [k, v] : entries_) {
            const V* ov = other.getPtr(k);
            if (!ov || !(*ov == v)) return false;
        }
        return true;
    }
    bool operator!=(const OrderedMap& other) const { return !(*this == other); }

private:
    ListType entries_;
    std::unordered_map<K, iterator> index_;
};

// Insertion-order-preserving set mirroring Kotlin's LinkedHashSet.
template <typename T>
class OrderedSet {
public:
    using ListType = std::list<T>;
    using iterator = typename ListType::iterator;
    using const_iterator = typename ListType::const_iterator;

    OrderedSet() = default;
    OrderedSet(std::initializer_list<T> init) {
        for (const auto& v : init) insert(v);
    }
    OrderedSet(const OrderedSet& other) {
        for (const auto& v : other.items_) insert(v);
    }
    OrderedSet& operator=(const OrderedSet& other) {
        if (this == &other) return *this;
        clear();
        for (const auto& v : other.items_) insert(v);
        return *this;
    }
    OrderedSet(OrderedSet&&) noexcept = default;
    OrderedSet& operator=(OrderedSet&&) noexcept = default;

    bool insert(const T& value) {
        if (index_.find(value) != index_.end()) return false;
        items_.push_back(value);
        index_[value] = std::prev(items_.end());
        return true;
    }

    bool add(const T& value) { return insert(value); }
    bool contains(const T& value) const { return index_.find(value) != index_.end(); }
    std::size_t count(const T& value) const { return contains(value) ? 1 : 0; }

    bool erase(const T& value) {
        auto it = index_.find(value);
        if (it == index_.end()) return false;
        items_.erase(it->second);
        index_.erase(it);
        return true;
    }

    void clear() {
        items_.clear();
        index_.clear();
    }

    bool empty() const { return items_.empty(); }
    std::size_t size() const { return items_.size(); }

    iterator begin() { return items_.begin(); }
    iterator end() { return items_.end(); }
    const_iterator begin() const { return items_.begin(); }
    const_iterator end() const { return items_.end(); }

    std::vector<T> toVector() const { return {items_.begin(), items_.end()}; }

    bool operator==(const OrderedSet& other) const {
        if (size() != other.size()) return false;
        for (const auto& v : items_) if (!other.contains(v)) return false;
        return true;
    }
    bool operator!=(const OrderedSet& other) const { return !(*this == other); }

private:
    ListType items_;
    std::unordered_map<T, iterator> index_;
};

// Deterministic PRNG matching Kotlin/Java Random API.
class Random {
public:
    Random();
    explicit Random(std::int64_t seed);

    void setSeed(std::int64_t seed);
    std::int32_t nextInt();
    std::int32_t nextInt(std::int32_t bound);
    std::int32_t nextInt(std::int32_t from, std::int32_t until);
    std::int64_t nextLong();
    float nextFloat();
    double nextDouble();
    bool nextBoolean();
    double nextGaussian();

    template <typename T>
    const T& random(const std::vector<T>& vec) {
        if (vec.empty()) throw std::out_of_range("Random::random on empty vector");
        return vec[static_cast<std::size_t>(nextInt(static_cast<std::int32_t>(vec.size())))];
    }

    template <typename T>
    void shuffle(std::vector<T>& vec) {
        for (std::size_t i = vec.size(); i > 1; --i) {
            std::size_t j = static_cast<std::size_t>(nextInt(static_cast<std::int32_t>(i)));
            std::swap(vec[i - 1], vec[j]);
        }
    }

    static Random& Default();

private:
    std::mt19937_64 engine_;
    bool hasNextGaussian_ = false;
    double nextGaussian_ = 0.0;
};

using Duration = std::chrono::milliseconds;
using Instant = std::chrono::system_clock::time_point;

std::string generateUUID();
std::int64_t currentTimeMillis();
std::int64_t nanoTime();

// String utilities mirroring Kotlin stdlib String extensions.
namespace str {

bool startsWith(std::string_view s, std::string_view prefix, bool ignoreCase = false);
bool endsWith(std::string_view s, std::string_view suffix, bool ignoreCase = false);
bool contains(std::string_view s, std::string_view sub, bool ignoreCase = false);
bool equalsIgnoreCase(std::string_view a, std::string_view b);
std::string toLower(std::string_view s);
std::string toUpper(std::string_view s);
std::string trim(std::string_view s);
std::string trimStart(std::string_view s);
std::string trimEnd(std::string_view s);
std::string removePrefix(std::string_view s, std::string_view prefix);
std::string removeSuffix(std::string_view s, std::string_view suffix);
std::string replaceAll(std::string_view s, std::string_view from, std::string_view to);
std::string replaceFirst(std::string_view s, std::string_view from, std::string_view to);
std::vector<std::string> split(std::string_view s, char delimiter);
std::vector<std::string> split(std::string_view s, std::string_view delimiter);
std::vector<std::string> lines(std::string_view s);
std::string join(const std::vector<std::string>& parts, std::string_view sep = ", ",
                 std::string_view prefix = "", std::string_view postfix = "");
std::string substringBefore(std::string_view s, std::string_view delim);
std::string substringAfter(std::string_view s, std::string_view delim);
std::string substringBeforeLast(std::string_view s, std::string_view delim);
std::string substringAfterLast(std::string_view s, std::string_view delim);
std::optional<int> toIntOrNull(std::string_view s);
std::optional<std::int64_t> toLongOrNull(std::string_view s);
std::optional<float> toFloatOrNull(std::string_view s);
std::optional<double> toDoubleOrNull(std::string_view s);
std::string formatFloat(float v, int decimals = 1);
bool isBlank(std::string_view s);
std::string padStart(std::string_view s, std::size_t length, char padChar = ' ');

} // namespace str

// Collection helpers mirroring Kotlin stdlib Iterable extensions.
template <typename Container, typename T>
bool contains(const Container& c, const T& value) {
    return std::find(c.begin(), c.end(), value) != c.end();
}

template <typename T, typename Pred>
std::vector<T> filter(const std::vector<T>& src, Pred pred) {
    std::vector<T> out;
    for (const auto& item : src) if (pred(item)) out.push_back(item);
    return out;
}

template <typename T, typename Fn>
auto map(const std::vector<T>& src, Fn fn) {
    using R = std::decay_t<decltype(fn(src[0]))>;
    std::vector<R> out;
    out.reserve(src.size());
    for (const auto& item : src) out.push_back(fn(item));
    return out;
}

template <typename Container, typename Pred>
bool any(const Container& c, Pred pred) {
    return std::any_of(c.begin(), c.end(), pred);
}

template <typename Container, typename Pred>
bool all(const Container& c, Pred pred) {
    return std::all_of(c.begin(), c.end(), pred);
}

template <typename Container, typename Pred>
bool none(const Container& c, Pred pred) {
    return std::none_of(c.begin(), c.end(), pred);
}

} // namespace gdx
