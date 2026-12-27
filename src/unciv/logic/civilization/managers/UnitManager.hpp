#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::civilization::managers {

/**
 * Manages the ordered list of [map::mapunit::MapUnit] instances belonging to a [Civilization],
 * unit spawning/placement near cities and tiles, triggered unit gain/loss effects, religious unit
 * affiliation, Great Person birth notifications/quests, and unit lookup queries.
 *
 * Not part of `GameInfo` serialization: on game load, [unitList_] is rebuilt from `Tile` unit
 * slots via `Tile::setUnitTransients -> MapUnit::assignOwner -> UnitManager::addUnit`.
 *
 * Mirrors `com.unciv.logic.civilization.managers.UnitManager` 1:1.
 */
class UnitManager {
public:
    /**
     * Optional runtime callbacks decoupling `UnitManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `City`, `QuestManager`, `ReligionManager`)
     * so header dependencies remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`PopupAlert::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `BaseUnit::RuntimeHooks`, `Building::RuntimeHooks`, `Spy::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `CityReligionManager::RuntimeHooks`,
     * `CityPopulationManager::RuntimeHooks`, `GameContext::RuntimeHooks`) when left unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo ---
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<map::TileMap*(GameInfo&)> getGameInfoTileMap;

        /** Mirrors `gameInfo.isReligionEnabled()`. */
        std::function<bool(const GameInfo&)> isGameInfoReligionEnabled;

        /** Mirrors `gameInfo.getAliveCityStates()`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoAliveCityStates;

        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `&civ.getEquivalentUnit(baseUnit)`. */
        std::function<const models::ruleset::unit::BaseUnit*(
            const Civilization&, const models::ruleset::unit::BaseUnit&)>
            getCivEquivalentUnit;

        /** Mirrors `civ.religionManager.religion`. */
        std::function<const models::Religion*(const Civilization&)> getCivReligion;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.forEachTriggeredUnique(trigger, state, triggerFilter, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;

        /** Mirrors `civ.cache.updateCivResources()`. */
        std::function<void(Civilization&)> updateCivResources;

        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(Civilization&)> updateCivStatsForNextTurn;

        /** Mirrors `civ.passThroughImpassableUnlocked = true; civ.passableImpassables.add(terrain)`. */
        std::function<void(Civilization&, const std::string& terrainName)>
            unlockCivPassableImpassable;

        /** Mirrors `cityState.questManager.handleIndividualQuests()`. */
        std::function<void(Civilization& cityState)> handleCityStateIndividualQuests;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        /** Mirrors `city.name`. */
        std::function<std::string(const city::City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const city::City&)> getCityLocation;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const city::City&)> getCityState;

        /** Mirrors `city.isInResistance()`. */
        std::function<bool(const city::City&)> isCityInResistance;

        /** Mirrors `city.isNaval()`. */
        std::function<bool(const city::City&)> isCityNaval;

        /** Mirrors `city.religion.getMajorityReligionName()`. */
        std::function<std::optional<std::string>(const city::City&)> getCityMajorityReligionName;
    };

    /** Back-pointer to the owning [Civilization] (`val civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    UnitManager() = default;
    explicit UnitManager(Civilization& civInfoRef) noexcept : civInfo(&civInfoRef) {}
    explicit UnitManager(Civilization* civInfoPtr) noexcept : civInfo(civInfoPtr) {}
    UnitManager(const UnitManager&) = default;
    UnitManager& operator=(const UnitManager&) = default;
    UnitManager(UnitManager&&) noexcept = default;
    UnitManager& operator=(UnitManager&&) noexcept = default;
    ~UnitManager() = default;

    void setCivInfo(Civilization& civInfoRef) noexcept { civInfo = &civInfoRef; }
    void setCivInfo(Civilization* civInfoPtr) noexcept { civInfo = civInfoPtr; }

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /**
     * Creates a new [MapUnit] and places it on the map.
     * @param unitName The [BaseUnit] name to instantiate - auto-mapped to a nation equivalent if one exists.
     * @param city     The City to place the new unit in or near (`nullptr` chooses a suitable city).
     * @return The new unit, or `nullptr` if invalid unitName, no tile found, or civ has no cities.
     */
    map::mapunit::MapUnit* addUnit(const std::string& unitName, city::City* city = nullptr);

    /**
     * Creates a new [MapUnit] and places it on the map.
     * @param baseUnit The [BaseUnit] to instantiate - auto-mapped to a nation equivalent if one exists.
     * @param city     The City to place the new unit in or near (`nullptr` chooses a suitable city).
     * @return The new unit, or `nullptr` if no tile found or civ has no cities.
     */
    map::mapunit::MapUnit* addUnit(const models::ruleset::unit::BaseUnit& baseUnit,
                                   city::City* city = nullptr);

    /**
     * Tries to place a [unitName] unit into the tile closest to [location].
     * @throws std::out_of_range if [unitName] is not found in `ruleset.units`.
     * @return Created [MapUnit], or `nullptr` if no suitable tile was found.
     */
    map::mapunit::MapUnit* placeUnitNearTile(const map::HexCoord& location,
                                             const std::string& unitName);

    /**
     * Tries to place a [baseUnit] unit into the tile closest to [location], copying optional
     * statistics from [copiedFrom], triggering gain uniques, updating resources and impassable
     * terrain permissions, and setting religious unit affiliation.
     * @return Created [MapUnit], or `nullptr` if no suitable tile was found.
     */
    map::mapunit::MapUnit* placeUnitNearTile(const map::HexCoord& location,
                                             const models::ruleset::unit::BaseUnit& baseUnit,
                                             std::optional<int> unitId = std::nullopt,
                                             map::mapunit::MapUnit* copiedFrom = nullptr);

    /** Mirrors `@Readonly fun getCivUnitsSize(): Int = unitList.size`. */
    int getCivUnitsSize() const noexcept { return static_cast<int>(unitList_.size()); }

    /**
     * Returns an ordered snapshot of all units owned by [civInfo].
     * Mirrors `@Readonly fun getCivUnits(): Sequence<MapUnit>`.
     */
    std::vector<map::mapunit::MapUnit*> getCivUnits() const { return unitList_; }

    /** Mirrors `@Readonly fun getCivGreatPeople(): Sequence<MapUnit>`. */
    std::vector<map::mapunit::MapUnit*> getCivGreatPeople() const;

    /**
     * Assigns an existing [mapUnit] to this manager.
     *
     * Used during load game via `setTransients` to regenerate a Civilization's unit list
     * from serialized `Tile` fields.
     * @param updateCivInfo When `true`, updates stats for next turn and (if needed) civ resources.
     */
    void addUnit(map::mapunit::MapUnit& mapUnit, bool updateCivInfo = true);
    void addUnit(map::mapunit::MapUnit* mapUnit, bool updateCivInfo = true);

    /**
     * Removes [mapUnit] from this manager and (when [updateCivInfo] is true) refreshes
     * upkeep stats, resources, and triggers `TriggerUponLosingUnit` uniques.
     */
    void removeUnit(map::mapunit::MapUnit& mapUnit, bool updateCivInfo = true);
    void removeUnit(map::mapunit::MapUnit* mapUnit, bool updateCivInfo = true);

    /** Mirrors `@Readonly fun getIdleUnits()`. */
    std::vector<map::mapunit::MapUnit*> getIdleUnits() const;

    /** Mirrors `@Readonly fun getUnitById(id: Int)`. */
    map::mapunit::MapUnit* getUnitById(int id) const;

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const models::ruleset::Ruleset& requireRuleset() const;
    GameInfo& requireGameInfo() const;

    /**
     * Ordered non-owning pointers to all units of [civInfo].
     * Replaced via copy-on-mutate in [addUnit] / [removeUnit] to mirror Kotlin's
     * copy-on-write list replacement semantics.
     */
    std::vector<map::mapunit::MapUnit*> unitList_;
};

} // namespace unciv::logic::civilization::managers
