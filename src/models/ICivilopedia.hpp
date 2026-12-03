#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// ICivilopedia - matches original project's ICivilopedia interface
class ICivilopedia {
public:
    virtual ~ICivilopedia() = default;
    virtual std::string getCivilopediaText() const = 0;
    virtual std::string getDescription() const = 0;
    virtual std::string getName() const = 0;
    virtual std::string getType() const = 0;
    virtual int getEra() const = 0;
    virtual bool isWonder() const = 0;
    virtual nlohmann::json toJson() const = 0;
};

} // namespace unciv