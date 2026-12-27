#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

/**
 * An Unciv map with all properties as produced by the map editor or MapGenerator,
 * or as part of a running game (`GameInfo`).
 *
 * Mirrors `com.unciv.logic.map.TileMap` 1:1.
 */
class TileMap {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Structure geared for simple serialization by Gdx.Json.
     *
     * Mirrors `TileMap.StartingLocation` 1:1.
     */
    struct StartingLocation {
        static constexpr bool isPartOfGameInfoSerialization = true;

        /** How a starting location may be used when the map is loaded for a new game. */
        enum class Usage {
            /** Starting location only (label `"None"`). */
            Normal,
            /** Use for "Select players from starting locations" (label `"Player"`, default). */
            Player,
            /** Use as first Human player (label `"Human"`). */
            Human
        };

        static constexpr Usage defaultUsage() noexcept { return Usage::Player; }
        static const std::string& usageLabel(Usage u);
        static const std::string& usageName(Usage u);
        static Usage usageFromString(std::string_view value);

        HexCoord position = HexCoord::Zero;
        std::string nation;
        Usage usage = Usage::Player; // default for maps saved prior to this feature

        StartingLocation() = default;
        StartingLocation(HexCoord pos, std::string nationName, Usage usageVal = Usage::Player)
            : position(pos), nation(std::move(nationName)), usage(usageVal) {}

        bool operator==(const StartingLocation& other) const = default;
        bool operator!=(const StartingLocation& other) const = default;

        nlohmann::json toJson() const;
        static StartingLocation fromJson(const nlohmann::json& j);
    };

    /**
     * Cached aggregated uniques and terrain name set for a specific ordered list of terrains on a tile.
     *
     * Mirrors `TileMap.TerrainListData` 1:1.
     */
    struct TerrainListData {
        models::ruleset::unique::UniqueMap uniques;
        std::unordered_set<std::string> terrainNameSet;

        TerrainListData() = default;
        TerrainListData(models::ruleset::unique::UniqueMap uniquesVal,
                        std::unordered_set<std::string> terrainNameSetVal)
            : uniques(std::move(uniquesVal)), terrainNameSet(std::move(terrainNameSetVal)) {}

        static const TerrainListData EMPTY;
        static const TerrainListData& empty();

        bool operator==(const TerrainListData& other) const;
        bool operator!=(const TerrainListData& other) const { return !(*this == other); }
    };

    /**
     * Thread-safe, clone-shareable cache mirroring Kotlin's
     * `ConcurrentHashMap<List<String>, TerrainListData>`.
     */
    class TerrainUniqueMapCache {
    public:
        TerrainUniqueMapCache();
        TerrainUniqueMapCache(const TerrainUniqueMapCache&) = default;
        TerrainUniqueMapCache& operator=(const TerrainUniqueMapCache&) = default;
        TerrainUniqueMapCache(TerrainUniqueMapCache&&) noexcept = default;
        TerrainUniqueMapCache& operator=(TerrainUniqueMapCache&&) noexcept = default;
        ~TerrainUniqueMapCache() = default;

        template <typename Factory>
        TerrainListData getOrPut(const std::vector<std::string>& key, Factory&& factory) {
            {
                std::lock_guard<std::mutex> lock(state_->mtx);
                const auto it = state_->map.find(key);
                if (it != state_->map.end()) {
                    return it->second;
                }
            }
            TerrainListData computed = factory();
            std::lock_guard<std::mutex> lock(state_->mtx);
            auto [it, inserted] = state_->map.emplace(key, std::move(computed));
            (void)inserted;
            return it->second;
        }

        bool contains(const std::vector<std::string>& key) const;
        std::optional<TerrainListData> get(const std::vector<std::string>& key) const;
        void put(const std::vector<std::string>& key, TerrainListData value);
        void clear();
        std::size_t size() const;
        bool empty() const;

        /**
         * Type-erased shared cache entry helper used by `tile::Tile::RuntimeHooks::getOrPutTileUniqueMapCache`
         * so tiles share immutable `tile::TerrainListData` objects across a `TileMap` and its clones
         * without requiring `Tile.hpp` in `TileMap.hpp`.
         */
        std::shared_ptr<const void> getOrPutSharedPayload(
            const std::vector<std::string>& key,
            const std::function<std::shared_ptr<const void>()>& factory);

    private:
        struct StringListHash {
            std::size_t operator()(const std::vector<std::string>& list) const noexcept;
        };

        struct State {
            mutable std::mutex mtx;
            std::unordered_map<std::vector<std::string>, TerrainListData, StringListHash> map;
            std::unordered_map<std::vector<std::string>, std::shared_ptr<const void>, StringListHash>
                sharedPayloads;
        };

        std::shared_ptr<State> state_;
    };

    /**
     * Visibility entry used internally by `getViewableTiles`.
     * Mirrors `TileMap.ViewableTile` 1:1.
     */
    struct ViewableTile {
        tile::Tile* tile = nullptr;
        int maxHeightSeenToTile = 0;
        bool isVisible = false;
        bool isAttackable = false;

        ViewableTile() = default;
        ViewableTile(tile::Tile* tilePtr, int maxHeight, bool visible, bool attackable) noexcept
            : tile(tilePtr),
              maxHeightSeenToTile(maxHeight),
              isVisible(visible),
              isAttackable(attackable) {}

        bool operator==(const ViewableTile& other) const noexcept = default;
        bool operator!=(const ViewableTile& other) const noexcept = default;
    };

    /** Behaviour of `assignContinents`. */
    enum class AssignContinentsMode {
        Assign,
        Reassign,
        Ensure,
        Clear
    };

    /**
     * Class to parse only the parameters and starting locations out of a map file.
     * Mirrors `TileMap.Preview` 1:1.
     */
    class Preview {
    public:
        MapParameters mapParameters;
        std::vector<StartingLocation> startingLocations;

        std::vector<std::string> getDeclaredNations() const;
        std::vector<std::string> getNationsForHumanPlayer() const;

        nlohmann::json toJson() const;
        static Preview fromJson(const nlohmann::json& j);
    };

    /**
     * Optional runtime callbacks decoupling `TileMap` from higher-layer logic definitions
     * (`GameInfo`, `Civilization`, `MapUnit`) so headers remain acyclic.
     */
    struct RuntimeHooks {
        // GameInfo queries
        /** Mirrors `gameInfo.gameParameters.players.size`. */
        std::function<int(const GameInfo& gameInfo)> getGameInfoPlayerCount;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo& gameInfo)>
            getGameInfoRuleset;

        // Unit placement & ownership (placeUnitNearTile)
        /** Mirrors `baseUnit.newMapUnit(civInfo, unitId)`. Falls back to `BaseUnit::newMapUnit`. */
        std::function<std::shared_ptr<mapunit::MapUnit>(
            const models::ruleset::unit::BaseUnit& baseUnit,
            civilization::Civilization& civInfo,
            std::optional<int> unitId)>
            createMapUnit;

        /** Mirrors `unit.movement.canPassThrough(tile)`. */
        std::function<bool(const mapunit::MapUnit& unit, const tile::Tile& tile)>
            canUnitPassThrough;

        /** Mirrors `unit.assignOwner(civInfo, updateCivInfo)`. */
        std::function<void(mapunit::MapUnit& unit,
                           civilization::Civilization& civInfo,
                           bool updateCivInfo)>
            assignUnitOwner;

        /** Mirrors `unit.originalOwner = civInfo.civID`. */
        std::function<void(mapunit::MapUnit& unit, const civilization::Civilization& civInfo)>
            setUnitOriginalOwner;

        /** Mirrors `unit.currentTile = tile`. */
        std::function<void(mapunit::MapUnit& unit, tile::Tile& tile)> setUnitCurrentTile;

        /** Mirrors `unit.cache.state = GameContext(unit)`. */
        std::function<void(mapunit::MapUnit& unit,
                           const models::ruleset::unique::GameContext& state)>
            setUnitCacheState;

        /** Mirrors `unit.movement.canMoveTo(tile)`. */
        std::function<bool(const mapunit::MapUnit& unit, const tile::Tile& tile)> canUnitMoveTo;

        /** Mirrors `unit.cache.canMoveOnWater`. */
        std::function<bool(const mapunit::MapUnit& unit)> canUnitMoveOnWater;

        /** Mirrors `civInfo.units.removeUnit(unit, updateCivInfo)`. */
        std::function<void(civilization::Civilization& civInfo,
                           mapunit::MapUnit& unit,
                           bool updateCivInfo)>
            removeUnitFromCiv;

        /** Mirrors `unit.putInTile(tile)` (taking ownership/placement of created unit). */
        std::function<void(const std::shared_ptr<mapunit::MapUnit>& unit, tile::Tile& tile)>
            putUnitInTile;

        /** Mirrors `unit.currentMovement = unit.getMaxMovement().toFloat()`. */
        std::function<void(mapunit::MapUnit& unit)> resetUnitMovementToMax;

        /** Mirrors `unit.addMovementMemory()`. */
        std::function<void(mapunit::MapUnit& unit)> addUnitMovementMemory;

        /** Mirrors `unit.promotions.addPromotion(promotionName, isFree)`. */
        std::function<void(mapunit::MapUnit& unit,
                           const std::string& promotionName,
                           bool isFree)>
            addUnitPromotion;

        /** Mirrors `civInfo.getMatchingUniques(uniqueType)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization& civInfo,
            models::ruleset::unique::UniqueType uniqueType)>
            getCivMatchingUniques;

        /** Mirrors `unit.matchesFilter(filter)`. */
        std::function<bool(const mapunit::MapUnit& unit, std::string_view filter)>
            unitMatchesFilter;

        /** Mirrors `civInfo.updateStatsForNextTurn()`. */
        std::function<void(civilization::Civilization& civInfo)> updateCivStatsForNextTurn;

        /** Mirrors `unit.getResourceRequirementsPerTurn().isNotEmpty()`. */
        std::function<bool(const mapunit::MapUnit& unit)> unitHasResourceRequirementsPerTurn;

        /** Mirrors `civInfo.cache.updateCivResources()`. */
        std::function<void(civilization::Civilization& civInfo)> updateCivResources;

        // Player stripping / switching & tile unit iteration
        /** Mirrors `tile.getUnits()`. */
        std::function<std::vector<mapunit::MapUnit*>(tile::Tile& tile)> getTileUnits;

        /** Mirrors `unit.owner`. */
        std::function<std::string(const mapunit::MapUnit& unit)> getUnitOwner;

        /** Mirrors `unit.removeFromTile()`. */
        std::function<void(mapunit::MapUnit& unit)> removeUnitFromTile;

        /** Mirrors `Civilization(newNation)`. */
        std::function<std::shared_ptr<civilization::Civilization>(
            const models::ruleset::nation::Nation& nation)>
            createCivilizationForNation;

        /** Mirrors `civ.civID`. */
        std::function<std::string(const civilization::Civilization& civ)> getCivId;

        /** Mirrors `unit.owner = newCiv.civID; unit.civ = newCiv; unit.setTransients(newCiv.gameInfo.ruleset)`. */
        std::function<void(mapunit::MapUnit& unit, civilization::Civilization& newCiv)>
            reassignUnitToCivilization;

        /** Fallback for `tile.setOwnerTransients()` when not directly callable on `Tile`. */
        std::function<void(tile::Tile& tile)> setTileOwnerTransients;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Registers TileMap/Tile callbacks on Stage 1 / Phase 2 utilities (`HexMath`, `OdTerrainUtil`,
     * `RouteNode`, `TileResource`) while preserving any higher-layer callbacks already installed.
     */
    static void registerRuntimeHooks();

    // --- Serialized fields ---

    MapParameters mapParameters;
    std::vector<std::shared_ptr<tile::Tile>> tileList;
    std::vector<StartingLocation> startingLocations;

    /** Optional freeform text a mod map creator can set for their players. */
    std::string description;

    // --- Transient fields ---

    /** Attention: stays null while in MapEditorScreen! */
    GameInfo* gameInfo = nullptr;

    /**
     * Keep a pointer to the Ruleset passed to setTransients, allowing subsequent
     * setTransients() calls without passing it again. Copied on `clone()`.
     */
    const models::ruleset::Ruleset* ruleset = nullptr;

    TerrainUniqueMapCache tileUniqueMapCache;

    /** Fast 2D lookup matrix indexed by `[x - leftX][y - bottomY]`. */
    std::vector<std::vector<tile::Tile*>> tileMatrix;

    int leftX = 0;
    int bottomY = 0;
    int width = 0;

    std::unordered_map<std::string, std::unordered_set<tile::Tile*>> startingLocationsByNation;

    /** Continent ID to continent size (tile count). */
    std::unordered_map<int, int> continentSizes;

    /** Continent IDs sorted by size descending. */
    std::vector<int> continentsSortedBySize;

    // --- Constructors & rule of 5 ---

    /** Constructs an empty TileMap reserving [initialCapacity] tiles. */
    explicit TileMap(int initialCapacity = 10);

    /** Creates a hexagonal map of given [radius] filled with the first available land terrain. */
    TileMap(int radius, const models::ruleset::Ruleset& ruleset, bool worldWrap = false);

    /** Creates a rectangular map of given [width] and [height] filled with the first available land terrain. */
    TileMap(int width, int height, const models::ruleset::Ruleset& ruleset, bool worldWrap = false);

    TileMap(const TileMap& other);
    TileMap& operator=(const TileMap& other);
    TileMap(TileMap&& other) noexcept;
    TileMap& operator=(TileMap&& other) noexcept;
    ~TileMap();

    // --- Lazily cached transient properties ---

    int maxLatitude() const;
    int getMaxLatitude() const { return maxLatitude(); }

    int maxLongitude() const;
    int getMaxLongitude() const { return maxLongitude(); }

    const gdx::OrderedSet<std::string>& naturalWonders() const;
    const gdx::OrderedSet<std::string>& getNaturalWonders() const { return naturalWonders(); }

    const gdx::OrderedSet<std::string>& resources() const;
    const gdx::OrderedSet<std::string>& getResources() const { return resources(); }

    const gdx::OrderedSet<const models::ruleset::tile::TileResource*>& resourceObjects() const;
    const gdx::OrderedSet<const models::ruleset::tile::TileResource*>& getResourceObjects() const {
        return resourceObjects();
    }

    /** Clears all lazily cached map-wide summaries (`maxLatitude`, `resources`, etc.). */
    void invalidateLazyCaches() const noexcept;

    /** Mirrors Kotlin `val values: Collection<Tile> get() = tileList`. */
    const std::vector<std::shared_ptr<tile::Tile>>& values() const noexcept { return tileList; }
    std::vector<std::shared_ptr<tile::Tile>>& values() noexcept { return tileList; }

    // --- Operators and Standards ---

    /** @return A deep-copy clone of the serializable fields, with no transients initialized. */
    TileMap clone() const;

    bool contains(const gdx::Vector2& vector) const;
    bool contains(const HexCoord& hexCoord) const;
    bool contains(int x, int y) const;

    tile::Tile& get(const gdx::Vector2& vector);
    const tile::Tile& get(const gdx::Vector2& vector) const;
    tile::Tile& get(const HexCoord& hexCoord);
    const tile::Tile& get(const HexCoord& hexCoord) const;
    tile::Tile& get(int x, int y);
    const tile::Tile& get(int x, int y) const;

    tile::Tile& operator[](const gdx::Vector2& vector) { return get(vector); }
    const tile::Tile& operator[](const gdx::Vector2& vector) const { return get(vector); }
    tile::Tile& operator[](const HexCoord& hexCoord) { return get(hexCoord); }
    const tile::Tile& operator[](const HexCoord& hexCoord) const { return get(hexCoord); }

    /**
     * @return Tile at hex coordinates (`x`, `y`) or `nullptr` if outside the map.
     *         Does NOT respect world wrap; use `getIfTileExistsOrNull` for that.
     */
    tile::Tile* getOrNull(int x, int y);
    const tile::Tile* getOrNull(int x, int y) const;
    tile::Tile* getOrNull(const HexCoord& hexCoord) { return getOrNull(hexCoord.x, hexCoord.y); }
    const tile::Tile* getOrNull(const HexCoord& hexCoord) const {
        return getOrNull(hexCoord.x, hexCoord.y);
    }

    // --- Pure Functions ---

    /** Can we access `gameInfo`? (False in MapEditor where there is a map but no game.) */
    bool hasGameInfo() const noexcept { return gameInfo != nullptr; }

    /**
     * @return All tiles in a hexagon of radius [distance], including [origin] and all up to
     *         [distance] steps away. Respects map edges and world wrap.
     */
    std::vector<tile::Tile*> getTilesInDistance(const HexCoord& origin, int distance);
    std::vector<const tile::Tile*> getTilesInDistance(const HexCoord& origin, int distance) const;

    /**
     * @return All tiles in a hexagonal ring around [origin] with distances in inclusive
     *         `[minDistance, maxDistance]`. Respects map edges and world wrap.
     */
    std::vector<tile::Tile*> getTilesInDistanceRange(const HexCoord& origin,
                                                     int minDistance,
                                                     int maxDistance);
    std::vector<const tile::Tile*> getTilesInDistanceRange(const HexCoord& origin,
                                                           int minDistance,
                                                           int maxDistance) const;

    /**
     * @return All tiles in a hexagonal ring 1 tile wide around [origin] at [distance].
     *         Contains [origin] iff `distance <= 0`. Respects map edges and world wrap.
     */
    std::vector<tile::Tile*> getTilesAtDistance(const HexCoord& origin, int distance);
    std::vector<const tile::Tile*> getTilesAtDistance(const HexCoord& origin, int distance) const;

    /** Invokes [op] for every tile within [distance] of [origin] (optionally filtered). */
    void forEachTileInDistance(const HexCoord& origin,
                               int distance,
                               const std::function<void(tile::Tile&)>& op);
    void forEachTileInDistance(const HexCoord& origin,
                               int distance,
                               const std::function<bool(const tile::Tile&)>& filter,
                               const std::function<void(tile::Tile&)>& op);
    void forEachTileInDistance(const HexCoord& origin,
                               int distance,
                               const std::function<void(const tile::Tile&)>& op) const;
    void forEachTileInDistance(const HexCoord& origin,
                               int distance,
                               const std::function<bool(const tile::Tile&)>& filter,
                               const std::function<void(const tile::Tile&)>& op) const;

    /** Invokes [op] for every tile at distances `[minDistance, maxDistance]` around [origin]. */
    void forEachTileInDistanceRange(const HexCoord& origin,
                                    int minDistance,
                                    int maxDistance,
                                    const std::function<void(tile::Tile&)>& op);
    void forEachTileInDistanceRange(const HexCoord& origin,
                                    int minDistance,
                                    int maxDistance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(tile::Tile&)>& op);
    void forEachTileInDistanceRange(const HexCoord& origin,
                                    int minDistance,
                                    int maxDistance,
                                    const std::function<void(const tile::Tile&)>& op) const;
    void forEachTileInDistanceRange(const HexCoord& origin,
                                    int minDistance,
                                    int maxDistance,
                                    const std::function<bool(const tile::Tile&)>& filter,
                                    const std::function<void(const tile::Tile&)>& op) const;

    /** Invokes [op] for every tile at exact ring [distance] around [origin]. */
    void forEachTileAtDistance(const HexCoord& origin,
                               int distance,
                               const std::function<void(tile::Tile&)>& op);
    void forEachTileAtDistance(const HexCoord& origin,
                               int distance,
                               const std::function<bool(const tile::Tile&)>& filter,
                               const std::function<void(tile::Tile&)>& op);
    void forEachTileAtDistance(const HexCoord& origin,
                               int distance,
                               const std::function<void(const tile::Tile&)>& op) const;
    void forEachTileAtDistance(const HexCoord& origin,
                               int distance,
                               const std::function<bool(const tile::Tile&)>& filter,
                               const std::function<void(const tile::Tile&)>& op) const;

    /**
     * @return All tiles within [rectangle] (parallel with rectangular map edges),
     *         respecting world edges and wrap.
     */
    std::vector<tile::Tile*> getTilesInRectangle(const gdx::Rectangle& rectangle);
    std::vector<const tile::Tile*> getTilesInRectangle(const gdx::Rectangle& rectangle) const;

    /**
     * @return Tile at hex coordinates (`x`, `y`) or `nullptr` if outside the map.
     *         Respects map edges and world wrap.
     */
    tile::Tile* getIfTileExistsOrNull(int x, int y);
    const tile::Tile* getIfTileExistsOrNull(int x, int y) const;
    tile::Tile* getIfTileExistsOrNull(const HexCoord& hexCoord) {
        return getIfTileExistsOrNull(hexCoord.x, hexCoord.y);
    }
    const tile::Tile* getIfTileExistsOrNull(const HexCoord& hexCoord) const {
        return getIfTileExistsOrNull(hexCoord.x, hexCoord.y);
    }

    /**
     * Returns the clock position (2, 4, 6, 8, 10, 12) of [otherTile] seen from [tile]'s position.
     * Returns `-1` if they are not neighbors.
     */
    int getNeighborTileClockPosition(const tile::Tile& tile, const tile::Tile& otherTile) const;
    int getNeighborTileClockPosition(const HexCoord& tilePos, const HexCoord& otherPos) const;

    /**
     * Returns the neighbor tile of [tile] at [clockPosition], if it exists (respecting world wrap).
     * Returns `nullptr` if there is no such neighbor or [clockPosition] is invalid.
     */
    tile::Tile* getClockPositionNeighborTile(const tile::Tile& tile, int clockPosition);
    const tile::Tile* getClockPositionNeighborTile(const tile::Tile& tile, int clockPosition) const;

    /**
     * Converts relative direction of [otherTile] seen from [tile]'s position into a world-space
     * vector of length sqrt(3).
     */
    gdx::Vector2 getNeighborTilePositionAsWorldCoords(const tile::Tile& tile,
                                                      const tile::Tile& otherTile) const;

    /**
     * Returns the closest position to `(0, 0)` outside the map which can be wrapped to [position].
     */
    HexCoord getUnwrappedPosition(const HexCoord& position) const;

    /**
     * @return List of tiles visible (or attackable if [forAttack] is true) from [position]
     *         for a unit with sight range [sightDistance].
     */
    std::vector<tile::Tile*> getViewableTiles(const HexCoord& position,
                                              int sightDistance,
                                              bool forAttack = false);
    std::vector<const tile::Tile*> getViewableTiles(const HexCoord& position,
                                                    int sightDistance,
                                                    bool forAttack = false) const;

    /**
     * Builds a set of incompatibility descriptions between this map and [ruleset] for the
     * new game loader (may be called before `setTransients`).
     */
    std::unordered_set<std::string> getRulesetIncompatibility(
        const models::ruleset::Ruleset& ruleset);

    bool isWaterMap();
    bool usingArchipelagoRegions() const;

    // --- State-Changing Methods ---

    /**
     * Initializes transients - without this, most coordinate operations will fail.
     *
     * @param rulesetPtr Required unless already stored on this TileMap (e.g. cloned map).
     * @param setUnitCivTransients When false, Civ-specific unit initialization is skipped (map editor).
     */
    void setTransients(const models::ruleset::Ruleset* rulesetPtr = nullptr,
                       bool setUnitCivTransients = true);
    void setTransients(const models::ruleset::Ruleset& rulesetRef,
                       bool setUnitCivTransients = true);

    /** Initializes `Civilization::neutralRoads` based on `Tile::roadOwner`. */
    void setNeutralTransients();

    /** Strips missing terrain, resource, improvement, wonder, and nation references. */
    void removeMissingTerrainModReferences(const models::ruleset::Ruleset& ruleSet);

    /**
     * Tries to place a unit of [unitName] into the tile closest to [position] (max 10 tiles away).
     * @return Created `MapUnit*` or `nullptr` if no suitable tile was found.
     */
    mapunit::MapUnit* placeUnitNearTile(const HexCoord& position,
                                        const std::string& unitName,
                                        civilization::Civilization& civInfo,
                                        std::optional<int> unitId = std::nullopt);

    /**
     * Tries to place [baseUnit] into the tile closest to [position] (max 10 tiles away).
     * @return Created `MapUnit*` or `nullptr` if no suitable tile was found.
     */
    mapunit::MapUnit* placeUnitNearTile(const HexCoord& position,
                                        const models::ruleset::unit::BaseUnit& baseUnit,
                                        civilization::Civilization& civInfo,
                                        std::optional<int> unitId = std::nullopt);

    /** Strips all units and starting locations for [player] in place. */
    void stripPlayer(const models::metadata::Player& player);

    /** Finds all units and starting locations of [player] and reassigns them to [newNation]. */
    void switchPlayersNation(const models::metadata::Player& player,
                             const models::ruleset::nation::Nation& newNation);

    /** Initializes `startingLocationsByNation` transients from `startingLocations`. */
    void setStartingLocationsTransients();

    /**
     * Adds a starting position, maintaining transients.
     * Will not replace an existing StartingLocation to update its usage.
     * @return `true` if the starting position was not already stored.
     */
    bool addStartingLocation(const std::string& nationName,
                             tile::Tile& tile,
                             StartingLocation::Usage usage = StartingLocation::Usage::Player);

    /** Removes a starting position, maintaining transients. */
    bool removeStartingLocation(const std::string& nationName, tile::Tile& tile);

    /** Removes all starting positions for [nationName], maintaining transients. */
    void removeStartingLocations(const std::string& nationName);

    /** Removes all starting positions for [position], rebuilding transients. */
    void removeStartingLocations(const HexCoord& position);

    /** Clears all starting positions and transient lookup sets. */
    void clearStartingLocations();

    /**
     * Assigns continent IDs to connected passable land tiles and populates `continentSizes`
     * and `continentsSortedBySize`.
     */
    void assignContinents(AssignContinentsMode mode);

    // --- Serialization ---

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static TileMap fromJson(const nlohmann::json& j);

private:
    struct LazyCache {
        mutable std::optional<int> maxLatitude;
        mutable std::optional<int> maxLongitude;
        mutable std::optional<gdx::OrderedSet<std::string>> naturalWonders;
        mutable std::optional<gdx::OrderedSet<std::string>> resources;
        mutable std::optional<gdx::OrderedSet<const models::ruleset::tile::TileResource*>>
            resourceObjects;

        LazyCache() = default;
        LazyCache(const LazyCache&) noexcept {}
        LazyCache& operator=(const LazyCache&) noexcept {
            clear();
            return *this;
        }
        LazyCache(LazyCache&& other) noexcept { other.clear(); }
        LazyCache& operator=(LazyCache&& other) noexcept {
            clear();
            other.clear();
            return *this;
        }

        void clear() const noexcept {
            maxLatitude.reset();
            maxLongitude.reset();
            naturalWonders.reset();
            resources.reset();
            resourceObjects.reset();
        }
    };

    void updateContinentsSortedBySize();
    void rebindTileMapPointers() noexcept;
    void rebuildTransientPointersAfterCopy();

    LazyCache lazyCache_;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, TileMap::StartingLocation::Usage usage);
void from_json(const nlohmann::json& j, TileMap::StartingLocation::Usage& usage);
void to_json(nlohmann::json& j, const TileMap::StartingLocation& loc);
void from_json(const nlohmann::json& j, TileMap::StartingLocation& loc);
void to_json(nlohmann::json& j, const TileMap::Preview& preview);
void from_json(const nlohmann::json& j, TileMap::Preview& preview);
void to_json(nlohmann::json& j, const TileMap& tileMap);
void from_json(const nlohmann::json& j, TileMap& tileMap);

} // namespace unciv::logic::map
