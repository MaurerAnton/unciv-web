#include "unciv/models/tilesets/TileSet.hpp"

#include <stdexcept>
#include <utility>

namespace unciv::models::tilesets {

TileSet::TileSet(std::string name) : name(std::move(name)) {}

void TileSet::cacheConfigFromMod(const std::string& modName, const TileSetConfig& modConfig) {
    modNameToConfig_.insertOrAssign(modName, modConfig);
}

void TileSet::mergeModConfig(const std::string& modName) {
    const TileSetConfig* configToMerge = modNameToConfig_.getPtr(modName);
    if (!configToMerge) return;
    config.updateConfig(*configToMerge);
}

void TileSet::resetConfig() {
    config = TileSetConfig();
}

nlohmann::json TileSet::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["name"] = name;
    j["config"] = config.toJson();
    if (fallback != nullptr) {
        j["fallback"] = fallback->name;
    }
    if (!modNameToConfig_.empty()) {
        nlohmann::json modsJson = nlohmann::json::object();
        for (const auto& [modName, modConfig] : modNameToConfig_) {
            modsJson[modName] = modConfig.toJson();
        }
        j["modNameToConfig"] = std::move(modsJson);
    }
    return j;
}

TileSet TileSet::fromJson(const nlohmann::json& j) {
    if (j.is_discarded() || !j.is_object()) {
        throw std::runtime_error("TileSet JSON must be a valid object");
    }

    std::string parsedName;
    if (j.contains("name") && j["name"].is_string()) {
        parsedName = j["name"].get<std::string>();
    }
    TileSet tileset(std::move(parsedName));

    if (j.contains("config") && !j["config"].is_null()) {
        tileset.config = TileSetConfig::fromJson(j["config"]);
    }
    if (j.contains("modNameToConfig") && !j["modNameToConfig"].is_null()) {
        if (!j["modNameToConfig"].is_object()) {
            throw std::runtime_error("TileSet.modNameToConfig must be an object");
        }
        for (auto it = j["modNameToConfig"].begin(); it != j["modNameToConfig"].end(); ++it) {
            if (it.value().is_null()) continue;
            tileset.cacheConfigFromMod(it.key(), TileSetConfig::fromJson(it.value()));
        }
    }
    return tileset;
}

bool TileSet::operator==(const TileSet& other) const {
    if (name != other.name) return false;
    if (config != other.config) return false;
    if (modNameToConfig_ != other.modNameToConfig_) return false;
    if ((fallback == nullptr) != (other.fallback == nullptr)) return false;
    if (fallback != nullptr && fallback->name != other.fallback->name) return false;
    return true;
}

} // namespace unciv::models::tilesets
