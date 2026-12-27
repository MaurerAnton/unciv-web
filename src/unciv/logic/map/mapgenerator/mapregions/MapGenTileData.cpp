#include "unciv/logic/map/mapgenerator/mapregions/MapGenTileData.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::mapgenerator::mapregions {

namespace {

std::size_t impactTypeIndex(ImpactType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(IMPACT_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid ImpactType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, IMPACT_TYPE_COUNT>& impactTypeNamesTable() {
    static const std::array<std::string, IMPACT_TYPE_COUNT> kNames = {
        "Strategic",
        "Luxury",
        "Bonus",
        "MinorCiv"
    };
    return kNames;
}

const std::unordered_map<std::string, ImpactType>& impactTypeMap() {
    static const std::unordered_map<std::string, ImpactType> kMap = {
        {"Strategic", ImpactType::Strategic},
        {"Luxury", ImpactType::Luxury},
        {"Bonus", ImpactType::Bonus},
        {"MinorCiv", ImpactType::MinorCiv}
    };
    return kMap;
}

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapGenTileData::RuntimeHooks& hooksSlot() {
    static MapGenTileData::RuntimeHooks hooks;
    return hooks;
}

MapGenTileData::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

} // namespace

const std::array<ImpactType, IMPACT_TYPE_COUNT>& ImpactTypeUtil::entries() {
    static const std::array<ImpactType, IMPACT_TYPE_COUNT> kEntries = {
        ImpactType::Strategic,
        ImpactType::Luxury,
        ImpactType::Bonus,
        ImpactType::MinorCiv
    };
    return kEntries;
}

const std::array<ImpactType, IMPACT_TYPE_COUNT>& ImpactTypeUtil::values() {
    return entries();
}

const std::string& ImpactTypeUtil::name(ImpactType type) {
    return impactTypeNamesTable()[impactTypeIndex(type)];
}

int ImpactTypeUtil::ordinal(ImpactType type) {
    return static_cast<int>(impactTypeIndex(type));
}

ImpactType ImpactTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::map::mapgenerator::mapregions::ImpactType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<ImpactType> ImpactTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = impactTypeMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool ImpactTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& ImpactTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : impactTypeNamesTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json ImpactTypeUtil::toJson(ImpactType type) {
    return nlohmann::json(name(type));
}

ImpactType ImpactTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for ImpactType");
    }
    return valueOf(j.get<std::string>());
}

const std::string& impactTypeName(ImpactType type) {
    return ImpactTypeUtil::name(type);
}

std::ostream& operator<<(std::ostream& os, ImpactType type) {
    return os << ImpactTypeUtil::name(type);
}

void to_json(nlohmann::json& j, ImpactType type) {
    j = ImpactTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, ImpactType& type) {
    type = ImpactTypeUtil::fromJson(j);
}

MapGenTileData::MapGenTileData(unciv::logic::map::tile::Tile& tileRef,
                               Region* regionPtr,
                               const unciv::models::ruleset::Ruleset& ruleset)
    : tile(&tileRef), region(regionPtr) {
    evaluate(inspectTileViaHooks(tileRef), ruleset);
}

MapGenTileData::MapGenTileData(unciv::logic::map::tile::Tile* tilePtr,
                               Region* regionPtr,
                               const unciv::models::ruleset::Ruleset& ruleset)
    : tile(tilePtr), region(regionPtr) {
    if (tilePtr == nullptr) {
        throw std::invalid_argument("MapGenTileData requires a non-null Tile");
    }
    evaluate(inspectTileViaHooks(*tilePtr), ruleset);
}

MapGenTileData::MapGenTileData(unciv::logic::map::tile::Tile* tilePtr,
                               Region* regionPtr,
                               const TileSnapshot& snapshot,
                               const unciv::models::ruleset::Ruleset& ruleset)
    : tile(tilePtr), region(regionPtr) {
    evaluate(snapshot, ruleset);
}

void MapGenTileData::addCloseStartPenalty(int penalty) noexcept {
    if (closeStartPenalty == 0) {
        closeStartPenalty = penalty;
    } else {
        // Multiple overlapping values - take the higher one and add 20 %
        closeStartPenalty = std::max(closeStartPenalty, penalty);
        closeStartPenalty = std::min(97, static_cast<int>(static_cast<float>(closeStartPenalty) * 1.2f));
    }
}

void MapGenTileData::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

MapGenTileData::RuntimeHooks MapGenTileData::getRuntimeHooks() {
    return currentHooks();
}

void MapGenTileData::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

MapGenTileData::TileSnapshot MapGenTileData::inspectTileViaHooks(
    const unciv::logic::map::tile::Tile& tileRef) {
    const RuntimeHooks hooks = currentHooks();
    if (!hooks.inspectTile) {
        throw std::runtime_error(
            "MapGenTileData requires RuntimeHooks::inspectTile to be registered");
    }
    return hooks.inspectTile(tileRef);
}

void MapGenTileData::evaluate(const TileSnapshot& snapshot,
                              const unciv::models::ruleset::Ruleset& ruleset) {
    // Check if we are two tiles from coast (a bad starting site)
    if (!snapshot.isAdjacentToCoast && snapshot.anyNeighborAdjacentToCoast) {
        isTwoFromCoast_ = true;
    }

    // Check first available out of unbuildable features, then other features, then base terrain
    const unciv::models::ruleset::tile::Terrain* terrainToCheck = nullptr;
    if (!snapshot.hasTerrainFeatures) {
        terrainToCheck = snapshot.baseTerrain;
    } else {
        for (const auto* feature : snapshot.terrainFeatureObjects) {
            if (feature != nullptr && feature->unbuildable) {
                terrainToCheck = feature;
                break;
            }
        }
        if (terrainToCheck == nullptr) {
            for (const auto* feature : snapshot.terrainFeatureObjects) {
                if (feature != nullptr) {
                    terrainToCheck = feature;
                    break;
                }
            }
        }
        if (terrainToCheck == nullptr) {
            terrainToCheck = snapshot.baseTerrain;
        }
    }

    if (terrainToCheck == nullptr) {
        return;
    }

    // Add all applicable qualities
    unciv::models::ruleset::unique::GameContext::Params ctxParams{};
    ctxParams.region = region;
    const unciv::models::ruleset::unique::GameContext regionContext(ctxParams);

    terrainToCheck->forEachMatchingUnique(
        unciv::models::ruleset::unique::UniqueType::HasQuality,
        regionContext,
        [this](const unciv::models::ruleset::unique::Unique& unique) {
            if (unique.params.empty()) {
                return;
            }
            const std::string& quality = unique.params[0];
            if (quality == "Food") {
                isFood_ = true;
            } else if (quality == "Desirable") {
                isGood_ = true;
            } else if (quality == "Production") {
                isProd_ = true;
            } else if (quality == "Undesirable") {
                isJunk_ = true;
            }
        });

    // Were there in fact no explicit qualities defined for any region at all?
    // If so let's guess at qualities to preserve mod compatibility.
    const auto& uniqueObjects = terrainToCheck->uniqueObjects();
    const bool hasNoExplicitQuality = std::none_of(
        uniqueObjects.begin(),
        uniqueObjects.end(),
        [](const unciv::models::ruleset::unique::Unique& unique) {
            return unique.type == unciv::models::ruleset::unique::UniqueType::HasQuality;
        });

    if (hasNoExplicitQuality) {
        if (snapshot.isWater) {
            return; // Most water type tiles have no qualities
        }

        // Is it junk?
        if (terrainToCheck->impassable) {
            isJunk_ = true;
            return; // Don't bother checking the rest, junk is junk
        }

        // Take possible improvements into account
        std::optional<float> maxImpFood;
        std::optional<float> maxImpProd;
        std::optional<float> bestImpValue;

        for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
            (void)impKey;
            const bool canBuildOnTerrain =
                std::find(improvement.terrainsCanBeBuiltOn.begin(),
                          improvement.terrainsCanBeBuiltOn.end(),
                          terrainToCheck->name) != improvement.terrainsCanBeBuiltOn.end();
            if (!canBuildOnTerrain ||
                improvement.uniqueTo.has_value() ||
                improvement.hasUnique(unciv::models::ruleset::unique::UniqueType::GreatImprovement)) {
                continue;
            }

            if (!maxImpFood.has_value() || improvement.food > *maxImpFood) {
                maxImpFood = improvement.food;
            }
            if (!maxImpProd.has_value() || improvement.production > *maxImpProd) {
                maxImpProd = improvement.production;
            }
            const float impTotal =
                improvement.food + improvement.production + improvement.gold +
                improvement.culture + improvement.science + improvement.faith;
            if (!bestImpValue.has_value() || impTotal > *bestImpValue) {
                bestImpValue = impTotal;
            }
        }

        const float maxFood = terrainToCheck->food + maxImpFood.value_or(0.0f);
        const float maxProd = terrainToCheck->production + maxImpProd.value_or(0.0f);
        const float bestImprovementValue = bestImpValue.value_or(0.0f);
        const float maxOverall =
            terrainToCheck->food + terrainToCheck->production + terrainToCheck->gold +
            terrainToCheck->culture + terrainToCheck->science + terrainToCheck->faith +
            bestImprovementValue;

        if (maxFood >= 2.0f) {
            isFood_ = true;
        }
        if (maxProd >= 2.0f) {
            isProd_ = true;
        }
        if (maxOverall >= 3.0f) {
            isGood_ = true;
        }
    }
}

} // namespace unciv::logic::map::mapgenerator::mapregions
