#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/tilesets/TileSet.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"

#include <functional>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::tilesets {

/**
 * Global cache of map tilesets across built-in assets and mods,
 * mirroring com.unciv.models.tilesets.TileSetCache.
 */
class TileSetCache : public gdx::OrderedMap<std::string, TileSet> {
public:
    static constexpr const char* DEFAULT_TILESET = "HexaRealm";

    using CurrentTileSetGetter = std::function<std::string()>;
    using CurrentTileSetSetter = std::function<void(const std::string&)>;
    using VisualModsProvider = std::function<std::vector<std::string>()>;
    using AvailableTileSetsProvider = std::function<std::vector<std::string>()>;
    using ModFoldersProvider = std::function<std::vector<gdx::FileHandle>()>;

    TileSetCache() = default;
    TileSetCache(const TileSetCache& other);
    TileSetCache& operator=(const TileSetCache& other);
    TileSetCache(TileSetCache&& other) = default;
    TileSetCache& operator=(TileSetCache&& other) = default;

    static TileSetCache& instance();

    bool containsKey(const std::string& tileSetName) const { return contains(tileSetName); }
    TileSet* get(const std::string& tileSetName) { return getPtr(tileSetName); }
    const TileSet* get(const std::string& tileSetName) const { return getPtr(tileSetName); }

    void setCurrentTileSetProvider(CurrentTileSetGetter getter,
                                   CurrentTileSetSetter setter = nullptr);
    void setVisualModsProvider(VisualModsProvider provider);
    void setAvailableTileSetsProvider(AvailableTileSetsProvider provider);
    void setModFoldersProvider(ModFoldersProvider provider);

    std::string getCurrentTileSetName() const;
    void setCurrentTileSetName(const std::string& tileSetName);

    TileSet& getCurrent();
    const TileSet& getCurrent() const;

    /**
     * Combine TileSetConfigs for chosen mods.
     * Vanilla is always active, even with a base ruleset mod active.
     * Permanent visual mods are always included when a visual mods provider is configured.
     * Other active mods are passed via `ruleSetMods`.
     */
    void assembleTileSetConfigs(const std::vector<std::string>& ruleSetMods = {});
    void assembleTileSetConfigs(const std::vector<std::string>& ruleSetMods,
                                const std::vector<std::string>& visualMods);

    template <typename StringSet>
        requires(std::is_same_v<std::decay_t<StringSet>, gdx::OrderedSet<std::string>> ||
                 std::is_same_v<std::decay_t<StringSet>, std::set<std::string>> ||
                 std::is_same_v<std::decay_t<StringSet>, std::unordered_set<std::string>>)
    void assembleTileSetConfigs(const StringSet& ruleSetMods) {
        std::vector<std::string> list(ruleSetMods.begin(), ruleSetMods.end());
        assembleTileSetConfigs(list);
    }

    /**
     * Load JSON tileset config files and perform an initial assembleTileSetConfigs({})
     * run without explicit mods. Hardened against broken mod JSON files.
     */
    void loadTileSetConfigs(bool consoleMode = false);

    /**
     * Standalone/explicit overload accepting available built-in tileset names and mod folder handles.
     */
    void loadTileSetConfigs(bool consoleMode,
                            const std::vector<std::string>& availableTileSets,
                            const std::vector<gdx::FileHandle>& modFolders);

    /**
     * Standalone helper loading internal tileset JSONs from `internalTileSetsPath` and mod
     * tilesets from each path in `modPaths`, linking fallbacks, and assembling configs.
     */
    void loadTileSetConfigsFromPaths(const std::string& internalTileSetsPath,
                                     const std::vector<std::string>& modPaths,
                                     const std::vector<std::string>& activeModNames = {});

    /**
     * Loads tileset configs from a single mod directory path or handle into the cache.
     */
    void loadModTileSetConfigs(const std::string& modPath);
    void loadModTileSetConfigs(const gdx::FileHandle& modFolder);

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);

private:
    void loadConfigFiles(const std::vector<gdx::FileHandle>& files, const std::string& configId);
    void linkFallbacks();
    void rebindCopiedFallbacks(const TileSetCache& source);

    std::string currentTileSetName_ = DEFAULT_TILESET;
    CurrentTileSetGetter currentTileSetGetter_;
    CurrentTileSetSetter currentTileSetSetter_;
    VisualModsProvider visualModsProvider_;
    AvailableTileSetsProvider availableTileSetsProvider_;
    ModFoldersProvider modFoldersProvider_;
};

} // namespace unciv::models::tilesets
