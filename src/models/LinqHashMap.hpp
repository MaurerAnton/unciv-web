#pragma once

#include <unordered_map>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

namespace unciv {

// LinqHashMap - matches original project's LinqHashMap class
template<typename K, typename V>
class LinqHashMap {
public:
    LinqHashMap() = default;
    
    std::unordered_map<K, std::unique_ptr<V>> data;
    
    V* get(const K& key);
    const V* get(const K& key) const;
    void put(const K& key, std::unique_ptr<V> value);
    void remove(const K& key);
    bool containsKey(const K& key) const;
    bool containsValue(const V* value) const;
    int size() const;
    bool empty() const;
    void clear();
    
    std::vector<K> keys() const;
    std::vector<V*> values();
    std::vector<const V*> values() const;
    
    // Serialization
    nlohmann::json toJson() const;
};

} // namespace unciv