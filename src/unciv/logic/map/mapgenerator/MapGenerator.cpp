#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"

#include "unciv/logic/map/mapgenerator/MapLandmassGenerator.hpp"
#include "unciv/logic/map/mapgenerator/NaturalWonderGenerator.hpp"
#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MinorCivPlacer.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/LuxuryResourcePlacementLogic.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/MapRegionResources.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/StrategicBonusResourcePlacementLogic.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/logic/map/tile/TileNormalizer.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::mapgenerator {

namespace {

constexpr const char* kDefaultCreatedWithVersion = "5.0.10 (Build 1295)";
constexpr double kEulerE = 2.718281828459045;

constexpr const char* kConstOcean = "Ocean";
constexpr const char* kConstSnow = "Snow";
constexpr const char* kConstTundra = "Tundra";
constexpr const char* kConstPlains = "Plains";
constexpr const char* kConstGrassland = "Grassland";
constexpr const char* kConstDesert = "Desert";
constexpr const char* kConstForest = "Forest";
constexpr const char* kConstJungle = "Jungle";

struct StepMetadata {
    MapGeneratorSteps step;
    std::string name;
    std::string label;
};

const std::array<StepMetadata, MAP_GENERATOR_STEPS_COUNT>& stepMetadataTable() {
    static const std::array<StepMetadata, MAP_GENERATOR_STEPS_COUNT> kTable = {{
        {MapGeneratorSteps::None, "None", ""},
        {MapGeneratorSteps::All, "All", "All"},
        {MapGeneratorSteps::Landmass, "Landmass", "Generate landmass"},
        {MapGeneratorSteps::HumidityAndTemperature,
         "HumidityAndTemperature",
         "Humidity and temperature"},
        {MapGeneratorSteps::Elevation, "Elevation", "Raise mountains and hills"},
        {MapGeneratorSteps::LakesAndCoast, "LakesAndCoast", "Lakes and coastline"},
        {MapGeneratorSteps::Vegetation, "Vegetation", "Sprout vegetation"},
        {MapGeneratorSteps::RareFeatures, "RareFeatures", "Spawn rare features"},
        {MapGeneratorSteps::Ice, "Ice", "Distribute ice"},
        {MapGeneratorSteps::Continents, "Continents", "Assign continent IDs"},
        {MapGeneratorSteps::NaturalWonders, "NaturalWonders", "Place Natural Wonders"},
        {MapGeneratorSteps::Rivers, "Rivers", "Let the rivers flow"},
        {MapGeneratorSteps::Resources, "Resources", "Spread Resources"},
        {MapGeneratorSteps::AncientRuins, "AncientRuins", "Create ancient ruins"}
    }};
    return kTable;
}

std::size_t stepIndex(MapGeneratorSteps step) {
    const int raw = static_cast<int>(step);
    if (raw < 0 || raw >= static_cast<int>(MAP_GENERATOR_STEPS_COUNT)) {
        throw std::invalid_argument("Invalid MapGeneratorSteps enum value");
    }
    return static_cast<std::size_t>(raw);
}

std::mutex& mapGeneratorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapGenerator::RuntimeHooks& mapGeneratorHooksSlot() {
    static MapGenerator::RuntimeHooks hooks;
    return hooks;
}

MapGenerator::RuntimeHooks currentMapGeneratorHooks() {
    std::lock_guard<std::mutex> lock(mapGeneratorHooksMutex());
    return mapGeneratorHooksSlot();
}

void ensureMapGeneratorHooksRegistered() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { MapGenerator::registerRuntimeHooks(); });
}

std::string resolveCreatedWithVersion() {
    const auto hooks = currentMapGeneratorHooks();
    if (hooks.getCreatedWithVersion) {
        return hooks.getCreatedWithVersion();
    }
    return kDefaultCreatedWithVersion;
}

std::vector<civilization::Civilization*> resolveGameInfoCivilizations(const GameInfo& gameInfo) {
    const auto hooks = currentMapGeneratorHooks();
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(&gameInfo);
    }
    return {};
}

std::string resolveCivName(const civilization::Civilization& civ) {
    const auto hooks = currentMapGeneratorHooks();
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    const auto mapRegionHooks = mapregions::MapRegions::getRuntimeHooks();
    if (mapRegionHooks.getCivName) {
        return mapRegionHooks.getCivName(civ);
    }
    const auto minorHooks = mapregions::MinorCivPlacer::getRuntimeHooks();
    if (minorHooks.getCivName) {
        return minorHooks.getCivName(civ);
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    if (mapRegionHooks.getCivId) {
        return mapRegionHooks.getCivId(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto tileMapHooks = TileMap::getRuntimeHooks();
    if (tileMapHooks.getCivId) {
        return tileMapHooks.getCivId(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    throw std::runtime_error(
        "MapGenerator requires RuntimeHooks::getCivName (or MapRegions/MinorCivPlacer/Tile hook) to be registered");
}

bool resolveIsMajorCiv(const civilization::Civilization& civ,
                       const models::ruleset::Ruleset& ruleset) {
    const auto hooks = currentMapGeneratorHooks();
    if (hooks.isMajorCiv) {
        return hooks.isMajorCiv(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    const std::string civName = resolveCivName(civ);
    const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(civName);
    return nation != nullptr && nation->isMajorCiv();
}

bool resolveIsCityState(const civilization::Civilization& civ,
                        const models::ruleset::Ruleset& ruleset) {
    const auto hooks = currentMapGeneratorHooks();
    if (hooks.isCityState) {
        return hooks.isCityState(civ);
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    const std::string civName = resolveCivName(civ);
    const models::ruleset::nation::Nation* nation = ruleset.nations.getPtr(civName);
    return nation != nullptr && nation->isCityState();
}

// Mirrors kotlin.math.sign(Double): returns -1.0, 0.0 (preserving sign), +1.0, or NaN.
double kotlinSign(double value) noexcept {
    if (std::isnan(value) || value == 0.0) {
        return value;
    }
    return value > 0.0 ? 1.0 : -1.0;
}

// Mirrors Kotlin Double.roundToInt() (throws on NaN, saturates at INT_MIN/INT_MAX).
int kotlinRoundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr double kMaxInt = static_cast<double>(std::numeric_limits<int>::max());
    constexpr double kMinInt = static_cast<double>(std::numeric_limits<int>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<int>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5));
}

// Mirrors Kotlin Float.roundToInt() (throws on NaN, saturates at INT_MIN/INT_MAX).
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr float kMaxInt = static_cast<float>(std::numeric_limits<int>::max());
    constexpr float kMinInt = static_cast<float>(std::numeric_limits<int>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<int>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

void convertSingleTileTerrain(const models::ruleset::Ruleset& ruleset, tile::Tile& tile) {
    models::ruleset::unique::GameContext::Params ctxParams{};
    ctxParams.tile = &tile;
    const models::ruleset::unique::GameContext tileContext(ctxParams);

    const auto conversionUniques = tile.getBaseTerrain().getMatchingUniques(
        models::ruleset::unique::UniqueType::ChangesTerrain, tileContext);
    const models::ruleset::unique::Unique* conversionUnique = nullptr;
    for (const models::ruleset::unique::Unique* unique : conversionUniques) {
        if (unique != nullptr && unique->params.size() >= 2 &&
            tile.isAdjacentTo(unique->params[1])) {
            conversionUnique = unique;
            break;
        }
    }
    if (conversionUnique == nullptr) {
        return;
    }

    const models::ruleset::tile::Terrain* terrain =
        ruleset.terrains.getPtr(conversionUnique->params[0]);
    if (terrain == nullptr) {
        return;
    }

    if (terrain->type != models::ruleset::tile::TerrainType::TerrainFeature) {
        tile.baseTerrain = terrain->name;
    } else if (tile.lastTerrain == nullptr ||
               !gdx::contains(terrain->occursOn, tile.lastTerrain->name)) {
        return;
    } else {
        tile.addTerrainFeature(terrain->name);
    }
    tile.setTerrainTransients();
}

} // namespace

// --- MapGeneratorStepsUtil ---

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

const std::string& MapGeneratorStepsUtil::name(MapGeneratorSteps step) {
    return stepMetadataTable()[stepIndex(step)].name;
}

const std::string& MapGeneratorStepsUtil::label(MapGeneratorSteps step) {
    return stepMetadataTable()[stepIndex(step)].label;
}

int MapGeneratorStepsUtil::ordinal(MapGeneratorSteps step) {
    return static_cast<int>(stepIndex(step));
}

MapGeneratorSteps MapGeneratorStepsUtil::valueOf(std::string_view stepName) {
    if (const auto parsed = safeValueOf(stepName)) {
        return *parsed;
    }
    throw std::invalid_argument("No enum constant MapGeneratorSteps." + std::string(stepName));
}

std::optional<MapGeneratorSteps> MapGeneratorStepsUtil::safeValueOf(std::string_view stepName) {
    for (const auto& entry : stepMetadataTable()) {
        if (entry.name == stepName) {
            return entry.step;
        }
    }
    return std::nullopt;
}

bool MapGeneratorStepsUtil::isValid(std::string_view stepName) {
    return safeValueOf(stepName).has_value();
}

const gdx::OrderedSet<std::string>& MapGeneratorStepsUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& entry : stepMetadataTable()) {
            set.insert(entry.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json MapGeneratorStepsUtil::toJson(MapGeneratorSteps step) {
    return nlohmann::json(name(step));
}

MapGeneratorSteps MapGeneratorStepsUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected string for MapGeneratorSteps JSON");
    }
    return valueOf(j.get<std::string>());
}

const std::string& mapGeneratorStepName(MapGeneratorSteps step) {
    return MapGeneratorStepsUtil::name(step);
}

const std::string& mapGeneratorStepLabel(MapGeneratorSteps step) {
    return MapGeneratorStepsUtil::label(step);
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

// --- MapGenerator::Helpers ---

void MapGenerator::Helpers::convertTerrains(const models::ruleset::Ruleset& ruleset,
                                            const std::vector<tile::Tile*>& tiles) {
    for (tile::Tile* tile : tiles) {
        if (tile != nullptr) {
            convertSingleTileTerrain(ruleset, *tile);
        }
    }
}

void MapGenerator::Helpers::convertTerrains(const models::ruleset::Ruleset& ruleset,
                                            const std::vector<std::shared_ptr<tile::Tile>>& tiles) {
    for (const std::shared_ptr<tile::Tile>& tilePtr : tiles) {
        if (tilePtr != nullptr) {
            convertSingleTileTerrain(ruleset, *tilePtr);
        }
    }
}

void MapGenerator::Helpers::convertTerrains(const models::ruleset::Ruleset& ruleset,
                                            const std::unordered_set<tile::Tile*>& tiles) {
    for (tile::Tile* tile : tiles) {
        if (tile != nullptr) {
            convertSingleTileTerrain(ruleset, *tile);
        }
    }
}

// --- MapGenerator lifecycle & hooks ---

MapGenerator::MapGenerator(const models::ruleset::Ruleset& rulesetRef,
                           const utils::CoroutineScope* coroutineScope)
    : ruleset(rulesetRef),
      coroutineScope_(coroutineScope != nullptr
                          ? std::optional<utils::CoroutineScope>(*coroutineScope)
                          : std::nullopt) {
    ensureMapGeneratorHooksRegistered();
    initializeTerrainPickers();
}

MapGenerator::MapGenerator(const models::ruleset::Ruleset& rulesetRef,
                           utils::CoroutineScope coroutineScope)
    : ruleset(rulesetRef), coroutineScope_(std::move(coroutineScope)) {
    ensureMapGeneratorHooksRegistered();
    initializeTerrainPickers();
}

void MapGenerator::initializeTerrainPickers() {
    terrainConditions_.clear();
    for (const auto& [terrainName, terrain] : ruleset.terrains) {
        (void)terrainName;
        if (terrain.hasUnique(models::ruleset::unique::UniqueType::NoNaturalGeneration)) {
            continue;
        }
        std::vector<TerrainOccursRange> conditions =
            TerrainOccursRange::getGenerationConditions(terrain);
        for (auto& cond : conditions) {
            terrainConditions_.push_back(std::move(cond));
        }
    }

    std::stable_sort(
        terrainConditions_.begin(),
        terrainConditions_.end(),
        [](const TerrainOccursRange& a, const TerrainOccursRange& b) {
            return static_cast<int>(a.isConstrained) < static_cast<int>(b.isConstrained);
        });

    baseTerrainPicker_.clear();
    terrainFeaturePicker_.clear();
    for (const TerrainOccursRange& cond : terrainConditions_) {
        if (cond.terrain == nullptr) {
            continue;
        }
        if (cond.terrain->type == models::ruleset::tile::TerrainType::Land ||
            cond.terrain->type == models::ruleset::tile::TerrainType::Water) {
            baseTerrainPicker_.push_back(cond);
        } else if (cond.terrain->type == models::ruleset::tile::TerrainType::TerrainFeature) {
            terrainFeaturePicker_.push_back(cond);
        }
    }
}

void MapGenerator::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mapGeneratorHooksMutex());
    mapGeneratorHooksSlot() = std::move(hooks);
}

MapGenerator::RuntimeHooks MapGenerator::getRuntimeHooks() {
    return currentMapGeneratorHooks();
}

void MapGenerator::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mapGeneratorHooksMutex());
    mapGeneratorHooksSlot() = RuntimeHooks{};
}

void MapGenerator::registerRuntimeHooks() {
    tile::Tile::registerRuntimeHooks();
    TileMap::registerRuntimeHooks();
    MapLandmassGenerator::registerRuntimeHooks();
    MapElevationGenerator::registerRuntimeHooks();
    RiverGenerator::registerRuntimeHooks();
    NaturalWonderGenerator::registerRuntimeHooks();
    mapregions::MapRegions::registerRuntimeHooks();
    resourceplacement::MapRegionResources::registerRuntimeHooks();
    resourceplacement::LuxuryResourcePlacementLogic::registerRuntimeHooks();
    resourceplacement::StrategicBonusResourcePlacementLogic::registerRuntimeHooks();

    auto tileHooks = tile::Tile::getRuntimeHooks();
    if (!tileHooks.convertTerrains) {
        tileHooks.convertTerrains = [](const models::ruleset::Ruleset& rulesetArg,
                                       const std::vector<tile::Tile*>& affectedTiles) {
            MapGenerator::Helpers::convertTerrains(rulesetArg, affectedTiles);
        };
        tile::Tile::setRuntimeHooks(std::move(tileHooks));
    }
}

double MapGenerator::getTileRadius(const tile::Tile& tile, const TileMap& tileMap) {
    // Numbers between 0.0-1.0
    const double latitudeRatio =
        static_cast<double>(std::abs(tile.latitude())) /
        static_cast<double>(tileMap.maxLatitude());
    const double longitudeRatio =
        static_cast<double>(std::abs(tile.longitude())) /
        static_cast<double>(tileMap.maxLongitude());
    return std::sqrt(std::pow(latitudeRatio, 2.0) + std::pow(longitudeRatio, 2.0));
}

// --- Core map generation entry points ---

TileMap MapGenerator::generateMap(const MapParameters& mapParameters,
                                  const models::metadata::GameParameters& gameParameters,
                                  GameInfo* gameInfo) {
    MapParameters mutableCopy = mapParameters;
    return generateMap(mutableCopy, gameParameters, gameInfo);
}

TileMap MapGenerator::generateMap(MapParameters& mapParameters,
                                  const models::metadata::GameParameters& gameParameters,
                                  GameInfo* gameInfo) {
    const MapSize mapSize = (mapParameters.mapSize.name != MapSize::autoSize)
                                ? mapParameters.mapSize
                                : resolveAutoMapSize(mapParameters, gameParameters, gameInfo);
    const std::string mapType = mapParameters.type;

    if (mapParameters.seed == 0) {
        mapParameters.seed = gdx::currentTimeMillis();
    }

    randomness_.seedRNG(mapParameters.seed);

    TileMap map =
        (mapParameters.shape == MapShape::rectangular)
            ? TileMap(mapSize.width, mapSize.height, ruleset, mapParameters.worldWrap)
            : TileMap(mapSize.radius, ruleset, mapParameters.worldWrap);

    mapParameters.createdWithVersion = resolveCreatedWithVersion();
    map.mapParameters = mapParameters;

    if (mapType == MapType::empty) {
        for (const auto& tilePtr : map.values()) {
            tilePtr->baseTerrain = kConstOcean;
            tilePtr->setTerrainTransients();
        }
        return map;
    }

    if (consoleTimings) {
        utils::debug("\nMapGenerator run with parameters %s", mapParameters.toString());
    }

    runAndMeasure("MapLandmassGenerator", [&]() {
        MapLandmassGenerator(map, ruleset, randomness_).generateLand();
    });
    runAndMeasure("applyHumidityAndTemperature", [&]() { applyHumidityAndTemperature(map); });
    runAndMeasure("raiseMountainsAndHills", [&]() {
        MapElevationGenerator(map, ruleset, terrainConditions_, randomness_).raiseMountainsAndHills();
    });
    runAndMeasure("spawnLakesAndCoasts", [&]() { spawnLakesAndCoasts(map); });
    runAndMeasure("spawnVegetation", [&]() { spawnVegetation(map); });
    runAndMeasure("spawnRareFeatures", [&]() { spawnRareFeatures(map); });
    runAndMeasure("spawnIce", [&]() { spawnIce(map); });
    runAndMeasure("assignContinents", [&]() {
        map.assignContinents(TileMap::AssignContinentsMode::Assign);
    });
    runAndMeasure("RiverGenerator", [&]() {
        RiverGenerator(map, randomness_, ruleset).spawnRivers();
    });
    convertTerrains(map.values());

    // Region based map generation - not used when generating maps in map editor
    std::vector<civilization::Civilization*> civilizations;
    if (gameInfo != nullptr) {
        civilizations = resolveGameInfoCivilizations(*gameInfo);
    }
    const bool isMapEditor = civilizations.empty();

    if (!isMapEditor) {
        map.gameInfo = gameInfo;
        mapregions::MapRegions regions(ruleset);
        runAndMeasure("generateRegions", [&]() {
            int majorCivCount = 0;
            for (civilization::Civilization* civ : civilizations) {
                if (civ != nullptr && ruleset.nations.at(resolveCivName(*civ)).isMajorCiv()) {
                    ++majorCivCount;
                }
            }
            regions.generateRegions(map, majorCivCount);
        });
        runAndMeasure("assignRegions", [&]() {
            std::vector<civilization::Civilization*> majorCivs;
            for (civilization::Civilization* civ : civilizations) {
                if (civ != nullptr && ruleset.nations.at(resolveCivName(*civ)).isMajorCiv()) {
                    majorCivs.push_back(civ);
                }
            }
            regions.assignRegions(map, majorCivs, gameParameters);
        });
        // Natural wonders need to go before most resources since there is a minimum distance
        runAndMeasure("NaturalWonderGenerator", [&]() {
            NaturalWonderGenerator(ruleset, randomness_).spawnNaturalWonders(map);
        });
        runAndMeasure("placeResourcesAndMinorCivs", [&]() {
            std::vector<civilization::Civilization*> cityStates;
            for (civilization::Civilization* civ : civilizations) {
                if (civ != nullptr && ruleset.nations.at(resolveCivName(*civ)).isCityState()) {
                    cityStates.push_back(civ);
                }
            }
            regions.placeResourcesAndMinorCivs(map, cityStates);
        });
    } else {
        runAndMeasure("NaturalWonderGenerator", [&]() {
            NaturalWonderGenerator(ruleset, randomness_).spawnNaturalWonders(map);
        });
        // Fallback spread resources function - used when generating maps in map editor
        runAndMeasure("spreadResources", [&]() { spreadResources(map); });
    }

    runAndMeasure("spreadAncientRuins", [&]() { spreadAncientRuins(map); });

    if (isMapEditor) {
        mirror(map);
    }

    // Map generation may generate incompatible terrain/feature combinations
    for (const auto& tilePtr : map.values()) {
        tile::TileNormalizer::normalizeToRuleset(*tilePtr, ruleset);
    }

    return map;
}

MapSize MapGenerator::resolveAutoMapSize(MapParameters& mapParameters,
                                         const models::metadata::GameParameters& gameParameters,
                                         GameInfo* gameInfo) const {
    (void)gameParameters;
    if (gameInfo == nullptr) {
        return mapParameters.mapSize;
    }

    const std::vector<civilization::Civilization*> civs = resolveGameInfoCivilizations(*gameInfo);
    int numberOfMajorCivs = 0;
    int numberOfMinorCivs = 0;
    for (const civilization::Civilization* civ : civs) {
        if (civ == nullptr) {
            continue;
        }
        if (resolveIsMajorCiv(*civ, ruleset)) {
            ++numberOfMajorCivs;
        }
        if (resolveIsCityState(*civ, ruleset)) {
            ++numberOfMinorCivs;
        }
    }

    // Tries to make the average distance between a civ and its closest neighbor close to 13 tiles
    const int majorCivContribution = 384 * numberOfMajorCivs - 134;
    const int targetNumberOfTiles = majorCivContribution + numberOfMinorCivs * 60;

    // Calculates map size from tile number, reversing area formulas
    constexpr double aspectRatio = 1.55; // Around the default aspect ratios
    mapParameters.mapSize.radius = kotlinRoundToInt(
        std::sqrt((1.0 / 3.0) * static_cast<double>(targetNumberOfTiles) - (1.0 / 12.0)) + 0.5);
    mapParameters.mapSize.height =
        kotlinRoundToInt(std::sqrt(static_cast<double>(targetNumberOfTiles) / aspectRatio));
    mapParameters.mapSize.width = kotlinRoundToInt(
        std::sqrt(static_cast<double>(targetNumberOfTiles) / aspectRatio) * aspectRatio);

    return mapParameters.mapSize;
}

HexCoord MapGenerator::flipTopBottom(const HexCoord& vector) noexcept {
    return HexCoord::of(-vector.y, -vector.x);
}

HexCoord MapGenerator::flipLeftRight(const HexCoord& vector) noexcept {
    return HexCoord::of(vector.y, vector.x);
}

void MapGenerator::mirror(TileMap& map) {
    const std::string& mirroringType = map.mapParameters.mirroring;
    if (mirroringType == MirroringType::none) {
        return;
    }

    auto getMirrorTile = [&](const tile::Tile& tile) -> tile::Tile* {
        // Don't use tile.getRow() here - it's (x+y)/2 with truncation, so x+y = -1, 0 and 1
        // all land in row 0, which made mirror pairs both count as "source" and stay unmirrored.
        // flipTopBottom negates rowSum, flipLeftRight negates column; tiles with rowSum/column == 0
        // lie on the axis.
        const int rowSum = tile.position.x + tile.position.y;
        const int column = tile.getColumn();
        HexCoord mirrorTileVector;

        if (mirroringType == MirroringType::topbottom) {
            if (rowSum <= 0) {
                return nullptr;
            }
            mirrorTileVector = flipTopBottom(tile.position);
        } else if (mirroringType == MirroringType::leftright) {
            if (column <= 0) {
                return nullptr;
            }
            mirrorTileVector = flipLeftRight(tile.position);
        } else if (mirroringType == MirroringType::aroundCenterTile) {
            if (rowSum < 0 || (rowSum == 0 && column <= 0)) {
                return nullptr;
            }
            mirrorTileVector = flipLeftRight(flipTopBottom(tile.position));
        } else if (mirroringType == MirroringType::fourway) {
            if (rowSum <= 0 && column <= 0) {
                return nullptr;
            } else if (rowSum <= 0) {
                mirrorTileVector = flipLeftRight(tile.position);
            } else if (column <= 0) {
                mirrorTileVector = flipTopBottom(tile.position);
            } else {
                mirrorTileVector = flipLeftRight(flipTopBottom(tile.position));
            }
        } else {
            return nullptr;
        }

        return map.getIfTileExistsOrNull(mirrorTileVector.x, mirrorTileVector.y);
    };

    auto copyTile = [&](tile::Tile& tile) {
        tile::Tile* mirrorTile = getMirrorTile(tile);
        if (mirrorTile == nullptr) {
            return;
        }

        // Wonder must be replaced first: setBaseTerrain normalizes against the tile's *current*
        // wonder, and a leftover wonder with turnsInto (e.g. Mountain) would override the mirrored
        // base terrain.
        tile.naturalWonder = mirrorTile->naturalWonder;
        tile.setBaseTerrain(mirrorTile->getBaseTerrain());
        tile.setTerrainFeatures(mirrorTile->terrainFeatures);
        tile.setTileResourceObject(mirrorTile->getTileResource());
        tile.resourceAmount = mirrorTile->resourceAmount;
        tile.setImprovementBasic(mirrorTile->getTileImprovement());

        for (tile::Tile* neighbor : tile.neighbors()) {
            if (neighbor == nullptr) {
                continue;
            }
            tile::Tile* neighborMirror = getMirrorTile(*neighbor);
            if (neighborMirror == nullptr) {
                continue;
            }
            if (!gdx::contains(mirrorTile->neighbors(), neighborMirror)) {
                continue; // we landed on the edge here
            }
            tile.setConnectedByRiver(*neighbor, mirrorTile->isConnectedByRiver(*neighborMirror));
        }
    };

    for (const auto& tilePtr : map.values()) {
        if (tilePtr != nullptr) {
            copyTile(*tilePtr);
        }
    }
}

void MapGenerator::generateSingleStep(TileMap& map, MapGeneratorSteps step) {
    if (map.mapParameters.seed == 0) {
        map.mapParameters.seed = gdx::currentTimeMillis();
    }

    randomness_.seedRNG(map.mapParameters.seed);

    runAndMeasure("SingleStep " + mapGeneratorStepName(step), [&]() {
        switch (step) {
            case MapGeneratorSteps::None:
                break;
            case MapGeneratorSteps::All:
                throw std::invalid_argument(
                    "MapGeneratorSteps.All cannot be used in generateSingleStep");
            case MapGeneratorSteps::Landmass:
                MapLandmassGenerator(map, ruleset, randomness_).generateLand();
                break;
            case MapGeneratorSteps::HumidityAndTemperature:
                applyHumidityAndTemperature(map);
                break;
            case MapGeneratorSteps::Elevation:
                MapElevationGenerator(map, ruleset, terrainConditions_, randomness_)
                    .raiseMountainsAndHills();
                break;
            case MapGeneratorSteps::LakesAndCoast:
                spawnLakesAndCoasts(map);
                break;
            case MapGeneratorSteps::Vegetation:
                spawnVegetation(map);
                break;
            case MapGeneratorSteps::RareFeatures:
                spawnRareFeatures(map);
                break;
            case MapGeneratorSteps::Ice:
                spawnIce(map);
                break;
            case MapGeneratorSteps::Continents:
                map.assignContinents(TileMap::AssignContinentsMode::Reassign);
                break;
            case MapGeneratorSteps::NaturalWonders:
                NaturalWonderGenerator(ruleset, randomness_).spawnNaturalWonders(map);
                break;
            case MapGeneratorSteps::Rivers: {
                std::unordered_set<tile::Tile*> resultingTiles;
                RiverGenerator(map, randomness_, ruleset).spawnRivers(&resultingTiles);
                convertTerrains(resultingTiles);
                break;
            }
            case MapGeneratorSteps::Resources:
                spreadResources(map);
                break;
            case MapGeneratorSteps::AncientRuins:
                spreadAncientRuins(map);
                break;
        }
    });
}

void MapGenerator::runAndMeasure(std::string_view text, const std::function<void()>& action) const {
    if (coroutineScope_.has_value() && !coroutineScope_->isActive()) {
        return;
    }
    if (!consoleTimings) {
        action();
        return;
    }
    const std::int64_t startNanos = gdx::nanoTime();
    action();
    const std::int64_t delta = gdx::nanoTime() - startNanos;
    utils::debug(
        "MapGenerator.%s took %s.%sms", text, delta / 1000000LL, (delta / 10000LL) % 100LL);
}

void MapGenerator::convertTerrains(const std::vector<tile::Tile*>& tiles) const {
    Helpers::convertTerrains(ruleset, tiles);
}

void MapGenerator::convertTerrains(const std::vector<std::shared_ptr<tile::Tile>>& tiles) const {
    Helpers::convertTerrains(ruleset, tiles);
}

void MapGenerator::convertTerrains(const std::unordered_set<tile::Tile*>& tiles) const {
    Helpers::convertTerrains(ruleset, tiles);
}

// --- Coast and lake generation ---

void MapGenerator::spreadCoast(TileMap& map, const std::vector<TerrainOccursRange>& coasts) {
    for (int i = 1; i <= map.mapParameters.maxCoastExtension; ++i) {
        std::vector<tile::Tile*> toCoast;
        for (const auto& tilePtr : map.values()) {
            if (tilePtr == nullptr || !tilePtr->isOcean) {
                continue;
            }
            const std::vector<tile::Tile*> tilesInDistance = tilePtr->getTilesInDistance(1);
            for (const tile::Tile* neighborTile : tilesInDistance) {
                if (neighborTile == nullptr) {
                    continue;
                }
                if (neighborTile->isLand) {
                    toCoast.push_back(tilePtr.get());
                    break;
                } else if (neighborTile->getBaseTerrain().isCoast()) {
                    const bool randBool = randomness_.RNG.nextBoolean();
                    if (randBool) {
                        toCoast.push_back(tilePtr.get());
                    }
                    break;
                }
            }
        }
        for (tile::Tile* tile : toCoast) {
            std::vector<TerrainOccursRange> matching;
            for (const TerrainOccursRange& candidate : coasts) {
                if (candidate.matchesHumidityAndTemp(*tile)) {
                    matching.push_back(candidate);
                }
            }
            const auto& pool = matching.empty() ? coasts : matching;
            const TerrainOccursRange& coast = randomness_.RNG.random(pool);
            tile->baseTerrain = coast.name();
            tile->setTransients();
        }
    }
}

void MapGenerator::spawnLakesAndCoasts(TileMap& map) {
    std::vector<TerrainOccursRange> lakeTerrains;
    for (const TerrainOccursRange& cond : terrainConditions_) {
        if (cond.isFreshwater() && !cond.rareFeature && cond.terrain != nullptr &&
            cond.terrain->type == models::ruleset::tile::TerrainType::Water) {
            lakeTerrains.push_back(cond);
        }
    }

    if (!lakeTerrains.empty()) {
        // Define lakes
        gdx::OrderedSet<tile::Tile*> waterTiles;
        for (const auto& tilePtr : map.values()) {
            if (tilePtr != nullptr && tilePtr->isWater) {
                waterTiles.insert(tilePtr.get());
            }
        }

        gdx::OrderedSet<tile::Tile*> tilesInArea;
        std::deque<tile::Tile*> tilesToCheck;

        const int maxLakeSize = ruleset.modOptions.constants.maxLakeSize;

        while (!waterTiles.empty()) {
            tile::Tile* initialWaterTile = *waterTiles.begin();
            waterTiles.erase(initialWaterTile);
            tilesInArea.insert(initialWaterTile);
            tilesToCheck.push_back(initialWaterTile);

            // Floodfill to cluster water tiles
            while (!tilesToCheck.empty()) {
                tile::Tile* tileWeAreChecking = tilesToCheck.front();
                tilesToCheck.pop_front();
                for (tile::Tile* neighbor : tileWeAreChecking->neighbors()) {
                    if (neighbor == nullptr) {
                        continue;
                    }
                    if (tilesInArea.contains(neighbor)) {
                        continue;
                    }
                    if (!waterTiles.contains(neighbor)) {
                        continue;
                    }
                    tilesInArea.insert(neighbor);
                    tilesToCheck.push_back(neighbor);
                    waterTiles.erase(neighbor);
                }
            }

            std::vector<TerrainOccursRange> matchingLakes;
            for (const TerrainOccursRange& candidate : lakeTerrains) {
                if (candidate.matchesHumidityAndTemp(*initialWaterTile)) {
                    matchingLakes.push_back(candidate);
                }
            }
            const auto& lakePool = matchingLakes.empty() ? lakeTerrains : matchingLakes;
            const TerrainOccursRange& lakeTerrain = randomness_.RNG.random(lakePool);
            if (static_cast<int>(tilesInArea.size()) <= maxLakeSize) {
                for (tile::Tile* tile : tilesInArea) {
                    tile->baseTerrain = lakeTerrain.name();
                    tile->setTransients();
                }
            }
            tilesInArea.clear();
        }
    }

    // Coasts
    std::vector<TerrainOccursRange> coasts;
    for (const TerrainOccursRange& cond : terrainConditions_) {
        if (cond.isCoast() && !cond.rareFeature) {
            coasts.push_back(cond);
        }
    }
    if (!coasts.empty()) {
        spreadCoast(map, coasts);
    }
}

// --- Ancient ruins and map-editor resource spreading ---

void MapGenerator::spreadAncientRuins(TileMap& map) {
    std::vector<const models::ruleset::tile::TileImprovement*> ruinsEquivalents;
    for (const auto& [impName, improvement] : ruleset.tileImprovements) {
        (void)impName;
        if (improvement.isAncientRuinsEquivalent()) {
            ruinsEquivalents.push_back(&improvement);
        }
    }
    if (map.mapParameters.noRuins || ruinsEquivalents.empty()) {
        return;
    }

    auto isPlaceable = [](const models::ruleset::tile::TileImprovement& improvement,
                          const tile::Tile& tile) -> bool {
        return tile.improvementFunctions.canImprovementBeBuiltHere(
            improvement, models::ruleset::unique::GameContext::ignoreConditionalsContext());
    };

    std::vector<tile::Tile*> suitableTiles;
    for (const auto& tilePtr : map.values()) {
        if (tilePtr == nullptr || !tilePtr->isLand || tilePtr->isImpassible()) {
            continue;
        }
        const bool anyPlaceable = std::any_of(
            ruinsEquivalents.begin(),
            ruinsEquivalents.end(),
            [&isPlaceable, &tilePtr](const models::ruleset::tile::TileImprovement* improvement) {
                return isPlaceable(*improvement, *tilePtr);
            });
        if (anyPlaceable) {
            suitableTiles.push_back(tilePtr.get());
        }
    }

    const int desiredRuins = kotlinRoundToInt(
        static_cast<float>(suitableTiles.size()) *
        ruleset.modOptions.constants.ancientRuinCountMultiplier);
    const std::vector<tile::Tile*> locations = randomness_.chooseSpreadOutLocations(
        desiredRuins, suitableTiles, map.mapParameters.mapSize.radius);

    for (tile::Tile* tile : locations) {
        if (tile == nullptr) {
            continue;
        }
        models::ruleset::unique::GameContext::Params ctxParams{};
        ctxParams.tile = tile;
        gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                              .stateBasedRandom("MapGenerator.spreadAncientRuins");
        std::vector<const models::ruleset::tile::TileImprovement*> placeableRuins;
        for (const models::ruleset::tile::TileImprovement* imp : ruinsEquivalents) {
            if (isPlaceable(*imp, *tile)) {
                placeableRuins.push_back(imp);
            }
        }
        if (placeableRuins.empty()) {
            continue;
        }
        const models::ruleset::tile::TileImprovement* ruins = rng.random(placeableRuins);
        tile->setImprovementBasic(ruins);
    }
}

void MapGenerator::spreadResources(TileMap& tileMap) {
    const int mapRadius = tileMap.mapParameters.mapSize.radius;
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr != nullptr) {
            tilePtr->clearTileResource();
        }
    }

    std::vector<TerrainOccursRange> snowTerrains;
    for (const TerrainOccursRange& cond : terrainConditions_) {
        if (cond.maybeSnow()) {
            snowTerrains.push_back(cond);
        }
    }

    spreadStrategicResources(tileMap, mapRadius, snowTerrains);
    spreadResources(tileMap, mapRadius, models::ruleset::tile::ResourceType::Luxury, snowTerrains);
    spreadResources(tileMap, mapRadius, models::ruleset::tile::ResourceType::Bonus, snowTerrains);
}

void MapGenerator::spreadStrategicResources(TileMap& tileMap,
                                            int mapRadius,
                                            const std::vector<TerrainOccursRange>& snowTerrains) {
    std::vector<const models::ruleset::tile::TileResource*> strategicResources;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType == models::ruleset::tile::ResourceType::Strategic) {
            strategicResources.push_back(&resource);
        }
    }
    if (strategicResources.empty()) {
        return;
    }

    // Passable tiles without resources yet, not adjacent to a Natural Wonder
    std::vector<tile::Tile*> candidateTiles;
    int landCandidateCount = 0;
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr || tilePtr->resource.has_value() || tilePtr->isImpassible()) {
            continue;
        }
        const auto& nbrs = tilePtr->neighbors();
        const bool adjacentToWonder = std::any_of(
            nbrs.begin(),
            nbrs.end(),
            [](const tile::Tile* neighbor) {
                return neighbor != nullptr && neighbor->isNaturalWonder();
            });
        if (adjacentToWonder) {
            continue;
        }
        candidateTiles.push_back(tilePtr.get());
        if (tilePtr->isLand) {
            ++landCandidateCount;
        }
    }

    const float totalNumberOfResources =
        static_cast<float>(landCandidateCount) * tileMap.mapParameters.resourceRichness;
    const int resourcesPerType =
        static_cast<int>(totalNumberOfResources / static_cast<float>(strategicResources.size()));

    for (const models::ruleset::tile::TileResource* resource : strategicResources) {
        // Remove tiles where previous resources have been placed or snow hills
        std::vector<tile::Tile*> suitableTiles;
        for (tile::Tile* tile : candidateTiles) {
            const bool isSnow = std::any_of(
                snowTerrains.begin(),
                snowTerrains.end(),
                [tile](const TerrainOccursRange& terrain) {
                    return tile->baseTerrain == terrain.name();
                });
            if (isSnow && tile->isHill()) {
                continue;
            }
            if (!tile->resource.has_value() && resource->generatesNaturallyOn(*tile)) {
                suitableTiles.push_back(tile);
            }
        }

        const std::vector<tile::Tile*> locations =
            randomness_.chooseSpreadOutLocations(resourcesPerType, suitableTiles, mapRadius);
        for (tile::Tile* location : locations) {
            if (location != nullptr) {
                location->setTileResource(*resource, std::nullopt, randomness_.RNG);
            }
        }
    }
}

void MapGenerator::spreadResources(TileMap& tileMap,
                                   int mapRadius,
                                   models::ruleset::tile::ResourceType resourceType,
                                   const std::vector<TerrainOccursRange>& snowTerrains) {
    std::vector<const models::ruleset::tile::TileResource*> resourcesOfType;
    for (const auto& [resName, resource] : ruleset.tileResources) {
        (void)resName;
        if (resource.resourceType == resourceType) {
            resourcesOfType.push_back(&resource);
        }
    }

    std::vector<tile::Tile*> suitableTiles;
    int passableLandCount = 0;
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        if (tilePtr->isLand && !tilePtr->isImpassible()) {
            ++passableLandCount;
        }
        const bool isSnow = std::any_of(
            snowTerrains.begin(),
            snowTerrains.end(),
            [&tilePtr](const TerrainOccursRange& terrain) {
                return tilePtr->baseTerrain == terrain.name();
            });
        if (isSnow && tilePtr->isHill()) {
            continue;
        }
        if (tilePtr->resource.has_value()) {
            continue;
        }
        const auto& nbrs = tilePtr->neighbors();
        const bool adjacentToWonder = std::any_of(
            nbrs.begin(),
            nbrs.end(),
            [](const tile::Tile* neighbor) {
                return neighbor != nullptr && neighbor->isNaturalWonder();
            });
        if (adjacentToWonder) {
            continue;
        }
        const bool anyGenerates = std::any_of(
            resourcesOfType.begin(),
            resourcesOfType.end(),
            [&tilePtr](const models::ruleset::tile::TileResource* res) {
                return res->generatesNaturallyOn(*tilePtr);
            });
        if (anyGenerates) {
            suitableTiles.push_back(tilePtr.get());
        }
    }

    const float numberOfResources =
        static_cast<float>(passableLandCount) * tileMap.mapParameters.resourceRichness;
    const std::vector<tile::Tile*> locations = randomness_.chooseSpreadOutLocations(
        static_cast<int>(numberOfResources), suitableTiles, mapRadius);

    models::Counter<std::string> resourceToNumber;

    for (tile::Tile* tile : locations) {
        if (tile == nullptr) {
            continue;
        }
        std::vector<const models::ruleset::tile::TileResource*> possibleResources;
        for (const models::ruleset::tile::TileResource* res : resourcesOfType) {
            if (res->generatesNaturallyOn(*tile)) {
                possibleResources.push_back(res);
            }
        }
        if (possibleResources.empty()) {
            continue;
        }

        const models::ruleset::tile::TileResource* resourceWithLeastAssignments =
            possibleResources.front();
        int leastCount = resourceToNumber.get(resourceWithLeastAssignments->name);
        for (std::size_t i = 1; i < possibleResources.size(); ++i) {
            const int candidateCount = resourceToNumber.get(possibleResources[i]->name);
            if (candidateCount < leastCount) {
                leastCount = candidateCount;
                resourceWithLeastAssignments = possibleResources[i];
            }
        }

        resourceToNumber.add(resourceWithLeastAssignments->name, 1);
        tile->setTileResource(*resourceWithLeastAssignments, std::nullopt, randomness_.RNG);
    }
}

// --- Climate, vegetation, rare features, and ice generation ---

void MapGenerator::applyHumidityAndTemperature(TileMap& tileMap) {
    const double humiditySeed = static_cast<double>(randomness_.RNG.nextInt());
    const double temperatureSeed = static_cast<double>(randomness_.RNG.nextInt());

    tileMap.setTransients(ruleset);

    const double scale = static_cast<double>(tileMap.mapParameters.tilesPerBiomeArea);
    const float temperatureintensity = tileMap.mapParameters.temperatureintensity;
    const float temperatureShift = tileMap.mapParameters.temperatureShift;
    const float humidityShift = (temperatureShift > 0.0f) ? (-temperatureShift / 2.0f) : 0.0f;

    std::vector<TerrainOccursRange> landTerrains;
    std::vector<TerrainOccursRange> coastTerrains;
    std::vector<TerrainOccursRange> oceanTerrains;
    std::unordered_set<std::string> elevationTerrains;

    for (const TerrainOccursRange& item : baseTerrainPicker_) {
        if (item.terrain == nullptr) {
            continue;
        }
        if (item.terrain->type == models::ruleset::tile::TerrainType::Land &&
            !item.terrain->impassable && !item.isRough() && !item.rareFeature) {
            landTerrains.push_back(item);
        }
        if (item.terrain->isCoast() && !item.rareFeature) {
            coastTerrains.push_back(item);
        }
        if (item.terrain->isOcean() && !item.rareFeature) {
            oceanTerrains.push_back(item);
        }
        if (item.occursInChains) {
            elevationTerrains.insert(item.name());
        }
    }

    const bool noTerrainUniques = std::none_of(
        landTerrains.begin(),
        landTerrains.end(),
        [](const TerrainOccursRange& item) { return item.isConstrained; });

    auto getExpectedTemperature = [&tileMap](const tile::Tile& tile) -> double {
        // Latitude in range -1.0 (south pole equivalent) to +1.0 (north pole equivalent).
        const double normalizedLatitude =
            (tileMap.mapParameters.shape == MapShape::flatEarth)
                ? (2.0 * getTileRadius(tile, tileMap) - 1.0)
                : (static_cast<double>(tile.latitude()) / static_cast<double>(tileMap.maxLatitude()));
        // Flat earth temperature should be -1.0 at latitudes +/-0.9, and -1.111 at latitudes +/-1.0.
        const double adjustedLatitude =
            (tileMap.mapParameters.shape == MapShape::flatEarth)
                ? (normalizedLatitude * 10.0 / 9.0)
                : normalizedLatitude;
        // Translate from latitude to temperature.
        if (tileMap.mapParameters.type == MapType::boreal) {
            // Starting temperature is -0.4 across most (southern ~75%) of the map,
            // declining to -1.0 in the north so ice can spawn.
            return -0.4 - 0.6 * std::pow(kEulerE, 5.0 * adjustedLatitude - 5.0);
        }
        // Cold poles, warm equator.
        return 1.0 - 2.0 * std::abs(adjustedLatitude);
    };

    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        if (elevationTerrains.find(tile.baseTerrain) != elevationTerrains.end()) {
            continue;
        }

        const double humidityRandom =
            randomness_.getPerlinNoise(tile, humiditySeed, 1, 0.5, 2.0, scale);
        const double humidity =
            std::clamp((humidityRandom + 1.0) / 2.0 + static_cast<double>(humidityShift), 0.0, 1.0);
        tile.humidity = humidity;

        const double expectedTemperature = getExpectedTemperature(tile);

        const double randomTemperature =
            randomness_.getPerlinNoise(tile, temperatureSeed, 1, 0.5, 2.0, scale);
        double temperature = (5.0 * expectedTemperature + randomTemperature) / 6.0;
        temperature = std::pow(std::abs(temperature), 1.0 - static_cast<double>(temperatureintensity)) *
                      kotlinSign(temperature);
        temperature = std::clamp(temperature + static_cast<double>(temperatureShift), -1.0, 1.0);
        tile.temperature = temperature;

        // Legacy static map generation rules - necessary for existing base ruleset mods
        if (noTerrainUniques) {
            std::string autoTerrain;
            if (temperature < -0.4) {
                autoTerrain = (humidity < 0.5) ? kConstSnow : kConstTundra;
            } else if (temperature < 0.8) {
                autoTerrain = (humidity < 0.5) ? kConstPlains : kConstGrassland;
            } else if (temperature <= 1.0) {
                autoTerrain = (humidity < 0.7) ? kConstDesert : kConstPlains;
            } else {
                utils::debug("applyHumidityAndTemperature: Invalid temperature %s", temperature);
                continue;
            }
            if (ruleset.terrains.contains(autoTerrain)) {
                tile.baseTerrain = autoTerrain;
                tile.setTerrainTransients();
            }
            continue;
        }

        const std::vector<TerrainOccursRange>& terrains =
            tile.isLand
                ? landTerrains
                : (tile.getBaseTerrain().isCoast() ? coastTerrains : oceanTerrains);

        std::vector<TerrainOccursRange> matching;
        for (const TerrainOccursRange& candidate : terrains) {
            if (candidate.matchesTempAndTerrain(tile)) {
                matching.push_back(candidate);
            }
        }
        const auto& pool = matching.empty() ? terrains : matching;
        if (!pool.empty()) {
            const TerrainOccursRange& matchingTerrain = randomness_.RNG.random(pool);
            tile.baseTerrain = matchingTerrain.name();
            tile.setTerrainTransients();
        } else {
            utils::debug(
                "applyHumidityAndTemperature: No terrain found for temperature: %s, humidity: %s",
                temperature,
                humidity);
        }
    }
}

void MapGenerator::spawnVegetation(TileMap& tileMap) {
    const double vegetationSeed = static_cast<double>(randomness_.RNG.nextInt());

    std::vector<TerrainOccursRange> vegetationTerrains;
    for (const TerrainOccursRange& item : terrainFeaturePicker_) {
        if (item.hasVegitation && !item.rareFeature) {
            vegetationTerrains.push_back(item);
        }
    }
    if (vegetationTerrains.empty()) {
        for (const TerrainOccursRange& item : terrainFeaturePicker_) {
            if (item.name() == kConstForest || item.name() == kConstJungle) {
                vegetationTerrains.push_back(item);
            }
        }
    }

    std::unordered_set<std::string> candidateTerrains;
    for (const TerrainOccursRange& item : vegetationTerrains) {
        if (item.terrain == nullptr) {
            continue;
        }
        for (const std::string& occursOnName : item.terrain->occursOn) {
            candidateTerrains.insert(occursOnName);
        }
    }

    // Some map types are more forested than others
    const double vegetationRichness =
        static_cast<double>(tileMap.mapParameters.vegetationRichness) +
        ((tileMap.mapParameters.type == MapType::boreal) ? 0.10 : 0.0);

    // Checking tile.baseTerrain in candidateTerrains makes sure forest does not spawn on desert hill
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        if (candidateTerrains.find(tile.baseTerrain) == candidateTerrains.end() ||
            tile.lastTerrain == nullptr ||
            candidateTerrains.find(tile.lastTerrain->name) == candidateTerrains.end()) {
            continue;
        }

        const double vegetation =
            (randomness_.getPerlinNoise(tile, vegetationSeed, 1, 0.5, 2.0, 3.0) + 1.0) / 2.0;
        if (vegetation <= vegetationRichness) {
            std::vector<TerrainOccursRange> possibleVegetation;
            for (const TerrainOccursRange& item : vegetationTerrains) {
                if (item.terrain != nullptr && item.matchesTempAndTerrain(tile) &&
                    NaturalWonderGenerator::fitsTerrainUniques(*item.terrain, tile)) {
                    possibleVegetation.push_back(item);
                }
            }
            if (possibleVegetation.empty()) {
                continue;
            }
            const TerrainOccursRange& randomVegetation = randomness_.RNG.random(possibleVegetation);
            tile.hasVegetation = true;
            tile.addTerrainFeature(randomVegetation.name());
        }
    }
}

void MapGenerator::spawnRareFeatures(TileMap& tileMap) {
    std::vector<TerrainOccursRange> rareFeatures;
    for (const TerrainOccursRange& item : terrainFeaturePicker_) {
        if (item.rareFeature) {
            rareFeatures.push_back(item);
        }
    }

    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr || !tilePtr->terrainFeatures.empty()) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        if (randomness_.RNG.nextDouble() <=
            static_cast<double>(tileMap.mapParameters.rareFeaturesRichness)) {
            const models::ruleset::tile::Terrain* hillFeature = tile.getHillTerrain();
            std::vector<TerrainOccursRange> possibleFeatures;
            for (const TerrainOccursRange& item : rareFeatures) {
                if (item.terrain != nullptr && item.matchesTempAndTerrain(tile) &&
                    (hillFeature == nullptr ||
                     gdx::contains(item.terrain->occursOn, hillFeature->name)) &&
                    NaturalWonderGenerator::fitsTerrainUniques(*item.terrain, tile)) {
                    possibleFeatures.push_back(item);
                }
            }
            if (!possibleFeatures.empty()) {
                tile.addTerrainFeature(randomness_.RNG.random(possibleFeatures).name());
            }
        }
    }
}

void MapGenerator::spawnIce(TileMap& tileMap) {
    std::vector<TerrainOccursRange> oceanTerrains;
    for (const TerrainOccursRange& item : baseTerrainPicker_) {
        if (item.terrain != nullptr && item.terrain->isOcean() && item.tempFrom <= -1.0f) {
            oceanTerrains.push_back(item);
        }
    }
    if (oceanTerrains.empty()) {
        for (const TerrainOccursRange& item : terrainFeaturePicker_) {
            if (item.terrain != nullptr && item.terrain->isOcean()) {
                oceanTerrains.push_back(item);
            }
        }
    }

    std::vector<TerrainOccursRange> iceTerrains;
    for (const TerrainOccursRange& item : terrainFeaturePicker_) {
        if (item.terrain != nullptr && item.terrain->isIce()) {
            iceTerrains.push_back(item);
        }
    }

    if (iceTerrains.empty()) {
        return;
    }

    if (tileMap.mapParameters.shape == MapShape::flatEarth) {
        spawnFlatEarthIceWalls(tileMap, iceTerrains, oceanTerrains);
    }

    tileMap.setTransients(ruleset);
    const double temperatureSeed = static_cast<double>(randomness_.RNG.nextInt());
    const double scale = static_cast<double>(tileMap.mapParameters.tilesPerBiomeArea);
    const double maxLat = static_cast<double>(tileMap.maxLatitude());

    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        const bool isOceanBase = std::any_of(
            oceanTerrains.begin(),
            oceanTerrains.end(),
            [&tile](const TerrainOccursRange& ocean) { return ocean.name() == tile.baseTerrain; });
        if (!isOceanBase || !tile.terrainFeatures.empty()) {
            continue;
        }

        const double randomTemperature =
            randomness_.getPerlinNoise(tile, temperatureSeed, 1, 0.5, 2.0, scale);
        const double latitudeTemperature =
            1.0 - 2.0 * static_cast<double>(std::abs(tile.latitude())) / maxLat;
        double iceTemperature = (latitudeTemperature + randomTemperature) / 2.0;
        iceTemperature =
            std::pow(
                std::abs(iceTemperature),
                1.0 - static_cast<double>(tileMap.mapParameters.temperatureintensity)) *
            kotlinSign(iceTemperature);
        iceTemperature =
            std::clamp(iceTemperature + static_cast<double>(tileMap.mapParameters.temperatureShift),
                       -1.0,
                       1.0);

        std::vector<std::string> matchingIceNames;
        for (const TerrainOccursRange& item : iceTerrains) {
            if (item.terrain != nullptr && item.matchesTempAndTerrain(tile, iceTemperature) &&
                NaturalWonderGenerator::fitsTerrainUniques(*item.terrain, tile)) {
                matchingIceNames.push_back(item.terrain->name);
            }
        }
        if (!matchingIceNames.empty()) {
            tile.addTerrainFeature(randomness_.RNG.random(matchingIceNames));
        }
    }
}

void MapGenerator::spawnFlatEarthIceWalls(TileMap& tileMap,
                                          const std::vector<TerrainOccursRange>& iceTerrains,
                                          const std::vector<TerrainOccursRange>& oceanTerrains) {
    std::vector<TerrainOccursRange> snowTerrains;
    std::vector<TerrainOccursRange> mountainTerrains;
    for (const TerrainOccursRange& item : baseTerrainPicker_) {
        if (item.maybeSnow()) {
            snowTerrains.push_back(item);
        }
        if (item.terrain != nullptr && item.terrain->impassable && item.occursInChains &&
            !item.rareFeature) {
            mountainTerrains.push_back(item);
        }
    }

    std::vector<TerrainOccursRange> allArcticTerrains;
    allArcticTerrains.reserve(iceTerrains.size() + snowTerrains.size() + mountainTerrains.size());
    allArcticTerrains.insert(allArcticTerrains.end(), iceTerrains.begin(), iceTerrains.end());
    allArcticTerrains.insert(allArcticTerrains.end(), snowTerrains.begin(), snowTerrains.end());
    allArcticTerrains.insert(
        allArcticTerrains.end(), mountainTerrains.begin(), mountainTerrains.end());

    // Skip the tile loop if nothing can be done in it
    if (allArcticTerrains.empty()) {
        return;
    }

    // Flat Earth needs a 1 tile wide perimeter of ice/mountain/snow and a 2 radius cluster
    // of ice in the center.
    for (const auto& tilePtr : tileMap.values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        tile::Tile& tile = *tilePtr;
        const bool isCenterTile = (tile.latitude() == 0 && tile.longitude() == 0);
        const bool isEdgeTile = (tile.neighbors().size() < 6);

        // Make center tiles ice or snow or mountain depending on availability
        if (isCenterTile) {
            spawnFlatEarthCenterIceWall(tile, iceTerrains, mountainTerrains, oceanTerrains);
        }

        // Make edge tiles randomly ice or snow or mountain if available
        if (isEdgeTile) {
            spawnFlatEarthEdgeIceWall(tile, allArcticTerrains, iceTerrains);
        }
    }
}

void MapGenerator::spawnBestIce(tile::Tile& tile,
                                const std::vector<TerrainOccursRange>& iceTerrains,
                                const std::vector<TerrainOccursRange>& mountainTerrains,
                                const std::vector<TerrainOccursRange>& oceanTerrains) {
    std::vector<TerrainOccursRange> matchingIce;
    for (const TerrainOccursRange& item : iceTerrains) {
        if (item.matchesTempAndTerrain(tile, -1.0)) {
            matchingIce.push_back(item);
        }
    }

    std::optional<TerrainOccursRange> ice;
    if (!matchingIce.empty()) {
        ice = randomness_.RNG.random(matchingIce);
    } else if (!iceTerrains.empty()) {
        ice = randomness_.RNG.random(iceTerrains);
    }

    if (ice.has_value() && ice->terrain != nullptr) {
        if (!ice->matchesTempAndTerrain(tile, -1.0)) {
            std::vector<TerrainOccursRange> fallbackCandidates;
            for (const TerrainOccursRange& ocean : oceanTerrains) {
                if (gdx::contains(ice->terrain->occursOn, ocean.name())) {
                    fallbackCandidates.push_back(ocean);
                }
            }
            if (fallbackCandidates.empty()) {
                for (const TerrainOccursRange& ocean : oceanTerrains) {
                    if (ocean.isOcean()) {
                        fallbackCandidates.push_back(ocean);
                    }
                }
            }
            if (!fallbackCandidates.empty()) {
                tile.baseTerrain = randomness_.RNG.random(fallbackCandidates).name();
            }
        }
        tile.removeTerrainFeatures();
        tile.addTerrainFeature(ice->terrain->name);
        tile.setTerrainTransients();
    } else if (!mountainTerrains.empty()) {
        std::vector<TerrainOccursRange> matchingMountains;
        for (const TerrainOccursRange& item : mountainTerrains) {
            if (item.matchesHumidity(tile, -1.0)) {
                matchingMountains.push_back(item);
            }
        }
        const auto& mountainPool =
            matchingMountains.empty() ? mountainTerrains : matchingMountains;
        const TerrainOccursRange& mountain = randomness_.RNG.random(mountainPool);
        if (mountain.terrain != nullptr) {
            tile.baseTerrain = mountain.terrain->name;
        }
        tile.removeTerrainFeatures();
    }

    tile.setTerrainTransients();
}

void MapGenerator::spawnFlatEarthCenterIceWall(
    tile::Tile& tile,
    const std::vector<TerrainOccursRange>& iceTerrains,
    const std::vector<TerrainOccursRange>& mountainTerrains,
    const std::vector<TerrainOccursRange>& oceanTerrains) {
    // Spawn ice on center tile
    spawnBestIce(tile, iceTerrains, mountainTerrains, oceanTerrains);

    // Spawn circle of ice around center tile
    for (tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        spawnBestIce(*neighbor, iceTerrains, mountainTerrains, oceanTerrains);

        // Spawn partial circle of ice around circle of ice
        for (tile::Tile* neighbor2 : neighbor->neighbors()) {
            if (neighbor2 == nullptr) {
                continue;
            }
            // Do nothing most of the time at random.
            if (randomness_.RNG.nextDouble() > 0.75) {
                spawnBestIce(*neighbor2, iceTerrains, mountainTerrains, oceanTerrains);
            }
        }
    }
}

void MapGenerator::spawnRandomIce(tile::Tile& tile,
                                  const TerrainOccursRange& arcticTerrain,
                                  const std::vector<TerrainOccursRange>& iceTerrains) {
    if (arcticTerrain.terrain == nullptr) {
        return;
    }
    tile.removeTerrainFeatures();
    if (arcticTerrain.terrain->type == models::ruleset::tile::TerrainType::Land &&
        arcticTerrain.terrain->impassable) {
        tile.baseTerrain = arcticTerrain.terrain->name;
    } else if (arcticTerrain.terrain->type == models::ruleset::tile::TerrainType::Land) {
        // Legacy code forced ice on snow even though that's impossible
        tile.baseTerrain = arcticTerrain.terrain->name;
        if (!iceTerrains.empty()) {
            const TerrainOccursRange& pickedIce = randomness_.RNG.random(iceTerrains);
            if (pickedIce.terrain != nullptr) {
                tile.addTerrainFeature(pickedIce.terrain->name);
            }
        }
    } else if (arcticTerrain.terrain->type == models::ruleset::tile::TerrainType::TerrainFeature &&
               arcticTerrain.matchesTempAndTerrain(tile)) {
        tile.addTerrainFeature(arcticTerrain.terrain->name);
    } else {
        // Legacy code forced ice on ocean without checking if possible
        tile.baseTerrain = kConstOcean;
        tile.addTerrainFeature(arcticTerrain.terrain->name);
    }
    tile.setTerrainTransients();
}

void MapGenerator::spawnFlatEarthEdgeIceWall(tile::Tile& tile,
                                             const std::vector<TerrainOccursRange>& arcticTerrains,
                                             const std::vector<TerrainOccursRange>& iceTerrains) {
    std::vector<TerrainOccursRange> matchingTempAndTerrain;
    for (const TerrainOccursRange& item : arcticTerrains) {
        if (item.matchesTempAndTerrain(tile, -1.0)) {
            matchingTempAndTerrain.push_back(item);
        }
    }

    std::vector<TerrainOccursRange> matchingHumidity;
    if (matchingTempAndTerrain.empty()) {
        for (const TerrainOccursRange& item : arcticTerrains) {
            if (item.matchesHumidity(tile, -1.0)) {
                matchingHumidity.push_back(item);
            }
        }
    }

    const auto& pool = !matchingTempAndTerrain.empty()
                           ? matchingTempAndTerrain
                           : (!matchingHumidity.empty() ? matchingHumidity : arcticTerrains);
    const TerrainOccursRange arcticTerrain = randomness_.RNG.random(pool);
    spawnRandomIce(tile, arcticTerrain, iceTerrains);

    // Spawn partial circle of arctic tiles next to the edge
    for (const tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr) {
            continue;
        }
        const bool neighborIsEdgeTile = (neighbor->neighbors().size() < 6);
        // Do not redo edge tile (already done); do nothing most of the time at random.
        // Preserves upstream call targeting `tile`.
        if (!neighborIsEdgeTile && randomness_.RNG.nextDouble() >= 0.75) {
            spawnRandomIce(tile, arcticTerrain, iceTerrains);
        }
    }
}

} // namespace unciv::logic::map::mapgenerator
