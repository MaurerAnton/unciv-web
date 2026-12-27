#pragma once

#include <string>
#include <vector>

namespace unciv {

// Unit promotion definition loaded from data/jsons/UnitPromotions.json.
struct Promotion {
    std::string name;
    std::string effect;
    std::vector<std::string> prerequisites;
    std::vector<std::string> unitTypes;
    std::vector<std::string> uniques;
};

} // namespace unciv
