#pragma once

#include <vector>
#include <cstdlib>
#include <unordered_map>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>

namespace unciv {

// LinqCollection - matches original project's LinqCollection class
// 7f8e1707b: upstream dropped Linq entirely once Kotlin extensions could do the
// same job; the port keeps this helper, which is what the extensions replaced.
template<typename T>
class LinqCollection {
public:
    LinqCollection() = default;
    explicit LinqCollection(const std::vector<std::unique_ptr<T>>& items);
    
    std::vector<std::unique_ptr<T>> items;
    
    // LINQ-style operations
    template<typename Predicate>
    LinqCollection<T> where(Predicate predicate) const;
    
    template<typename Func>
    auto select(Func func) const -> LinqCollection<decltype(func(std::declval<T*>()))>;
    
    T* firstOrDefault(std::function<bool(const T*)> predicate) const;
    T* lastOrDefault(std::function<bool(const T*)> predicate) const;
    int count(std::function<bool(const T*)> predicate) const;
    int count() const;
    bool any(std::function<bool(const T*)> predicate) const;
    bool all(std::function<bool(const T*)> predicate) const;
    
    // Range-for support: iterate the owned items.
    auto begin() { return items.begin(); }
    auto end() { return items.end(); }
    auto begin() const { return items.begin(); }
    auto end() const { return items.end(); }
    bool empty() const { return items.empty(); }
    std::size_t size() const { return items.size(); }

    // Upstream LinqCollection.getRandom() - note the fix in commit 279269d4a:
    // the size is *not* decremented, otherwise the last element is never picked.
    T* getRandom() const {
        if (items.empty()) return nullptr;
        return items[std::rand() % items.size()].get();
    }

    T& operator[](int index);
    const T& operator[](int index) const;
    
    void add(std::unique_ptr<T> item);
    void remove(T* item);
    void clear();
    
    std::vector<T*> toVector() const;
    std::vector<std::unique_ptr<T>> toUniqueVector() const;
    
    // Serialization
    nlohmann::json toJson() const;
};

} // namespace unciv