#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace unciv {

// NamedStats - matches the original project's NamedStats class:
// a stat that carries its own name (used for things that display themselves).
struct NamedStats {
    std::string name;
    int value = 0;

    NamedStats() = default;
    NamedStats(const std::string& name, int value);

    const std::string& getName() const;

    bool operator==(const NamedStats& other) const;
    bool operator!=(const NamedStats& other) const;

    // The original returns the name itself from toString()
    std::string toString() const;

    nlohmann::json toJson() const;
    static NamedStats fromJson(const nlohmann::json& j);
};

} // namespace unciv
