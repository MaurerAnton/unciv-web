#pragma once

#include <string>

namespace unciv {

// Upstream names everything the way the player reads it - "Trading post",
// "Settler", "Stock Market" - while the Civ5 derived files this port reads spell
// the same things IMPROVEMENT_TRADING_POST, UNIT_SETTLER and
// BUILDING_STOCK_MARKET. Everything that has to compare against a readable name
// (social policies do, all over the place) asks here first.
inline std::string DisplayName(const std::string& typeName) {
    std::string readable = typeName;
    for (const char* prefix : {"BUILDING_", "IMPROVEMENT_", "UNIT_", "TECH_",
                               "TERRAIN_", "FEATURE_", "RESOURCE_"}) {
        const std::string asPrefix(prefix);
        if (readable.rfind(asPrefix, 0) == 0) {
            readable = readable.substr(asPrefix.size());
            break;
        }
    }
    bool capitalize = true;
    for (char& letter : readable) {
        if (letter == '_') {
            letter = ' ';
            capitalize = true;
        } else if (capitalize) {
            letter = (char)std::toupper((unsigned char)letter);
            capitalize = false;
        } else {
            letter = (char)std::tolower((unsigned char)letter);
        }
    }
    return readable;
}

// "Trading post" and "Trading Post" are the same improvement - upstream itself
// is not consistent about the capital letters.
inline bool NameEquals(const std::string& a, const std::string& b) {
    auto simple = [](std::string s) {
        for (char& letter : s) letter = (char)std::tolower((unsigned char)letter);
        return s;
    };
    return simple(DisplayName(a)) == simple(DisplayName(b));
}

} // namespace unciv
