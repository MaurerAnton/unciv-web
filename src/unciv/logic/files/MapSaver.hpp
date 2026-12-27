#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"

#include <string>
#include <vector>

namespace unciv::logic::files {

/**
 * Serialization and persistence utilities for custom maps under the local `maps/` directory.
 *
 * Mirrors `com.unciv.logic.files.MapSaver` 1:1.
 */
class MapSaver {
public:
    static constexpr const char* mapsFolder = "maps";
    static bool saveZipped;

    static map::TileMap mapFromSavedString(const std::string& mapString);
    static std::string mapToSavedString(map::TileMap& tileMap);

    static void saveMap(const std::string& mapName, map::TileMap& tileMap);
    static map::TileMap loadMap(const gdx::FileHandle& mapFile);

    static std::vector<gdx::FileHandle> getMaps();

    static map::MapParameters loadMapParameters(const gdx::FileHandle& mapFile);
    static map::TileMap::Preview loadMapPreview(const gdx::FileHandle& mapFile);

    /** Registers `MapSaver::loadMap` with `GameStarter::RuntimeHooks`. */
    static void registerRuntimeHooks();

private:
    static gdx::FileHandle getMap(const std::string& mapName);
    static map::TileMap mapFromJson(const std::string& jsonText);
};

} // namespace unciv::logic::files
