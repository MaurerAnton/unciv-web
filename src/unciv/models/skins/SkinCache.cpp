#include "unciv/models/skins/SkinCache.hpp"

#include "gdx/Gdx.hpp"

#include <cassert>
#include <exception>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::models::skins {

SkinCache& SkinCache::instance() {
    static SkinCache cache;
    return cache;
}

void SkinCache::setVisualModsProvider(VisualModsProvider provider) {
    visualModsProvider_ = std::move(provider);
}

void SkinCache::setAvailableSkinsProvider(AvailableSkinsProvider provider) {
    availableSkinsProvider_ = std::move(provider);
}

void SkinCache::setModFoldersProvider(ModFoldersProvider provider) {
    modFoldersProvider_ = std::move(provider);
}

void SkinCache::assembleSkinConfigs(const std::vector<std::string>& ruleSetMods) {
    std::vector<std::string> visualMods;
    if (visualModsProvider_) {
        visualMods = visualModsProvider_();
    }
    assembleSkinConfigs(ruleSetMods, visualMods);
}

void SkinCache::assembleSkinConfigs(const std::vector<std::string>& ruleSetMods,
                                    const std::vector<std::string>& visualMods) {
    // Needs to be an ordered list and not a set, so subsequent mods override previous ones
    // deterministically instead of relying on hash order.
    std::vector<std::string> mods;
    mods.reserve(1 + visualMods.size() + ruleSetMods.size());
    mods.emplace_back(""); // Placeholder for built-in skins

    for (const auto& mod : visualMods) {
        mods.push_back(mod);
    }
    for (const auto& mod : ruleSetMods) {
        mods.push_back(mod);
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

    clear();
    for (const auto& mod : distinctMods) {
        // Built-in skins all have empty strings as their `.mod`, so loop through all matching entries.
        for (const auto& [key, config] : allConfigs_) {
            if (key.mod != mod) continue;
            const std::string& skin = key.skin;
            if (SkinConfig* existing = getPtr(skin)) {
                existing->updateConfig(config);
            } else {
                insertOrAssign(skin, config.clone());
            }
        }
    }
}

void SkinCache::loadInternalSkinFiles(const std::vector<gdx::FileHandle>& fileHandles) {
    for (const auto& configFile : fileHandles) {
        const std::string skinName =
            gdx::str::removeSuffix(configFile.nameWithoutExtension(), "Config");
        try {
            const SkinAndMod key{skinName, ""};
            assert(allConfigs_.find(key) == allConfigs_.end());
            allConfigs_[key] = SkinConfig::fromJsonFile(configFile);
            gdx::Gdx::app().debug("SkinCache",
                                  "SkinConfig loaded successfully: " + configFile.name());
        } catch (const std::exception& ex) {
            gdx::Gdx::app().debug("SkinCache",
                                  "Exception loading SkinConfig '" + configFile.path() + "':");
            gdx::Gdx::app().debug("SkinCache", std::string("  ") + ex.what());
        }
    }
}

void SkinCache::loadModSkinConfigs(const std::string& modPath) {
    loadModSkinConfigs(gdx::FileHandle(modPath));
}

void SkinCache::loadModSkinConfigs(const gdx::FileHandle& modFolder) {
    const std::string modName = modFolder.name();
    if (gdx::str::startsWith(modName, ".")) return;
    if (!modFolder.isDirectory()) return;

    std::string skinName;
    for (const auto& configFile : modFolder.child("jsons/Skins").list()) {
        try {
            skinName = gdx::str::removeSuffix(configFile.nameWithoutExtension(), "Config");
            const SkinAndMod key{skinName, modName};
            assert(allConfigs_.find(key) == allConfigs_.end());
            allConfigs_[key] = SkinConfig::fromJsonFile(configFile);
            gdx::Gdx::app().debug("SkinCache", "Skin loaded successfully: " + configFile.path());
        } catch (const std::exception& ex) {
            gdx::Gdx::app().debug("SkinCache",
                                  "Exception loading Skin '" + modFolder.name() + "/jsons/Skins/" +
                                      skinName + "':");
            gdx::Gdx::app().debug("SkinCache", std::string("  ") + ex.what());
        }
    }
}

void SkinCache::loadSkinConfigs(bool consoleMode) {
    allConfigs_.clear();

    // Load internal skins
    std::vector<gdx::FileHandle> fileHandles;
    if (consoleMode) {
        fileHandles = gdx::FileHandle("jsons/Skins").list();
    } else if (availableSkinsProvider_) {
        for (const auto& skin : availableSkinsProvider_()) {
            gdx::FileHandle handle = gdx::Gdx::files().internal("jsons/Skins/" + skin + ".json");
            if (handle.exists()) {
                fileHandles.push_back(std::move(handle));
            }
        }
    } else {
        for (const auto& handle : gdx::Gdx::files().internal("jsons/Skins").list()) {
            if (!handle.isDirectory() && handle.extension() == "json") {
                fileHandles.push_back(handle);
            }
        }
    }
    loadInternalSkinFiles(fileHandles);

    // Load mod skins
    std::vector<gdx::FileHandle> modsHandles;
    if (consoleMode) {
        modsHandles = gdx::FileHandle("mods").list();
    } else if (modFoldersProvider_) {
        modsHandles = modFoldersProvider_();
    } else {
        modsHandles = gdx::Gdx::files().local("mods").list();
    }

    for (const auto& modFolder : modsHandles) {
        loadModSkinConfigs(modFolder);
    }

    assembleSkinConfigs(std::vector<std::string>{}); // Initial game setup with no game loaded
}

void SkinCache::loadSkinConfigs(bool consoleMode,
                                const std::vector<std::string>& availableSkins,
                                const std::vector<gdx::FileHandle>& modFolders) {
    allConfigs_.clear();

    std::vector<gdx::FileHandle> fileHandles;
    if (consoleMode) {
        fileHandles = gdx::FileHandle("jsons/Skins").list();
    } else {
        for (const auto& skin : availableSkins) {
            gdx::FileHandle handle = gdx::Gdx::files().internal("jsons/Skins/" + skin + ".json");
            if (handle.exists()) {
                fileHandles.push_back(std::move(handle));
            }
        }
    }
    loadInternalSkinFiles(fileHandles);

    for (const auto& modFolder : modFolders) {
        loadModSkinConfigs(modFolder);
    }

    assembleSkinConfigs(std::vector<std::string>{});
}

void SkinCache::loadSkinConfigsFromPaths(const std::string& internalSkinsPath,
                                         const std::vector<std::string>& modPaths,
                                         const std::vector<std::string>& activeModNames) {
    allConfigs_.clear();

    if (!internalSkinsPath.empty()) {
        std::vector<gdx::FileHandle> internalFiles;
        for (const auto& fh : gdx::FileHandle(internalSkinsPath).list()) {
            if (!fh.isDirectory() && fh.extension() == "json") {
                internalFiles.push_back(fh);
            }
        }
        loadInternalSkinFiles(internalFiles);
    }

    for (const auto& modPath : modPaths) {
        loadModSkinConfigs(modPath);
    }

    assembleSkinConfigs(activeModNames);
}

void SkinCache::clearAllConfigs() {
    allConfigs_.clear();
    clear();
}

nlohmann::json SkinCache::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [skinName, config] : *this) {
        j[skinName] = config.toJson();
    }
    return j;
}

void SkinCache::fromJson(const nlohmann::json& j) {
    if (j.is_discarded() || !j.is_object()) {
        throw std::runtime_error("SkinCache JSON must be a valid object");
    }
    clear();
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.value().is_null()) continue;
        insertOrAssign(it.key(), SkinConfig::fromJson(it.value()));
    }
}

} // namespace unciv::models::skins
