#pragma once

#include <map>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// LinqCounter - matches the original project's LinqCounter class (ede3a92c4):
// a map from key to amount that answers 0 for keys it does not hold and forgets
// keys whose count drops to zero.
template<typename K>
class LinqCounter {
public:
    LinqCounter() = default;

    const std::map<K, int>& data() const { return m_data; }

    // Upstream overrides get() so that it never returns null for a missing key.
    int get(const K& key) const {
        auto it = m_data.find(key);
        return it == m_data.end() ? 0 : it->second;
    }

    void add(const K& key, int value) {
        if (m_data.find(key) == m_data.end()) m_data[key] = value;
        else m_data[key] = get(key) + value;
        if (get(key) == 0) m_data.erase(key); // nothing of this sort left
    }

    void add(const LinqCounter<K>& other) {
        for (const auto& [key, value] : other.data()) add(key, value);
    }

    // d6a521968: take another counter away - anything whose count reaches zero
    // disappears.
    void remove(const LinqCounter<K>& other) {
        for (const auto& [key, value] : other.data()) add(key, -value);
    }

    LinqCounter<K> clone() const {
        LinqCounter<K> counter;
        counter.add(*this);
        return counter;
    }

    bool empty() const { return m_data.empty(); }
    int size() const { return (int)m_data.size(); }
    bool containsKey(const K& key) const { return m_data.find(key) != m_data.end(); }
    void put(const K& key, int value) { m_data[key] = value; }

    std::vector<K> keys() const {
        std::vector<K> result;
        for (const auto& [key, value] : m_data) result.push_back(key);
        return result;
    }

    void clear() { m_data.clear(); }

    // Serialization
    nlohmann::json toJson() const {
        nlohmann::json j = nlohmann::json::array();
        for (const auto& [key, value] : m_data) {
            nlohmann::json entry;
            entry["key"] = key;
            entry["value"] = value;
            j.push_back(entry);
        }
        return j;
    }

    static LinqCounter<K> fromJson(const nlohmann::json& j) {
        LinqCounter<K> counter;
        if (!j.is_array()) return counter;
        for (const auto& entry : j) {
            if (!entry.is_object()) continue;
            if (!entry.contains("key") || !entry.contains("value")) continue;
            counter.put(entry["key"].template get<K>(), entry["value"].template get<int>());
        }
        return counter;
    }

private:
    std::map<K, int> m_data;
};

} // namespace unciv
