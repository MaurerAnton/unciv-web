#include "unciv/logic/map/TileMap.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/OdTerrain.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& tileMapHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileMap::RuntimeHooks& tileMapHooksSlot() {
    static TileMap::RuntimeHooks hooks;
    return hooks;
}

TileMap::RuntimeHooks currentTileMapHooks() {
    std::lock_guard<std::mutex> lock(tileMapHooksMutex());
    return tileMapHooksSlot();
}

// Mirrors MapLandmassGenerator.getInitializationTerrain(ruleset, type).
std::string getInitializationTerrain(const models::ruleset::Ruleset& ruleset,
                                     models::ruleset::tile::TerrainType type) {
    for (const auto& [name, terrain] : ruleset.terrains) {
        if (terrain.type == type &&
            !terrain.hasUnique(models::ruleset::unique::UniqueType::NoNaturalGeneration)) {
            return name;
        }
    }
    throw std::runtime_error("Cannot create map - no " +
                             models::ruleset::tile::TerrainTypeUtil::name(type) +
                             " terrains found!");
}

// --- C++20 concept-guarded Tile interop helpers ---

template <typename ValT>
std::optional<std::string> toOptionalString(const ValT& val) {
    using CleanT = std::remove_cvref_t<ValT>;
    if constexpr (std::is_same_v<CleanT, std::optional<std::string>>) {
        return val;
    } else if constexpr (std::is_same_v<CleanT, std::string>) {
        if (val.empty()) return std::nullopt;
        return val;
    } else if constexpr (std::is_pointer_v<CleanT>) {
        if (val == nullptr || val->empty()) return std::nullopt;
        return *val;
    } else {
        return std::nullopt;
    }
}

template <typename FieldT>
void assignOptionalString(FieldT& field, const std::optional<std::string>& value) {
    using CleanT = std::remove_cvref_t<FieldT>;
    if constexpr (std::is_same_v<CleanT, std::optional<std::string>>) {
        field = value;
    } else if constexpr (std::is_same_v<CleanT, std::string>) {
        field = value.value_or("");
    }
}

template <typename TileT>
int tileLatitude(const TileT& tile) {
    if constexpr (requires { { tile.latitude() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.latitude());
    } else if constexpr (requires { { tile.latitude } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.latitude);
    } else {
        return HexMath::getLatitude(tile.position);
    }
}

template <typename TileT>
int tileLongitude(const TileT& tile) {
    if constexpr (requires { { tile.longitude() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.longitude());
    } else if constexpr (requires { { tile.longitude } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.longitude);
    } else {
        return HexMath::getLongitude(tile.position);
    }
}

template <typename TileT>
std::optional<std::string> tileNaturalWonder(const TileT& tile) {
    if constexpr (requires { tile.naturalWonder; }) {
        return toOptionalString(tile.naturalWonder);
    } else if constexpr (requires { tile.getNaturalWonderName(); }) {
        return toOptionalString(tile.getNaturalWonderName());
    } else {
        return std::nullopt;
    }
}

template <typename TileT>
bool tileIsNaturalWonder(const TileT& tile) {
    if constexpr (requires { { tile.isNaturalWonder() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isNaturalWonder());
    } else {
        return tileNaturalWonder(tile).has_value();
    }
}

template <typename TileT>
std::optional<std::string> tileResourceName(const TileT& tile) {
    if constexpr (requires { tile.resource; }) {
        return toOptionalString(tile.resource);
    } else if constexpr (requires { tile.getResource(); }) {
        return toOptionalString(tile.getResource());
    } else {
        return std::nullopt;
    }
}

template <typename TileT>
const models::ruleset::tile::TileResource* tileResourceObject(
    const TileT& tile,
    const models::ruleset::Ruleset* fallbackRuleset) {
    if constexpr (requires { tile.getTileResource(); }) {
        return tile.getTileResource();
    } else if constexpr (requires { tile.tileResource(); }) {
        return tile.tileResource();
    } else if constexpr (requires { tile.tileResource; }) {
        using FieldT = std::remove_cvref_t<decltype(tile.tileResource)>;
        if constexpr (std::is_pointer_v<FieldT>) {
            if (tile.tileResource != nullptr) return tile.tileResource;
        }
    }
    const auto resName = tileResourceName(tile);
    if (!resName.has_value()) return nullptr;
    if (fallbackRuleset != nullptr) {
        return fallbackRuleset->tileResources.getPtr(*resName);
    }
    return nullptr;
}

template <typename TileT>
bool tileIsWater(const TileT& tile) {
    if constexpr (requires { { tile.isWater() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater());
    } else if constexpr (requires { { tile.isWater } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater);
    } else if constexpr (requires { tile.getBaseTerrain(); }) {
        const auto& bt = tile.getBaseTerrain();
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(bt)>>) {
            return bt != nullptr && bt->type == models::ruleset::tile::TerrainType::Water;
        } else {
            return bt.type == models::ruleset::tile::TerrainType::Water;
        }
    } else {
        return false;
    }
}

template <typename TileT>
bool tileIsLand(const TileT& tile) {
    if constexpr (requires { { tile.isLand() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isLand());
    } else if constexpr (requires { { tile.isLand } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isLand);
    } else if constexpr (requires { tile.getBaseTerrain(); }) {
        const auto& bt = tile.getBaseTerrain();
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(bt)>>) {
            return bt != nullptr && bt->type == models::ruleset::tile::TerrainType::Land;
        } else {
            return bt.type == models::ruleset::tile::TerrainType::Land;
        }
    } else {
        return !tileIsWater(tile);
    }
}

template <typename TileT>
bool tileIsImpassible(const TileT& tile) {
    if constexpr (requires { { tile.isImpassible() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isImpassible());
    } else if constexpr (requires { { tile.isImpassable() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isImpassable());
    } else {
        return false;
    }
}

template <typename TileT>
int tileGetContinent(const TileT& tile) {
    if constexpr (requires { { tile.getContinent() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.getContinent());
    } else if constexpr (requires { { tile.continent } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.continent);
    } else {
        return -1;
    }
}

template <typename TileT>
void tileSetContinent(TileT& tile, int continentId) {
    if constexpr (requires { tile.setContinent(continentId); }) {
        tile.setContinent(continentId);
    } else if constexpr (requires { tile.continent = continentId; }) {
        if (tile.continent != -1) {
            throw std::runtime_error("Continent already assigned @ " +
                                     tile.position.toPrettyString());
        }
        tile.continent = continentId;
    }
}

template <typename TileT>
void tileClearContinent(TileT& tile) {
    if constexpr (requires { tile.clearContinent(); }) {
        tile.clearContinent();
    } else if constexpr (requires { tile.continent = -1; }) {
        tile.continent = -1;
    }
}

template <typename TileT>
int tileZeroBasedIndex(const TileT& tile) {
    if constexpr (requires { { tile.zeroBasedIndex } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.zeroBasedIndex);
    } else if constexpr (requires { { tile.getZeroBasedIndex() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.getZeroBasedIndex());
    } else {
        return 0;
    }
}

template <typename TileT>
void tileAssignZeroBasedIndex(TileT& tile, int index) {
    if constexpr (requires { tile.zeroBasedIndex = index; }) {
        tile.zeroBasedIndex = index;
    }
}

template <typename TileT>
void tileAssignTileMap(TileT& tile, TileMap* mapPtr) {
    if constexpr (requires { tile.tileMap = mapPtr; }) {
        tile.tileMap = mapPtr;
    } else if constexpr (requires { tile.setTileMap(mapPtr); }) {
        tile.setTileMap(mapPtr);
    }
}

template <typename TileT>
void tileAssignRuleset(TileT& tile, const models::ruleset::Ruleset* rulesetPtr) {
    if constexpr (requires { tile.ruleset = rulesetPtr; }) {
        tile.ruleset = rulesetPtr;
    } else if constexpr (requires {
                             tile.ruleset = const_cast<models::ruleset::Ruleset*>(rulesetPtr);
                         }) {
        tile.ruleset = const_cast<models::ruleset::Ruleset*>(rulesetPtr);
    } else if constexpr (requires { tile.setRuleset(rulesetPtr); }) {
        tile.setRuleset(rulesetPtr);
    } else if constexpr (requires { tile.setRuleset(*rulesetPtr); }) {
        if (rulesetPtr != nullptr) {
            tile.setRuleset(*rulesetPtr);
        }
    }
}

template <typename TileT>
void tileInitializeTransients(TileT& tile, bool setUnitCivTransients) {
    if constexpr (requires {
                      tile.setTerrainTransients();
                      tile.setUnitTransients(setUnitCivTransients);
                  }) {
        tile.setTerrainTransients();
        tile.setUnitTransients(setUnitCivTransients);
    } else if constexpr (requires { tile.setTerrainTransients(); }) {
        tile.setTerrainTransients();
    } else if constexpr (requires { tile.setTransients(); }) {
        tile.setTransients();
    }
}

template <typename TileT>
void tileInitializeOwnerTransients(TileT& tile, const TileMap::RuntimeHooks& hooks) {
    if constexpr (requires { tile.setOwnerTransients(); }) {
        tile.setOwnerTransients();
    } else if (hooks.setTileOwnerTransients) {
        hooks.setTileOwnerTransients(tile);
    }
}

template <typename TileT>
std::vector<tile::Tile*> tileNeighbors(const TileT& tile) {
    if constexpr (requires { tile.getNeighbors(); }) {
        auto raw = tile.getNeighbors();
        std::vector<tile::Tile*> out;
        if constexpr (requires { raw.size(); }) {
            out.reserve(raw.size());
        }
        for (auto&& n : raw) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else if constexpr (requires { std::begin(tile.neighbors); std::end(tile.neighbors); }) {
        std::vector<tile::Tile*> out;
        if constexpr (requires { tile.neighbors.size(); }) {
            out.reserve(tile.neighbors.size());
        }
        for (auto&& n : tile.neighbors) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else if constexpr (requires { tile.neighbors(); }) {
        auto raw = tile.neighbors();
        std::vector<tile::Tile*> out;
        for (auto&& n : raw) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(n)>>) {
                if (n != nullptr) {
                    out.push_back(const_cast<tile::Tile*>(n));
                }
            } else {
                out.push_back(const_cast<tile::Tile*>(&n));
            }
        }
        return out;
    } else {
        return {};
    }
}

template <typename TileT>
int computeTileUnitHeightFallback(const TileT& tile,
                                  const models::ruleset::Ruleset* rulesetPtr) {
    if (rulesetPtr == nullptr) return 0;
    int total = 0;
    auto accumulateTerrain = [&](const std::string& terrainName) {
        const auto* terrain = rulesetPtr->terrains.getPtr(terrainName);
        if (terrain == nullptr) return;
        for (const auto* unique :
             terrain->getMatchingUniques(models::ruleset::unique::UniqueType::VisibilityElevation)) {
            if (unique != nullptr && !unique->params.empty()) {
                if (auto val = gdx::str::toIntOrNull(unique->params[0])) {
                    total += *val;
                }
            }
        }
    };
    accumulateTerrain(tile.baseTerrain);
    if (auto nw = tileNaturalWonder(tile)) {
        accumulateTerrain(*nw);
    }
    for (const auto& feat : tile.terrainFeatures) {
        accumulateTerrain(feat);
    }
    return total;
}

template <typename TileT>
int tileUnitHeight(const TileT& tile, const models::ruleset::Ruleset* rulesetPtr) {
    if constexpr (requires { { tile.unitHeight } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.unitHeight);
    } else if constexpr (requires { { tile.unitHeight() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.unitHeight());
    } else if constexpr (requires { { tile.getUnitHeight() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.getUnitHeight());
    } else {
        return computeTileUnitHeightFallback(tile, rulesetPtr);
    }
}

template <typename TileT>
int tileTileHeight(const TileT& tile, const models::ruleset::Ruleset* rulesetPtr) {
    if constexpr (requires { { tile.tileHeight } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.tileHeight);
    } else if constexpr (requires { { tile.tileHeight() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.tileHeight());
    } else if constexpr (requires { { tile.getTileHeight() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.getTileHeight());
    } else {
        const int uHeight = tileUnitHeight(tile, rulesetPtr);
        if (rulesetPtr == nullptr) return uHeight;
        auto blocksLos = [&](const std::string& terrainName) -> bool {
            const auto* terrain = rulesetPtr->terrains.getPtr(terrainName);
            return terrain != nullptr &&
                   terrain->hasUnique(
                       models::ruleset::unique::UniqueType::BlocksLineOfSightAtSameElevation);
        };
        bool blocks = blocksLos(tile.baseTerrain);
        if (!blocks) {
            if (auto nw = tileNaturalWonder(tile)) {
                blocks = blocksLos(*nw);
            }
        }
        if (!blocks) {
            for (const auto& feat : tile.terrainFeatures) {
                if (blocksLos(feat)) {
                    blocks = true;
                    break;
                }
            }
        }
        return blocks ? uHeight + 1 : uHeight;
    }
}

template <typename TileT>
int tileAerialDistance(const TileMap& tileMap, const TileT& a, const TileT& b) {
    if constexpr (requires { { a.aerialDistanceTo(b) } -> std::convertible_to<int>; }) {
        return static_cast<int>(a.aerialDistanceTo(b));
    } else {
        const HexCoord& posA = a.position;
        const HexCoord& posB = b.position;
        const int xDelta = posA.x - posB.x;
        const int yDelta = posA.y - posB.y;
        const int distance =
            std::max({std::abs(xDelta), std::abs(yDelta), std::abs(xDelta - yDelta)});
        if (!tileMap.mapParameters.worldWrap || distance <= tileMap.width / 2) {
            return distance;
        }
        const HexCoord unwrappedB = tileMap.getUnwrappedPosition(posB);
        const int xDeltaW = posA.x - unwrappedB.x;
        const int yDeltaW = posA.y - unwrappedB.y;
        const int wrappedDistance =
            std::max({std::abs(xDeltaW), std::abs(yDeltaW), std::abs(xDeltaW - yDeltaW)});
        return std::min(distance, wrappedDistance);
    }
}

template <typename TileT>
std::unordered_set<std::string> tileRulesetIncompatibility(
    const TileT& tile,
    const models::ruleset::Ruleset& ruleset) {
    if constexpr (requires { tile.getRulesetIncompatibility(ruleset); }) {
        auto raw = tile.getRulesetIncompatibility(ruleset);
        std::unordered_set<std::string> out;
        for (const auto& item : raw) {
            out.insert(item);
        }
        return out;
    } else {
        std::unordered_set<std::string> out;
        if (!ruleset.terrains.contains(tile.baseTerrain)) {
            out.insert("Base terrain [" + tile.baseTerrain + "] does not exist in ruleset!");
        }
        for (const auto& feat : tile.terrainFeatures) {
            if (!ruleset.terrains.contains(feat)) {
                out.insert("Terrain feature [" + feat + "] does not exist in ruleset!");
            }
        }
        if (auto res = tileResourceName(tile)) {
            if (!ruleset.tileResources.contains(*res)) {
                out.insert("Resource [" + *res + "] does not exist in ruleset!");
            }
        }
        if constexpr (requires { tile.improvement; }) {
            if (auto imp = toOptionalString(tile.improvement)) {
                if (!ruleset.tileImprovements.contains(*imp)) {
                    out.insert("Improvement [" + *imp + "] does not exist in ruleset!");
                }
            }
        }
        if (auto nw = tileNaturalWonder(tile)) {
            if (!ruleset.terrains.contains(*nw)) {
                out.insert("Natural Wonder [" + *nw + "] does not exist in ruleset!");
            }
        }
        return out;
    }
}

template <typename TileT>
void tileRemoveMissingTerrainModReferences(TileT& tile,
                                           const models::ruleset::Ruleset& ruleset) {
    if constexpr (requires { tile.removeMissingTerrainModReferences(ruleset); }) {
        tile.removeMissingTerrainModReferences(ruleset);
    } else {
        std::vector<std::string> validFeatures;
        validFeatures.reserve(tile.terrainFeatures.size());
        for (const auto& feat : tile.terrainFeatures) {
            if (ruleset.terrains.contains(feat)) {
                validFeatures.push_back(feat);
            }
        }
        if constexpr (requires { tile.terrainFeatures = std::move(validFeatures); }) {
            tile.terrainFeatures = std::move(validFeatures);
        } else if constexpr (requires { tile.setTerrainFeatures(validFeatures); }) {
            tile.setTerrainFeatures(validFeatures);
        }

        if (auto res = tileResourceName(tile)) {
            if (!ruleset.tileResources.contains(*res)) {
                if constexpr (requires { tile.resource; }) {
                    assignOptionalString(tile.resource, std::nullopt);
                }
            }
        }
        if constexpr (requires { tile.improvement; }) {
            if (auto imp = toOptionalString(tile.improvement)) {
                if (!ruleset.tileImprovements.contains(*imp)) {
                    assignOptionalString(tile.improvement, std::nullopt);
                }
            }
        }
        if constexpr (requires { tile.naturalWonder; }) {
            if (auto nw = toOptionalString(tile.naturalWonder)) {
                if (!ruleset.terrains.contains(*nw)) {
                    assignOptionalString(tile.naturalWonder, std::nullopt);
                }
            }
        }
    }
}

template <typename TileT>
std::shared_ptr<TileT> cloneTileToSharedPtr(const TileT& tile) {
    if constexpr (requires { tile.clone(); }) {
        auto cloned = tile.clone();
        using ClonedT = std::remove_cvref_t<decltype(cloned)>;
        if constexpr (std::is_same_v<ClonedT, std::shared_ptr<TileT>>) {
            return cloned;
        } else if constexpr (std::is_same_v<ClonedT, std::unique_ptr<TileT>>) {
            return std::shared_ptr<TileT>(std::move(cloned));
        } else if constexpr (std::is_pointer_v<ClonedT>) {
            return std::shared_ptr<TileT>(cloned);
        } else {
            return std::make_shared<TileT>(std::move(cloned));
        }
    } else if constexpr (std::is_copy_constructible_v<TileT>) {
        return std::make_shared<TileT>(tile);
    } else {
        auto out = std::make_shared<TileT>();
        out->position = tile.position;
        out->baseTerrain = tile.baseTerrain;
        if constexpr (requires { out->terrainFeatures = tile.terrainFeatures; }) {
            out->terrainFeatures = tile.terrainFeatures;
        }
        if constexpr (requires { out->resource = tile.resource; }) {
            out->resource = tile.resource;
        }
        if constexpr (requires { out->improvement = tile.improvement; }) {
            out->improvement = tile.improvement;
        }
        if constexpr (requires { out->roadStatus = tile.roadStatus; }) {
            out->roadStatus = tile.roadStatus;
        }
        out->hasBottomRightRiver = tile.hasBottomRightRiver;
        out->hasBottomRiver = tile.hasBottomRiver;
        out->hasBottomLeftRiver = tile.hasBottomLeftRiver;
        return out;
    }
}

template <typename TileT>
nlohmann::json tileToJson(const TileT& tile) {
    if constexpr (requires { { tile.toJson() } -> std::convertible_to<nlohmann::json>; }) {
        return tile.toJson();
    } else {
        nlohmann::json obj = nlohmann::json::object();
        obj["position"] = tile.position.toJson();
        obj["baseTerrain"] = tile.baseTerrain;
        if (!tile.terrainFeatures.empty()) {
            obj["terrainFeatures"] = tile.terrainFeatures;
        }
        if (auto res = tileResourceName(tile)) {
            obj["resource"] = *res;
        }
        if constexpr (requires { tile.improvement; }) {
            if (auto imp = toOptionalString(tile.improvement)) {
                obj["improvement"] = *imp;
            }
        }
        if constexpr (requires { tile.roadStatus; }) {
            if (tile.roadStatus != tile::RoadStatus::None) {
                obj["roadStatus"] = tile::RoadStatusUtil::toJson(tile.roadStatus);
            }
        }
        if (tile.hasBottomRightRiver) obj["hasBottomRightRiver"] = true;
        if (tile.hasBottomRiver) obj["hasBottomRiver"] = true;
        if (tile.hasBottomLeftRiver) obj["hasBottomLeftRiver"] = true;
        const int cont = tileGetContinent(tile);
        if (cont != -1) obj["continent"] = cont;
        return obj;
    }
}

template <typename TileT>
std::shared_ptr<TileT> tileFromJson(const nlohmann::json& elem) {
    if constexpr (requires { TileT::fromJson(elem); }) {
        auto parsed = TileT::fromJson(elem);
        using ParsedT = std::remove_cvref_t<decltype(parsed)>;
        if constexpr (std::is_same_v<ParsedT, std::shared_ptr<TileT>>) {
            return parsed;
        } else if constexpr (std::is_same_v<ParsedT, std::unique_ptr<TileT>>) {
            return std::shared_ptr<TileT>(std::move(parsed));
        } else {
            return std::make_shared<TileT>(std::move(parsed));
        }
    } else {
        auto t = std::make_shared<TileT>();
        const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(elem);
        if (!obj.is_object()) return t;

        if (obj.contains("position") && !obj.at("position").is_null()) {
            t->position = HexCoord::fromJson(obj.at("position"));
        }
        if (obj.contains("baseTerrain") && obj.at("baseTerrain").is_string()) {
            t->baseTerrain = obj.at("baseTerrain").get<std::string>();
        }
        if (obj.contains("terrainFeatures")) {
            const nlohmann::json* arr = &unciv::json::detail::unwrapGdxValue(obj.at("terrainFeatures"));
            if (arr->is_object() && arr->contains("items") && arr->at("items").is_array()) {
                arr = &arr->at("items");
            }
            if (arr->is_array()) {
                std::vector<std::string> features;
                for (const auto& f : *arr) {
                    const nlohmann::json& fv = unciv::json::detail::unwrapGdxValue(f);
                    if (fv.is_string()) features.push_back(fv.get<std::string>());
                }
                if constexpr (requires { t->terrainFeatures = std::move(features); }) {
                    t->terrainFeatures = std::move(features);
                }
            }
        }
        if constexpr (requires { t->resource; }) {
            if (obj.contains("resource") && obj.at("resource").is_string()) {
                assignOptionalString(t->resource, obj.at("resource").get<std::string>());
            }
        }
        if constexpr (requires { t->improvement; }) {
            if (obj.contains("improvement") && obj.at("improvement").is_string()) {
                assignOptionalString(t->improvement, obj.at("improvement").get<std::string>());
            }
        }
        if constexpr (requires { t->roadStatus; }) {
            if (obj.contains("roadStatus") && !obj.at("roadStatus").is_null()) {
                t->roadStatus = tile::RoadStatusUtil::fromJson(obj.at("roadStatus"));
            }
        }
        if (obj.contains("hasBottomRightRiver") && obj.at("hasBottomRightRiver").is_boolean()) {
            t->hasBottomRightRiver = obj.at("hasBottomRightRiver").get<bool>();
        }
        if (obj.contains("hasBottomRiver") && obj.at("hasBottomRiver").is_boolean()) {
            t->hasBottomRiver = obj.at("hasBottomRiver").get<bool>();
        }
        if (obj.contains("hasBottomLeftRiver") && obj.at("hasBottomLeftRiver").is_boolean()) {
            t->hasBottomLeftRiver = obj.at("hasBottomLeftRiver").get<bool>();
        }
        if (obj.contains("continent") && obj.at("continent").is_number_integer()) {
            const int cont = obj.at("continent").get<int>();
            if constexpr (requires { t->continent = cont; }) {
                t->continent = cont;
            } else if (cont >= 0) {
                tileSetContinent(*t, cont);
            }
        }
        return t;
    }
}

template <typename TileT>
std::vector<mapunit::MapUnit*> tileGetUnits(TileT& tile, const TileMap::RuntimeHooks& hooks) {
    if (hooks.getTileUnits) {
        return hooks.getTileUnits(tile);
    }
    if constexpr (requires { tile.getUnits(); }) {
        auto raw = tile.getUnits();
        std::vector<mapunit::MapUnit*> out;
        for (auto&& u : raw) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(u)>>) {
                if (u != nullptr) out.push_back(u);
            } else if constexpr (requires { u.get(); }) {
                if (u != nullptr) out.push_back(u.get());
            } else {
                out.push_back(&u);
            }
        }
        return out;
    } else {
        return {};
    }
}

template <typename TileT>
const TileMap* tileGetTileMapPtr(const TileT& tile) {
    if constexpr (requires { tile.tileMap; }) {
        using FieldT = std::remove_cvref_t<decltype(tile.tileMap)>;
        if constexpr (std::is_pointer_v<FieldT>) {
            return tile.tileMap;
        } else {
            return &tile.tileMap;
        }
    } else {
        return nullptr;
    }
}

const nlohmann::json* unwrapJsonArray(const nlohmann::json& j, const char* key) {
    if (!j.is_object() || !j.contains(key) || j.at(key).is_null()) {
        return nullptr;
    }
    const nlohmann::json* node = &unciv::json::detail::unwrapGdxValue(j.at(key));
    if (node->is_object() && node->contains("items") && node->at("items").is_array()) {
        node = &node->at("items");
    }
    return node->is_array() ? node : nullptr;
}

int squareSum(const HexCoord& hexCoord) noexcept {
    return hexCoord.x * hexCoord.x + hexCoord.y * hexCoord.y;
}

} // namespace

// --- StartingLocation ---

const std::string& TileMap::StartingLocation::usageLabel(Usage u) {
    static const std::string kNone = "None";
    static const std::string kPlayer = "Player";
    static const std::string kHuman = "Human";
    switch (u) {
        case Usage::Normal:
            return kNone;
        case Usage::Player:
            return kPlayer;
        case Usage::Human:
            return kHuman;
    }
    return kPlayer;
}

const std::string& TileMap::StartingLocation::usageName(Usage u) {
    static const std::string kNormal = "Normal";
    static const std::string kPlayer = "Player";
    static const std::string kHuman = "Human";
    switch (u) {
        case Usage::Normal:
            return kNormal;
        case Usage::Player:
            return kPlayer;
        case Usage::Human:
            return kHuman;
    }
    return kPlayer;
}

TileMap::StartingLocation::Usage TileMap::StartingLocation::usageFromString(
    std::string_view value) {
    if (value == "Normal" || value == "None") return Usage::Normal;
    if (value == "Human") return Usage::Human;
    return Usage::Player;
}

nlohmann::json TileMap::StartingLocation::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["position"] = position.toJson();
    obj["nation"] = nation;
    obj["usage"] = usageName(usage);
    return obj;
}

TileMap::StartingLocation TileMap::StartingLocation::fromJson(const nlohmann::json& j) {
    StartingLocation loc;
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return loc;
    }
    if (obj.contains("position") && !obj.at("position").is_null()) {
        loc.position = HexCoord::fromJson(obj.at("position"));
    }
    if (obj.contains("nation") && !obj.at("nation").is_null()) {
        const nlohmann::json& natVal = unciv::json::detail::unwrapGdxValue(obj.at("nation"));
        if (natVal.is_string()) {
            loc.nation = natVal.get<std::string>();
        }
    }
    if (obj.contains("usage") && !obj.at("usage").is_null()) {
        const nlohmann::json& useVal = unciv::json::detail::unwrapGdxValue(obj.at("usage"));
        if (useVal.is_string()) {
            loc.usage = usageFromString(useVal.get_ref<const std::string&>());
        }
    }
    return loc;
}

// --- TerrainListData ---

const TileMap::TerrainListData TileMap::TerrainListData::EMPTY{};

const TileMap::TerrainListData& TileMap::TerrainListData::empty() {
    static const TerrainListData kEmpty{};
    return kEmpty;
}

bool TileMap::TerrainListData::operator==(const TerrainListData& other) const {
    return uniques == other.uniques && terrainNameSet == other.terrainNameSet;
}

// --- TerrainUniqueMapCache ---

std::size_t TileMap::TerrainUniqueMapCache::StringListHash::operator()(
    const std::vector<std::string>& list) const noexcept {
    std::size_t seed = list.size();
    const std::hash<std::string> hasher;
    for (const auto& item : list) {
        const std::size_t h = hasher(item);
        seed ^= h + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    }
    return seed;
}

TileMap::TerrainUniqueMapCache::TerrainUniqueMapCache()
    : state_(std::make_shared<State>()) {}

bool TileMap::TerrainUniqueMapCache::contains(const std::vector<std::string>& key) const {
    std::lock_guard<std::mutex> lock(state_->mtx);
    return state_->map.find(key) != state_->map.end();
}

std::optional<TileMap::TerrainListData> TileMap::TerrainUniqueMapCache::get(
    const std::vector<std::string>& key) const {
    std::lock_guard<std::mutex> lock(state_->mtx);
    const auto it = state_->map.find(key);
    if (it == state_->map.end()) return std::nullopt;
    return it->second;
}

void TileMap::TerrainUniqueMapCache::put(const std::vector<std::string>& key,
                                         TerrainListData value) {
    std::lock_guard<std::mutex> lock(state_->mtx);
    state_->map.insert_or_assign(key, std::move(value));
}

void TileMap::TerrainUniqueMapCache::clear() {
    std::lock_guard<std::mutex> lock(state_->mtx);
    state_->map.clear();
    state_->sharedPayloads.clear();
}

std::size_t TileMap::TerrainUniqueMapCache::size() const {
    std::lock_guard<std::mutex> lock(state_->mtx);
    return std::max(state_->map.size(), state_->sharedPayloads.size());
}

bool TileMap::TerrainUniqueMapCache::empty() const {
    std::lock_guard<std::mutex> lock(state_->mtx);
    return state_->map.empty() && state_->sharedPayloads.empty();
}

std::shared_ptr<const void> TileMap::TerrainUniqueMapCache::getOrPutSharedPayload(
    const std::vector<std::string>& key,
    const std::function<std::shared_ptr<const void>()>& factory) {
    {
        std::lock_guard<std::mutex> lock(state_->mtx);
        const auto it = state_->sharedPayloads.find(key);
        if (it != state_->sharedPayloads.end()) {
            return it->second;
        }
    }
    std::shared_ptr<const void> computed = factory ? factory() : nullptr;
    std::lock_guard<std::mutex> lock(state_->mtx);
    auto [it, inserted] = state_->sharedPayloads.emplace(key, std::move(computed));
    (void)inserted;
    return it->second;
}

// --- Preview ---

std::vector<std::string> TileMap::Preview::getDeclaredNations() const {
    gdx::OrderedSet<std::string> seen;
    for (const auto& loc : startingLocations) {
        if (loc.usage != StartingLocation::Usage::Normal) {
            seen.insert(loc.nation);
        }
    }
    return seen.toVector();
}

std::vector<std::string> TileMap::Preview::getNationsForHumanPlayer() const {
    gdx::OrderedSet<std::string> seen;
    for (const auto& loc : startingLocations) {
        if (loc.usage == StartingLocation::Usage::Human) {
            seen.insert(loc.nation);
        }
    }
    return seen.toVector();
}

nlohmann::json TileMap::Preview::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["mapParameters"] = mapParameters.toJson();
    nlohmann::json startsArr = nlohmann::json::array();
    for (const auto& loc : startingLocations) {
        startsArr.push_back(loc.toJson());
    }
    obj["startingLocations"] = std::move(startsArr);
    return obj;
}

TileMap::Preview TileMap::Preview::fromJson(const nlohmann::json& j) {
    Preview preview;
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return preview;
    }
    if (obj.contains("mapParameters") && !obj.at("mapParameters").is_null()) {
        preview.mapParameters = MapParameters::fromJson(obj.at("mapParameters"));
    }
    if (const nlohmann::json* startsArr = unwrapJsonArray(obj, "startingLocations")) {
        preview.startingLocations.reserve(startsArr->size());
        for (const auto& elem : *startsArr) {
            preview.startingLocations.push_back(StartingLocation::fromJson(elem));
        }
    }
    return preview;
}

// --- RuntimeHooks ---

void TileMap::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileMapHooksMutex());
    tileMapHooksSlot() = std::move(hooks);
}

TileMap::RuntimeHooks TileMap::getRuntimeHooks() {
    return currentTileMapHooks();
}

void TileMap::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileMapHooksMutex());
    tileMapHooksSlot() = RuntimeHooks{};
}

void TileMap::registerRuntimeHooks() {
    // 1. TileMap -> Tile hooks (all 17 TileMap callbacks declared in tile::Tile::RuntimeHooks)
    {
        auto tileHooks = tile::Tile::getRuntimeHooks();
        if (!tileHooks.getTileMapViewableTiles) {
            tileHooks.getTileMapViewableTiles =
                [](const TileMap& tileMap, const HexCoord& pos, int distance) {
                return const_cast<TileMap&>(tileMap).getViewableTiles(pos, distance);
            };
        }
        if (!tileHooks.getTileMapTilesInDistance) {
            tileHooks.getTileMapTilesInDistance =
                [](const TileMap& tileMap, const HexCoord& pos, int distance) {
                return const_cast<TileMap&>(tileMap).getTilesInDistance(pos, distance);
            };
        }
        if (!tileHooks.getTileMapTilesInDistanceRange) {
            tileHooks.getTileMapTilesInDistanceRange =
                [](const TileMap& tileMap, const HexCoord& pos, int minDistance, int maxDistance) {
                return const_cast<TileMap&>(tileMap).getTilesInDistanceRange(
                    pos, minDistance, maxDistance);
            };
        }
        if (!tileHooks.getTileMapTilesAtDistance) {
            tileHooks.getTileMapTilesAtDistance =
                [](const TileMap& tileMap, const HexCoord& pos, int distance) {
                return const_cast<TileMap&>(tileMap).getTilesAtDistance(pos, distance);
            };
        }
        if (!tileHooks.forEachTileMapTileInDistance) {
            tileHooks.forEachTileMapTileInDistance =
                [](const TileMap& tileMap, const HexCoord& pos, int distance,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileInDistance(pos, distance, op);
            };
        }
        if (!tileHooks.forEachTileMapTileInDistanceFiltered) {
            tileHooks.forEachTileMapTileInDistanceFiltered =
                [](const TileMap& tileMap, const HexCoord& pos, int distance,
                   const std::function<bool(const tile::Tile&)>& filter,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileInDistance(pos, distance, filter, op);
            };
        }
        if (!tileHooks.forEachTileMapTileInDistanceRange) {
            tileHooks.forEachTileMapTileInDistanceRange =
                [](const TileMap& tileMap, const HexCoord& pos, int minDistance, int maxDistance,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileInDistanceRange(
                    pos, minDistance, maxDistance, op);
            };
        }
        if (!tileHooks.forEachTileMapTileInDistanceRangeFiltered) {
            tileHooks.forEachTileMapTileInDistanceRangeFiltered =
                [](const TileMap& tileMap, const HexCoord& pos, int minDistance, int maxDistance,
                   const std::function<bool(const tile::Tile&)>& filter,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileInDistanceRange(
                    pos, minDistance, maxDistance, filter, op);
            };
        }
        if (!tileHooks.forEachTileMapTileAtDistance) {
            tileHooks.forEachTileMapTileAtDistance =
                [](const TileMap& tileMap, const HexCoord& pos, int distance,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileAtDistance(pos, distance, op);
            };
        }
        if (!tileHooks.forEachTileMapTileAtDistanceFiltered) {
            tileHooks.forEachTileMapTileAtDistanceFiltered =
                [](const TileMap& tileMap, const HexCoord& pos, int distance,
                   const std::function<bool(const tile::Tile&)>& filter,
                   const std::function<void(tile::Tile&)>& op) {
                const_cast<TileMap&>(tileMap).forEachTileAtDistance(pos, distance, filter, op);
            };
        }
        if (!tileHooks.getTileMapParameters) {
            tileHooks.getTileMapParameters =
                [](const TileMap& tileMap) -> const MapParameters* {
                return &tileMap.mapParameters;
            };
        }
        if (!tileHooks.getTileMapWidth) {
            tileHooks.getTileMapWidth = [](const TileMap& tileMap) -> int {
                return tileMap.width;
            };
        }
        if (!tileHooks.getTileMapUnwrappedPosition) {
            tileHooks.getTileMapUnwrappedPosition =
                [](const TileMap& tileMap, const HexCoord& pos) -> HexCoord {
                return tileMap.getUnwrappedPosition(pos);
            };
        }
        if (!tileHooks.getNeighborTileClockPosition) {
            tileHooks.getNeighborTileClockPosition =
                [](const TileMap& tileMap, const tile::Tile& tile,
                   const tile::Tile& otherTile) -> int {
                return tileMap.getNeighborTileClockPosition(tile, otherTile);
            };
        }
        if (!tileHooks.tileMapHasGameInfo) {
            tileHooks.tileMapHasGameInfo = [](const TileMap& tileMap) -> bool {
                return tileMap.hasGameInfo();
            };
        }
        if (!tileHooks.getTileMapGameInfo) {
            tileHooks.getTileMapGameInfo = [](const TileMap& tileMap) -> GameInfo* {
                return tileMap.gameInfo;
            };
        }
        if (!tileHooks.getOrPutTileUniqueMapCache) {
            tileHooks.getOrPutTileUniqueMapCache =
                [](TileMap& tileMap,
                   const std::vector<std::string>& terrainNameList,
                   const std::function<std::shared_ptr<const tile::TerrainListData>()>& factory)
                    -> std::shared_ptr<const tile::TerrainListData> {
                const std::shared_ptr<const void> erased =
                    tileMap.tileUniqueMapCache.getOrPutSharedPayload(
                        terrainNameList,
                        [&factory]() -> std::shared_ptr<const void> {
                            return std::static_pointer_cast<const void>(
                                factory ? factory() : tile::TerrainListData::emptyPtr());
                        });
                return std::static_pointer_cast<const tile::TerrainListData>(erased);
            };
        }
        tile::Tile::setRuntimeHooks(std::move(tileHooks));
    }

    // 2. HexMath hooks
    {
        auto hexHooks = HexMath::getRuntimeHooks();
        if (!hexHooks.getTileZeroBasedIndex) {
            hexHooks.getTileZeroBasedIndex = [](const tile::Tile& tile) -> int {
                return tileZeroBasedIndex(tile);
            };
        }
        if (!hexHooks.getNeighborTileClockPosition) {
            hexHooks.getNeighborTileClockPosition =
                [](const tile::Tile& tile, const tile::Tile& neighbor) -> int {
                const TileMap* mapPtr = tileGetTileMapPtr(tile);
                if (mapPtr == nullptr) return -1;
                return mapPtr->getNeighborTileClockPosition(tile, neighbor);
            };
        }
        HexMath::setRuntimeHooks(std::move(hexHooks));
    }

    // 3. OdTerrainUtil hooks
    {
        auto odHooks = OdTerrainUtil::getRuntimeHooks();
        if (!odHooks.getTileBaseTerrain) {
            odHooks.getTileBaseTerrain = [](const tile::Tile& tile) -> std::string {
                return tile.baseTerrain;
            };
        }
        if (!odHooks.getTileTerrainFeatures) {
            odHooks.getTileTerrainFeatures =
                [](const tile::Tile& tile) -> std::vector<std::string> {
                return tile.terrainFeatures;
            };
        }
        OdTerrainUtil::setRuntimeHooks(std::move(odHooks));
    }

    // 4. RouteNode hooks
    {
        auto routeHooks = pathingmap::RouteNode::getRuntimeHooks();
        if (!routeHooks.getTileZeroBasedIndex) {
            routeHooks.getTileZeroBasedIndex = [](const tile::Tile& tile) -> std::int32_t {
                return static_cast<std::int32_t>(tileZeroBasedIndex(tile));
            };
        }
        if (!routeHooks.getTileMapSize) {
            routeHooks.getTileMapSize = [](const tile::Tile& tile) -> std::int32_t {
                const TileMap* mapPtr = tileGetTileMapPtr(tile);
                return mapPtr != nullptr ? static_cast<std::int32_t>(mapPtr->tileList.size()) : 0;
            };
        }
        if (!routeHooks.getNeighborTileClockPosition) {
            routeHooks.getNeighborTileClockPosition =
                [](const tile::Tile& tile, const tile::Tile& parentTile) -> std::int32_t {
                const TileMap* mapPtr = tileGetTileMapPtr(tile);
                if (mapPtr == nullptr) return -1;
                return static_cast<std::int32_t>(
                    mapPtr->getNeighborTileClockPosition(tile, parentTile));
            };
        }
        if (!routeHooks.getTileByIndex) {
            routeHooks.getTileByIndex = [](const TileMap& tileMap,
                                           std::int32_t tileIdx) -> tile::Tile* {
                if (tileIdx < 0 || static_cast<std::size_t>(tileIdx) >= tileMap.tileList.size()) {
                    return nullptr;
                }
                return tileMap.tileList[static_cast<std::size_t>(tileIdx)].get();
            };
        }
        if (!routeHooks.getClockPositionNeighborTile) {
            routeHooks.getClockPositionNeighborTile =
                [](const TileMap& tileMap, const tile::Tile& tile,
                   std::int32_t clockPosition) -> tile::Tile* {
                return const_cast<tile::Tile*>(
                    tileMap.getClockPositionNeighborTile(tile, static_cast<int>(clockPosition)));
            };
        }
        pathingmap::RouteNode::setRuntimeHooks(std::move(routeHooks));
    }

    // 5. TileResource hooks
    {
        auto resHooks = models::ruleset::tile::TileResource::getRuntimeHooks();
        if (!resHooks.getTileMapContinentsSortedBySize) {
            resHooks.getTileMapContinentsSortedBySize =
                [](const tile::Tile& tile) -> std::vector<int> {
                const TileMap* mapPtr = tileGetTileMapPtr(tile);
                return mapPtr != nullptr ? mapPtr->continentsSortedBySize : std::vector<int>{};
            };
        }
        if (!resHooks.getTileContinent) {
            resHooks.getTileContinent = [](const tile::Tile& tile) -> int {
                return tileGetContinent(tile);
            };
        }
        models::ruleset::tile::TileResource::setRuntimeHooks(std::move(resHooks));
    }
}

// --- Constructors & Rule of 5 ---

TileMap::TileMap(int initialCapacity) {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { TileMap::registerRuntimeHooks(); });
    if (initialCapacity > 0) {
        tileList.reserve(static_cast<std::size_t>(initialCapacity));
    }
}

TileMap::TileMap(int radius, const models::ruleset::Ruleset& rulesetRef, bool worldWrap)
    : TileMap(HexMath::getNumberOfTilesInHexagon(radius)) {
    startingLocations.clear();
    const std::string firstAvailableLandTerrain =
        getInitializationTerrain(rulesetRef, models::ruleset::tile::TerrainType::Land);
    for (const HexCoord& vector : HexMath::getHexCoordsInDistance(HexCoord::Zero, radius, worldWrap)) {
        auto tile = std::make_shared<tile::Tile>();
        tile->position = vector.asSerializable();
        tile->baseTerrain = firstAvailableLandTerrain;
        tileList.push_back(std::move(tile));
    }
    setTransients(&rulesetRef);
}

TileMap::TileMap(int widthVal,
                 int heightVal,
                 const models::ruleset::Ruleset& rulesetRef,
                 bool worldWrap)
    : TileMap(widthVal * heightVal) {
    startingLocations.clear();
    const std::string firstAvailableLandTerrain =
        getInitializationTerrain(rulesetRef, models::ruleset::tile::TerrainType::Land);

    // world-wrap maps must always have an even width, so round down
    const int wrapAdjustedWidth = (worldWrap && widthVal % 2 != 0) ? widthVal - 1 : widthVal;

    // Even widths will have coordinates ranging -x..(x-1), not -x..x, which is always an odd-sized range
    // e.g. w=4 -> -2..1, w=5 -> -2..2, w=6 -> -3..2, w=7 -> -3..3
    for (int column = -wrapAdjustedWidth / 2; column <= (wrapAdjustedWidth - 1) / 2; ++column) {
        for (int row = -heightVal / 2; row <= (heightVal - 1) / 2; ++row) {
            auto tile = std::make_shared<tile::Tile>();
            tile->position = HexMath::getTileCoordsFromColumnRow(column, row).asSerializable();
            tile->baseTerrain = firstAvailableLandTerrain;
            tileList.push_back(std::move(tile));
        }
    }

    setTransients(&rulesetRef);
}

TileMap::TileMap(const TileMap& other)
    : mapParameters(other.mapParameters),
      startingLocations(other.startingLocations),
      description(other.description),
      gameInfo(other.gameInfo),
      ruleset(other.ruleset),
      tileUniqueMapCache(other.tileUniqueMapCache),
      leftX(other.leftX),
      bottomY(other.bottomY),
      width(other.width),
      continentSizes(other.continentSizes),
      continentsSortedBySize(other.continentsSortedBySize) {
    tileList.reserve(other.tileList.size());
    for (const auto& t : other.tileList) {
        if (t) {
            tileList.push_back(cloneTileToSharedPtr(*t));
        }
    }
    if (!other.tileMatrix.empty()) {
        rebuildTransientPointersAfterCopy();
    } else {
        rebindTileMapPointers();
    }
}

TileMap& TileMap::operator=(const TileMap& other) {
    if (this == &other) return *this;
    TileMap copied(other);
    *this = std::move(copied);
    return *this;
}

TileMap::TileMap(TileMap&& other) noexcept
    : mapParameters(std::move(other.mapParameters)),
      tileList(std::move(other.tileList)),
      startingLocations(std::move(other.startingLocations)),
      description(std::move(other.description)),
      gameInfo(other.gameInfo),
      ruleset(other.ruleset),
      tileUniqueMapCache(std::move(other.tileUniqueMapCache)),
      tileMatrix(std::move(other.tileMatrix)),
      leftX(other.leftX),
      bottomY(other.bottomY),
      width(other.width),
      startingLocationsByNation(std::move(other.startingLocationsByNation)),
      continentSizes(std::move(other.continentSizes)),
      continentsSortedBySize(std::move(other.continentsSortedBySize)),
      lazyCache_(std::move(other.lazyCache_)) {
    other.gameInfo = nullptr;
    other.ruleset = nullptr;
    other.leftX = 0;
    other.bottomY = 0;
    other.width = 0;
    rebindTileMapPointers();
}

TileMap& TileMap::operator=(TileMap&& other) noexcept {
    if (this == &other) return *this;
    mapParameters = std::move(other.mapParameters);
    tileList = std::move(other.tileList);
    startingLocations = std::move(other.startingLocations);
    description = std::move(other.description);
    gameInfo = other.gameInfo;
    ruleset = other.ruleset;
    tileUniqueMapCache = std::move(other.tileUniqueMapCache);
    tileMatrix = std::move(other.tileMatrix);
    leftX = other.leftX;
    bottomY = other.bottomY;
    width = other.width;
    startingLocationsByNation = std::move(other.startingLocationsByNation);
    continentSizes = std::move(other.continentSizes);
    continentsSortedBySize = std::move(other.continentsSortedBySize);
    lazyCache_ = std::move(other.lazyCache_);

    other.gameInfo = nullptr;
    other.ruleset = nullptr;
    other.leftX = 0;
    other.bottomY = 0;
    other.width = 0;
    rebindTileMapPointers();
    return *this;
}

TileMap::~TileMap() = default;

void TileMap::rebindTileMapPointers() noexcept {
    for (const auto& t : tileList) {
        if (t) {
            tileAssignTileMap(*t, this);
        }
    }
}

void TileMap::rebuildTransientPointersAfterCopy() {
    tileMatrix.clear();
    startingLocationsByNation.clear();
    if (tileList.empty()) return;

    int topY = std::numeric_limits<int>::min();
    int minY = std::numeric_limits<int>::max();
    int rightX = std::numeric_limits<int>::min();
    int minX = std::numeric_limits<int>::max();
    for (const auto& t : tileList) {
        if (!t) continue;
        topY = std::max(topY, t->position.y);
        minY = std::min(minY, t->position.y);
        rightX = std::max(rightX, t->position.x);
        minX = std::min(minX, t->position.x);
    }
    bottomY = minY;
    leftX = minX;

    const std::size_t colCount = static_cast<std::size_t>(rightX - leftX + 1);
    const std::size_t rowCount = static_cast<std::size_t>(topY - bottomY + 1);
    tileMatrix.assign(colCount, std::vector<tile::Tile*>(rowCount, nullptr));

    for (std::size_t i = 0; i < tileList.size(); ++i) {
        tile::Tile* ptr = tileList[i].get();
        if (ptr == nullptr) continue;
        tileMatrix[static_cast<std::size_t>(ptr->position.x - leftX)]
                  [static_cast<std::size_t>(ptr->position.y - bottomY)] = ptr;
        tileAssignTileMap(*ptr, this);
        tileAssignZeroBasedIndex(*ptr, static_cast<int>(i));
        if (ruleset != nullptr) {
            tileAssignRuleset(*ptr, ruleset);
        }
        ptr->invalidateNeighborsCache();
    }
    if (!startingLocations.empty()) {
        setStartingLocationsTransients();
    }
}

// --- Lazy Transient Properties ---

int TileMap::maxLatitude() const {
    if (!lazyCache_.maxLatitude.has_value()) {
        if (tileList.empty()) {
            lazyCache_.maxLatitude = 0;
        } else {
            int maxLat = 0;
            for (const auto& t : tileList) {
                if (t) {
                    maxLat = std::max(maxLat, std::abs(tileLatitude(*t)));
                }
            }
            lazyCache_.maxLatitude = maxLat;
        }
    }
    return *lazyCache_.maxLatitude;
}

int TileMap::maxLongitude() const {
    if (!lazyCache_.maxLongitude.has_value()) {
        if (tileList.empty()) {
            lazyCache_.maxLongitude = 0;
        } else {
            int maxLon = 0;
            for (const auto& t : tileList) {
                if (t) {
                    maxLon = std::max(maxLon, std::abs(tileLongitude(*t)));
                }
            }
            lazyCache_.maxLongitude = maxLon;
        }
    }
    return *lazyCache_.maxLongitude;
}

const gdx::OrderedSet<std::string>& TileMap::naturalWonders() const {
    if (!lazyCache_.naturalWonders.has_value()) {
        gdx::OrderedSet<std::string> set;
        for (const auto& t : tileList) {
            if (t && tileIsNaturalWonder(*t)) {
                if (auto nw = tileNaturalWonder(*t)) {
                    set.insert(*nw);
                }
            }
        }
        lazyCache_.naturalWonders = std::move(set);
    }
    return *lazyCache_.naturalWonders;
}

const gdx::OrderedSet<std::string>& TileMap::resources() const {
    if (!lazyCache_.resources.has_value()) {
        gdx::OrderedSet<std::string> set;
        for (const auto& t : tileList) {
            if (t) {
                if (auto res = tileResourceName(*t)) {
                    set.insert(*res);
                }
            }
        }
        lazyCache_.resources = std::move(set);
    }
    return *lazyCache_.resources;
}

const gdx::OrderedSet<const models::ruleset::tile::TileResource*>& TileMap::resourceObjects()
    const {
    if (!lazyCache_.resourceObjects.has_value()) {
        gdx::OrderedSet<const models::ruleset::tile::TileResource*> set;
        for (const auto& t : tileList) {
            if (t) {
                if (const auto* obj = tileResourceObject(*t, ruleset)) {
                    set.insert(obj);
                }
            }
        }
        lazyCache_.resourceObjects = std::move(set);
    }
    return *lazyCache_.resourceObjects;
}

void TileMap::invalidateLazyCaches() const noexcept {
    lazyCache_.clear();
}

// --- Operators and Standards ---

TileMap TileMap::clone() const {
    TileMap toReturn(static_cast<int>(tileList.size()));
    for (const auto& t : tileList) {
        if (t) {
            toReturn.tileList.push_back(cloneTileToSharedPtr(*t));
        }
    }
    toReturn.mapParameters = mapParameters;
    toReturn.ruleset = ruleset;

    // Note during normal play this is empty. Supported for MapEditorScreen.getMapCloneForSave.
    toReturn.startingLocations.clear();
    toReturn.startingLocations.reserve(startingLocations.size());
    toReturn.startingLocations.insert(toReturn.startingLocations.end(),
                                      startingLocations.begin(),
                                      startingLocations.end());

    toReturn.description = description;
    toReturn.tileUniqueMapCache = tileUniqueMapCache;

    return toReturn;
}

bool TileMap::contains(const gdx::Vector2& vector) const {
    return contains(static_cast<int>(vector.x), static_cast<int>(vector.y));
}

bool TileMap::contains(const HexCoord& hexCoord) const {
    return contains(hexCoord.x, hexCoord.y);
}

bool TileMap::contains(int x, int y) const {
    return getOrNull(x, y) != nullptr;
}

tile::Tile& TileMap::get(const gdx::Vector2& vector) {
    return get(static_cast<int>(vector.x), static_cast<int>(vector.y));
}

const tile::Tile& TileMap::get(const gdx::Vector2& vector) const {
    return get(static_cast<int>(vector.x), static_cast<int>(vector.y));
}

tile::Tile& TileMap::get(const HexCoord& hexCoord) {
    return get(hexCoord.x, hexCoord.y);
}

const tile::Tile& TileMap::get(const HexCoord& hexCoord) const {
    return get(hexCoord.x, hexCoord.y);
}

tile::Tile& TileMap::get(int x, int y) {
    tile::Tile* tile = getOrNull(x, y);
    if (tile == nullptr) {
        throw std::out_of_range("TileMap::get: no tile at (" + std::to_string(x) + "," +
                                std::to_string(y) + ")");
    }
    return *tile;
}

const tile::Tile& TileMap::get(int x, int y) const {
    const tile::Tile* tile = getOrNull(x, y);
    if (tile == nullptr) {
        throw std::out_of_range("TileMap::get: no tile at (" + std::to_string(x) + "," +
                                std::to_string(y) + ")");
    }
    return *tile;
}

tile::Tile* TileMap::getOrNull(int x, int y) {
    const int xi = x - leftX;
    const int yi = y - bottomY;
    if (xi < 0 || static_cast<std::size_t>(xi) >= tileMatrix.size()) {
        return nullptr;
    }
    const auto& col = tileMatrix[static_cast<std::size_t>(xi)];
    if (yi < 0 || static_cast<std::size_t>(yi) >= col.size()) {
        return nullptr;
    }
    return col[static_cast<std::size_t>(yi)];
}

const tile::Tile* TileMap::getOrNull(int x, int y) const {
    const int xi = x - leftX;
    const int yi = y - bottomY;
    if (xi < 0 || static_cast<std::size_t>(xi) >= tileMatrix.size()) {
        return nullptr;
    }
    const auto& col = tileMatrix[static_cast<std::size_t>(xi)];
    if (yi < 0 || static_cast<std::size_t>(yi) >= col.size()) {
        return nullptr;
    }
    return col[static_cast<std::size_t>(yi)];
}

// --- Pure Functions ---

std::vector<tile::Tile*> TileMap::getTilesInDistance(const HexCoord& origin, int distance) {
    return getTilesInDistanceRange(origin, 0, distance);
}

std::vector<const tile::Tile*> TileMap::getTilesInDistance(const HexCoord& origin,
                                                           int distance) const {
    return getTilesInDistanceRange(origin, 0, distance);
}

std::vector<tile::Tile*> TileMap::getTilesInDistanceRange(const HexCoord& origin,
                                                          int minDistance,
                                                          int maxDistance) {
    std::vector<tile::Tile*> result;
    for (int d = minDistance; d <= maxDistance; ++d) {
        auto ring = getTilesAtDistance(origin, d);
        result.insert(result.end(), ring.begin(), ring.end());
    }
    return result;
}

std::vector<const tile::Tile*> TileMap::getTilesInDistanceRange(const HexCoord& origin,
                                                                int minDistance,
                                                                int maxDistance) const {
    std::vector<const tile::Tile*> result;
    for (int d = minDistance; d <= maxDistance; ++d) {
        auto ring = getTilesAtDistance(origin, d);
        result.insert(result.end(), ring.begin(), ring.end());
    }
    return result;
}

std::vector<tile::Tile*> TileMap::getTilesAtDistance(const HexCoord& origin, int distance) {
    std::vector<tile::Tile*> result;
    if (distance <= 0) {
        result.push_back(&get(origin));
        return result;
    }

    result.reserve(static_cast<std::size_t>(distance) * 6);
    const int centerX = origin.x;
    const int centerY = origin.y;

    // Start from 6 o'clock point which means (-distance, -distance) away from the center point
    int currentX = centerX - distance;
    int currentY = centerY - distance;

    auto pushIfExists = [&](int x, int y) {
        if (tile::Tile* t = getIfTileExistsOrNull(x, y)) {
            result.push_back(t);
        }
    };

    for (int step = 0; step < distance; ++step) { // From 6 to 8
        pushIfExists(currentX, currentY);
        // Opposite side of the clock: 2*origin - current = origin + delta
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentX += 1; // upwards to the left, towards 8 o'clock
    }
    for (int step = 0; step < distance; ++step) { // 8 to 10
        pushIfExists(currentX, currentY);
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentX += 1;
        currentY += 1; // up the left side of the hexagon (+1, +1)
    }
    for (int step = 0; step < distance; ++step) { // 10 to 12
        pushIfExists(currentX, currentY);
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentY += 1; // up the top-left side of the hexagon ("up and to the right")
    }
    return result;
}

std::vector<const tile::Tile*> TileMap::getTilesAtDistance(const HexCoord& origin,
                                                           int distance) const {
    std::vector<const tile::Tile*> result;
    if (distance <= 0) {
        result.push_back(&get(origin));
        return result;
    }

    result.reserve(static_cast<std::size_t>(distance) * 6);
    const int centerX = origin.x;
    const int centerY = origin.y;

    int currentX = centerX - distance;
    int currentY = centerY - distance;

    auto pushIfExists = [&](int x, int y) {
        if (const tile::Tile* t = getIfTileExistsOrNull(x, y)) {
            result.push_back(t);
        }
    };

    for (int step = 0; step < distance; ++step) {
        pushIfExists(currentX, currentY);
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentX += 1;
    }
    for (int step = 0; step < distance; ++step) {
        pushIfExists(currentX, currentY);
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentX += 1;
        currentY += 1;
    }
    for (int step = 0; step < distance; ++step) {
        pushIfExists(currentX, currentY);
        pushIfExists(2 * centerX - currentX, 2 * centerY - currentY);
        currentY += 1;
    }
    return result;
}

void TileMap::forEachTileInDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<void(tile::Tile&)>& op) {
    forEachTileInDistance(
        origin, distance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileInDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(tile::Tile&)>& op) {
    for (int i = 0; i <= distance; ++i) {
        forEachTileAtDistance(origin, i, filter, op);
    }
}

void TileMap::forEachTileInDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<void(const tile::Tile&)>& op) const {
    forEachTileInDistance(
        origin, distance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileInDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(const tile::Tile&)>& op) const {
    for (int i = 0; i <= distance; ++i) {
        forEachTileAtDistance(origin, i, filter, op);
    }
}

void TileMap::forEachTileInDistanceRange(const HexCoord& origin,
                                         int minDistance,
                                         int maxDistance,
                                         const std::function<void(tile::Tile&)>& op) {
    forEachTileInDistanceRange(
        origin, minDistance, maxDistance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileInDistanceRange(const HexCoord& origin,
                                         int minDistance,
                                         int maxDistance,
                                         const std::function<bool(const tile::Tile&)>& filter,
                                         const std::function<void(tile::Tile&)>& op) {
    for (int i = minDistance; i <= maxDistance; ++i) {
        forEachTileAtDistance(origin, i, filter, op);
    }
}

void TileMap::forEachTileInDistanceRange(const HexCoord& origin,
                                         int minDistance,
                                         int maxDistance,
                                         const std::function<void(const tile::Tile&)>& op) const {
    forEachTileInDistanceRange(
        origin, minDistance, maxDistance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileInDistanceRange(const HexCoord& origin,
                                         int minDistance,
                                         int maxDistance,
                                         const std::function<bool(const tile::Tile&)>& filter,
                                         const std::function<void(const tile::Tile&)>& op) const {
    for (int i = minDistance; i <= maxDistance; ++i) {
        forEachTileAtDistance(origin, i, filter, op);
    }
}

void TileMap::forEachTileAtDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<void(tile::Tile&)>& op) {
    forEachTileAtDistance(
        origin, distance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileAtDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(tile::Tile&)>& op) {
    if (distance <= 0) {
        tile::Tile& tile = get(origin);
        if (!filter || filter(tile)) {
            op(tile);
        }
    } else if (distance == 1) {
        for (tile::Tile* tile : tileNeighbors(get(origin))) {
            if (tile != nullptr && (!filter || filter(*tile))) {
                op(*tile);
            }
        }
    } else {
        const int centerX = origin.x;
        const int centerY = origin.y;

        // Start from 6 o'clock point which means (-distance, -distance) away from the center point
        int currentX = centerX - distance;
        int currentY = centerY - distance;

        auto visit = [&](int x, int y) {
            tile::Tile* tile = getIfTileExistsOrNull(x, y);
            if (tile != nullptr && (!filter || filter(*tile))) {
                op(*tile);
            }
        };

        for (int step = 0; step < distance; ++step) { // From 6 to 8
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentX += 1;
        }
        for (int step = 0; step < distance; ++step) { // 8 to 10
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentX += 1;
            currentY += 1;
        }
        for (int step = 0; step < distance; ++step) { // 10 to 12
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentY += 1;
        }
    }
}

void TileMap::forEachTileAtDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<void(const tile::Tile&)>& op) const {
    forEachTileAtDistance(
        origin, distance, [](const tile::Tile&) { return true; }, op);
}

void TileMap::forEachTileAtDistance(const HexCoord& origin,
                                    int distance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(const tile::Tile&)>& op) const {
    if (distance <= 0) {
        const tile::Tile& tile = get(origin);
        if (!filter || filter(tile)) {
            op(tile);
        }
    } else if (distance == 1) {
        for (const tile::Tile* tile : tileNeighbors(get(origin))) {
            if (tile != nullptr && (!filter || filter(*tile))) {
                op(*tile);
            }
        }
    } else {
        const int centerX = origin.x;
        const int centerY = origin.y;

        int currentX = centerX - distance;
        int currentY = centerY - distance;

        auto visit = [&](int x, int y) {
            const tile::Tile* tile = getIfTileExistsOrNull(x, y);
            if (tile != nullptr && (!filter || filter(*tile))) {
                op(*tile);
            }
        };

        for (int step = 0; step < distance; ++step) {
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentX += 1;
        }
        for (int step = 0; step < distance; ++step) {
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentX += 1;
            currentY += 1;
        }
        for (int step = 0; step < distance; ++step) {
            visit(currentX, currentY);
            visit(2 * centerX - currentX, 2 * centerY - currentY);
            currentY += 1;
        }
    }
}

std::vector<tile::Tile*> TileMap::getTilesInRectangle(const gdx::Rectangle& rectangle) {
    std::vector<tile::Tile*> result;
    const int x = static_cast<int>(rectangle.x);
    const int y = static_cast<int>(rectangle.y);
    const int w = static_cast<int>(rectangle.width);
    const int h = static_cast<int>(rectangle.height);
    for (int worldColumnNumber = x; worldColumnNumber < x + w; ++worldColumnNumber) {
        for (int worldRowNumber = y; worldRowNumber < y + h; ++worldRowNumber) {
            const HexCoord hexCoords =
                HexMath::getTileCoordsFromColumnRow(worldColumnNumber, worldRowNumber);
            if (tile::Tile* t = getIfTileExistsOrNull(hexCoords.x, hexCoords.y)) {
                result.push_back(t);
            }
        }
    }
    return result;
}

std::vector<const tile::Tile*> TileMap::getTilesInRectangle(
    const gdx::Rectangle& rectangle) const {
    std::vector<const tile::Tile*> result;
    const int x = static_cast<int>(rectangle.x);
    const int y = static_cast<int>(rectangle.y);
    const int w = static_cast<int>(rectangle.width);
    const int h = static_cast<int>(rectangle.height);
    for (int worldColumnNumber = x; worldColumnNumber < x + w; ++worldColumnNumber) {
        for (int worldRowNumber = y; worldRowNumber < y + h; ++worldRowNumber) {
            const HexCoord hexCoords =
                HexMath::getTileCoordsFromColumnRow(worldColumnNumber, worldRowNumber);
            if (const tile::Tile* t = getIfTileExistsOrNull(hexCoords.x, hexCoords.y)) {
                result.push_back(t);
            }
        }
    }
    return result;
}

tile::Tile* TileMap::getIfTileExistsOrNull(int x, int y) {
    tile::Tile* tile = getOrNull(x, y);
    if (tile != nullptr) return tile;

    if (!mapParameters.worldWrap) {
        return nullptr;
    }

    int radius = mapParameters.mapSize.radius;
    if (mapParameters.shape == MapShape::rectangular) {
        radius = mapParameters.mapSize.width / 2;
    }

    // Maybe tile is "outside of the map" in world wrap.

    // A. Get tile wrapped around from right to left
    tile::Tile* rightSideTile = getOrNull(x + radius, y - radius);
    if (rightSideTile != nullptr) return rightSideTile;

    // B. Get tile wrapped around from left to right
    tile::Tile* leftSideTile = getOrNull(x - radius, y + radius);
    if (leftSideTile != nullptr) return leftSideTile;

    return nullptr;
}

const tile::Tile* TileMap::getIfTileExistsOrNull(int x, int y) const {
    const tile::Tile* tile = getOrNull(x, y);
    if (tile != nullptr) return tile;

    if (!mapParameters.worldWrap) {
        return nullptr;
    }

    int radius = mapParameters.mapSize.radius;
    if (mapParameters.shape == MapShape::rectangular) {
        radius = mapParameters.mapSize.width / 2;
    }

    const tile::Tile* rightSideTile = getOrNull(x + radius, y - radius);
    if (rightSideTile != nullptr) return rightSideTile;

    const tile::Tile* leftSideTile = getOrNull(x - radius, y + radius);
    if (leftSideTile != nullptr) return leftSideTile;

    return nullptr;
}

int TileMap::getNeighborTileClockPosition(const tile::Tile& tile,
                                          const tile::Tile& otherTile) const {
    return getNeighborTileClockPosition(tile.position, otherTile.position);
}

int TileMap::getNeighborTileClockPosition(const HexCoord& tilePos,
                                          const HexCoord& otherPos) const {
    const int radius = (mapParameters.shape == MapShape::rectangular)
                           ? mapParameters.mapSize.width / 2
                           : mapParameters.mapSize.radius;
    const int x1 = tilePos.x;
    const int y1 = tilePos.y;
    const int x2 = otherPos.x;
    const int y2 = otherPos.y;

    const int xDifference = x1 - x2;
    const int yDifference = y1 - y2;
    const int xWrapDifferenceBottom = (radius < 3) ? 0 : x1 - (x2 - radius);
    const int yWrapDifferenceBottom = (radius < 3) ? 0 : y1 - (y2 - radius);
    const int xWrapDifferenceTop = (radius < 3) ? 0 : x1 - (x2 + radius);
    const int yWrapDifferenceTop = (radius < 3) ? 0 : y1 - (y2 + radius);

    if (xDifference == 1 && yDifference == 1) return 6;   // otherTile is below
    if (xDifference == -1 && yDifference == -1) return 12; // otherTile is above
    if (xDifference == 1 || xWrapDifferenceBottom == 1) return 4;  // bottom-right
    if (yDifference == 1 || yWrapDifferenceBottom == 1) return 8;  // bottom-left
    if (xDifference == -1 || xWrapDifferenceTop == -1) return 10;  // top-left
    if (yDifference == -1 || yWrapDifferenceTop == -1) return 2;   // top-right
    return -1;
}

tile::Tile* TileMap::getClockPositionNeighborTile(const tile::Tile& tile, int clockPosition) {
    const HexCoord difference = HexMath::getClockPositionToHexcoord(clockPosition);
    if (difference == HexCoord::Zero) return nullptr;
    const HexCoord possibleNeighborPosition = tile.position.plus(difference);
    return getIfTileExistsOrNull(possibleNeighborPosition.x, possibleNeighborPosition.y);
}

const tile::Tile* TileMap::getClockPositionNeighborTile(const tile::Tile& tile,
                                                        int clockPosition) const {
    const HexCoord difference = HexMath::getClockPositionToHexcoord(clockPosition);
    if (difference == HexCoord::Zero) return nullptr;
    const HexCoord possibleNeighborPosition = tile.position.plus(difference);
    return getIfTileExistsOrNull(possibleNeighborPosition.x, possibleNeighborPosition.y);
}

gdx::Vector2 TileMap::getNeighborTilePositionAsWorldCoords(const tile::Tile& tile,
                                                           const tile::Tile& otherTile) const {
    return HexMath::getClockPositionToWorldVector(getNeighborTileClockPosition(tile, otherTile));
}

HexCoord TileMap::getUnwrappedPosition(const HexCoord& position) const {
    if (!contains(position)) {
        return position; // The position is outside the map so it is unwrapped already
    }

    const int radius = (mapParameters.shape == MapShape::rectangular)
                           ? mapParameters.mapSize.width / 2
                           : mapParameters.mapSize.radius;

    const HexCoord vectorUnwrappedLeft = HexCoord::of(position.x + radius, position.y - radius);
    const HexCoord vectorUnwrappedRight = HexCoord::of(position.x - radius, position.y + radius);

    return (squareSum(vectorUnwrappedRight) < squareSum(vectorUnwrappedLeft))
               ? vectorUnwrappedRight
               : vectorUnwrappedLeft;
}

std::vector<tile::Tile*> TileMap::getViewableTiles(const HexCoord& position,
                                                   int sightDistance,
                                                   bool forAttack) {
    tile::Tile& originTile = get(position);
    const int aUnitHeight = tileUnitHeight(originTile, ruleset);
    std::vector<ViewableTile> viewableTiles;
    viewableTiles.emplace_back(&originTile, aUnitHeight, true, false);

    for (int i = 1; i <= sightDistance + 1; ++i) {
        // Avoid using tiles at the same distance to "see over" each other.
        std::vector<ViewableTile> tilesToAddInDistanceI;

        forEachTileAtDistance(position, i, [&](tile::Tile& cTile) {
            const int cTileHeight = tileTileHeight(cTile, ruleset);

            // For the sightDistance+1 layer ("one out of sight"), visible only if higher than origin.
            if (i == sightDistance + 1 && (cTileHeight <= aUnitHeight || forAttack)) {
                return;
            }

            // Looking from height a to height c over maximum intervening height b:
            // visible iff a >= b || c > b.
            int bMinimumHighestSeenTerrainSoFar = std::numeric_limits<int>::max();
            bool foundAdjacent = false;
            for (const ViewableTile& vt : viewableTiles) {
                if (vt.tile != nullptr && tileAerialDistance(*this, *vt.tile, cTile) == 1) {
                    bMinimumHighestSeenTerrainSoFar =
                        std::min(bMinimumHighestSeenTerrainSoFar, vt.maxHeightSeenToTile);
                    foundAdjacent = true;
                }
            }
            if (!foundAdjacent) {
                return;
            }

            const int cUnitHeight = tileUnitHeight(cTile, ruleset);
            tilesToAddInDistanceI.emplace_back(
                &cTile,
                std::max(cTileHeight, bMinimumHighestSeenTerrainSoFar),
                aUnitHeight >= bMinimumHighestSeenTerrainSoFar ||
                    cTileHeight > bMinimumHighestSeenTerrainSoFar,
                aUnitHeight >= bMinimumHighestSeenTerrainSoFar ||
                    cUnitHeight > bMinimumHighestSeenTerrainSoFar);
        });

        viewableTiles.insert(viewableTiles.end(),
                             tilesToAddInDistanceI.begin(),
                             tilesToAddInDistanceI.end());
    }

    std::vector<tile::Tile*> result;
    result.reserve(viewableTiles.size());
    if (forAttack) {
        for (const ViewableTile& vt : viewableTiles) {
            if (vt.isAttackable && vt.tile != nullptr) {
                result.push_back(vt.tile);
            }
        }
        return result;
    }

    for (const ViewableTile& vt : viewableTiles) {
        if (vt.isVisible && vt.tile != nullptr) {
            result.push_back(vt.tile);
        }
    }
    return result;
}

std::vector<const tile::Tile*> TileMap::getViewableTiles(const HexCoord& position,
                                                         int sightDistance,
                                                         bool forAttack) const {
    const auto mutableResult =
        const_cast<TileMap*>(this)->getViewableTiles(position, sightDistance, forAttack);
    return std::vector<const tile::Tile*>(mutableResult.begin(), mutableResult.end());
}

std::unordered_set<std::string> TileMap::getRulesetIncompatibility(
    const models::ruleset::Ruleset& rulesetRef) {
    std::unordered_set<std::string> rulesetIncompatibilities;
    for (const auto& t : tileList) {
        if (!t) continue;
        for (const auto& msg : tileRulesetIncompatibility(*t, rulesetRef)) {
            rulesetIncompatibilities.insert(msg);
        }
    }

    // All the rest is to find missing nations
    try {
        // This can fail if the map contains a resource that isn't in the ruleset
        setTransients(&rulesetRef);
    } catch (const std::exception&) {
        return rulesetIncompatibilities;
    }

    setStartingLocationsTransients();
    for (const auto& loc : startingLocations) {
        if (!rulesetRef.nations.contains(loc.nation)) {
            rulesetIncompatibilities.insert("Nation [" + loc.nation +
                                            "] does not exist in ruleset!");
        }
    }
    rulesetIncompatibilities.erase("");
    return rulesetIncompatibilities;
}

bool TileMap::isWaterMap() {
    assignContinents(AssignContinentsMode::Ensure);
    int bigIslands = 0;
    for (const auto& [continentId, size] : continentSizes) {
        (void)continentId;
        if (size > 20) {
            ++bigIslands;
        }
    }
    int players = 0;
    const RuntimeHooks hooks = currentTileMapHooks();
    if (gameInfo != nullptr && hooks.getGameInfoPlayerCount) {
        players = hooks.getGameInfoPlayerCount(*gameInfo);
    }
    return bigIslands >= players;
}

bool TileMap::usingArchipelagoRegions() const {
    if (continentSizes.empty()) {
        return false;
    }
    float totalLand = 0.0f;
    int largestContinent = std::numeric_limits<int>::min();
    for (const auto& [continentId, size] : continentSizes) {
        (void)continentId;
        totalLand += static_cast<float>(size);
        largestContinent = std::max(largestContinent, size);
    }
    if (totalLand <= 0.0f) {
        return false;
    }
    return static_cast<float>(largestContinent) / totalLand < 0.25f;
}

// --- State-Changing Methods ---

void TileMap::setTransients(const models::ruleset::Ruleset* rulesetPtr,
                            bool setUnitCivTransients) {
    if (rulesetPtr != nullptr) {
        ruleset = rulesetPtr;
        // Rebind to a fresh terrain unique cache so re-transienting with a replaced Ruleset
        // never serves stale entries or mutates a sibling clone's shared cache.
        tileUniqueMapCache = TerrainUniqueMapCache{};
    }
    if (ruleset == nullptr) {
        throw std::logic_error("TileMap.setTransients called without ruleset");
    }
    if (tileList.empty()) {
        throw std::logic_error("No tiles were found in the save?!");
    }

    if (tileMatrix.empty()) {
        int topY = std::numeric_limits<int>::min();
        int minY = std::numeric_limits<int>::max();
        int rightX = std::numeric_limits<int>::min();
        int minX = std::numeric_limits<int>::max();
        for (const auto& t : tileList) {
            if (!t) continue;
            topY = std::max(topY, t->position.y);
            minY = std::min(minY, t->position.y);
            rightX = std::max(rightX, t->position.x);
            minX = std::min(minX, t->position.x);
        }
        bottomY = minY;
        leftX = minX;

        const std::size_t colCount = static_cast<std::size_t>(rightX - leftX + 1);
        const std::size_t rowCount = static_cast<std::size_t>(topY - bottomY + 1);
        tileMatrix.clear();
        tileMatrix.reserve(colCount);
        for (std::size_t c = 0; c < colCount; ++c) {
            tileMatrix.emplace_back(rowCount, nullptr);
        }
    } else {
        // The map generator calls setTransients repeatedly; guard against resizing mismatch.
        const int matrixSize = static_cast<int>(tileMatrix.size());
        if (matrixSize < -2 * leftX || matrixSize > 3 - 2 * leftX) {
            throw std::logic_error(
                "TileMap.setTransients called on existing tileMatrix of different size");
        }
    }

    for (const auto& tileInfo : tileList) {
        if (!tileInfo) continue;
        tileMatrix[static_cast<std::size_t>(tileInfo->position.x - leftX)]
                  [static_cast<std::size_t>(tileInfo->position.y - bottomY)] = tileInfo.get();
    }
    for (std::size_t index = 0; index < tileList.size(); ++index) {
        const auto& tileInfo = tileList[index];
        if (!tileInfo) continue;
        tileAssignTileMap(*tileInfo, this);
        tileAssignZeroBasedIndex(*tileInfo, static_cast<int>(index));
        tileAssignRuleset(*tileInfo, ruleset);
    }
    for (const auto& tileInfo : tileList) {
        if (!tileInfo) continue;
        // Never call setTerrainTransients before tileMatrix and ruleset are complete on all tiles.
        tileInitializeTransients(*tileInfo, setUnitCivTransients);
    }

    int minColumn = std::numeric_limits<int>::max();
    int maxColumn = std::numeric_limits<int>::min();
    for (const auto& t : tileList) {
        if (!t) continue;
        const int col = HexMath::getColumn(t->position);
        minColumn = std::min(minColumn, col);
        maxColumn = std::max(maxColumn, col);
    }
    width = maxColumn - minColumn + 1;
    invalidateLazyCaches();
}

void TileMap::setTransients(const models::ruleset::Ruleset& rulesetRef,
                            bool setUnitCivTransients) {
    setTransients(&rulesetRef, setUnitCivTransients);
}

void TileMap::setNeutralTransients() {
    const RuntimeHooks hooks = currentTileMapHooks();
    for (const auto& tileInfo : tileList) {
        if (!tileInfo) continue;
        tileInitializeOwnerTransients(*tileInfo, hooks);
    }
}

void TileMap::removeMissingTerrainModReferences(const models::ruleset::Ruleset& ruleSet) {
    // Runs before setTransients, so do not rely on Tile.ruleset being available.
    for (const auto& tile : tileList) {
        if (tile) {
            tileRemoveMissingTerrainModReferences(*tile, ruleSet);
        }
    }
    startingLocations.erase(
        std::remove_if(startingLocations.begin(), startingLocations.end(),
                       [&ruleSet](const StartingLocation& loc) {
                           return !ruleSet.nations.contains(loc.nation);
                       }),
        startingLocations.end());
}

mapunit::MapUnit* TileMap::placeUnitNearTile(const HexCoord& position,
                                             const std::string& unitName,
                                             civilization::Civilization& civInfo,
                                             std::optional<int> unitId) {
    const RuntimeHooks hooks = currentTileMapHooks();
    const models::ruleset::Ruleset* activeRuleset = ruleset;
    if (gameInfo != nullptr && hooks.getGameInfoRuleset) {
        if (const auto* giRuleset = hooks.getGameInfoRuleset(*gameInfo)) {
            activeRuleset = giRuleset;
        }
    }
    if (activeRuleset == nullptr) {
        throw std::logic_error("TileMap::placeUnitNearTile requires an initialized ruleset");
    }
    const auto* baseUnit = activeRuleset->units.getPtr(unitName);
    if (baseUnit == nullptr) {
        throw std::out_of_range("TileMap::placeUnitNearTile: unit not found in ruleset: " +
                                unitName);
    }
    return placeUnitNearTile(position, *baseUnit, civInfo, unitId);
}

mapunit::MapUnit* TileMap::placeUnitNearTile(const HexCoord& position,
                                             const models::ruleset::unit::BaseUnit& baseUnit,
                                             civilization::Civilization& civInfo,
                                             std::optional<int> unitId) {
    const RuntimeHooks hooks = currentTileMapHooks();
    const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();

    std::shared_ptr<mapunit::MapUnit> unit;
    if (hooks.createMapUnit) {
        unit = hooks.createMapUnit(baseUnit, civInfo, unitId);
    } else {
        unit = baseUnit.newMapUnit(civInfo, unitId);
    }
    if (!unit) {
        return nullptr;
    }

    auto getPassableNeighbours = [&](const tile::Tile& tile) -> std::vector<tile::Tile*> {
        std::vector<tile::Tile*> passable;
        for (tile::Tile* neighbor : tileNeighbors(tile)) {
            if (neighbor != nullptr &&
                (!hooks.canUnitPassThrough || hooks.canUnitPassThrough(*unit, *neighbor))) {
                passable.push_back(neighbor);
            }
        }
        return passable;
    };

    // Both civ name and actual civ must be assigned to evaluate canMoveTo.
    if (hooks.assignUnitOwner) {
        hooks.assignUnitOwner(*unit, civInfo, false);
    }
    if (hooks.setUnitOriginalOwner) {
        hooks.setUnitOriginalOwner(*unit, civInfo);
    }

    tile::Tile* unitToPlaceTile = nullptr;
    tile::Tile& currentTile = get(position);
    if (hooks.setUnitCurrentTile) {
        hooks.setUnitCurrentTile(*unit, currentTile);
    }
    if (hooks.setUnitCacheState) {
        hooks.setUnitCacheState(*unit, models::ruleset::unique::GameContext(unit.get()));
    }
    if (!hooks.canUnitMoveTo || hooks.canUnitMoveTo(*unit, currentTile)) {
        unitToPlaceTile = &currentTile;
    }

    // If original tile is unsuitable, search nearby passable tiles (max 10 rings).
    if (unitToPlaceTile == nullptr) {
        struct TileCandidates {
            std::vector<tile::Tile*> primary;
            std::vector<tile::Tile*> secondary;

            TileCandidates() = default;
            TileCandidates(bool isRestrictedLandUnit, const std::vector<tile::Tile*>& tiles) {
                if (!isRestrictedLandUnit) {
                    primary = tiles;
                } else {
                    for (tile::Tile* tile : tiles) {
                        if (tile == nullptr) continue;
                        if (tileIsLand(*tile)) {
                            primary.push_back(tile);
                        } else {
                            secondary.push_back(tile);
                        }
                    }
                }
            }

            std::vector<tile::Tile*> allTiles() const {
                std::vector<tile::Tile*> all;
                all.reserve(primary.size() + secondary.size());
                all.insert(all.end(), primary.begin(), primary.end());
                all.insert(all.end(), secondary.begin(), secondary.end());
                return all;
            }
        };

        const bool canMoveOnWater = hooks.canUnitMoveOnWater ? hooks.canUnitMoveOnWater(*unit) : false;
        const bool isRestrictedLandUnit = baseUnit.isLandUnit() && !canMoveOnWater;
        int tryCount = 0;
        std::unordered_set<tile::Tile*> checkedCandidates;
        TileCandidates potentialCandidates(isRestrictedLandUnit, getPassableNeighbours(currentTile));

        while (unitToPlaceTile == nullptr && tryCount++ < 10) {
            // Land units should prefer going onto land tiles.
            for (tile::Tile* candidate : potentialCandidates.primary) {
                if (candidate != nullptr &&
                    (!hooks.canUnitMoveTo || hooks.canUnitMoveTo(*unit, *candidate))) {
                    unitToPlaceTile = candidate;
                    break;
                }
            }
            if (unitToPlaceTile == nullptr) {
                for (tile::Tile* candidate : potentialCandidates.secondary) {
                    if (candidate != nullptr &&
                        (!hooks.canUnitMoveTo || hooks.canUnitMoveTo(*unit, *candidate))) {
                        unitToPlaceTile = candidate;
                        break;
                    }
                }
            }
            if (unitToPlaceTile != nullptr) {
                continue;
            }

            const std::vector<tile::Tile*> allCurrent = potentialCandidates.allTiles();
            for (tile::Tile* t : allCurrent) {
                checkedCandidates.insert(t);
            }

            gdx::OrderedSet<tile::Tile*> newCandidateSet;
            for (tile::Tile* t : allCurrent) {
                if (t == nullptr) continue;
                for (tile::Tile* neighbor : getPassableNeighbours(*t)) {
                    if (neighbor != nullptr &&
                        checkedCandidates.find(neighbor) == checkedCandidates.end()) {
                        newCandidateSet.insert(neighbor);
                    }
                }
            }
            potentialCandidates = TileCandidates(isRestrictedLandUnit, newCandidateSet.toVector());
        }
    }

    if (unitToPlaceTile == nullptr) {
        if (hooks.removeUnitFromCiv) {
            hooks.removeUnitFromCiv(civInfo, *unit, false);
        }
        return nullptr;
    }

    // Only once we know the unit can be placed do we place it into the tile and civ.
    if (hooks.putUnitInTile) {
        hooks.putUnitInTile(unit, *unitToPlaceTile);
    }
    if (hooks.resetUnitMovementToMax) {
        hooks.resetUnitMovementToMax(*unit);
    }
    if (hooks.addUnitMovementMemory) {
        hooks.addUnitMovementMemory(*unit);
    }

    auto addPromo = [&](const std::string& promoName, bool isFree) {
        if (hooks.addUnitPromotion) {
            hooks.addUnitPromotion(*unit, promoName, isFree);
        } else if (baseUnitHooks.addMapUnitPromotion) {
            baseUnitHooks.addMapUnitPromotion(*unit, promoName, isFree);
        }
    };

    for (const std::string& promotion : baseUnit.promotions) {
        addPromo(promotion, true);
    }

    std::vector<const models::ruleset::unique::Unique*> gainPromoUniques;
    if (hooks.getCivMatchingUniques) {
        gainPromoUniques = hooks.getCivMatchingUniques(
            civInfo, models::ruleset::unique::UniqueType::UnitsGainPromotion);
    } else if (baseUnitHooks.getCivMatchingUniques) {
        const auto civState = baseUnitHooks.getCivState
                                  ? baseUnitHooks.getCivState(civInfo)
                                  : models::ruleset::unique::GameContext(&civInfo);
        gainPromoUniques = baseUnitHooks.getCivMatchingUniques(
            civInfo, models::ruleset::unique::UniqueType::UnitsGainPromotion, civState);
    }

    auto matchesUnitFilter = [&](std::string_view filter) -> bool {
        if (hooks.unitMatchesFilter) {
            return hooks.unitMatchesFilter(*unit, filter);
        }
        if (baseUnitHooks.mapUnitMatchesFilter) {
            return baseUnitHooks.mapUnitMatchesFilter(*unit, filter);
        }
        return baseUnit.matchesFilter(filter);
    };

    for (const auto* unique : gainPromoUniques) {
        if (unique != nullptr && unique->params.size() >= 2 &&
            matchesUnitFilter(unique->params[0])) {
            addPromo(unique->params[1], true);
        }
    }

    // Update civ stats since the new unit changes unit upkeep and resource consumption.
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civInfo);
    }

    const bool hasResReqs = hooks.unitHasResourceRequirementsPerTurn
                                ? hooks.unitHasResourceRequirementsPerTurn(*unit)
                                : !baseUnit.getResourceRequirementsPerTurn().isEmpty();
    if (hasResReqs && hooks.updateCivResources) {
        hooks.updateCivResources(civInfo);
    }

    return unit.get();
}

void TileMap::stripPlayer(const models::metadata::Player& player) {
    const RuntimeHooks hooks = currentTileMapHooks();
    for (const auto& tile : tileList) {
        if (!tile) continue;
        for (mapunit::MapUnit* unit : tileGetUnits(*tile, hooks)) {
            if (unit != nullptr && hooks.getUnitOwner && hooks.removeUnitFromTile &&
                hooks.getUnitOwner(*unit) == player.chosenCiv) {
                hooks.removeUnitFromTile(*unit);
            }
        }
    }
    startingLocations.erase(
        std::remove_if(startingLocations.begin(), startingLocations.end(),
                       [&player](const StartingLocation& loc) {
                           return loc.nation == player.chosenCiv;
                       }),
        startingLocations.end());
    startingLocationsByNation.erase(player.chosenCiv);
}

void TileMap::switchPlayersNation(const models::metadata::Player& player,
                                  const models::ruleset::nation::Nation& newNation) {
    const RuntimeHooks hooks = currentTileMapHooks();
    std::shared_ptr<civilization::Civilization> newCiv;
    if (hooks.createCivilizationForNation) {
        newCiv = hooks.createCivilizationForNation(newNation);
    }
    const std::string newCivId =
        (newCiv && hooks.getCivId) ? hooks.getCivId(*newCiv) : newNation.name;

    if (newCiv && hooks.getUnitOwner && hooks.reassignUnitToCivilization) {
        for (const auto& tile : tileList) {
            if (!tile) continue;
            for (mapunit::MapUnit* unit : tileGetUnits(*tile, hooks)) {
                if (unit != nullptr && hooks.getUnitOwner(*unit) == player.chosenCiv) {
                    hooks.reassignUnitToCivilization(*unit, *newCiv);
                }
            }
        }
    }

    std::vector<StartingLocation> toUpdate;
    for (const auto& element : startingLocations) {
        if (element.nation != player.chosenCiv) {
            toUpdate.push_back(element);
        }
    }
    for (const auto& element : toUpdate) {
        const auto it = std::find(startingLocations.begin(), startingLocations.end(), element);
        if (it != startingLocations.end()) {
            startingLocations.erase(it);
        }
        const bool alreadyExists = std::any_of(
            startingLocations.begin(), startingLocations.end(),
            [&](const StartingLocation& loc) {
                return loc.nation == newCivId && loc.position == element.position;
            });
        if (!alreadyExists) {
            startingLocations.emplace_back(element.position, newCivId);
        }
    }
    setStartingLocationsTransients();
}

void TileMap::setStartingLocationsTransients() {
    startingLocationsByNation.clear();
    for (const auto& loc : startingLocations) {
        unciv::utils::addToMapOfSets(startingLocationsByNation, loc.nation, &get(loc.position));
    }
}

bool TileMap::addStartingLocation(const std::string& nationName,
                                  tile::Tile& tile,
                                  StartingLocation::Usage usage) {
    if (unciv::utils::contains(startingLocationsByNation, nationName, &tile)) {
        return false;
    }
    startingLocations.emplace_back(tile.position, nationName, usage);
    return unciv::utils::addToMapOfSets(startingLocationsByNation, nationName, &tile);
}

bool TileMap::removeStartingLocation(const std::string& nationName, tile::Tile& tile) {
    if (!unciv::utils::contains(startingLocationsByNation, nationName, &tile)) {
        return false;
    }
    startingLocations.erase(
        std::remove_if(startingLocations.begin(), startingLocations.end(),
                       [&](const StartingLocation& loc) {
                           return loc.position == tile.position && loc.nation == nationName;
                       }),
        startingLocations.end());
    return startingLocationsByNation.at(nationName).erase(&tile) > 0;
    // Do not clean up an empty startingLocationsByNation[nationName] set.
}

void TileMap::removeStartingLocations(const std::string& nationName) {
    const auto it = startingLocationsByNation.find(nationName);
    if (it == startingLocationsByNation.end()) {
        return;
    }
    startingLocations.erase(
        std::remove_if(startingLocations.begin(), startingLocations.end(),
                       [&nationName](const StartingLocation& loc) {
                           return loc.nation == nationName;
                       }),
        startingLocations.end());
    it->second.clear();
}

void TileMap::removeStartingLocations(const HexCoord& position) {
    startingLocations.erase(
        std::remove_if(startingLocations.begin(), startingLocations.end(),
                       [&position](const StartingLocation& loc) {
                           return loc.position == position;
                       }),
        startingLocations.end());
    setStartingLocationsTransients();
}

void TileMap::clearStartingLocations() {
    startingLocations.clear();
    startingLocationsByNation.clear();
}

void TileMap::assignContinents(AssignContinentsMode mode) {
    if (mode == AssignContinentsMode::Clear) {
        for (const auto& tile : tileList) {
            if (tile) tileClearContinent(*tile);
        }
        continentSizes.clear();
        continentsSortedBySize.clear();
        return;
    }

    if (mode == AssignContinentsMode::Ensure) {
        if (!continentSizes.empty()) {
            return;
        }
        for (const auto& tile : tileList) {
            if (!tile) continue;
            const int continent = tileGetContinent(*tile);
            if (continent == -1) continue;
            continentSizes[continent] = 1 + continentSizes[continent];
        }
        if (!continentSizes.empty()) {
            updateContinentsSortedBySize();
            return;
        }
    }

    std::vector<tile::Tile*> landTiles;
    landTiles.reserve(tileList.size());
    for (const auto& tile : tileList) {
        if (tile && tileIsLand(*tile) && !tileIsImpassible(*tile)) {
            landTiles.push_back(tile.get());
        }
    }

    int currentContinent = 0;
    continentSizes.clear();

    if (mode == AssignContinentsMode::Reassign) {
        for (const auto& tile : tileList) {
            if (tile) tileClearContinent(*tile);
        }
    }

    while (!landTiles.empty()) {
        BFS bfs(landTiles[landTiles.size() / 2], [](tile::Tile* t) {
            return t != nullptr && tileIsLand(*t) && !tileIsImpassible(*t);
        });
        bfs.stepToEnd();
        const std::unordered_set<tile::Tile*> continent = bfs.getReachedTiles();
        for (tile::Tile* t : continent) {
            if (t != nullptr) {
                tileSetContinent(*t, currentContinent);
            }
        }
        continentSizes[currentContinent] = static_cast<int>(continent.size());

        ++currentContinent;
        std::vector<tile::Tile*> remaining;
        remaining.reserve(landTiles.size() > continent.size()
                              ? landTiles.size() - continent.size()
                              : 0);
        for (tile::Tile* t : landTiles) {
            if (continent.find(t) == continent.end()) {
                remaining.push_back(t);
            }
        }
        landTiles = std::move(remaining);
    }

    updateContinentsSortedBySize();
}

void TileMap::updateContinentsSortedBySize() {
    continentsSortedBySize.clear();
    std::vector<std::pair<int, int>> entries(continentSizes.begin(), continentSizes.end());
    std::sort(entries.begin(), entries.end(),
              [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                  if (a.second != b.second) return a.second > b.second;
                  return a.first < b.first;
              });
    continentsSortedBySize.reserve(entries.size());
    for (const auto& [continentId, size] : entries) {
        (void)size;
        continentsSortedBySize.push_back(continentId);
    }
}

// --- Serialization ---

nlohmann::json TileMap::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["mapParameters"] = mapParameters.toJson();

    nlohmann::json tilesArr = nlohmann::json::array();
    for (const auto& t : tileList) {
        if (t) {
            tilesArr.push_back(tileToJson(*t));
        }
    }
    obj["tileList"] = std::move(tilesArr);

    if (!startingLocations.empty()) {
        nlohmann::json startsArr = nlohmann::json::array();
        for (const auto& loc : startingLocations) {
            startsArr.push_back(loc.toJson());
        }
        obj["startingLocations"] = std::move(startsArr);
    }

    if (!description.empty()) {
        obj["description"] = description;
    }

    return obj;
}

void TileMap::loadFromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (obj.contains("mapParameters") && !obj.at("mapParameters").is_null()) {
        mapParameters = MapParameters::fromJson(obj.at("mapParameters"));
    }

    tileList.clear();
    if (const nlohmann::json* tilesArr = unwrapJsonArray(obj, "tileList")) {
        tileList.reserve(tilesArr->size());
        for (const auto& elem : *tilesArr) {
            tileList.push_back(tileFromJson<tile::Tile>(elem));
        }
    }

    startingLocations.clear();
    if (const nlohmann::json* startsArr = unwrapJsonArray(obj, "startingLocations")) {
        startingLocations.reserve(startsArr->size());
        for (const auto& elem : *startsArr) {
            startingLocations.push_back(StartingLocation::fromJson(elem));
        }
    }

    description.clear();
    if (obj.contains("description") && !obj.at("description").is_null()) {
        const nlohmann::json& descVal = unciv::json::detail::unwrapGdxValue(obj.at("description"));
        if (descVal.is_string()) {
            description = descVal.get<std::string>();
        }
    }

    tileMatrix.clear();
    startingLocationsByNation.clear();
    continentSizes.clear();
    continentsSortedBySize.clear();
    invalidateLazyCaches();
}

TileMap TileMap::fromJson(const nlohmann::json& j) {
    TileMap map;
    map.loadFromJson(j);
    return map;
}

// --- ADL JSON Hooks ---

void to_json(nlohmann::json& j, TileMap::StartingLocation::Usage usage) {
    j = TileMap::StartingLocation::usageName(usage);
}

void from_json(const nlohmann::json& j, TileMap::StartingLocation::Usage& usage) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        usage = TileMap::StartingLocation::usageFromString(unwrapped.get_ref<const std::string&>());
    } else {
        usage = TileMap::StartingLocation::Usage::Player;
    }
}

void to_json(nlohmann::json& j, const TileMap::StartingLocation& loc) {
    j = loc.toJson();
}

void from_json(const nlohmann::json& j, TileMap::StartingLocation& loc) {
    loc = TileMap::StartingLocation::fromJson(j);
}

void to_json(nlohmann::json& j, const TileMap::Preview& preview) {
    j = preview.toJson();
}

void from_json(const nlohmann::json& j, TileMap::Preview& preview) {
    preview = TileMap::Preview::fromJson(j);
}

void to_json(nlohmann::json& j, const TileMap& tileMap) {
    j = tileMap.toJson();
}

void from_json(const nlohmann::json& j, TileMap& tileMap) {
    tileMap = TileMap::fromJson(j);
}

} // namespace unciv::logic::map
