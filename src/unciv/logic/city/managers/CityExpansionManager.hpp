#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::city::managers {

/**
 * Manages cultural border growth, tile purchasing, expansion tile scoring,
 * and tile ownership acquisition/relinquishment for a [City].
 *
 * Mirrors `com.unciv.logic.city.managers.CityExpansionManager : IsPartOfGameInfoSerialization` 1:1.
 */
class CityExpansionManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Thrown by `buyTile` when the target tile has no neighbor owned by this city. */
    class TriedToBuyNonContiguousTileException : public std::runtime_error {
    public:
        explicit TriedToBuyNonContiguousTileException(const std::string& msg)
            : std::runtime_error(msg) {}
    };

    /** Thrown by `buyTile` when the owning civilization lacks sufficient gold (outside god mode). */
    class NotEnoughGoldToBuyTileException : public std::runtime_error {
    public:
        explicit NotEnoughGoldToBuyTileException(const std::string& msg)
            : std::runtime_error(msg) {}
    };

    /**
     * Optional runtime callbacks decoupling `CityExpansionManager` from complete `City`,
     * `CityStats`, `Civilization`, and `GameInfo` definitions so headers remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `CityResources::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `UnitMovement::RuntimeHooks`,
     * `Building::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`, and
     * `GameContext::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        // --- City ---
        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const City&)> getCityCiv;

        /** Mirrors `city.id`. */
        std::function<std::string(const City&)> getCityId;

        /** Mirrors `city.name` (also `city.toString()`). */
        std::function<std::string(const City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const City&)> getCityLocation;

        /** Mirrors `city.getCenterTile()`. */
        std::function<map::tile::Tile*(const City&)> getCityCenterTile;

        /** Mirrors `city.tiles` (set/list of owned tile coordinates). */
        std::function<std::vector<map::HexCoord>(const City&)> getCityTilePositions;

        /** Mirrors `city.getTiles()`. */
        std::function<std::vector<map::tile::Tile*>(const City&)> getCityTiles;

        /** Mirrors `city.tiles = city.tiles.withItem(position)`. */
        std::function<void(City&, const map::HexCoord& position)> addCityTilePosition;

        /** Mirrors `city.tiles = city.tiles.withoutItem(position)`. */
        std::function<void(City&, const map::HexCoord& position)> removeCityTilePosition;

        /** Mirrors `city.isPuppet`. */
        std::function<bool(const City&)> isCityPuppet;

        /** Mirrors `city.isBeingRazed`. */
        std::function<bool(const City&)> isCityBeingRazed;

        /** Mirrors `city.isInResistance()`. */
        std::function<bool(const City&)> isCityInResistance;

        /** Mirrors `tile in city.tilesInRange`. */
        std::function<bool(const City&, const map::tile::Tile&)> cityTilesInRangeContains;

        /** Mirrors `city.getWorkRange()`. */
        std::function<int(const City&)> getCityWorkRange;

        /** Mirrors `city.getExpandRange()`. */
        std::function<int(const City&)> getCityExpandRange;

        /** Mirrors `city.isWorked(tile)`. */
        std::function<bool(const City&, const map::tile::Tile&)> isCityWorkingTile;

        /** Mirrors `city.stopWorkingTile(tile)`. */
        std::function<void(City&, map::tile::Tile&)> stopCityWorkingTile;

        /** Mirrors `city.reassignPopulationDeferred()`. */
        std::function<void(City&)> cityReassignPopulationDeferred;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const City&)> getCityState;

        /** Mirrors `city.forEachMatchingUnique(uniqueType, city.state, true, op)`. */
        std::function<void(
            const City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCityMatchingUnique;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const City&, std::string_view filter)> cityMatchesInFilter;

        /** Mirrors `&city.population`. */
        std::function<CityPopulationManager*(City&)> getCityPopulationManager;

        /** Optional direct override mirroring `city.population.autoAssignPopulation()`. */
        std::function<void(City&)> cityAutoAssignPopulation;

        /** Mirrors `&city.expansion`. */
        std::function<CityExpansionManager*(City&)> getCityExpansionManager;

        /** Optional direct override mirroring `city.expansion.relinquishOwnership(tile)`. */
        std::function<void(City&, map::tile::Tile&)> relinquishCityTileOwnership;

        /** Mirrors `city.cityStats.update()`. */
        std::function<void(City&)> updateCityStats;

        // --- Civilization & GameInfo ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;

        /** Mirrors `gameInfo.speed.cultureCostModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedCultureCostModifier;

        /** Mirrors `gameInfo.speed.goldCostModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedGoldCostModifier;

        /** Mirrors `gameInfo.gameParameters.godMode`. */
        std::function<bool(const GameInfo&)> isGameInfoGodMode;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const civilization::Civilization&)> isCivCityState;

        /** Mirrors `civ.gold`. */
        std::function<int(const civilization::Civilization&)> getCivGold;

        /** Mirrors `civ.addGold(amount)`. */
        std::function<void(civilization::Civilization&, int amount)> addCivGold;

        /** Mirrors `civ.canSeeResource(resource)`. */
        std::function<bool(const civilization::Civilization&,
                           const models::ruleset::tile::TileResource*)>
            canCivSeeResource;

        /** Mirrors `civ.hasExplored(tile)`. */
        std::function<bool(const civilization::Civilization&, const map::tile::Tile&)>
            civHasExplored;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<City*>(const civilization::Civilization&)> getCivCities;

        /** Mirrors `civ.cache.updateOurTiles()`. */
        std::function<void(civilization::Civilization&)> updateCivOurTiles;

        /** Mirrors `passingCiv.diplomacyFunctions.canPassThroughTiles(tileOwner)`. */
        std::function<bool(const civilization::Civilization& passingCiv,
                           const civilization::Civilization& tileOwner)>
            canCivPassThroughTiles;

        /** Mirrors `civ.addNotification(text, locations, category, icon)`. */
        std::function<void(
            civilization::Civilization&,
            const std::string& text,
            const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
            models::ruleset::unique::TriggerNotificationCategory category,
            const std::vector<std::string>& icons)>
            addCivNotification;
    };

    /** Transient back-pointer to the owning [City] (`@Transient lateinit var city: City`). */
    City* city = nullptr;

    /** Accumulated border expansion culture (`var cultureStored: Int = 0`). */
    int cultureStored = 0;

    CityExpansionManager() = default;
    CityExpansionManager(const CityExpansionManager&) = default;
    CityExpansionManager& operator=(const CityExpansionManager&) = default;
    CityExpansionManager(CityExpansionManager&&) noexcept = default;
    CityExpansionManager& operator=(CityExpansionManager&&) noexcept = default;
    ~CityExpansionManager() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    /** Mirrors `fun clone(): CityExpansionManager`. */
    CityExpansionManager clone() const;

    /** Number of claimed tiles excluding the city center and its immediate neighbors. */
    int tilesClaimed() const;

    /** Culture required for the next cultural border expansion. */
    int getCultureToNextTile() const;

    /** Whether [tile] may currently be bought by this city. */
    bool canBuyTile(const map::tile::Tile& tile) const;

    /**
     * Purchases [tile] with gold, claims ownership, and schedules population reassignment.
     * Throws [TriedToBuyNonContiguousTileException] or [NotEnoughGoldToBuyTileException].
     */
    void buyTile(map::tile::Tile& tile);

    /** Gold cost to purchase [tile], accounting for distance, claimed tiles, speed, and uniques. */
    int getGoldCostOfTile(const map::tile::Tile& tile, int extraTiles = 0) const;

    /** Unowned tiles within `city.getExpandRange()` of the city center. */
    std::vector<map::tile::Tile*> getChoosableTiles() const;

    /** Chooses the lowest-ranked unowned tile within expand range, or `nullptr` if none. */
    map::tile::Tile* chooseNewTileToOwn() const;

    /** Ranks a tile for cultural border expansion - lower values are better. */
    int rankTileForExpansion(const map::tile::Tile& tile) const;

    // --- State-changing functions ---

    /** Relinquishes all currently owned tiles, then claims the center tile and unowned ring-1 tiles. */
    void reset();

    /**
     * Removes one tile from this city's owned tiles unconditionally, updating worked/locked
     * tiles, improvement markers, tile ownership, civ tile cache, city stats, and tile history.
     */
    void relinquishOwnership(map::tile::Tile& tile);

    /**
     * Takes one tile into possession of this city, either unowned or owned by another city.
     * Manages auto population reassignment, stats, displacing units, waking idle workers,
     * and recording ownership history.
     */
    void takeOwnership(map::tile::Tile& tile);

    /** Advances cultural border growth by [culture] and notifies on border expansion. */
    void nextTurn(float culture);

    /** Restores `tile.setOwningCity(city)` across all tiles owned by this city. */
    void setTransients();

    bool operator==(const CityExpansionManager& other) const noexcept {
        return cultureStored == other.cultureStored;
    }
    bool operator!=(const CityExpansionManager& other) const noexcept {
        return !(*this == other);
    }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static CityExpansionManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::optional<map::HexCoord> addNewTileWithCulture();
};

void to_json(nlohmann::json& j, const CityExpansionManager& manager);
void from_json(const nlohmann::json& j, CityExpansionManager& manager);

} // namespace unciv::logic::city::managers
