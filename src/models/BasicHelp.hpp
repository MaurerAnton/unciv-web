#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// BasicHelp - matches original project's BasicHelp class
class BasicHelp {
public:
    std::string id;
    std::string text;
    std::string type; // "tech", "building", "unit", "improvement", "resource", "terrain"
    
    BasicHelp() = default;
    BasicHelp(const std::string& id, const std::string& text, const std::string& type);
    
    nlohmann::json toJson() const;
    static std::unique_ptr<BasicHelp> fromJson(const nlohmann::json& j);
};

} // namespace unciv