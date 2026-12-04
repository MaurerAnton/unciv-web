#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// TechColumn - matches original project's TechColumn model
struct TechColumn {
    // a8bb9f53b: the medieval technologies were given pictures too, a few days
    // after the ancient and classical ones, so that the icons reach as far as
    // the third era. A column here is nothing but a place in the tree to stand,
    // so it carries no picture of its own.
    std::string name;
    int x = 0;
    int y = 0;
    int columnIndex = 0;
    bool isStartingTech = false;
    
    nlohmann::json toJson() const;
    static TechColumn fromJson(const nlohmann::json& j);
};

} // namespace unciv