#include "models/LinqHashMap.hpp"

namespace unciv {

template<typename K, typename V>
V* LinqHashMap<K, V>::get(const K& key) {
    auto it = data.find(key);
    return it != data.end() ? it->second.get() : nullptr;
}

template<typename K, typename V>
const V* LinqHashMap<K, V>::get(const K& key) const {
    auto it = data.find(key);
    return it != data.end() ? it->second.get() : nullptr;
}

template<typename K, typename V>
void LinqHashMap<K, V>::put(const K& key, std::unique_ptr<V> value) {
    data[key] = std::move(value);
}

template<typename K, typename V>
void LinqHashMap<K, V>::remove(const K& key) {
    data.erase(key);
}

template<typename K, typename V>
bool LinqHashMap<K, V>::containsKey(const K& key) const {
    return data.find(key) != data.end();
}

template<typename K, typename V>
bool LinqHashMap<K, V>::containsValue(const V* value) const {
    for (const auto& [k, v] : data) {
        if (v.get() == value) return true;
    }
    return false;
}

template<typename K, typename V>
int LinqHashMap<K, V>::size() const {
    return static_cast<int>(data.size());
}

template<typename K, typename V>
bool LinqHashMap<K, V>::empty() const {
    return data.empty();
}

template<typename K, typename V>
void LinqHashMap<K, V>::clear() {
    data.clear();
}

template<typename K, typename V>
std::vector<K> LinqHashMap<K, V>::keys() const {
    std::vector<K> result;
    for (const auto& [k, v] : data) {
        result.push_back(k);
    }
    return result;
}

template<typename K, typename V>
std::vector<V*> LinqHashMap<K, V>::values() {
    std::vector<V*> result;
    for (auto& [k, v] : data) {
        result.push_back(v.get());
    }
    return result;
}

template<typename K, typename V>
std::vector<const V*> LinqHashMap<K, V>::values() const {
    std::vector<const V*> result;
    for (const auto& [k, v] : data) {
        result.push_back(v.get());
    }
    return result;
}

template<typename K, typename V>
nlohmann::json LinqHashMap<K, V>::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [k, v] : data) {
        j[k] = v->toJson();
    }
    return j;
}

} // namespace unciv