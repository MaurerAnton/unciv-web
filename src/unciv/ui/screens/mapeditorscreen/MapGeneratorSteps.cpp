#include "unciv/ui/screens/mapeditorscreen/MapGeneratorSteps.hpp"

#include <ostream>
#include <stdexcept>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

// Mirrors `private object MapGeneratorStepsHelpers` in MapGeneratorSteps.kt 1:1.
void applyLandmass(const logic::map::MapParameters& newParameters,
                   logic::map::MapParameters& actualParameters) {
    actualParameters.type = newParameters.type;
    actualParameters.waterThreshold = newParameters.waterThreshold;
    actualParameters.seed = newParameters.seed;
}

void applyElevation(const logic::map::MapParameters& newParameters,
                    logic::map::MapParameters& actualParameters) {
    actualParameters.elevationExponent = newParameters.elevationExponent;
}

void applyHumidityAndTemperature(const logic::map::MapParameters& newParameters,
                                 logic::map::MapParameters& actualParameters) {
    actualParameters.temperatureintensity = newParameters.temperatureintensity;
    actualParameters.temperatureShift = newParameters.temperatureShift;
}

void applyLakesAndCoast(const logic::map::MapParameters& newParameters,
                        logic::map::MapParameters& actualParameters) {
    actualParameters.maxCoastExtension = newParameters.maxCoastExtension;
}

void applyVegetation(const logic::map::MapParameters& newParameters,
                     logic::map::MapParameters& actualParameters) {
    actualParameters.vegetationRichness = newParameters.vegetationRichness;
}

void applyRareFeatures(const logic::map::MapParameters& newParameters,
                       logic::map::MapParameters& actualParameters) {
    actualParameters.rareFeaturesRichness = newParameters.rareFeaturesRichness;
}

void applyResources(const logic::map::MapParameters& newParameters,
                    logic::map::MapParameters& actualParameters) {
    actualParameters.resourceRichness = newParameters.resourceRichness;
}

const std::array<MapGeneratorStepInfo, MAP_GENERATOR_STEPS_COUNT>& stepInfoTable() {
    static const std::array<MapGeneratorStepInfo, MAP_GENERATOR_STEPS_COUNT> table = {{
        {MapGeneratorSteps::None, "None", "", false},
        {MapGeneratorSteps::All, "All", "All", false},
        {MapGeneratorSteps::Landmass, "Landmass", "Generate landmass", true},
        {MapGeneratorSteps::HumidityAndTemperature, "HumidityAndTemperature",
         "Humidity and temperature", true},
        {MapGeneratorSteps::Elevation, "Elevation", "Raise mountains and hills", true},
        {MapGeneratorSteps::LakesAndCoast, "LakesAndCoast", "Lakes and coastline", true},
        {MapGeneratorSteps::Vegetation, "Vegetation", "Sprout vegetation", true},
        {MapGeneratorSteps::RareFeatures, "RareFeatures", "Spawn rare features", true},
        {MapGeneratorSteps::Ice, "Ice", "Distribute ice", false},
        {MapGeneratorSteps::Continents, "Continents", "Assign continent IDs", false},
        {MapGeneratorSteps::NaturalWonders, "NaturalWonders", "Place Natural Wonders", false},
        {MapGeneratorSteps::Rivers, "Rivers", "Let the rivers flow", false},
        {MapGeneratorSteps::Resources, "Resources", "Spread Resources", true},
        {MapGeneratorSteps::AncientRuins, "AncientRuins", "Create ancient ruins", false}
    }};
    return table;
}

} // namespace

const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& MapGeneratorStepsUtil::entries() {
    static const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT> kEntries = {
        MapGeneratorSteps::None,
        MapGeneratorSteps::All,
        MapGeneratorSteps::Landmass,
        MapGeneratorSteps::HumidityAndTemperature,
        MapGeneratorSteps::Elevation,
        MapGeneratorSteps::LakesAndCoast,
        MapGeneratorSteps::Vegetation,
        MapGeneratorSteps::RareFeatures,
        MapGeneratorSteps::Ice,
        MapGeneratorSteps::Continents,
        MapGeneratorSteps::NaturalWonders,
        MapGeneratorSteps::Rivers,
        MapGeneratorSteps::Resources,
        MapGeneratorSteps::AncientRuins
    };
    return kEntries;
}

const std::array<MapGeneratorSteps, MAP_GENERATOR_STEPS_COUNT>& MapGeneratorStepsUtil::values() {
    return entries();
}

const MapGeneratorStepInfo& MapGeneratorStepsUtil::info(MapGeneratorSteps step) {
    const std::size_t idx = static_cast<std::size_t>(step);
    const auto& table = stepInfoTable();
    if (idx < table.size()) {
        return table[idx];
    }
    return table[0];
}

const std::string& MapGeneratorStepsUtil::name(MapGeneratorSteps step) {
    return info(step).name;
}

const std::string& MapGeneratorStepsUtil::label(MapGeneratorSteps step) {
    return info(step).label;
}

int MapGeneratorStepsUtil::ordinal(MapGeneratorSteps step) noexcept {
    return static_cast<int>(step);
}

MapGeneratorSteps MapGeneratorStepsUtil::valueOf(std::string_view enumName) {
    if (const auto found = safeValueOf(enumName)) {
        return *found;
    }
    throw std::invalid_argument("Unknown MapGeneratorSteps: " + std::string(enumName));
}

std::optional<MapGeneratorSteps> MapGeneratorStepsUtil::safeValueOf(std::string_view enumName) {
    for (const auto& entry : stepInfoTable()) {
        if (entry.name == enumName) {
            return entry.step;
        }
    }
    return std::nullopt;
}

bool MapGeneratorStepsUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& MapGeneratorStepsUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& entry : stepInfoTable()) {
            set.insert(entry.name);
        }
        return set;
    }();
    return kNames;
}

bool MapGeneratorStepsUtil::hasCopyParameters(MapGeneratorSteps step) noexcept {
    return info(step).hasCopyParameters;
}

MapGeneratorStepCopyParametersFn MapGeneratorStepsUtil::copyParametersFn(MapGeneratorSteps step) {
    switch (step) {
        case MapGeneratorSteps::Landmass:
            return applyLandmass;
        case MapGeneratorSteps::HumidityAndTemperature:
            return applyHumidityAndTemperature;
        case MapGeneratorSteps::Elevation:
            return applyElevation;
        case MapGeneratorSteps::LakesAndCoast:
            return applyLakesAndCoast;
        case MapGeneratorSteps::Vegetation:
            return applyVegetation;
        case MapGeneratorSteps::RareFeatures:
            return applyRareFeatures;
        case MapGeneratorSteps::Resources:
            return applyResources;
        case MapGeneratorSteps::None:
        case MapGeneratorSteps::All:
        case MapGeneratorSteps::Ice:
        case MapGeneratorSteps::Continents:
        case MapGeneratorSteps::NaturalWonders:
        case MapGeneratorSteps::Rivers:
        case MapGeneratorSteps::AncientRuins:
            return nullptr;
    }
    return nullptr;
}

void MapGeneratorStepsUtil::copyParameters(MapGeneratorSteps step,
                                           const logic::map::MapParameters& newParameters,
                                           logic::map::MapParameters& actualParameters) {
    switch (step) {
        case MapGeneratorSteps::Landmass:
            applyLandmass(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::HumidityAndTemperature:
            applyHumidityAndTemperature(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::Elevation:
            applyElevation(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::LakesAndCoast:
            applyLakesAndCoast(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::Vegetation:
            applyVegetation(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::RareFeatures:
            applyRareFeatures(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::Resources:
            applyResources(newParameters, actualParameters);
            break;
        case MapGeneratorSteps::None:
        case MapGeneratorSteps::All:
        case MapGeneratorSteps::Ice:
        case MapGeneratorSteps::Continents:
        case MapGeneratorSteps::NaturalWonders:
        case MapGeneratorSteps::Rivers:
        case MapGeneratorSteps::AncientRuins:
            break;
    }
}

nlohmann::json MapGeneratorStepsUtil::toJson(MapGeneratorSteps step) {
    return nlohmann::json(name(step));
}

MapGeneratorSteps MapGeneratorStepsUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get_ref<const std::string&>());
    }
    throw std::invalid_argument("Expected string for MapGeneratorSteps JSON");
}

const std::string& mapGeneratorStepName(MapGeneratorSteps step) {
    return MapGeneratorStepsUtil::name(step);
}

const std::string& mapGeneratorStepLabel(MapGeneratorSteps step) {
    return MapGeneratorStepsUtil::label(step);
}

bool mapGeneratorStepHasCopyParameters(MapGeneratorSteps step) noexcept {
    return MapGeneratorStepsUtil::hasCopyParameters(step);
}

void copyMapGeneratorStepParameters(MapGeneratorSteps step,
                                    const logic::map::MapParameters& newParameters,
                                    logic::map::MapParameters& actualParameters) {
    MapGeneratorStepsUtil::copyParameters(step, newParameters, actualParameters);
}

std::ostream& operator<<(std::ostream& os, MapGeneratorSteps step) {
    return os << MapGeneratorStepsUtil::name(step);
}

void to_json(nlohmann::json& j, MapGeneratorSteps step) {
    j = MapGeneratorStepsUtil::toJson(step);
}

void from_json(const nlohmann::json& j, MapGeneratorSteps& step) {
    step = MapGeneratorStepsUtil::fromJson(j);
}

} // namespace unciv::ui::screens::mapeditorscreen
