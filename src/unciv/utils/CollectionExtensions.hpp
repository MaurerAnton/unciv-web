#pragma once

#include "gdx/KotlinCompat.hpp"

#include <algorithm>
#include <bit>
#include <bitset>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::utils {

// Dynamic bitset mirroring java.util.BitSet for Unciv pathing and map caches.
class BitSet {
public:
    BitSet() = default;
    explicit BitSet(int initialBits);

    void set(int bitIndex);
    void set(int bitIndex, bool value);
    void set(int fromIndex, int toIndex);
    void set(int fromIndex, int toIndex, bool value);

    void clear();
    void clear(int bitIndex);
    void clear(int fromIndex, int toIndex);

    void flip(int bitIndex);
    void flip(int fromIndex, int toIndex);

    bool get(int bitIndex) const;
    BitSet get(int fromIndex, int toIndex) const;

    int nextSetBit(int fromIndex) const;
    int nextClearBit(int fromIndex) const;
    int previousSetBit(int fromIndex) const;
    int previousClearBit(int fromIndex) const;

    bool isEmpty() const noexcept;
    int length() const noexcept;
    int size() const noexcept;
    int cardinality() const noexcept;

    bool intersects(const BitSet& other) const noexcept;
    void andWith(const BitSet& other);
    void orWith(const BitSet& other);
    void xorWith(const BitSet& other);
    void andNot(const BitSet& other);

    template <typename Action>
    void forEachSetBit(Action&& action) const {
        int bit = nextSetBit(0);
        while (bit >= 0) {
            action(bit);
            if (bit == std::numeric_limits<int>::max()) break;
            bit = nextSetBit(bit + 1);
        }
    }

    bool operator==(const BitSet& other) const noexcept;
    bool operator!=(const BitSet& other) const noexcept;

private:
    static std::size_t wordIndex(int bitIndex) noexcept;
    void ensureWordCapacity(std::size_t wordIdx);
    void trimTrailingZeros() noexcept;

    std::vector<std::uint64_t> words_;
};

// LibGDX primitive array aliases corresponding to com.badlogic.gdx.utils.IntArray / LongArray.
using GdxIntArray = std::vector<std::int32_t>;
using GdxLongArray = std::vector<std::int64_t>;

/** Get one random element of a given list.
 *
 * The probability for each element is proportional to the value of its corresponding element in the weights list.
 */
template <typename T>
T randomWeighted(const std::vector<T>& list, const std::vector<float>& weights, gdx::Random& random) {
    if (list.empty()) {
        throw std::out_of_range("Empty list.");
    }
    if (list.size() != weights.size()) {
        throw std::invalid_argument("Weights size does not match this list size.");
    }

    float totalWeight = 0.0f;
    for (float w : weights) {
        totalWeight += w;
    }
    const double randDouble = random.nextDouble();
    float sum = 0.0f;

    for (std::size_t i = 0; i < weights.size(); ++i) {
        sum += weights[i] / totalWeight;
        if (randDouble <= static_cast<double>(sum)) {
            return list[i];
        }
    }
    return list.back();
}

template <typename T>
T randomWeighted(const std::vector<T>& list, const std::vector<float>& weights, gdx::Random&& random) {
    return randomWeighted(list, weights, random);
}

/** Get one random element of a given list.
 *
 * The probability for each element is proportional to the result of getWeight (evaluated only once).
 */
template <typename T, typename WeightFn>
T randomWeighted(const std::vector<T>& list, gdx::Random& random, WeightFn&& getWeight) {
    std::vector<float> weights;
    weights.reserve(list.size());
    for (const auto& item : list) {
        weights.push_back(static_cast<float>(getWeight(item)));
    }
    return randomWeighted(list, weights, random);
}

template <typename T, typename WeightFn>
T randomWeighted(const std::vector<T>& list, gdx::Random&& random, WeightFn&& getWeight) {
    return randomWeighted(list, random, std::forward<WeightFn>(getWeight));
}

/** Gets a clone of any list with an additional item.
 *
 * Solves concurrent modification problems - everyone who had a reference to the previous list
 * can keep using it because it has not changed.
 */
template <typename T>
std::vector<T> withItem(const std::vector<T>& list, const T& item) {
    std::vector<T> newList;
    newList.reserve(list.size() + 1);
    newList.insert(newList.end(), list.begin(), list.end());
    newList.push_back(item);
    return newList;
}

/** Gets a clone of an unordered set with an additional item. */
template <typename T, typename Hash, typename KeyEqual, typename Alloc>
std::unordered_set<T, Hash, KeyEqual, Alloc> withItem(
    const std::unordered_set<T, Hash, KeyEqual, Alloc>& set, const T& item) {
    std::unordered_set<T, Hash, KeyEqual, Alloc> newSet(set);
    newSet.insert(item);
    return newSet;
}

/** Gets a clone of an ordered std::set with an additional item. */
template <typename T, typename Compare, typename Alloc>
std::set<T, Compare, Alloc> withItem(const std::set<T, Compare, Alloc>& set, const T& item) {
    std::set<T, Compare, Alloc> newSet(set);
    newSet.insert(item);
    return newSet;
}

/** Gets a clone of a gdx::OrderedSet with an additional item. */
template <typename T>
gdx::OrderedSet<T> withItem(const gdx::OrderedSet<T>& set, const T& item) {
    gdx::OrderedSet<T> newSet(set);
    newSet.insert(item);
    return newSet;
}

/** Gets a clone of any list without the first occurrence of a given item. */
template <typename T>
std::vector<T> withoutItem(const std::vector<T>& list, const T& item) {
    std::vector<T> newList(list);
    auto it = std::find(newList.begin(), newList.end(), item);
    if (it != newList.end()) {
        newList.erase(it);
    }
    return newList;
}

/** Gets a clone of an unordered set without a given item. */
template <typename T, typename Hash, typename KeyEqual, typename Alloc>
std::unordered_set<T, Hash, KeyEqual, Alloc> withoutItem(
    const std::unordered_set<T, Hash, KeyEqual, Alloc>& set, const T& item) {
    std::unordered_set<T, Hash, KeyEqual, Alloc> newSet(set);
    newSet.erase(item);
    return newSet;
}

/** Gets a clone of an ordered std::set without a given item. */
template <typename T, typename Compare, typename Alloc>
std::set<T, Compare, Alloc> withoutItem(const std::set<T, Compare, Alloc>& set, const T& item) {
    std::set<T, Compare, Alloc> newSet(set);
    newSet.erase(item);
    return newSet;
}

/** Gets a clone of a gdx::OrderedSet without a given item. */
template <typename T>
gdx::OrderedSet<T> withoutItem(const gdx::OrderedSet<T>& set, const T& item) {
    gdx::OrderedSet<T> newSet(set);
    newSet.erase(item);
    return newSet;
}

/** Converts any iterable collection or sequence to a contiguous array (std::vector). */
template <typename Iterable>
auto toGdxArray(const Iterable& items) {
    using ValueType = std::decay_t<decltype(*std::begin(items))>;
    std::vector<ValueType> arr;
    if constexpr (requires { items.size(); }) {
        arr.reserve(items.size());
    }
    for (const auto& it : items) {
        arr.push_back(it);
    }
    return arr;
}

template <typename T>
std::vector<T> toGdxArray(std::initializer_list<T> items) {
    return std::vector<T>(items.begin(), items.end());
}

/** Yields element into a collector vector if it is not null/empty. */
template <typename T>
void yieldIfNotNull(std::vector<T>& out, const std::optional<T>& element) {
    if (element.has_value()) {
        out.push_back(*element);
    }
}

template <typename T>
void yieldIfNotNull(std::vector<T>& out, std::optional<T>&& element) {
    if (element.has_value()) {
        out.push_back(std::move(*element));
    }
}

template <typename T>
void yieldIfNotNull(std::vector<T*>& out, T* element) {
    if (element != nullptr) {
        out.push_back(element);
    }
}

template <typename T>
void yieldIfNotNull(std::vector<std::shared_ptr<T>>& out, const std::shared_ptr<T>& element) {
    if (element != nullptr) {
        out.push_back(element);
    }
}

/** Yields element into a sink callback if it is not null/empty. */
template <typename Sink, typename T>
    requires std::invocable<Sink&, const T&>
void yieldIfNotNull(Sink&& yield, const std::optional<T>& element) {
    if (element.has_value()) {
        yield(*element);
    }
}

template <typename Sink, typename T>
    requires std::invocable<Sink&, T*>
void yieldIfNotNull(Sink&& yield, T* element) {
    if (element != nullptr) {
        yield(element);
    }
}

template <typename Sink, typename T>
    requires std::invocable<Sink&, const std::shared_ptr<T>&>
void yieldIfNotNull(Sink&& yield, const std::shared_ptr<T>& element) {
    if (element != nullptr) {
        yield(element);
    }
}

template <typename Target>
inline void yieldIfNotNull(Target&, std::nullptr_t) noexcept {}

/** Yields all elements into a collector vector if the iterable is not null/empty. */
template <typename T, typename Iterable>
void yieldAllNotNull(std::vector<T>& out, const std::optional<Iterable>& elements) {
    if (!elements.has_value()) return;
    if constexpr (requires { elements->size(); }) {
        out.reserve(out.size() + elements->size());
    }
    for (const auto& item : *elements) {
        out.push_back(item);
    }
}

template <typename T, typename Iterable>
void yieldAllNotNull(std::vector<T>& out, const Iterable* elements) {
    if (elements == nullptr) return;
    if constexpr (requires { elements->size(); }) {
        out.reserve(out.size() + elements->size());
    }
    for (const auto& item : *elements) {
        out.push_back(item);
    }
}

template <typename T, typename Iterable>
void yieldAllNotNull(std::vector<T>& out, const std::shared_ptr<Iterable>& elements) {
    if (elements == nullptr) return;
    yieldAllNotNull(out, elements.get());
}

/** Yields all elements into a sink callback if the iterable is not null/empty. */
template <typename Sink, typename Iterable>
    requires requires(Sink& sink, const Iterable& c) { sink(*std::begin(c)); }
void yieldAllNotNull(Sink&& yield, const std::optional<Iterable>& elements) {
    if (!elements.has_value()) return;
    for (const auto& item : *elements) {
        yield(item);
    }
}

template <typename Sink, typename Iterable>
    requires requires(Sink& sink, const Iterable& c) { sink(*std::begin(c)); }
void yieldAllNotNull(Sink&& yield, const Iterable* elements) {
    if (elements == nullptr) return;
    for (const auto& item : *elements) {
        yield(item);
    }
}

template <typename Sink, typename Iterable>
    requires requires(Sink& sink, const Iterable& c) { sink(*std::begin(c)); }
void yieldAllNotNull(Sink&& yield, const std::shared_ptr<Iterable>& elements) {
    if (elements == nullptr) return;
    yieldAllNotNull(std::forward<Sink>(yield), elements.get());
}

template <typename Target>
inline void yieldAllNotNull(Target&, std::nullptr_t) noexcept {}

/**
 * Simplifies adding to a map of sets where the map entry where the new element belongs is not
 * guaranteed to be already present in the map (sparse map).
 *
 * @param map The map of sets to update.
 * @param key The key identifying the set to add element to.
 * @param element The new element to be added to the set for key.
 * @return false if the element was already present, true if it was new.
 */
template <typename Map, typename KT, typename ET>
bool addToMapOfSets(Map& map, const KT& key, const ET& element) {
    auto& targetSet = map[key];
    auto result = targetSet.insert(element);
    if constexpr (std::is_same_v<decltype(result), bool>) {
        return result;
    } else {
        return result.second;
    }
}

/** Simplifies testing whether in a sparse map of sets the element exists for key. */
template <typename Map, typename KT, typename ET>
bool contains(const Map& map, const KT& key, const ET& element) {
    auto it = map.find(key);
    if (it == map.end()) return false;
    if constexpr (requires { it->second.contains(element); }) {
        return it->second.contains(element);
    } else {
        return it->second.find(element) != it->second.end();
    }
}

/** Sparse vector cache helper: returns existing non-empty entry at index or computes, grows, and stores it. */
template <typename T, typename Factory>
T& getOrPut(std::vector<std::optional<T>>& list, int index, Factory&& getValue) {
    if (index < 0) {
        throw std::out_of_range("Index out of range: " + std::to_string(index));
    }
    const auto idx = static_cast<std::size_t>(index);
    if (idx < list.size() && list[idx].has_value()) {
        return *list[idx];
    }

    T value = getValue();

    if (list.size() <= idx) {
        list.reserve(idx + 1);
        list.resize(idx + 1);
    }
    list[idx] = std::move(value);
    return *list[idx];
}

template <typename T, typename Factory>
T* getOrPut(std::vector<T*>& list, int index, Factory&& getValue) {
    if (index < 0) {
        throw std::out_of_range("Index out of range: " + std::to_string(index));
    }
    const auto idx = static_cast<std::size_t>(index);
    if (idx < list.size() && list[idx] != nullptr) {
        return list[idx];
    }

    T* value = getValue();

    if (list.size() <= idx) {
        list.reserve(idx + 1);
        list.resize(idx + 1, nullptr);
    }
    list[idx] = value;
    return value;
}

template <typename T, typename Factory>
std::shared_ptr<T> getOrPut(std::vector<std::shared_ptr<T>>& list, int index, Factory&& getValue) {
    if (index < 0) {
        throw std::out_of_range("Index out of range: " + std::to_string(index));
    }
    const auto idx = static_cast<std::size_t>(index);
    if (idx < list.size() && list[idx] != nullptr) {
        return list[idx];
    }

    std::shared_ptr<T> value = getValue();

    if (list.size() <= idx) {
        list.reserve(idx + 1);
        list.resize(idx + 1);
    }
    list[idx] = value;
    return value;
}

/** Iterates over all set bit indices in ascending order in a BitSet. */
template <typename Action>
void forEachSetBit(const BitSet& bitSet, Action&& action) {
    bitSet.forEachSetBit(std::forward<Action>(action));
}

/** Iterates over all set bit indices in ascending order in a fixed-size std::bitset. */
template <std::size_t N, typename Action>
void forEachSetBit(const std::bitset<N>& bitSet, Action&& action) {
    for (std::size_t i = 0; i < N; ++i) {
        if (bitSet.test(i)) {
            action(static_cast<int>(i));
        }
    }
}

/** Iterates over all set bit indices in ascending order in a std::vector<bool>. */
template <typename Action>
void forEachSetBit(const std::vector<bool>& bitSet, Action&& action) {
    for (std::size_t i = 0; i < bitSet.size(); ++i) {
        if (bitSet[i]) {
            action(static_cast<int>(i));
        }
    }
}

template <typename Op>
void forEach(const GdxIntArray& arr, Op&& op) {
    for (std::size_t i = 0; i < arr.size(); ++i) {
        op(arr[i]);
    }
}

template <typename T, typename Op>
T fold(const GdxIntArray& arr, T initial, Op&& op) {
    T acc = std::move(initial);
    for (std::size_t i = 0; i < arr.size(); ++i) {
        acc = op(std::move(acc), arr[i]);
    }
    return acc;
}

template <typename Op>
void forEach(const GdxLongArray& arr, Op&& op) {
    for (std::size_t i = 0; i < arr.size(); ++i) {
        op(arr[i]);
    }
}

template <typename T, typename Op>
T fold(const GdxLongArray& arr, T initial, Op&& op) {
    T acc = std::move(initial);
    for (std::size_t i = 0; i < arr.size(); ++i) {
        acc = op(std::move(acc), arr[i]);
    }
    return acc;
}

/**
 * Removes all elements in the range [start, endExclusive).
 *
 * This is an in-place operation that modifies the vector without re-allocation.
 *
 * @param list Target vector to mutate.
 * @param start Start index (inclusive).
 * @param endExclusive End index (exclusive).
 * @throws std::out_of_range if the range bounds are outside the vector.
 * @throws std::invalid_argument if start > endExclusive.
 */
template <typename T>
void removeRange(std::vector<T>& list, int start, int endExclusive) {
    if (start < 0) {
        throw std::out_of_range("start < 0: " + std::to_string(start));
    }
    if (endExclusive < 0 || static_cast<std::size_t>(endExclusive) > list.size()) {
        throw std::out_of_range("endExclusive out of bounds: " + std::to_string(endExclusive));
    }
    if (start > endExclusive) {
        throw std::invalid_argument("start (" + std::to_string(start) + ") > endExclusive (" +
                                    std::to_string(endExclusive) + ")");
    }
    list.erase(list.begin() + start, list.begin() + endExclusive);
}

} // namespace unciv::utils
