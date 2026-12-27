#include "unciv/models/tilesets/TileSetCache.hpp"

#include "gdx/Gdx.hpp"

#include <exception>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::models::tilesets {

TileSetCache::TileSetCache(const TileSetCache& other)
    : gdx::OrderedMap<std::string, TileSet>(other),
      currentTileSetName_(other.currentTileSetName_),
      currentTileSetGetter_(other.currentTileSetGetter_),
      currentTileSetSetter_(other.currentTileSetSetter_),
      visualModsProvider_(other.visualModsProvider_),
      availableTileSetsProvider_(other.availableTileSetsProvider_),
      modFoldersProvider_(other.modFoldersProvider_) {
    rebindCopiedFallbacks(other);
}

TileSetCache& TileSetCache::operator=(const TileSetCache& other) {
    if (this == &other) return *this;
    gdx::OrderedMap<std::string, TileSet>::operator=(other);
    currentTileSetName_ = other.currentTileSetName_;
    currentTileSetGetter_ = other.currentTileSetGetter_;
    currentTileSetSetter_ = other.currentTileSetSetter_;
    visualModsProvider_ = other.visualModsProvider_;
    availableTileSetsProvider_ = other.availableTileSetsProvider_;
    modFoldersProvider_ = other.modFoldersProvider_;
    rebindCopiedFallbacks(other);
    return *this;
}

TileSetCache& TileSetCache::instance() {
    static TileSetCache cache;
    return cache;
}

void TileSetCache::setCurrentTileSetProvider(CurrentTileSetGetter getter,
                                             CurrentTileSetSetter setter) {
    currentTileSetGetter_ = std::move(getter);
    currentTileSetSetter_ = std::move(setter);
}

void TileSetCache::setVisualModsProvider(VisualModsProvider provider) {
    visualModsProvider_ = std::move(provider);
}

void TileSetCache::setAvailableTileSetsProvider(AvailableTileSetsProvider provider) {
    availableTileSetsProvider_ = std::move(provider);
}

void TileSetCache::setModFoldersProvider(ModFoldersProvider provider) {
    modFoldersProvider_ = std::move(provider);
}

std::string TileSetCache::getCurrentTileSetName() const {
    if (currentTileSetGetter_) {
        return currentTileSetGetter_();
    }
    return currentTileSetName_;
}

void TileSetCache::setCurrentTileSetName(const std::string& tileSetName) {
    currentTileSetName_ = tileSetName;
    if (currentTileSetSetter_) {
        currentTileSetSetter_(tileSetName);
    }
}

TileSet& TileSetCache::getCurrent() {
    const std::string tileSetName = getCurrentTileSetName();
    TileSet* current = getPtr(tileSetName);
    if (!current) {
        throw std::out_of_range("Current tileset not found in TileSetCache: " + tileSetName);
    }
    return *current;
}

const TileSet& TileSetCache::getCurrent() const {
    const std::string tileSetName = getCurrentTileSetName();
    const TileSet* current = getPtr(tileSetName);
    if (!current) {
        throw std::out_of_range("Current tileset not found in TileSetCache: " + tileSetName);
    }
    return *current;
}

void TileSetCache::assembleTileSetConfigs(const std::vector<std::string>& ruleSetMods) {
    std::vector<std::string> visualMods;
    if (visualModsProvider_) {
        visualMods = visualModsProvider_();
    }
    assembleTileSetConfigs(ruleSetMods, visualMods);
}

void TileSetCache::assembleTileSetConfigs(const std::vector<std::string>& ruleSetMods,
                                          const std::vector<std::string>& visualMods) {
    // Needs to be an ordered list and not a set, so subsequent mods override previous ones
    // deterministically instead of relying on hash order.
    std::vector<std::string> mods;
    mods.reserve(1 + visualMods.size() + ruleSetMods.size());
    mods.emplace_back(TileSet::DEFAULT);

    for (const auto& mod : visualMods) {
        mods.push_back(mod);
    }
    for (const auto& mod : ruleSetMods) {
        mods.push_back(mod);
    }

    for (auto& [tilesetName, tileset] : *this) {
        (void)tilesetName;
        tileset.resetConfig();
    }

    // Preserve first-occurrence ordering (mirrors Kotlin List.distinct()).
    std::vector<std::string> distinctMods;
    distinctMods.reserve(mods.size());
    std::unordered_set<std::string> seen;
    for (const auto& mod : mods) {
        if (seen.insert(mod).second) {
            distinctMods.push_back(mod);
        }
    }

    for (const auto& mod : distinctMods) {
        for (auto& [tilesetName, tileset] : *this) {
            (void)tilesetName;
            tileset.mergeModConfig(mod);
        }
    }
}

void TileSetCache::loadModTileSetConfigs(const std::string& modPath) {
    loadModTileSetConfigs(gdx::FileHandle(modPath));
}

void TileSetCache::loadModTileSetConfigs(const gdx::FileHandle& modFolder) {
    const std::string modName = modFolder.name();
    if (!modFolder.isDirectory() || gdx::str::startsWith(modName, ".")) {
        return;
    }
    const std::vector<gdx::FileHandle> modFiles = modFolder.child("jsons/TileSets").list();
    loadConfigFiles(modFiles, modName);
}

void TileSetCache::linkFallbacks() {
    for (auto& [tilesetName, tileset] : *this) {
        (void)tilesetName;
        if (tileset.config.fallbackTileSet.has_value()) {
            tileset.fallback = getPtr(*tileset.config.fallbackTileSet);
        } else {
            tileset.fallback = nullptr;
        }
    }
}

void TileSetCache::rebindCopiedFallbacks(const TileSetCache& source) {
    for (auto& [tilesetName, tileset] : *this) {
        const TileSet* srcTileset = source.getPtr(tilesetName);
        if (!srcTileset || !srcTileset->fallback) {
            tileset.fallback = nullptr;
            continue;
        }
        const std::string& fallbackName = srcTileset->fallback->name;
        if (source.getPtr(fallbackName) == srcTileset->fallback) {
            tileset.fallback = getPtr(fallbackName);
        } else {
            tileset.fallback = srcTileset->fallback;
        }
    }
}

void TileSetCache::loadTileSetConfigs(bool consoleMode) {
    clear();

    // Load internal TileSets
    std::vector<gdx::FileHandle> internalFiles;
    if (consoleMode) {
        internalFiles = gdx::FileHandle("jsons/TileSets").list();
    } else if (availableTileSetsProvider_) {
        for (const auto& tileSet : availableTileSetsProvider_()) {
            gdx::FileHandle handle =
                gdx::Gdx::files().internal("jsons/TileSets/" + tileSet + ".json");
            if (handle.exists()) {
                internalFiles.push_back(std::move(handle));
            }
        }
    } else {
        internalFiles = gdx::Gdx::files().internal("jsons/TileSets").list();
    }

    loadConfigFiles(internalFiles, TileSet::DEFAULT);

    // Load mod TileSets
    std::vector<gdx::FileHandle> modsHandles;
    if (consoleMode) {
        modsHandles = gdx::FileHandle("mods").list();
    } else if (modFoldersProvider_) {
        modsHandles = modFoldersProvider_();
    } else {
        modsHandles = gdx::Gdx::files().local("mods").list();
    }

    for (const auto& modFolder : modsHandles) {
        loadModTileSetConfigs(modFolder);
    }

    linkFallbacks();

    // The tileset in settings was removed (either by deleting the folder or deleting the mod).
    if (!contains(getCurrentTileSetName())) {
        setCurrentTileSetName(DEFAULT_TILESET);
    }

    assembleTileSetConfigs(std::vector<std::string>{}); // Initial game setup with no game loaded
}

void TileSetCache::loadTileSetConfigs(bool consoleMode,
                                      const std::vector<std::string>& availableTileSets,
                                      const std::vector<gdx::FileHandle>& modFolders) {
    clear();

    std::vector<gdx::FileHandle> internalFiles;
    if (consoleMode) {
        internalFiles = gdx::FileHandle("jsons/TileSets").list();
    } else {
        for (const auto& tileSet : availableTileSets) {
            gdx::FileHandle handle =
                gdx::Gdx::files().internal("jsons/TileSets/" + tileSet + ".json");
            if (handle.exists()) {
                internalFiles.push_back(std::move(handle));
            }
        }
    }

    loadConfigFiles(internalFiles, TileSet::DEFAULT);

    for (const auto& modFolder : modFolders) {
        loadModTileSetConfigs(modFolder);
    }

    linkFallbacks();

    if (!contains(getCurrentTileSetName())) {
        setCurrentTileSetName(DEFAULT_TILESET);
    }

    assembleTileSetConfigs(std::vector<std::string>{});
}

void TileSetCache::loadTileSetConfigsFromPaths(const std::string& internalTileSetsPath,
                                               const std::vector<std::string>& modPaths,
                                               const std::vector<std::string>& activeModNames) {
    clear();

    if (!internalTileSetsPath.empty()) {
        const std::vector<gdx::FileHandle> internalFiles =
            gdx::FileHandle(internalTileSetsPath).list();
        loadConfigFiles(internalFiles, TileSet::DEFAULT);
    }

    for (const auto& modPath : modPaths) {
        loadModTileSetConfigs(modPath);
    }

    linkFallbacks();

    if (!contains(getCurrentTileSetName())) {
        setCurrentTileSetName(DEFAULT_TILESET);
    }

    assembleTileSetConfigs(activeModNames);
}

void TileSetCache::loadConfigFiles(const std::vector<gdx::FileHandle>& files,
                                   const std::string& configId) {
    for (const auto& configFile : files) {
        // jsons/TileSets shouldn't have subfolders, but if a mod has one, don't crash.
        if (configFile.isDirectory()) continue;
        // `files` is an unfiltered directory listing - ignore non-json files.
        if (configFile.extension() != "json") continue;

        TileSetConfig config;
        try {
            config = TileSetConfig::fromJsonFile(configFile);
        } catch (const std::exception&) {
            continue; // Ignore jsons that don't load
        }

        const std::string name =
            gdx::str::removeSuffix(configFile.nameWithoutExtension(), "Config");
        if (TileSet* existing = getPtr(name)) {
            existing->cacheConfigFromMod(configId, config);
        } else {
            TileSet tileset(name);
            tileset.cacheConfigFromMod(configId, config);
            insertOrAssign(name, std::move(tileset));
        }
    }
}

nlohmann::json TileSetCache::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [tilesetName, tileset] : *this) {
        j[tilesetName] = tileset.toJson();
    }
    return j;
}

void TileSetCache::fromJson(const nlohmann::json& j) {
    if (j.is_discarded() || !j.is_object()) {
        throw std::runtime_error("TileSetCache JSON must be a valid object");
    }
    clear();
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.value().is_null()) continue;
        TileSet tileset = TileSet::fromJson(it.value());
        if (tileset.name.empty()) {
            tileset.name = it.key();
        }
        insertOrAssign(it.key(), std::move(tileset));
    }
    linkFallbacks();
}

} // namespace unciv::models::tilesets
