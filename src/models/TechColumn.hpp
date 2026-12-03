#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// TechColumn - matches original project's TechColumn model
struct TechColumn {
    std::string name;
    int x = 0;
    int y = 0;
    int columnIndex = 0;
    bool isStartingTech = false;
    
    nlohmann::json toJson() const;
    static TechColumn fromJson(const nlohmann::json& j);
};

} // namespace unciv