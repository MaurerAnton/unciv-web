#include "game/ImageGetter.hpp"
#include <algorithm>
#include <filesystem>

// fb1f381f0 brought FreeType in, so the writing on the screen no longer has to
// come from a font somebody drew into an atlas of pictures - any font file will
// do. Nothing of it reaches this side: the port draws its text with the font the
// renderer was handed, and these are the picture files either way.
// 6cd78ca92 smoothed those pictures (linear filtering); the port's renderer
// picks that up where it puts the picture on screen.

namespace unciv {
namespace game {

std::string ImageGetter::getImageFileName(const std::string& name) {
    return name + ".png";
}

std::string ImageGetter::getTerrainImage(const std::string& terrainName) {
    // Upstream TileGroup: "TerrainIcons/" + tileInfo.GetLastTerrain().Name.replace(' ', '_')
    //                     + "_(Civ5).png"  (commit 279269d4a)
    std::string name = terrainName;
    std::replace(name.begin(), name.end(), ' ', '_');
    return "TerrainIcons/" + name + "_(Civ5).png";
}

std::string ImageGetter::getFeatureImage(const std::string& featureName) {
    return "FeatureIcons/" + featureName + ".png";
}

std::string ImageGetter::getResourceImage(const std::string& resourceName) {
    return "ResourceIcons/" + resourceName + ".png";
}

std::string ImageGetter::getImprovementImage(const std::string& improvementName) {
    return "ImprovementIcons/" + improvementName + ".png";
}

std::string ImageGetter::getBuildingImage(const std::string& buildingName) {
    return "BuildingIcons/" + buildingName + ".png";
}

std::string ImageGetter::getUnitImage(const std::string& unitName) {
    return "UnitIcons/" + unitName + ".png";
}

std::string ImageGetter::getTechnologyImage(const std::string& techName) {
    return "TechnologyIcons/" + techName + ".png";
}

std::string ImageGetter::getNationImage(const std::string& nationName) {
    return "NationIcons/" + nationName + ".png";
}

std::string ImageGetter::getIcon(const std::string& iconName) {
    return "Icons/" + iconName + ".png";
}

bool ImageGetter::imageExists(const std::string& filename) {
    return std::filesystem::exists(filename);
}

std::vector<std::string> ImageGetter::getImageList(const std::string& directory) {
    std::vector<std::string> images;
    if (!std::filesystem::exists(directory)) return images;
    
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.is_regular_file()) {
            images.push_back(entry.path().filename().string());
        }
    }
    
    return images;
}

} // namespace game
} // namespace unciv
