#include "unciv/models/ruleset/RulesetCache.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::models::ruleset {

namespace {

std::mutex& cacheHooksMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

RulesetCache::RuntimeHooks& cacheHooksSlot() {
    static auto* hooks = new RulesetCache::RuntimeHooks();
    return *hooks;
}

RulesetCache::RuntimeHooks currentCacheHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    return cacheHooksSlot();
}

gdx::FileHandle resolveModsFolder(const RulesetCache::RuntimeHooks& hooks, bool consoleMode) {
    if (consoleMode) {
        return gdx::FileHandle("mods");
    }
    if (hooks.getModsFolder) {
        return hooks.getModsFolder();
    }
    return gdx::Gdx::files().local("mods");
}

} // namespace

RulesetCache& RulesetCache::instance() {
    static auto* cache = new RulesetCache();
    return *cache;
}

gdx::FileHandle RulesetCache::getBuiltinRulesetFileHandle(metadata::BaseRuleset ruleset,
                                                          bool consoleMode) {
    const std::string fileName = "jsons/" + metadata::fullName(ruleset);
    if (consoleMode) {
        gdx::FileHandle direct(fileName);
        if (direct.exists()) {
            return direct;
        }
        gdx::FileHandle assetsFallback("assets/" + fileName);
        if (assetsFallback.exists()) {
            return assetsFallback;
        }
        return direct;
    }
    return gdx::Gdx::files().internal(fileName);
}

void RulesetCache::collectCauseMessages(const std::exception& ex,
                                        std::vector<std::string>& causeMessages) {
    if (ex.what() != nullptr && *ex.what() != '\0') {
        causeMessages.emplace_back(ex.what());
    }
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        collectCauseMessages(nested, causeMessages);
    } catch (...) {
    }
}

std::optional<Ruleset> RulesetCache::loadSingleRuleset(const gdx::FileHandle& modFolder,
                                                       std::vector<std::string>& errorLines,
                                                       std::mutex* errorLinesMutex) {
    try {
        Ruleset modRuleset;
        modRuleset.name = modFolder.name();
        modRuleset.load(modFolder.child("jsons"));
        modRuleset.folderLocation = modFolder;
        utils::Log::debug("Mod loaded successfully: %s", modRuleset.name);
        return modRuleset;
    } catch (const std::exception& ex) {
        std::vector<std::string> localErrors;
        localErrors.push_back("Exception loading mod '" + modFolder.name() + "':");
        const std::string topMessage = ex.what() ? std::string(ex.what()) : std::string();
        localErrors.push_back("  " + topMessage);

        std::vector<std::string> causes;
        collectCauseMessages(ex, causes);
        std::optional<std::string> detailCause;
        for (const std::string& msg : causes) {
            if (gdx::str::contains(msg, "line", true)) {
                detailCause = msg;
                break;
            }
        }
        if (!detailCause.has_value() && causes.size() > 1) {
            detailCause = causes.back();
        }
        if (detailCause.has_value() && *detailCause != topMessage) {
            localErrors.push_back("  " + *detailCause);
        }

        if (errorLinesMutex != nullptr) {
            std::lock_guard<std::mutex> lock(*errorLinesMutex);
            errorLines.insert(errorLines.end(), localErrors.begin(), localErrors.end());
        } else {
            errorLines.insert(errorLines.end(), localErrors.begin(), localErrors.end());
        }
        return std::nullopt;
    } catch (...) {
        std::vector<std::string> localErrors;
        localErrors.push_back("Exception loading mod '" + modFolder.name() + "':");
        localErrors.push_back("  Unknown exception");
        if (errorLinesMutex != nullptr) {
            std::lock_guard<std::mutex> lock(*errorLinesMutex);
            errorLines.insert(errorLines.end(), localErrors.begin(), localErrors.end());
        } else {
            errorLines.insert(errorLines.end(), localErrors.begin(), localErrors.end());
        }
        return std::nullopt;
    }
}

std::vector<std::string> RulesetCache::loadRulesets(bool consoleMode, bool noMods) {
    std::vector<gdx::FileHandle> modHandles;
    if (!noMods) {
        const auto hooks = currentCacheHooks();
        const gdx::FileHandle modsDir = resolveModsFolder(hooks, consoleMode);
        if (modsDir.exists() && modsDir.isDirectory()) {
            modHandles = modsDir.list();
        }
    }
    return loadRulesets(consoleMode, noMods, modHandles);
}

std::vector<std::string> RulesetCache::loadRulesets(
    bool consoleMode,
    bool noMods,
    const std::vector<gdx::FileHandle>& explicitModFolders) {
    // Register Stage 1 hooks before launching parallel worker threads.
    Ruleset::registerRuntimeHooks();

    constexpr bool kParallel = true; // set to false to debug loading issues more easily
    const std::int64_t startTimeMs = gdx::currentTimeMillis();

    std::mutex newRulesetsMutex;
    gdx::OrderedMap<std::string, Ruleset> newRulesets;

    auto loadBuiltinRuleset = [&](metadata::BaseRuleset base) {
        const gdx::FileHandle fileHandle = getBuiltinRulesetFileHandle(base, consoleMode);
        Ruleset loaded;
        loaded.name = metadata::fullName(base);
        try {
            loaded.load(fileHandle);
        } catch (const std::exception& ex) {
            std::cerr << "[RulesetCache] Failed to load built-in ruleset '" << loaded.name
                      << "' from '" << fileHandle.path() << "': "
                      << (ex.what() ? ex.what() : "(unknown)") << '\n';
            throw;
        }
        std::lock_guard<std::mutex> lock(newRulesetsMutex);
        std::string rulesetKey = loaded.name;
        newRulesets.insertOrAssign(std::move(rulesetKey), std::move(loaded));
    };

    // Base rulesets must be available for fallback for missing parts of custom rulesets.
    std::vector<std::function<void()>> builtinRulesetTasks;
    const auto& allBase = metadata::allBaseRulesets();
    builtinRulesetTasks.reserve(allBase.size());
    for (metadata::BaseRuleset base : allBase) {
        builtinRulesetTasks.emplace_back([&, base]() { loadBuiltinRuleset(base); });
    }
    utils::Concurrency::parallelize(builtinRulesetTasks, kParallel);

    // Make base rulesets available while loading other mods (in canonical BaseRuleset order).
    for (metadata::BaseRuleset base : allBase) {
        const std::string& full = metadata::fullName(base);
        if (const Ruleset* loadedBase = newRulesets.getPtr(full)) {
            insertOrAssign(full, *loadedBase);
        }
    }

    std::vector<std::string> errorLines;
    std::mutex errorLinesMutex;

    if (!noMods) {
        std::vector<std::function<void()>> modRulesetTasks;
        for (const gdx::FileHandle& modFolder : explicitModFolders) {
            const std::string folderName = modFolder.name();
            if (!folderName.empty() && folderName[0] == '.') {
                continue;
            }
            if (!modFolder.isDirectory()) {
                continue;
            }
            modRulesetTasks.emplace_back([&, modFolder]() {
                std::optional<Ruleset> modRuleset =
                    loadSingleRuleset(modFolder, errorLines, &errorLinesMutex);
                if (modRuleset.has_value()) {
                    std::lock_guard<std::mutex> lock(newRulesetsMutex);
                    std::string modName = modRuleset->name;
                    newRulesets.insertOrAssign(std::move(modName), std::move(*modRuleset));
                }
            });
        }

        utils::Concurrency::parallelize(modRulesetTasks, kParallel);
        if (utils::Log::shouldLog()) {
            for (const std::string& line : errorLines) {
                utils::Log::debug(line);
            }
        }
    }

    // Keep the old cache values until we are ready to replace everything atomically,
    // so the cache is never empty while loading ruleset files.
    clear();
    for (metadata::BaseRuleset base : allBase) {
        const std::string& full = metadata::fullName(base);
        if (Ruleset* loadedBase = newRulesets.getPtr(full)) {
            insertOrAssign(full, std::move(*loadedBase));
        }
    }
    for (auto& [rsName, rs] : newRulesets) {
        if (!contains(rsName)) {
            insertOrAssign(rsName, std::move(rs));
        }
    }

    const std::int64_t endTimeMs = gdx::currentTimeMillis();
    const std::int64_t loadTime = endTimeMs - startTimeMs;
    const std::string summaryLine =
        "Loaded " + std::to_string(size()) + " rulesets in " + std::to_string(loadTime) + "ms";

    const auto hooks = currentCacheHooks();
    if (hooks.logOutput) {
        hooks.logOutput(summaryLine);
    } else {
        std::cout << summaryLine << '\n';
    }

    return errorLines;
}

std::vector<std::string> RulesetCache::reloadSingleRuleset(const std::string& modName) {
    const auto hooks = currentCacheHooks();
    const gdx::FileHandle modsDir = resolveModsFolder(hooks, false);
    return reloadSingleRuleset(modName, modsDir);
}

std::vector<std::string> RulesetCache::reloadSingleRuleset(const std::string& modName,
                                                           const gdx::FileHandle& modsFolder) {
    Ruleset::registerRuntimeHooks();
    const gdx::FileHandle modFolder = modsFolder.child(modName);
    if (!modFolder.exists() || !modFolder.isDirectory()) {
        return {"No such mod"};
    }

    std::vector<std::string> errorLines;
    std::mutex errorLinesMutex;
    std::optional<Ruleset> loadedRuleset;

    std::vector<std::function<void()>> tasks;
    tasks.emplace_back([&]() {
        loadedRuleset = loadSingleRuleset(modFolder, errorLines, &errorLinesMutex);
    });
    utils::Concurrency::parallelize(tasks, true);

    if (loadedRuleset.has_value()) {
        insertOrAssign(modName, std::move(*loadedRuleset));
    }
    return errorLines;
}

Ruleset RulesetCache::getVanillaRuleset() const {
    const std::string& vanillaName = metadata::fullName(metadata::BaseRuleset::Civ_V_Vanilla);
    const Ruleset* found = getPtr(vanillaName);
    if (found == nullptr) {
        throw std::out_of_range("Vanilla ruleset '" + vanillaName + "' is not loaded in RulesetCache");
    }
    return found->clone(); // safeguard, so no-one edits the base ruleset by mistake
}

std::vector<std::string> RulesetCache::getSortedBaseRulesets() const {
    std::vector<std::string> baseRulesets;
    std::unordered_set<std::string> seen;
    for (const auto& [k, rs] : *this) {
        (void)k;
        if (rs.modOptions.isBaseRuleset && seen.insert(rs.name).second) {
            baseRulesets.push_back(rs.name);
        }
    }
    if (baseRulesets.size() < 2) {
        return baseRulesets;
    }

    // Sort base rulesets so built-in Unciv rulesets appear first (in BaseRuleset order),
    // followed by custom base rulesets sorted alphabetically.
    const auto& builtinEntries = metadata::allBaseRulesets();
    auto builtinRank = [&builtinEntries](const std::string& rulesetName) -> std::size_t {
        for (std::size_t idx = 0; idx < builtinEntries.size(); ++idx) {
            if (metadata::fullName(builtinEntries[idx]) == rulesetName) {
                return idx;
            }
        }
        return builtinEntries.size();
    };

    std::sort(baseRulesets.begin(), baseRulesets.end(),
              [&builtinRank](const std::string& lhs, const std::string& rhs) {
                  const std::size_t lhsRank = builtinRank(lhs);
                  const std::size_t rhsRank = builtinRank(rhs);
                  if (lhsRank != rhsRank) {
                      return lhsRank < rhsRank;
                  }
                  return lhs < rhs;
              });
    return baseRulesets;
}

Ruleset RulesetCache::getComplexRuleset(const logic::map::MapParameters& parameters) const {
    const auto hooks = currentCacheHooks();
    if (!hooks.getMapParametersModsAndBaseRuleset) {
        throw std::logic_error(
            "RulesetCache::RuntimeHooks::getMapParametersModsAndBaseRuleset is not configured");
    }
    const auto [modsSet, baseRulesetName] = hooks.getMapParametersModsAndBaseRuleset(parameters);
    const std::optional<std::string> optionalBase =
        baseRulesetName.empty() ? std::nullopt : std::optional<std::string>(baseRulesetName);
    return getComplexRuleset(modsSet, optionalBase);
}

Ruleset RulesetCache::getComplexRuleset(const metadata::GameParameters& parameters) const {
    const std::optional<std::string> optionalBase =
        parameters.baseRuleset.empty() ? std::nullopt
                                       : std::optional<std::string>(parameters.baseRuleset);
    return getComplexRuleset(parameters.mods, optionalBase);
}

Ruleset RulesetCache::getComplexRuleset(
    const gdx::OrderedSet<std::string>& mods,
    const std::optional<std::string>& optionalBaseRuleset) const {
    const Ruleset* basePtr = nullptr;
    std::optional<Ruleset> fallbackVanilla;

    if (optionalBaseRuleset.has_value()) {
        const Ruleset* candidate = getPtr(*optionalBaseRuleset);
        if (candidate != nullptr && candidate->modOptions.isBaseRuleset) {
            basePtr = candidate;
        }
    }
    if (basePtr == nullptr) {
        fallbackVanilla = getVanillaRuleset();
        basePtr = &(*fallbackVanilla);
    }

    std::vector<const Ruleset*> loadedMods;
    loadedMods.reserve(mods.size());
    for (const std::string& modName : mods) {
        const Ruleset* modPtr = getPtr(modName);
        if (modPtr != nullptr && !modPtr->modOptions.isBaseRuleset) {
            loadedMods.push_back(modPtr);
        }
    }

    return getComplexRuleset(*basePtr, loadedMods);
}

Ruleset RulesetCache::getComplexRuleset(
    const Ruleset& baseRuleset,
    const std::vector<const Ruleset*>& extensionRulesets) const {
    Ruleset newRuleset;

    std::vector<const Ruleset*> loadedMods;
    loadedMods.reserve(extensionRulesets.size() + 1);
    for (const Ruleset* ext : extensionRulesets) {
        if (ext != nullptr) {
            loadedMods.push_back(ext);
        }
    }
    loadedMods.push_back(&baseRuleset);

    std::stable_sort(loadedMods.begin(), loadedMods.end(),
                     [](const Ruleset* lhs, const Ruleset* rhs) {
                         return lhs->modOptions.isBaseRuleset && !rhs->modOptions.isBaseRuleset;
                     });

    for (const Ruleset* mod : loadedMods) {
        if (mod->modOptions.isBaseRuleset) {
            // Avoid accumulating onto a base ruleset's uniques list across repeated combines.
            newRuleset.modOptions.uniques.clear();
            newRuleset.modOptions.invalidateUniqueCaches();
            newRuleset.modOptions.isBaseRuleset = true;
            // Default tileset and unitset come from the base ruleset.
            newRuleset.modOptions.tileset = mod->modOptions.tileset;
            newRuleset.modOptions.unitset = mod->modOptions.unitset;
        }
        newRuleset.add(*mod);
        newRuleset.mods.insert(mod->name);
    }

    newRuleset.updateBuildingCosts(); // Calculate building costs only after all mods are added.
    newRuleset.updateResourceTransients();

    return newRuleset;
}

Ruleset RulesetCache::getComplexRuleset(const Ruleset& baseRuleset,
                                        const std::vector<Ruleset>& extensionRulesets) const {
    std::vector<const Ruleset*> ptrs;
    ptrs.reserve(extensionRulesets.size());
    for (const Ruleset& ext : extensionRulesets) {
        ptrs.push_back(&ext);
    }
    return getComplexRuleset(baseRuleset, ptrs);
}

std::pair<std::optional<Ruleset>, Ruleset::ErrorList> RulesetCache::checkCombinedModLinks(
    const gdx::OrderedSet<std::string>& mods,
    const std::optional<std::string>& baseRuleset,
    bool tryFixUnknownUniques) const {
    try {
        Ruleset newRuleset = getComplexRuleset(mods, baseRuleset);
        newRuleset.modOptions.isBaseRuleset = true; // Ensure full link validation runs.
        Ruleset::ErrorList errors = newRuleset.getErrorList(tryFixUnknownUniques);
        return {std::move(newRuleset), std::move(errors)};
    } catch (const std::runtime_error& ex) {
        // Mirrors catching UncivShowableException (e.g. building depending on missing tech).
        return {std::nullopt,
                Ruleset::ErrorList::of(ex.what() ? std::string(ex.what()) : std::string(),
                                       Ruleset::ErrorSeverity::Error)};
    }
}

nlohmann::json RulesetCache::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [key, rs] : *this) {
        obj[key] = rs.toJson();
    }
    return obj;
}

void RulesetCache::fromJson(const nlohmann::json& j) {
    clear();
    if (!j.is_object()) {
        return;
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        Ruleset rs = Ruleset::fromJson(it.value());
        if (rs.name.empty()) {
            rs.name = it.key();
        }
        insertOrAssign(it.key(), std::move(rs));
    }
}

void RulesetCache::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = std::move(hooks);
}

RulesetCache::RuntimeHooks RulesetCache::getRuntimeHooks() {
    return currentCacheHooks();
}

void RulesetCache::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const RulesetCache& cache) {
    j = cache.toJson();
}

void from_json(const nlohmann::json& j, RulesetCache& cache) {
    cache.fromJson(j);
}

} // namespace unciv::models::ruleset
