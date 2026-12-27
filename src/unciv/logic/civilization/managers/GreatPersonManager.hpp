#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Manages Great Person and Great General point accumulation, threshold scaling,
 * free Great Person entitlements, and the Maya Long Count Great Person pool.
 *
 * Mirrors `com.unciv.logic.civilization.managers.GreatPersonManager : IsPartOfGameInfoSerialization` 1:1.
 */
class GreatPersonManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Notification icon path mirroring `MayaCalendar.notificationIcon`. */
    static constexpr const char* MAYA_CALENDAR_NOTIFICATION_ICON = "MayaCalendar/Maya";

    /**
     * Optional runtime callbacks decoupling `GreatPersonManager` from complete `Civilization`,
     * `GameInfo`, `City`, and `UnitManager` definitions so header dependencies stay acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `BaseUnit::RuntimeHooks`, `PopupAlert::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, and `GreatPersonPointsBreakdown`
     * when left unset here.
     */
    struct RuntimeHooks {
        // --- Civilization & GameInfo ---
        /** Mirrors `civInfo.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&civInfo.gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const Civilization&)> getCivRuleset;

        /** Mirrors `civInfo.gameInfo.speed.modifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        /** Mirrors `civInfo.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civInfo.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civInfo.getCapital()`. */
        std::function<city::City*(const Civilization&)> getCivCapital;

        /** Mirrors `civInfo.getEquivalentUnit(unitName)`. */
        std::function<const models::ruleset::unit::BaseUnit*(const Civilization&,
                                                             const std::string& unitName)>
            getCivEquivalentUnit;

        /** Mirrors `civInfo.units.addUnit(baseUnit, city)`. */
        std::function<map::mapunit::MapUnit*(Civilization&,
                                             const models::ruleset::unit::BaseUnit& baseUnit,
                                             city::City* city)>
            addUnitToCiv;

        /** Mirrors `civInfo.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        /** Optional override mirroring `city.getGreatPersonPoints()`. Defaults to `GreatPersonPointsBreakdown(city).sum()`. */
        std::function<models::Counter<std::string>(const city::City&)> getCityGreatPersonPoints;
    };

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Base points, without speed modifier.
     * Initial values are lazily assigned in `getPointsRequiredForGreatPerson` as needed.
     */
    mutable models::Counter<std::string> pointsForNextGreatPersonCounter;

    int pointsForNextGreatGeneral = 200;

    /** Initial values assigned when needed in `getNewGreatPerson`. */
    models::Counter<std::string> pointsForNextGreatGeneralCounter;

    models::Counter<std::string> greatPersonPointsCounter;
    models::Counter<std::string> greatGeneralPointsCounter;
    int greatGeneralPoints = 0;
    int freeGreatPeople = 0;

    /** Marks subset of [freeGreatPeople] as subject to Maya ability restrictions (each only once until all used). */
    int mayaLimitedFreeGP = 0;

    /** Remaining candidates for Maya ability - whenever empty refilled from all GP, starts out empty. */
    gdx::OrderedSet<std::string> longCountGPPool;

    GreatPersonManager() = default;
    GreatPersonManager(const GreatPersonManager&) = default;
    GreatPersonManager& operator=(const GreatPersonManager&) = default;
    GreatPersonManager(GreatPersonManager&&) noexcept = default;
    GreatPersonManager& operator=(GreatPersonManager&&) noexcept = default;
    ~GreatPersonManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `fun clone(): GreatPersonManager`. */
    GreatPersonManager clone() const;

    /** Mirrors `@Readonly fun getPointsRequiredForGreatPerson(greatPerson: String): Int`. */
    int getPointsRequiredForGreatPerson(const std::string& greatPerson) const;

    /** Checks Great General and Great Person counters, returning the first eligible unit name (or `std::nullopt`). */
    std::optional<std::string> getNewGreatPerson();

    /** Add points from `getGreatPersonPointsForNextTurn()` (mirrors default parameter). */
    void addGreatPersonPoints();

    /** Add [toAdd] points to `greatPersonPointsCounter`. */
    void addGreatPersonPoints(const models::Counter<std::string>& toAdd);

    /** Add [amount] points for [name] (used in dev console). */
    void addGreatPersonPoints(const std::string& name, int amount);

    /** Triggers a Mayan Long Count Great Person grant and notification. */
    void triggerMayanGreatPerson();

    /** Get Great People specific to this manager's Civilization, already filtered by `isUnavailableBySettings`. */
    gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> getGreatPeople() const;

    /**
     * Returns the Great People this Civilization can currently select for a free grant.
     * An option being present does not guarantee placement will succeed when it is chosen.
     */
    gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> getFreeGreatPersonOptions() const;

    /**
     * Attempts to grant the named option, returning the placed unit or `nullptr` if the choice is not
     * currently available or placement fails. A failed placement consumes no entitlement or Maya
     * pool entry, though the existing placement internals may already have allocated a unit ID.
     */
    map::mapunit::MapUnit* chooseFreeGreatPerson(const std::string& unitName);

    /** Aggregates next-turn Great Person points across all cities of this civilization. */
    models::Counter<std::string> getGreatPersonPointsForNextTurn() const;

    bool operator==(const GreatPersonManager& other) const {
        return pointsForNextGreatPersonCounter == other.pointsForNextGreatPersonCounter &&
               pointsForNextGreatGeneral == other.pointsForNextGreatGeneral &&
               pointsForNextGreatGeneralCounter == other.pointsForNextGreatGeneralCounter &&
               greatPersonPointsCounter == other.greatPersonPointsCounter &&
               greatGeneralPointsCounter == other.greatGeneralPointsCounter &&
               greatGeneralPoints == other.greatGeneralPoints &&
               freeGreatPeople == other.freeGreatPeople &&
               mayaLimitedFreeGP == other.mayaLimitedFreeGP &&
               longCountGPPool == other.longCountGPPool;
    }
    bool operator!=(const GreatPersonManager& other) const { return !(*this == other); }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static GreatPersonManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Resolves the `UniqueType::GPPointPool` key for [greatPerson], or empty string if absent. */
    std::string getPoolKey(const std::string& greatPerson) const;
};

void to_json(nlohmann::json& j, const GreatPersonManager& manager);
void from_json(const nlohmann::json& j, GreatPersonManager& manager);

} // namespace unciv::logic::civilization::managers
