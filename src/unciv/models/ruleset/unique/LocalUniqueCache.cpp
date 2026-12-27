#include "unciv/models/ruleset/unique/LocalUniqueCache.hpp"

#include <mutex>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

std::mutex& cacheHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LocalUniqueCache::RuntimeHooks& cacheHooksSlot() {
    static LocalUniqueCache::RuntimeHooks hooks;
    return hooks;
}

LocalUniqueCache::RuntimeHooks currentCacheHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    return cacheHooksSlot();
}

} // namespace

void LocalUniqueCache::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = std::move(hooks);
}

LocalUniqueCache::RuntimeHooks LocalUniqueCache::getRuntimeHooks() {
    return currentCacheHooks();
}

void LocalUniqueCache::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = RuntimeHooks{};
}

LocalUniqueCache::LocalUniqueCache(bool cacheEnabled) : cache(cacheEnabled) {}

std::string LocalUniqueCache::uniqueTypeKeyPart(UniqueType uniqueType, const RuntimeHooks& hooks) {
    if (hooks.getUniqueTypeName) {
        return hooks.getUniqueTypeName(uniqueType);
    }
    return std::to_string(static_cast<int>(uniqueType));
}

void LocalUniqueCache::appendFilteredAndMultiplied(const UniqueList& source,
                                                   const GameContext& gameContext,
                                                   const RuntimeHooks& hooks,
                                                   UniqueList& out) {
    for (const Unique* uniquePtr : source) {
        if (uniquePtr == nullptr) {
            continue;
        }
        const bool applies =
            hooks.uniqueConditionalsApply ? hooks.uniqueConditionalsApply(*uniquePtr, gameContext)
                                          : true;
        if (!applies) {
            continue;
        }
        const int multiplier =
            hooks.uniqueGetMultiplier ? hooks.uniqueGetMultiplier(*uniquePtr, gameContext) : 1;
        for (int m = 0; m < multiplier; ++m) {
            out.push_back(uniquePtr);
        }
    }
}

const LocalUniqueCache::UniqueList& LocalUniqueCache::getCached(
    const std::string& key,
    const UniqueProvider& provider) const {
    auto it = keyToUniques_.find(key);
    if (it != keyToUniques_.end()) {
        return it->second;
    }
    UniqueList results = provider ? provider() : UniqueList{};
    auto inserted = keyToUniques_.emplace(key, std::move(results));
    return inserted.first->second;
}

LocalUniqueCache::UniqueList LocalUniqueCache::get(const std::string& key,
                                                   const UniqueProvider& provider) const {
    if (!cache) {
        return provider ? provider() : UniqueList{};
    }
    return getCached(key, provider);
}

LocalUniqueCache::UniqueList LocalUniqueCache::forCityGetMatchingUniques(
    const logic::city::City& city,
    UniqueType uniqueType,
    const GameContext& gameContext) const {
    const auto hooks = currentCacheHooks();
    UniqueList combined;

    auto execute = [&]() {
        // City uniques are a combination of *global civ* uniques plus *city relevant* uniques
        // (see City.getMatchingUniques()). We cache civ uniques separately so multiple cities
        // sharing the same LocalUniqueCache reuse the civ-level list.
        const std::string cityId = hooks.getCityId ? hooks.getCityId(city) : std::string{};
        const std::string key = "city-" + cityId + "-" + uniqueTypeKeyPart(uniqueType, hooks);

        auto cityProvider = [&]() -> UniqueList {
            if (!hooks.getCityLocalMatchingUniques) {
                return {};
            }
            return hooks.getCityLocalMatchingUniques(
                city, uniqueType, GameContext::IgnoreMultiplicationForCaching);
        };

        if (!cache) {
            UniqueList rawCityUniques = cityProvider();
            appendFilteredAndMultiplied(rawCityUniques, gameContext, hooks, combined);
        } else {
            const UniqueList& cachedCityUniques = getCached(key, cityProvider);
            appendFilteredAndMultiplied(cachedCityUniques, gameContext, hooks, combined);
        }

        if (hooks.getCityCiv) {
            if (const auto* civ = hooks.getCityCiv(city)) {
                UniqueList civUniques = forCivGetMatchingUniques(*civ, uniqueType, gameContext);
                combined.insert(combined.end(), civUniques.begin(), civUniques.end());
            }
        }
    };

    // Preserve exact upstream profiling span name (including original spelling).
    if (hooks.timeThis) {
        hooks.timeThis("LocalUniqueCache.forCiyGetMatchingUniques", execute);
    } else {
        execute();
    }
    return combined;
}

LocalUniqueCache::UniqueList LocalUniqueCache::forCityGetMatchingUniques(
    const logic::city::City& city,
    UniqueType uniqueType) const {
    const auto hooks = currentCacheHooks();
    const GameContext context =
        hooks.getCityState ? hooks.getCityState(city)
                           : GameContext(const_cast<logic::city::City*>(&city));
    return forCityGetMatchingUniques(city, uniqueType, context);
}

LocalUniqueCache::UniqueList LocalUniqueCache::forCivGetMatchingUniques(
    const logic::civilization::Civilization& civ,
    UniqueType uniqueType,
    const GameContext& gameContext) const {
    const auto hooks = currentCacheHooks();
    UniqueList filtered;

    auto execute = [&]() {
        // The uniques CACHED are ALL civ uniques, regardless of conditional matching.
        // The uniques RETURNED are uniques AFTER conditional matching and multiplication.
        // This allows reuse of cached values across runs with different conditionals (e.g.
        // iterating all tiles and evaluating StatPercentForObject per tile).
        const std::string civName = hooks.getCivName ? hooks.getCivName(civ) : std::string{};
        const std::string key = "civ-" + civName + "-" + uniqueTypeKeyPart(uniqueType, hooks);

        auto civProvider = [&]() -> UniqueList {
            if (!hooks.getCivMatchingUniques) {
                return {};
            }
            return hooks.getCivMatchingUniques(
                civ, uniqueType, GameContext::IgnoreMultiplicationForCaching);
        };

        if (!cache) {
            UniqueList rawCivUniques = civProvider();
            appendFilteredAndMultiplied(rawCivUniques, gameContext, hooks, filtered);
        } else {
            const UniqueList& cachedCivUniques = getCached(key, civProvider);
            appendFilteredAndMultiplied(cachedCivUniques, gameContext, hooks, filtered);
        }
    };

    if (hooks.timeThis) {
        hooks.timeThis("LocalUniqueCache.forCivGetMatchingUniques", execute);
    } else {
        execute();
    }
    return filtered;
}

LocalUniqueCache::UniqueList LocalUniqueCache::forCivGetMatchingUniques(
    const logic::civilization::Civilization& civ,
    UniqueType uniqueType) const {
    const auto hooks = currentCacheHooks();
    const GameContext context =
        hooks.getCivState ? hooks.getCivState(civ)
                          : GameContext(const_cast<logic::civilization::Civilization*>(&civ));
    return forCivGetMatchingUniques(civ, uniqueType, context);
}

void LocalUniqueCache::clear() noexcept {
    keyToUniques_.clear();
}

bool LocalUniqueCache::containsKey(const std::string& key) const {
    return keyToUniques_.find(key) != keyToUniques_.end();
}

} // namespace unciv::models::ruleset::unique
