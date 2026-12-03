#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// StringUtils - utility string functions (matches original project's StringUtils)
class StringUtils {
public:
    static std::string capitalize(const std::string& str);
    static std::string lowerCase(const std::string& str);
    static std::string upperCase(const std::string& str);
    static std::string trim(const std::string& str);
    static std::vector<std::string> split(const std::string& str, char delimiter);
    static std::string join(const std::vector<std::string>& parts, const std::string& delimiter);
    static bool startsWith(const std::string& str, const std::string& prefix);
    static bool endsWith(const std::string& str, const std::string& suffix);
    static std::string replace(const std::string& str, const std::string& from, const std::string& to);
    static bool contains(const std::string& str, const std::string& substr);
    static int indexOf(const std::string& str, const std::string& substr);
    static std::string format(const std::string& fmt, ...);
};

} // namespace unciv