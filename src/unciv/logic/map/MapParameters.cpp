#include "unciv/logic/map/MapParameters.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"

#include <iomanip>
#include <locale>
#include <memory>
#include <mutex>
#include <ostream>
#include <sstream>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& mapParamsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapParameters::RuntimeHooks& mapParamsHooksSlot() {
    static MapParameters::RuntimeHooks hooks;
    return hooks;
}

MapParameters::RuntimeHooks currentMapParamsHooks() {
    std::lock_guard<std::mutex> lock(mapParamsHooksMutex());
    return mapParamsHooksSlot();
}

std::string readStringField(const nlohmann::json& j, const char* key, const std::string& fallback) {
    if (!j.contains(key) || j.at(key).is_null()) return fallback;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_string()) return unwrapped.get<std::string>();
    return fallback;
}

bool readBoolField(const nlohmann::json& j, const char* key, bool fallback) {
    if (!j.contains(key) || j.at(key).is_null()) return fallback;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_boolean()) return unwrapped.get<bool>();
    if (unwrapped.is_string()) {
        const std::string trimmed = gdx::str::trim(unwrapped.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(trimmed, "true")) return true;
        if (gdx::str::equalsIgnoreCase(trimmed, "false")) return false;
    }
    if (unwrapped.is_number()) return unwrapped.get<double>() != 0.0;
    return fallback;
}

int readIntField(const nlohmann::json& j, const char* key, int fallback) {
    if (!j.contains(key) || j.at(key).is_null()) return fallback;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_number_integer()) return unwrapped.get<int>();
    if (unwrapped.is_number_float()) return static_cast<int>(unwrapped.get<double>());
    if (unwrapped.is_string()) {
        const std::string& s = unwrapped.get_ref<const std::string&>();
        if (auto iv = gdx::str::toIntOrNull(s)) return *iv;
        if (auto dv = gdx::str::toDoubleOrNull(s)) return static_cast<int>(*dv);
    }
    return fallback;
}

std::int64_t readInt64Field(const nlohmann::json& j, const char* key, std::int64_t fallback) {
    if (!j.contains(key) || j.at(key).is_null()) return fallback;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_number_integer()) return unwrapped.get<std::int64_t>();
    if (unwrapped.is_number_float()) return static_cast<std::int64_t>(unwrapped.get<double>());
    if (unwrapped.is_string()) {
        const std::string& s = unwrapped.get_ref<const std::string&>();
        if (auto lv = gdx::str::toLongOrNull(s)) return *lv;
        if (auto dv = gdx::str::toDoubleOrNull(s)) return static_cast<std::int64_t>(*dv);
    }
    return fallback;
}

float readFloatField(const nlohmann::json& j, const char* key, float fallback) {
    if (!j.contains(key) || j.at(key).is_null()) return fallback;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j.at(key));
    if (unwrapped.is_number()) return static_cast<float>(unwrapped.get<double>());
    if (unwrapped.is_string()) {
        if (auto fv = gdx::str::toFloatOrNull(unwrapped.get_ref<const std::string&>())) {
            return *fv;
        }
    }
    return fallback;
}

void readStringSetField(const nlohmann::json& j, const char* key, gdx::OrderedSet<std::string>& out) {
    if (!j.contains(key) || j.at(key).is_null()) return;
    const nlohmann::json* arr = &unciv::json::detail::unwrapGdxValue(j.at(key));
    if (arr->is_object() && arr->contains("items") && arr->at("items").is_array()) {
        arr = &arr->at("items");
    }
    if (!arr->is_array()) return;
    out.clear();
    for (const auto& elem : *arr) {
        const nlohmann::json& elemVal = unciv::json::detail::unwrapGdxValue(elem);
        if (elemVal.is_string()) {
            out.insert(elemVal.get<std::string>());
        }
    }
}

} // namespace

// --- MapShape ---

const std::vector<std::string>& MapShape::allValues() {
    static const std::vector<std::string> kValues = {
        rectangular,
        hexagonal,
        flatEarth
    };
    return kValues;
}

// --- MapType ---

const std::vector<std::string>& MapType::allValues() {
    static const std::vector<std::string> kValues = {
        pangaea,
        smallContinents,
        perlin,
        fractal,
        continentAndIslands,
        archipelago,
        twoContinents,
        threeContinents,
        innerSea,
        lakes,
        fourCorners,
        spiral,
        boreal
    };
    return kValues;
}

// --- MapParameters ---

void MapParameters::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapParamsHooksMutex());
    mapParamsHooksSlot() = std::move(hooks);
}

MapParameters::RuntimeHooks MapParameters::getRuntimeHooks() {
    return currentMapParamsHooks();
}

void MapParameters::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapParamsHooksMutex());
    mapParamsHooksSlot() = RuntimeHooks{};
}

void MapParameters::registerIntegrationHooks() {
    models::metadata::GameSetupInfo::MapParametersHooks setupHooks;
    setupHooks.createDefault = []() {
        return std::make_shared<MapParameters>();
    };
    setupHooks.clone = [](const MapParameters& params) {
        return std::make_shared<MapParameters>(params.clone());
    };
    setupHooks.reseed = [](MapParameters& params) {
        params.reseed();
    };
    setupHooks.configureInitialDefaults = [](MapParameters& params,
                                             const std::string& shapeVal,
                                             bool worldWrapVal) {
        params.shape = shapeVal;
        params.worldWrap = worldWrapVal;
    };
    setupHooks.toJson = [](const MapParameters& params) {
        return params.toJson();
    };
    setupHooks.fromJson = [](const nlohmann::json& j) {
        return std::make_shared<MapParameters>(MapParameters::fromJson(j));
    };
    models::metadata::GameSetupInfo::setMapParametersHooks(std::move(setupHooks));

    auto cacheHooks = models::ruleset::RulesetCache::getRuntimeHooks();
    cacheHooks.getMapParametersModsAndBaseRuleset = [](const MapParameters& params) {
        return std::make_pair(params.mods, params.baseRuleset);
    };
    models::ruleset::RulesetCache::setRuntimeHooks(std::move(cacheHooks));

    auto mapParamsHooks = MapParameters::getRuntimeHooks();
    if (!mapParamsHooks.safeValueOfMapResourceSetting) {
        mapParamsHooks.safeValueOfMapResourceSetting =
            [](std::string_view label) -> mapgenerator::MapResourceSetting {
            return mapgenerator::MapResourceSettingUtil::safeValueOf(label);
        };
    }
    MapParameters::setRuntimeHooks(std::move(mapParamsHooks));
}

MapParameters::MapParameters()
    : baseRuleset(models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK)),
      seed(gdx::currentTimeMillis()) {}

MapParameters MapParameters::clone() const {
    MapParameters toReturn;
    toReturn.name = name;
    toReturn.type = type;
    toReturn.shape = shape;
    toReturn.mapSize = mapSize.clone();
    toReturn.mapResources = mapResources;
    toReturn.noRuins = noRuins;
    toReturn.noNaturalWonders = noNaturalWonders;
    toReturn.worldWrap = worldWrap;
    toReturn.strategicBalance = strategicBalance;
    toReturn.legendaryStart = legendaryStart;
    toReturn.mods = mods;
    toReturn.baseRuleset = baseRuleset;
    toReturn.seed = seed;
    toReturn.tilesPerBiomeArea = tilesPerBiomeArea;
    toReturn.maxCoastExtension = maxCoastExtension;
    toReturn.elevationExponent = elevationExponent;
    toReturn.temperatureintensity = temperatureintensity;
    toReturn.temperatureShift = temperatureShift;
    toReturn.vegetationRichness = vegetationRichness;
    toReturn.rareFeaturesRichness = rareFeaturesRichness;
    toReturn.resourceRichness = resourceRichness;
    toReturn.waterThreshold = waterThreshold;
    toReturn.mirroring = mirroring;
    toReturn.createdWithVersion = createdWithVersion;
    return toReturn;
}

void MapParameters::reseed() {
    seed = gdx::currentTimeMillis();
}

void MapParameters::resetAdvancedSettings() {
    reseed();
    tilesPerBiomeArea = 6;
    maxCoastExtension = 3;
    elevationExponent = 0.7f;
    temperatureintensity = 0.6f;
    temperatureShift = 0.0f;
    vegetationRichness = 0.4f;
    rareFeaturesRichness = 0.05f;
    resourceRichness = 0.1f;
    waterThreshold = 0.0f;
}

mapgenerator::MapResourceSetting MapParameters::getMapResources() const {
    const RuntimeHooks hooks = currentMapParamsHooks();
    if (hooks.safeValueOfMapResourceSetting) {
        return hooks.safeValueOfMapResourceSetting(mapResources);
    }
    return mapgenerator::MapResourceSettingUtil::safeValueOf(mapResources);
}

bool MapParameters::getStrategicBalance() const {
    return strategicBalance || mapResources == kStrategicBalanceLabel;
}

bool MapParameters::getLegendaryStart() const {
    return legendaryStart || mapResources == kLegendaryStartLabel;
}

int MapParameters::getArea() const {
    if (shape == MapShape::hexagonal || shape == MapShape::flatEarth) {
        return HexMath::getNumberOfTilesInHexagon(mapSize.radius);
    }
    if (worldWrap && mapSize.width % 2 != 0) {
        return (mapSize.width - 1) * mapSize.height;
    }
    return mapSize.width * mapSize.height;
}

int MapParameters::numberOfTiles() const {
    if (shape == MapShape::hexagonal || shape == MapShape::flatEarth) {
        return 1 + 3 * mapSize.radius * (mapSize.radius - 1);
    }
    return mapSize.width * mapSize.height;
}

std::string MapParameters::displayMapDimensions() const {
    std::string dims;
    if (shape == MapShape::hexagonal || shape == MapShape::flatEarth) {
        dims = "R" + std::to_string(mapSize.radius);
    } else {
        dims = std::to_string(mapSize.width) + "x" + std::to_string(mapSize.height);
    }
    if (worldWrap) {
        dims.push_back('w');
    }
    return dims;
}

std::string MapParameters::niceToString(float value, int maxPrecision) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(maxPrecision) << value;
    std::string out = oss.str();
    while (!out.empty() && out.back() == '0') {
        out.pop_back();
    }
    while (!out.empty() && out.back() == '.') {
        out.pop_back();
    }
    return out;
}

std::string MapParameters::toString() const {
    std::string out;
    if (!name.empty()) {
        out += "\"" + name + "\" ";
    }
    out.push_back('(');
    if (mapSize.name != MapSize::custom) {
        out += "{" + mapSize.name + "} ";
    }
    if (worldWrap) {
        out += "{World Wrap} ";
    }
    out += "{" + shape + "}";
    out += " " + displayMapDimensions() + ")";
    if (mapResources != kDefaultMapResourcesLabel) {
        out += " {Resource Setting}: {" + mapResources + "}";
    }
    if (strategicBalance) {
        out += " {Strategic Balance}";
    }
    if (legendaryStart) {
        out += " {Legendary Start}";
    }
    if (name.empty()) {
        return out;
    }
    out.push_back('\n');
    if (type != MapGeneratedMainType::custom && type != MapType::empty) {
        out += "{Map Generation Type}: {" + type + "}, ";
    }
    out += "{RNG Seed} " + std::to_string(seed);
    out += ", {Map Elevation}=" + niceToString(elevationExponent, 2);
    out += ", {Temperature intensity}=" + niceToString(temperatureintensity, 2);
    out += ", {Resource richness}=" + niceToString(resourceRichness, 3);
    out += ", {Vegetation richness}=" + niceToString(vegetationRichness, 2);
    out += ", {Rare features richness}=" + niceToString(rareFeaturesRichness, 3);
    out += ", {Max Coast extension}=" + std::to_string(maxCoastExtension);
    out += ", {Biome size}=" + std::to_string(tilesPerBiomeArea);
    out += ", {Water level}=" + niceToString(waterThreshold, 2);
    return out;
}

bool MapParameters::operator==(const MapParameters& other) const {
    return name == other.name &&
           type == other.type &&
           shape == other.shape &&
           mapSize == other.mapSize &&
           mapResources == other.mapResources &&
           mirroring == other.mirroring &&
           noRuins == other.noRuins &&
           noNaturalWonders == other.noNaturalWonders &&
           worldWrap == other.worldWrap &&
           strategicBalance == other.strategicBalance &&
           legendaryStart == other.legendaryStart &&
           mods == other.mods &&
           baseRuleset == other.baseRuleset &&
           createdWithVersion == other.createdWithVersion &&
           seed == other.seed &&
           tilesPerBiomeArea == other.tilesPerBiomeArea &&
           maxCoastExtension == other.maxCoastExtension &&
           elevationExponent == other.elevationExponent &&
           temperatureintensity == other.temperatureintensity &&
           vegetationRichness == other.vegetationRichness &&
           rareFeaturesRichness == other.rareFeaturesRichness &&
           resourceRichness == other.resourceRichness &&
           waterThreshold == other.waterThreshold &&
           temperatureShift == other.temperatureShift;
}

nlohmann::json MapParameters::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["name"] = name;
    obj["type"] = type;
    obj["shape"] = shape;
    obj["mapSize"] = mapSize.toJson();
    obj["mapResources"] = mapResources;
    obj["mirroring"] = mirroring;
    obj["noRuins"] = noRuins;
    obj["noNaturalWonders"] = noNaturalWonders;
    obj["worldWrap"] = worldWrap;
    obj["strategicBalance"] = strategicBalance;
    obj["legendaryStart"] = legendaryStart;

    nlohmann::json modsArr = nlohmann::json::array();
    for (const auto& mod : mods) {
        modsArr.push_back(mod);
    }
    obj["mods"] = std::move(modsArr);

    obj["baseRuleset"] = baseRuleset;
    obj["createdWithVersion"] = createdWithVersion;
    obj["seed"] = seed;
    obj["tilesPerBiomeArea"] = tilesPerBiomeArea;
    obj["maxCoastExtension"] = maxCoastExtension;
    obj["elevationExponent"] = elevationExponent;
    obj["temperatureintensity"] = temperatureintensity;
    obj["vegetationRichness"] = vegetationRichness;
    obj["rareFeaturesRichness"] = rareFeaturesRichness;
    obj["resourceRichness"] = resourceRichness;
    obj["waterThreshold"] = waterThreshold;
    obj["temperatureShift"] = temperatureShift;
    return obj;
}

MapParameters MapParameters::fromJson(const nlohmann::json& j) {
    MapParameters params;
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_object()) {
        return params;
    }

    params.name = readStringField(unwrapped, "name", params.name);
    params.type = readStringField(unwrapped, "type", params.type);
    params.shape = readStringField(unwrapped, "shape", params.shape);
    if (unwrapped.contains("mapSize") && !unwrapped.at("mapSize").is_null()) {
        params.mapSize = MapSize::fromJson(unwrapped.at("mapSize"));
    }
    params.mapResources = readStringField(unwrapped, "mapResources", params.mapResources);
    params.mirroring = readStringField(unwrapped, "mirroring", params.mirroring);
    params.noRuins = readBoolField(unwrapped, "noRuins", params.noRuins);
    params.noNaturalWonders = readBoolField(unwrapped, "noNaturalWonders", params.noNaturalWonders);
    params.worldWrap = readBoolField(unwrapped, "worldWrap", params.worldWrap);
    params.strategicBalance = readBoolField(unwrapped, "strategicBalance", params.strategicBalance);
    params.legendaryStart = readBoolField(unwrapped, "legendaryStart", params.legendaryStart);
    readStringSetField(unwrapped, "mods", params.mods);
    params.baseRuleset = readStringField(unwrapped, "baseRuleset", params.baseRuleset);
    params.createdWithVersion =
        readStringField(unwrapped, "createdWithVersion", params.createdWithVersion);
    params.seed = readInt64Field(unwrapped, "seed", params.seed);
    params.tilesPerBiomeArea = readIntField(unwrapped, "tilesPerBiomeArea", params.tilesPerBiomeArea);
    params.maxCoastExtension = readIntField(unwrapped, "maxCoastExtension", params.maxCoastExtension);
    params.elevationExponent =
        readFloatField(unwrapped, "elevationExponent", params.elevationExponent);
    params.temperatureintensity =
        readFloatField(unwrapped, "temperatureintensity", params.temperatureintensity);
    params.vegetationRichness =
        readFloatField(unwrapped, "vegetationRichness", params.vegetationRichness);
    params.rareFeaturesRichness =
        readFloatField(unwrapped, "rareFeaturesRichness", params.rareFeaturesRichness);
    params.resourceRichness =
        readFloatField(unwrapped, "resourceRichness", params.resourceRichness);
    params.waterThreshold = readFloatField(unwrapped, "waterThreshold", params.waterThreshold);
    params.temperatureShift =
        readFloatField(unwrapped, "temperatureShift", params.temperatureShift);
    return params;
}

std::ostream& operator<<(std::ostream& os, const MapParameters& params) {
    return os << params.toString();
}

void to_json(nlohmann::json& j, const MapParameters& params) {
    j = params.toJson();
}

void from_json(const nlohmann::json& j, MapParameters& params) {
    params = MapParameters::fromJson(j);
}

} // namespace unciv::logic::map
