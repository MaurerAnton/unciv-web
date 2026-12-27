#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv {

// Terrain model - matches original project's Terrain class
class Terrain {
public:
    Terrain() = default;
    Terrain(const std::string& type);
    
    std::string type;
    std::string name;
    std::string description;
    std::string civilopedia;
    std::string strategy;
    // c4736f046: the kinds of ground a feature grows on - upstream asks a
    // Forest which terrains it occurs on before scattering it over the map.
    std::vector<std::string> occursOn;
    bool water = false;
    bool impassable = false;
    // Upstream Terrain.unbuildable - a feature such as Forest or Jungle that has
    // to be cleared before anything can be built on it (6a73c3f37 lets roads and
    // railroads ignore this).
    bool unbuildable = false;
    int movement = 1;
    // 7ff9f1794: how much easier the ground is to defend - standing on a hill or
    // in a forest is worth a quarter again to whoever is being attacked, and a
    // marsh is worth rather less. Added to whatever the base terrain already
    // gives by TileInfo::getDefensiveBonus().
    float defenceBonus = 0.0f;
    int food = 0;
    int production = 0;
    int gold = 0;
    int science = 0;
    int culture = 0;
    int faith = 0;
    std::vector<std::string> features;
    std::vector<std::string> resources;
    std::vector<std::string> improvements;
    std::string removeTech;
    int removeTime = 0;
    int removeProduction = 0;
    
    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<Terrain> fromJson(const nlohmann::json& j);
};

} // namespace unciv