#include "unciv/logic/files/MapSaver.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"

#include <utility>

namespace unciv::logic::files {

bool MapSaver::saveZipped = true;

namespace {

gdx::FileHandle resolveLocalFile(const std::string& path) {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getLocalFile(path);
    }
    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().customDataDirectory.has_value()) {
        return gdx::Gdx::files()
            .absolute(*UncivGame::current().customDataDirectory)
            .child(path);
    }
    return gdx::Gdx::files().local(path);
}

} // namespace

gdx::FileHandle MapSaver::getMap(const std::string& mapName) {
    return resolveLocalFile(std::string(mapsFolder) + "/" + mapName);
}

map::TileMap MapSaver::mapFromSavedString(const std::string& mapString) {
    std::string unzippedJson;
    try {
        unzippedJson = FileConversions::unzip(gdx::str::trim(mapString));
    } catch (...) {
        unzippedJson = mapString;
    }
    return mapFromJson(unzippedJson);
}

std::string MapSaver::mapToSavedString(map::TileMap& tileMap) {
    tileMap.assignContinents(map::TileMap::AssignContinentsMode::Reassign);
    const std::string mapJson = unciv::json::json().toJson(tileMap);
    return saveZipped ? FileConversions::zip(mapJson) : mapJson;
}

void MapSaver::saveMap(const std::string& mapName, map::TileMap& tileMap) {
    tileMap.assignContinents(map::TileMap::AssignContinentsMode::Reassign);
    FileConversions::writeJson(getMap(mapName), tileMap, saveZipped);
}

map::TileMap MapSaver::loadMap(const gdx::FileHandle& mapFile) {
    auto loaded = FileConversions::readJson<map::TileMap>(mapFile);
    if (!loaded.has_value()) {
        throw unciv::json::SerializationException("Map file is empty: " + mapFile.path());
    }
    return std::move(*loaded);
}

std::vector<gdx::FileHandle> MapSaver::getMaps() {
    return resolveLocalFile(mapsFolder).list();
}

map::TileMap MapSaver::mapFromJson(const std::string& jsonText) {
    return unciv::json::json().fromJson<map::TileMap>(jsonText);
}

map::MapParameters MapSaver::loadMapParameters(const gdx::FileHandle& mapFile) {
    return loadMapPreview(mapFile).mapParameters;
}

map::TileMap::Preview MapSaver::loadMapPreview(const gdx::FileHandle& mapFile) {
    auto preview = FileConversions::readJson<map::TileMap::Preview>(mapFile);
    if (!preview.has_value()) {
        throw unciv::json::SerializationException("Map file is empty: " + mapFile.path());
    }
    return std::move(*preview);
}

void MapSaver::registerRuntimeHooks() {
    auto hooks = GameStarter::getRuntimeHooks();
    if (!hooks.loadMap) {
        hooks.loadMap = [](const gdx::FileHandle& mapFile) -> map::TileMap {
            return MapSaver::loadMap(mapFile);
        };
        GameStarter::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::logic::files
