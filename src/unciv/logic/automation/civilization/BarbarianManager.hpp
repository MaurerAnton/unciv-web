#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/BarbarianEncampment.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <memory>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::automation::civilization {

/**
 * Manages barbarian encampment placement, lifecycle updates, attack acceleration,
 * shared barbarian technology synchronization, and land/naval unit spawning.
 *
 * Mirrors `com.unciv.logic.automation.civilization.BarbarianManager` 1:1.
 */
class BarbarianManager : public IsPartOfGameInfoSerialization {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    std::vector<BarbarianEncampment> encampments;

    /** Transient back-pointers initialized by [setTransients]. */
    GameInfo* gameInfo = nullptr;
    map::TileMap* tileMap = nullptr;

    BarbarianManager() = default;
    BarbarianManager(const BarbarianManager&) = default;
    BarbarianManager& operator=(const BarbarianManager&) = default;
    BarbarianManager(BarbarianManager&&) noexcept = default;
    BarbarianManager& operator=(BarbarianManager&&) noexcept = default;
    ~BarbarianManager() override = default;

    /** Deep-clones serialized encampments (transients left uninitialized). */
    BarbarianManager clone() const;

    /** Binds [gameInfo] and [tileMap], adopting any pre-existing encampment tiles on the map. */
    void setTransients(GameInfo& gameInfoRef);

    /** Checks for destroyed camps, retires expired ghosts, spawns new camps, and ticks all camps. */
    void updateEncampments();

    /** Called when an encampment was attacked; speeds up time to next spawn. */
    void campAttacked(map::HexCoord position);

    /** Attempts to place one or more new barbarian encampments in fog-of-war land tiles. */
    void placeBarbarianEncampment(bool forTesting = false);

    /** Creates a new camp on [tile] without placement checks and without emitting notifications. */
    void createNewCamp(map::tile::Tile& tile);
    void createNewCamp(map::tile::Tile& tile, gdx::Random& rng);

    /**
     * Attempts to spawn a random barbarian [map::mapunit::MapUnit] at or near [tile].
     * @param allegiance Owning civilization (`nullptr` defaults to `gameInfo->getBarbarianCivilization()`).
     *                   If non-barbarian, skips barbarian cap/turn restrictions.
     * @return The newly spawned unit, or `nullptr` if unsuccessful.
     */
    map::mapunit::MapUnit* spawnBarbarian(
        map::tile::Tile& tile,
        logic::civilization::Civilization* allegiance = nullptr);

    /** Returns a mutable list of encampment tiles, allowing in-place sorting. */
    std::vector<map::tile::Tile*> getEncampmentTiles() const;

    /** Helper resolving the `BarbarianManager` instance stored on [gameInfo.barbarians], or `nullptr`. */
    static BarbarianManager* fromGameInfo(GameInfo& gameInfoRef) noexcept;
    static const BarbarianManager* fromGameInfo(const GameInfo& gameInfoRef) noexcept;
    static std::shared_ptr<BarbarianManager> fromGameInfoShared(GameInfo& gameInfoRef) noexcept;

    /**
     * Wires `BarbarianManager` lifecycle, serialization, turn-update, camp-attack, and
     * unit-spawn callbacks into `GameInfo`, `TurnManager`, `Battle`, and `MapUnit` runtime hooks.
     */
    static void registerRuntimeHooks();

    bool operator==(const BarbarianManager& other) const noexcept {
        return encampments == other.encampments;
    }
    bool operator!=(const BarbarianManager& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static BarbarianManager fromJson(const nlohmann::json& j);

private:
    void notifyCivsOfBarbarianEncampment(const map::tile::Tile& tile) const;

    map::mapunit::MapUnit* spawnUnit(
        map::HexCoord position,
        bool naval,
        logic::civilization::Civilization* allegiance = nullptr);

    void updateBarbarianTech();

    const models::ruleset::unit::BaseUnit* chooseBarbarianUnit(bool naval) const;
};

void to_json(nlohmann::json& j, const BarbarianManager& manager);
void from_json(const nlohmann::json& j, BarbarianManager& manager);

} // namespace unciv::logic::automation::civilization
