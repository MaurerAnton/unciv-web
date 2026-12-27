#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <concepts>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city::managers {

/**
 * Manages religious pressures, follower counts, majority religion calculation,
 * holy city status, inquisitor protection, surrounding city pressure spread,
 * and first-adoption bonuses for a [City].
 *
 * Mirrors `com.unciv.logic.city.managers.CityReligionManager : IsPartOfGameInfoSerialization` 1:1.
 */
class CityReligionManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Easter-egg internal atheism/no-religion pressure key mirroring `Constants.noReligionName`. */
    static constexpr std::string_view NO_RELIGION_NAME = "The religion of TheLegend27";

    /**
     * Optional runtime callbacks decoupling `CityReligionManager` from complete `City`,
     * `Civilization`, `GameInfo`, and `Religion` definitions so header dependencies stay acyclic.
     *
     * Overlapping callbacks automatically fall back to `CityPopulationManager::RuntimeHooks`,
     * `CityExpansionManager::RuntimeHooks`, `CityResources::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, and `GameContext::RuntimeHooks` when left unset.
     */
    struct RuntimeHooks {
        // --- City ---
        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const City&)> getCityCiv;

        /** Mirrors `city.name`. */
        std::function<std::string(const City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const City&)> getCityLocation;

        /** Mirrors `city.getCenterTile()`. */
        std::function<map::tile::Tile*(const City&)> getCityCenterTile;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const City&)> getCityState;

        /** Mirrors `city.population.population`. */
        std::function<int(const City&)> getCityPopulation;

        /** Mirrors `city.isHolyCity()`. Defaults to `religionThisIsTheHolyCityOf != null && !isBlockedHolyCity`. */
        std::function<bool(const City&)> isCityHolyCity;

        /** Mirrors `&city.religion` (used when querying other cities in spread calculations). */
        std::function<const CityReligionManager*(const City&)> getCityReligionManager;

        /** Mirrors `city.forEachMatchingUnique(uniqueType, city.state, true, op)`. */
        std::function<void(
            const City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const City&, std::string_view filter)> cityMatchesInFilter;

        /** Mirrors `city.cityStats.update()`. */
        std::function<void(City&)> updateCityStats;

        // --- GameInfo ---
        /** Mirrors `gameInfo.isReligionEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;

        /** Mirrors `gameInfo.speed.religiousPressureAdjacentCity`. */
        std::function<int(const GameInfo&)> getGameInfoReligiousPressureAdjacentCity;

        /** Mirrors `gameInfo.speed.modifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        /** Mirrors `gameInfo.religions[religionName]`. */
        std::function<const models::Religion*(const GameInfo&, const std::string& religionName)>
            getGameInfoReligion;

        /** Mirrors `gameInfo.getCities()`. */
        std::function<std::vector<const City*>(const GameInfo&)> getGameInfoCities;

        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization&)>
            getCivState;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const civilization::Civilization&,
                           models::ruleset::unique::UniqueType)>
            civHasUnique;

        /** Mirrors `civ.getMatchingUniques(uniqueType)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType)>
            getCivMatchingUniques;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.addStat(stat, amount)`. */
        std::function<void(civilization::Civilization&, models::stats::Stat, int amount)>
            addCivStat;

        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const civilization::Civilization&, const map::tile::Tile&)>
            civHasExplored;

        /** Mirrors `civ.cache.updateCivResources()`. */
        std::function<void(civilization::Civilization&)> updateCivResources;

        /** Mirrors `civ.addNotification(text, location, category, icon)`. */
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
            models::ruleset::unique::TriggerNotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;

        // --- Religion ---
        /** Mirrors `religion.name`. */
        std::function<std::string(const models::Religion&)> getReligionName;

        /** Mirrors `religion.getReligionDisplayName()`. */
        std::function<std::string(const models::Religion&)> getReligionDisplayName;

        /** Mirrors `&religion.foundingCiv`. */
        std::function<civilization::Civilization*(const models::Religion&)> getReligionFoundingCiv;

        /** Mirrors `religion.isPantheon()`. */
        std::function<bool(const models::Religion&)> isReligionPantheon;

        /** Mirrors `religion.isMajorReligion()`. */
        std::function<bool(const models::Religion&)> isReligionMajorReligion;

        /** Mirrors `&religion.followerBeliefUniqueMap`. */
        std::function<const models::ruleset::unique::UniqueMap*(const models::Religion&)>
            getReligionFollowerBeliefUniqueMap;
    };

    /** Transient back-pointer to the owning [City] (`@Transient lateinit var city: City`). */
    City* city = nullptr;

    /** Name of the religion for which this city is the Holy City, if any. */
    std::optional<std::string> religionThisIsTheHolyCityOf;

    /** True if an Inquisitor removed Holy City status from this city. */
    bool isBlockedHolyCity = false;

    CityReligionManager();
    CityReligionManager(const CityReligionManager&) = default;
    CityReligionManager& operator=(const CityReligionManager&) = default;
    CityReligionManager(CityReligionManager&&) noexcept = default;
    CityReligionManager& operator=(CityReligionManager&&) noexcept = default;
    ~CityReligionManager() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    /** Mirrors `fun clone(): CityReligionManager`. */
    CityReligionManager clone() const;

    /**
     * Binds owning [city] and recalculates cached followers without triggering
     * majority-religion adoption notifications/bonuses.
     */
    void setTransients(City& cityRef);
    void setTransients(City* cityPtr);

    /** End-of-turn religious pressure update from surrounding cities and Holy City pressure. */
    void endTurn();

    // --- Follower belief unique queries ---

    /** Mirrors `@Readonly @Deprecated fun getUniques(uniqueType: UniqueType): Sequence<Unique>`. */
    std::vector<const models::ruleset::unique::Unique*> getUniques(
        models::ruleset::unique::UniqueType uniqueType) const;

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, filter, op)`. */
    template <typename Filter, typename Op>
    void forEachMatchingUnique(models::ruleset::unique::UniqueType uniqueType,
                               const models::ruleset::unique::GameContext& gameContext,
                               Filter&& filter,
                               Op&& op) const {
        const models::ruleset::unique::UniqueMap* uniqueMap = getMajorityReligionUniqueMap();
        if (uniqueMap == nullptr) {
            return;
        }
        uniqueMap->forEachMatchingUnique(
            uniqueType, gameContext, std::forward<Filter>(filter), std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, op)`. */
    template <typename Op>
    void forEachMatchingUnique(models::ruleset::unique::UniqueType uniqueType,
                               const models::ruleset::unique::GameContext& gameContext,
                               Op&& op) const {
        forEachMatchingUnique(uniqueType,
                              gameContext,
                              models::ruleset::unique::UniqueMap::NO_UNIQUE_FILTER,
                              std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(uniqueType, filter = ..., op = ...)` with default `city.state`. */
    template <typename Filter, typename Op>
        requires (!std::same_as<std::remove_cvref_t<Filter>, models::ruleset::unique::GameContext> &&
                  std::predicate<Filter&, const models::ruleset::unique::Unique&>)
    void forEachMatchingUnique(models::ruleset::unique::UniqueType uniqueType,
                               Filter&& filter,
                               Op&& op) const {
        forEachMatchingUnique(
            uniqueType, getCityStateContext(), std::forward<Filter>(filter), std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(uniqueType, op)` with default `city.state`. */
    template <typename Op>
    void forEachMatchingUnique(models::ruleset::unique::UniqueType uniqueType, Op&& op) const {
        forEachMatchingUnique(uniqueType,
                              getCityStateContext(),
                              models::ruleset::unique::UniqueMap::NO_UNIQUE_FILTER,
                              std::forward<Op>(op));
    }

    /** Mirrors `@Readonly fun getAllUniques(): Sequence<Unique>`. */
    std::vector<const models::ruleset::unique::Unique*> getAllUniques() const;

    /** Mirrors `forEachUnique(filter, op)`. */
    template <typename Filter, typename Op>
        requires std::predicate<Filter&, const models::ruleset::unique::Unique&>
    void forEachUnique(Filter&& filter, Op&& op) const {
        const models::ruleset::unique::UniqueMap* uniqueMap = getMajorityReligionUniqueMap();
        if (uniqueMap == nullptr) {
            return;
        }
        uniqueMap->forEachUnique(std::forward<Filter>(filter), std::forward<Op>(op));
    }

    /** Convenience overload iterating all follower-belief uniques without filter. */
    template <typename Op>
    void forEachUnique(Op&& op) const {
        const models::ruleset::unique::UniqueMap* uniqueMap = getMajorityReligionUniqueMap();
        if (uniqueMap == nullptr) {
            return;
        }
        uniqueMap->forEachUnique(std::forward<Op>(op));
    }

    // --- Pressures and followers ---

    /** Returns a copy of the per-religion pressure counter (`pressures.clone()`). */
    models::Counter<std::string> getPressures() const { return pressures_.clone(); }

    /** Adds [amount] religious pressure for [religionName] (no-op if religion is disabled). */
    void addPressure(const std::string& religionName,
                     int amount,
                     bool shouldUpdateFollowers = true);

    /** Removes pressures from all religions except [religion] and atheism (`NO_RELIGION_NAME`). */
    void removeAllPressuresExceptFor(const std::string& religion);

    /** Adjusts pressure and followers when city population changes by [populationChangeAmount]. */
    void updatePressureOnPopulationChange(int populationChangeAmount);

    /** Returns a copy of the cached follower counter (`followers.clone()`). */
    models::Counter<std::string> getNumberOfFollowers() const { return followers_.clone(); }

    /** Number of followers of [religion]. */
    int getFollowersOf(const std::string& religion) const { return followers_[religion]; }

    /** Number of followers of the current majority religion, or 0 if none. */
    int getFollowersOfMajorityReligion() const;

    /** Total followers of all religions other than [religion]. */
    int getFollowersOfOtherReligionsThan(std::string_view religion) const;

    /**
     * Removes all pantheons except for the one founded by the current owner of the city.
     * Should be called whenever a city changes hands (conquering, trading, etc.).
     */
    void removeUnknownPantheons();

    /** Name of the majority religion, or `std::nullopt` if no religion holds a majority. */
    std::optional<std::string> getMajorityReligionName() const;

    /** Pointer to the majority [models::Religion], or `nullptr` if none. */
    const models::Religion* getMajorityReligion() const;

    /**
     * Doesn't update pressures; returns the pressure that surrounding cities (and Holy City
     * self-pressure) would add if updated right now.
     */
    models::Counter<std::string> getPressuresFromSurroundingCities() const;

    /**
     * Returns true if an Inquisitor (unit with `PreventSpreadingReligion` and non-null `religion`,
     * different from [fromReligion] if specified) stands on or adjacent to this city.
     */
    bool isProtectedByInquisitor(const std::optional<std::string>& fromReligion = std::nullopt) const;

    /**
     * Calculates how much pressure [otherReligion] is lacking compared to the majority religion.
     * Gaining more than this amount makes [otherReligion] the majority.
     */
    int getPressureDeficit(const std::optional<std::string>& otherReligion) const;

    /** Read-only view of religions previously adopted by this city. */
    const gdx::OrderedSet<std::string>& getReligionsAtSomePointAdopted() const noexcept {
        return religionsAtSomePointAdopted_;
    }

    bool operator==(const CityReligionManager& other) const {
        return religionsAtSomePointAdopted_ == other.religionsAtSomePointAdopted_ &&
               pressures_ == other.pressures_ &&
               religionThisIsTheHolyCityOf == other.religionThisIsTheHolyCityOf &&
               isBlockedHolyCity == other.isBlockedHolyCity;
    }
    bool operator!=(const CityReligionManager& other) const {
        return !(*this == other);
    }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static CityReligionManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void clearAllPressures();
    void triggerReligionAdoption(const std::string& newMajorityReligion);
    void updateNumberOfFollowers(bool checkForReligionAdoption = true);
    void getAffectedBySurroundingCities();
    int getSpreadRange() const;
    int pressureAmountToAdjacentCities(const City& pressuredCity) const;
    int getPressureFromAdjacentCities() const;

    const models::ruleset::unique::UniqueMap* getMajorityReligionUniqueMap() const;
    models::ruleset::unique::GameContext getCityStateContext() const;

    // Tracked for "[Stats] when a city adopts this religion for the first time".
    gdx::OrderedSet<std::string> religionsAtSomePointAdopted_;
    models::Counter<std::string> pressures_;

    // Transient cached followers and lazy adjacent-city base pressure.
    models::Counter<std::string> followers_;
    mutable std::optional<int> pressureFromAdjacentCitiesCache_;
};

void to_json(nlohmann::json& j, const CityReligionManager& manager);
void from_json(const nlohmann::json& j, CityReligionManager& manager);

} // namespace unciv::logic::city::managers
