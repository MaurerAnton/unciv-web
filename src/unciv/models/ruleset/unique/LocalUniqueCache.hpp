#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace unciv::models::ruleset::unique {

/**
 * Used to cache results of getMatchingUniques.
 * Must only be used when we are sure the matching uniques will not change in the meantime.
 *
 * Mirrors com.unciv.models.ruleset.unique.LocalUniqueCache 1:1.
 * Uniques are cached unmultiplied and unfiltered (queried with
 * GameContext::IgnoreMultiplicationForCaching), then filtered by conditionalsApply(gameContext)
 * and multiplied by getUniqueMultiplier(gameContext) upon retrieval.
 */
class LocalUniqueCache {
public:
    using UniqueList = std::vector<const Unique*>;
    using UniqueProvider = std::function<UniqueList()>;

    /**
     * Optional runtime callbacks populated by the logic and ruleset layers so
     * LocalUniqueCache can query City, Civilization, Unique, UniqueType, and Timers
     * without circular header includes.
     */
    struct RuntimeHooks {
        std::function<std::string(const logic::city::City&)> getCityId;
        std::function<const logic::civilization::Civilization*(const logic::city::City&)>
            getCityCiv;
        std::function<GameContext(const logic::city::City&)> getCityState;
        std::function<UniqueList(const logic::city::City&, UniqueType, const GameContext&)>
            getCityLocalMatchingUniques;

        std::function<std::string(const logic::civilization::Civilization&)> getCivName;
        std::function<GameContext(const logic::civilization::Civilization&)> getCivState;
        std::function<UniqueList(
            const logic::civilization::Civilization&, UniqueType, const GameContext&)>
            getCivMatchingUniques;

        std::function<std::string(UniqueType)> getUniqueTypeName;
        std::function<bool(const Unique&, const GameContext&)> uniqueConditionalsApply;
        std::function<int(const Unique&, const GameContext&)> uniqueGetMultiplier;

        /** Optional profiling callback mirroring Timers.timeThis(name, block). */
        std::function<void(std::string_view spanName, const std::function<void()>& body)> timeThis;
    };

    bool cache = true;

    explicit LocalUniqueCache(bool cache = true);

    LocalUniqueCache(const LocalUniqueCache&) = default;
    LocalUniqueCache& operator=(const LocalUniqueCache&) = default;
    LocalUniqueCache(LocalUniqueCache&&) noexcept = default;
    LocalUniqueCache& operator=(LocalUniqueCache&&) noexcept = default;
    ~LocalUniqueCache() = default;

    /**
     * Mirrors LocalUniqueCache.forCityGetMatchingUniques(city, uniqueType, gameContext).
     *
     * City uniques are a combination of global civ uniques plus city-relevant uniques.
     * Civ uniques are cached separately so multiple cities sharing the same cache reuse them.
     */
    UniqueList forCityGetMatchingUniques(const logic::city::City& city,
                                         UniqueType uniqueType,
                                         const GameContext& gameContext) const;

    /** Overload defaulting gameContext to city.state. */
    UniqueList forCityGetMatchingUniques(const logic::city::City& city,
                                         UniqueType uniqueType) const;

    /**
     * Mirrors LocalUniqueCache.forCivGetMatchingUniques(civ, uniqueType, gameContext).
     *
     * The uniques cached are ALL civ uniques, regardless of conditional matching.
     * The uniques returned are uniques AFTER conditional matching and multiplication.
     */
    UniqueList forCivGetMatchingUniques(const logic::civilization::Civilization& civ,
                                        UniqueType uniqueType,
                                        const GameContext& gameContext) const;

    /** Overload defaulting gameContext to civ.state. */
    UniqueList forCivGetMatchingUniques(const logic::civilization::Civilization& civ,
                                        UniqueType uniqueType) const;

    /**
     * Compile-time typed overload of forCityGetMatchingUniques when City, Civilization,
     * Unique, and UniqueType are complete at the call site.
     */
    template <typename CityT, typename UniqueT = Unique>
    std::vector<const UniqueT*> forCityGetMatchingUniquesTyped(
        const CityT& city,
        UniqueType uniqueType,
        const GameContext& gameContext,
        std::string_view uniqueTypeName) const {
        std::string key = "city-" + city.id + "-" + std::string(uniqueTypeName);
        std::vector<const UniqueT*> result;
        const auto appendFiltered = [&](const UniqueList& cachedList) {
            for (const Unique* rawPtr : cachedList) {
                if (rawPtr == nullptr) continue;
                const auto* typedPtr = static_cast<const UniqueT*>(rawPtr);
                if (typedPtr->conditionalsApply(gameContext)) {
                    const int mult = typedPtr->getUniqueMultiplier(gameContext);
                    for (int m = 0; m < mult; ++m) {
                        result.push_back(typedPtr);
                    }
                }
            }
        };

        auto cityProvider = [&]() -> UniqueList {
            UniqueList collected;
            for (const auto& u :
                 city.getLocalMatchingUniques(uniqueType,
                                              GameContext::IgnoreMultiplicationForCaching)) {
                if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(u)>>) {
                    if (u != nullptr) {
                        collected.push_back(static_cast<const Unique*>(u));
                    }
                } else {
                    collected.push_back(static_cast<const Unique*>(&u));
                }
            }
            return collected;
        };

        if (!cache) {
            appendFiltered(cityProvider());
        } else {
            appendFiltered(getCached(key, cityProvider));
        }

        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(city.civ)>>) {
            if (city.civ != nullptr) {
                using CivType = std::remove_cv_t<std::remove_pointer_t<
                    std::remove_cvref_t<decltype(city.civ)>>>;
                auto civResults = forCivGetMatchingUniquesTyped<CivType, UniqueT>(
                    *city.civ, uniqueType, gameContext, uniqueTypeName);
                result.insert(result.end(), civResults.begin(), civResults.end());
            }
        } else {
            using CivType = std::remove_cvref_t<decltype(city.civ)>;
            auto civResults = forCivGetMatchingUniquesTyped<CivType, UniqueT>(
                city.civ, uniqueType, gameContext, uniqueTypeName);
            result.insert(result.end(), civResults.begin(), civResults.end());
        }
        return result;
    }

    /**
     * Compile-time typed overload of forCivGetMatchingUniques when Civilization, Unique,
     * and UniqueType are complete at the call site.
     */
    template <typename CivT, typename UniqueT = Unique>
    std::vector<const UniqueT*> forCivGetMatchingUniquesTyped(
        const CivT& civ,
        UniqueType uniqueType,
        const GameContext& gameContext,
        std::string_view uniqueTypeName) const {
        std::string key = "civ-" + civ.civName + "-" + std::string(uniqueTypeName);
        std::vector<const UniqueT*> result;
        const auto appendFiltered = [&](const UniqueList& cachedList) {
            for (const Unique* rawPtr : cachedList) {
                if (rawPtr == nullptr) continue;
                const auto* typedPtr = static_cast<const UniqueT*>(rawPtr);
                if (typedPtr->conditionalsApply(gameContext)) {
                    const int mult = typedPtr->getUniqueMultiplier(gameContext);
                    for (int m = 0; m < mult; ++m) {
                        result.push_back(typedPtr);
                    }
                }
            }
        };

        auto civProvider = [&]() -> UniqueList {
            UniqueList collected;
            for (const auto& u :
                 civ.getMatchingUniques(uniqueType, GameContext::IgnoreMultiplicationForCaching)) {
                if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(u)>>) {
                    if (u != nullptr) {
                        collected.push_back(static_cast<const Unique*>(u));
                    }
                } else {
                    collected.push_back(static_cast<const Unique*>(&u));
                }
            }
            return collected;
        };

        if (!cache) {
            appendFiltered(civProvider());
        } else {
            appendFiltered(getCached(key, civProvider));
        }
        return result;
    }

    /** Clears all cached entries. */
    void clear() noexcept;

    /** Number of currently cached keys. */
    std::size_t size() const noexcept { return keyToUniques_.size(); }

    /** Returns true if no entries are currently cached. */
    bool empty() const noexcept { return keyToUniques_.empty(); }

    /** Returns true if the given cache key is already populated. */
    bool containsKey(const std::string& key) const;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Gets cached results by key, computing and caching on miss when cache == true. */
    const UniqueList& getCached(const std::string& key, const UniqueProvider& provider) const;

    /** Mirrors LocalUniqueCache.get(key, sequence) for both cached and uncached modes. */
    UniqueList get(const std::string& key, const UniqueProvider& provider) const;

    static void appendFilteredAndMultiplied(const UniqueList& source,
                                            const GameContext& gameContext,
                                            const RuntimeHooks& hooks,
                                            UniqueList& out);

    static std::string uniqueTypeKeyPart(UniqueType uniqueType, const RuntimeHooks& hooks);

    // Pre-resolved lists of cached Unique pointers keyed by entity and UniqueType.
    mutable std::unordered_map<std::string, UniqueList> keyToUniques_;
};

} // namespace unciv::models::ruleset::unique
