#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/skins/SkinConfig.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::models::skins {

/**
 * Global cache of UI skin configurations across built-in skins and mods,
 * mirroring com.unciv.models.skins.SkinCache.
 */
class SkinCache : public gdx::OrderedMap<std::string, SkinConfig> {
public:
    using VisualModsProvider = std::function<std::vector<std::string>()>;
    using AvailableSkinsProvider = std::function<std::vector<std::string>()>;
    using ModFoldersProvider = std::function<std::vector<gdx::FileHandle>()>;

    SkinCache() = default;

    static SkinCache& instance();

    bool containsKey(const std::string& skinName) const { return contains(skinName); }
    SkinConfig* get(const std::string& skinName) { return getPtr(skinName); }
    const SkinConfig* get(const std::string& skinName) const { return getPtr(skinName); }

    void setVisualModsProvider(VisualModsProvider provider);
    void setAvailableSkinsProvider(AvailableSkinsProvider provider);
    void setModFoldersProvider(ModFoldersProvider provider);

    /**
     * Combine SkinConfigs for chosen mods.
     * Vanilla is always active, even with a base ruleset mod active.
     * Permanent visual mods are always included when a visual mods provider is configured.
     * Other active mods are passed via `ruleSetMods`.
     */
    void assembleSkinConfigs(const std::vector<std::string>& ruleSetMods = {});
    void assembleSkinConfigs(const std::vector<std::string>& ruleSetMods,
                             const std::vector<std::string>& visualMods);

    template <typename StringSet>
        requires(std::is_same_v<std::decay_t<StringSet>, gdx::OrderedSet<std::string>> ||
                 std::is_same_v<std::decay_t<StringSet>, std::set<std::string>> ||
                 std::is_same_v<std::decay_t<StringSet>, std::unordered_set<std::string>>)
    void assembleSkinConfigs(const StringSet& ruleSetMods) {
        std::vector<std::string> list(ruleSetMods.begin(), ruleSetMods.end());
        assembleSkinConfigs(list);
    }

    /**
     * Load built-in and mod SkinConfig JSON files and run an initial assembleSkinConfigs({}).
     */
    void loadSkinConfigs(bool consoleMode = false);

    /**
     * Standalone/explicit overload accepting available built-in skin names and mod folder handles.
     */
    void loadSkinConfigs(bool consoleMode,
                         const std::vector<std::string>& availableSkins,
                         const std::vector<gdx::FileHandle>& modFolders);

    /**
     * Standalone helper loading internal skin JSONs from `internalSkinsPath` and mod skins
     * from each path in `modPaths`, followed by assembling configs for the given active mods.
     */
    void loadSkinConfigsFromPaths(const std::string& internalSkinsPath,
                                  const std::vector<std::string>& modPaths,
                                  const std::vector<std::string>& activeModNames = {});

    /**
     * Loads skin configs from a single mod directory path or handle into `allConfigs_`.
     */
    void loadModSkinConfigs(const std::string& modPath);
    void loadModSkinConfigs(const gdx::FileHandle& modFolder);

    void clearAllConfigs();

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);

private:
    struct SkinAndMod {
        std::string skin;
        std::string mod;

        bool operator==(const SkinAndMod& other) const = default;
        bool operator<(const SkinAndMod& other) const {
            if (mod != other.mod) return mod < other.mod;
            return skin < other.skin;
        }
    };

    void loadInternalSkinFiles(const std::vector<gdx::FileHandle>& fileHandles);

    std::map<SkinAndMod, SkinConfig> allConfigs_;
    VisualModsProvider visualModsProvider_;
    AvailableSkinsProvider availableSkinsProvider_;
    ModFoldersProvider modFoldersProvider_;
};

} // namespace unciv::models::skins
