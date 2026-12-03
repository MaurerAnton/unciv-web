#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace unciv {
namespace game {

// ImageGetter - matches original project's ImageGetter class
class ImageGetter {
public:
    static std::string getImageFileName(const std::string& name);
    static std::string getTerrainImage(const std::string& terrainName);
    static std::string getFeatureImage(const std::string& featureName);
    static std::string getResourceImage(const std::string& resourceName);
    static std::string getImprovementImage(const std::string& improvementName);
    static std::string getBuildingImage(const std::string& buildingName);
    static std::string getUnitImage(const std::string& unitName);
    static std::string getTechnologyImage(const std::string& techName);
    static std::string getNationImage(const std::string& nationName);
    static std::string getIcon(const std::string& iconName);
    
    static bool imageExists(const std::string& filename);
    static std::vector<std::string> getImageList(const std::string& directory);
};

} // namespace game
} // namespace unciv
