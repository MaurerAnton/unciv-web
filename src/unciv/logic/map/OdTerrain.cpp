#include "unciv/logic/map/OdTerrain.hpp"

#include "unciv/json/UncivJson.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map {

namespace {

std::mutex& odTerrainHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

OdTerrainUtil::RuntimeHooks& odTerrainHooksSlot() {
    static OdTerrainUtil::RuntimeHooks hooks;
    return hooks;
}

OdTerrainUtil::RuntimeHooks currentOdTerrainHooks() {
    std::lock_guard<std::mutex> lock(odTerrainHooksMutex());
    return odTerrainHooksSlot();
}

const std::array<OdTerrainMetadata, OD_TERRAIN_COUNT>& metadataTable() {
    static const std::array<OdTerrainMetadata, OD_TERRAIN_COUNT> kTable = {{
        {OdTerrain::Ocean, "Ocean", "ocean", "Ocean", std::nullopt},
        {OdTerrain::CoastalSea, "CoastalSea", "coastal_sea", "Coast", std::nullopt},
        {OdTerrain::Lakes, "Lakes", "lakes", "Lakes", std::nullopt},
        {OdTerrain::InlandSea, "InlandSea", "inland_sea", "Lakes", std::nullopt},
        {OdTerrain::Mountain, "Mountain", "mountain", "Mountain", std::nullopt},
        {OdTerrain::Hills, "Hills", "hills", "Plains", std::string("Hill")},
        {OdTerrain::Desert, "Desert", "desert", "Desert", std::nullopt},
        {OdTerrain::Plains, "Plains", "plains", "Plains", std::nullopt},
        {OdTerrain::Forest, "Forest", "forest", "Grassland", std::string("Forest")},
        {OdTerrain::Jungle, "Jungle", "jungle", "Plains", std::string("Jungle")},
        {OdTerrain::Swamp, "Swamp", "swamp", "Grassland", std::string("Marsh")},
        {OdTerrain::Tundra, "Tundra", "tundra", "Tundra", std::nullopt},
        {OdTerrain::Frozen, "Frozen", "frozen", "Snow", std::nullopt}
    }};
    return kTable;
}

std::size_t toIndex(OdTerrain terrain) noexcept {
    switch (terrain) {
        case OdTerrain::Ocean:
            return 0;
        case OdTerrain::CoastalSea:
            return 1;
        case OdTerrain::Lakes:
            return 2;
        case OdTerrain::InlandSea:
            return 3;
        case OdTerrain::Mountain:
            return 4;
        case OdTerrain::Hills:
            return 5;
        case OdTerrain::Desert:
            return 6;
        case OdTerrain::Plains:
            return 7;
        case OdTerrain::Forest:
            return 8;
        case OdTerrain::Jungle:
            return 9;
        case OdTerrain::Swamp:
            return 10;
        case OdTerrain::Tundra:
            return 11;
        case OdTerrain::Frozen:
            return 12;
    }
    return 7; // Plains
}

} // namespace

void OdTerrainUtil::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(odTerrainHooksMutex());
    odTerrainHooksSlot() = std::move(hooks);
}

OdTerrainUtil::RuntimeHooks OdTerrainUtil::getRuntimeHooks() {
    return currentOdTerrainHooks();
}

void OdTerrainUtil::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(odTerrainHooksMutex());
    odTerrainHooksSlot() = RuntimeHooks{};
}

const std::array<OdTerrain, OD_TERRAIN_COUNT>& OdTerrainUtil::entries() {
    static const std::array<OdTerrain, OD_TERRAIN_COUNT> kEntries = {
        OdTerrain::Ocean,
        OdTerrain::CoastalSea,
        OdTerrain::Lakes,
        OdTerrain::InlandSea,
        OdTerrain::Mountain,
        OdTerrain::Hills,
        OdTerrain::Desert,
        OdTerrain::Plains,
        OdTerrain::Forest,
        OdTerrain::Jungle,
        OdTerrain::Swamp,
        OdTerrain::Tundra,
        OdTerrain::Frozen
    };
    return kEntries;
}

const std::array<OdTerrain, OD_TERRAIN_COUNT>& OdTerrainUtil::values() {
    return entries();
}

const OdTerrainMetadata& OdTerrainUtil::metadata(OdTerrain terrain) {
    return metadataTable()[toIndex(terrain)];
}

const std::string& OdTerrainUtil::name(OdTerrain terrain) {
    return metadata(terrain).name;
}

const std::string& OdTerrainUtil::token(OdTerrain terrain) {
    return metadata(terrain).token;
}

const std::string& OdTerrainUtil::baseTerrain(OdTerrain terrain) {
    return metadata(terrain).baseTerrain;
}

const std::optional<std::string>& OdTerrainUtil::feature(OdTerrain terrain) {
    return metadata(terrain).feature;
}

int OdTerrainUtil::ordinal(OdTerrain terrain) noexcept {
    return static_cast<int>(toIndex(terrain));
}

OdTerrain OdTerrainUtil::valueOf(std::string_view terrainName) {
    if (auto found = safeValueOf(terrainName)) {
        return *found;
    }
    throw std::invalid_argument("Unknown OdTerrain: " + std::string(terrainName));
}

std::optional<OdTerrain> OdTerrainUtil::safeValueOf(std::string_view terrainName) {
    for (const auto& entry : metadataTable()) {
        if (entry.name == terrainName) {
            return entry.terrain;
        }
    }
    return std::nullopt;
}

bool OdTerrainUtil::isValid(std::string_view terrainName) {
    return safeValueOf(terrainName).has_value();
}

const gdx::OrderedSet<std::string>& OdTerrainUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& entry : metadataTable()) {
            set.insert(entry.name);
        }
        return set;
    }();
    return kNames;
}

std::optional<OdTerrain> OdTerrainUtil::forToken(std::string_view tokenStr) {
    const std::string wanted = gdx::str::toLower(tokenStr);
    for (const auto& entry : metadataTable()) {
        if (entry.token == wanted) {
            return entry.terrain;
        }
    }
    return std::nullopt;
}

OdTerrain OdTerrainUtil::forTile(std::string_view tileBaseTerrain,
                                 const std::vector<std::string>& tileTerrainFeatures) {
    // First pass: a match on both base terrain AND implied feature wins over base alone.
    for (const auto& entry : metadataTable()) {
        if (entry.baseTerrain == tileBaseTerrain && entry.feature.has_value()) {
            if (std::find(tileTerrainFeatures.begin(), tileTerrainFeatures.end(),
                          *entry.feature) != tileTerrainFeatures.end()) {
                return entry.terrain;
            }
        }
    }
    // Second pass: bare base terrain match (feature == null).
    for (const auto& entry : metadataTable()) {
        if (entry.baseTerrain == tileBaseTerrain && !entry.feature.has_value()) {
            return entry.terrain;
        }
    }
    return OdTerrain::Plains; // Grassland has no token of its own
}

OdTerrain OdTerrainUtil::forTile(const tile::Tile& tile) {
    const RuntimeHooks hooks = currentOdTerrainHooks();
    if (!hooks.getTileBaseTerrain || !hooks.getTileTerrainFeatures) {
        throw std::runtime_error(
            "OdTerrainUtil::forTile requires OdTerrainUtil::RuntimeHooks to be registered");
    }
    return forTile(hooks.getTileBaseTerrain(tile), hooks.getTileTerrainFeatures(tile));
}

nlohmann::json OdTerrainUtil::toJson(OdTerrain terrain) {
    return name(terrain);
}

OdTerrain OdTerrainUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        const std::string& text = unwrapped.get_ref<const std::string&>();
        if (auto byName = safeValueOf(text)) {
            return *byName;
        }
        if (auto byToken = forToken(text)) {
            return *byToken;
        }
    }
    throw std::invalid_argument("Invalid OdTerrain JSON value: " + j.dump());
}

const OdTerrainMetadata& odTerrainMetadata(OdTerrain terrain) {
    return OdTerrainUtil::metadata(terrain);
}

const std::string& odTerrainName(OdTerrain terrain) {
    return OdTerrainUtil::name(terrain);
}

const std::string& odTerrainToken(OdTerrain terrain) {
    return OdTerrainUtil::token(terrain);
}

const std::string& odTerrainBaseTerrain(OdTerrain terrain) {
    return OdTerrainUtil::baseTerrain(terrain);
}

const std::optional<std::string>& odTerrainFeature(OdTerrain terrain) {
    return OdTerrainUtil::feature(terrain);
}

std::optional<OdTerrain> odTerrainForToken(std::string_view tokenStr) {
    return OdTerrainUtil::forToken(tokenStr);
}

OdTerrain odTerrainForTile(std::string_view tileBaseTerrain,
                           const std::vector<std::string>& tileTerrainFeatures) {
    return OdTerrainUtil::forTile(tileBaseTerrain, tileTerrainFeatures);
}

OdTerrain odTerrainForTile(const tile::Tile& tile) {
    return OdTerrainUtil::forTile(tile);
}

OdTerrain odTerrainValueOf(std::string_view terrainName) {
    return OdTerrainUtil::valueOf(terrainName);
}

std::optional<OdTerrain> odTerrainSafeValueOf(std::string_view terrainName) {
    return OdTerrainUtil::safeValueOf(terrainName);
}

std::ostream& operator<<(std::ostream& os, OdTerrain terrain) {
    return os << OdTerrainUtil::name(terrain);
}

void to_json(nlohmann::json& j, OdTerrain terrain) {
    j = OdTerrainUtil::toJson(terrain);
}

void from_json(const nlohmann::json& j, OdTerrain& terrain) {
    terrain = OdTerrainUtil::fromJson(j);
}

} // namespace unciv::logic::map
