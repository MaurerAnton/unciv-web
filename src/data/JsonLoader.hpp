#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace unciv {

// JsonLoader - thin wrapper around reading Unciv's JSON data files
// (Buildings.json, Techs.json, Terrains.json, ...).
//
// The implementation lives in data/Database.cpp; it is used by Database to fill
// its own structures, and can be used directly when a raw json document is needed.
class JsonLoader {
public:
    JsonLoader();

    // Parse one file. Returns false (and logs) when the file is missing or invalid.
    bool load(const std::string& path);

    // Load every json file Unciv ships in its assets directory.
    bool loadFromDirectory(const std::string& dir);

    // Single top level value, empty json when the key is absent.
    nlohmann::json get(const std::string& key) const;

    // Whole document.
    nlohmann::json getAll() const;

    bool has(const std::string& key) const;

    void clear();

private:
    nlohmann::json json;
};

} // namespace unciv
