#pragma once

#include <memory>
#include <string>
#include <vector>

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

namespace unciv::tests {

/**
 * Shared test environment bootstrap mirroring upstream `GdxTestRunner` + `TestGame`.
 * Initializes headless Gdx, configures asset paths, registers all runtime hooks,
 * and loads the bundled Vanilla and Gods & Kings rulesets once.
 */
void ensureTestEnvironment();

/**
 * Lightweight assertion helper that always runs even under Release (-DNDEBUG) builds.
 */
void testAssert(bool condition, const char* expr, const char* file, int line);

#define UNCIV_TEST_ASSERT(cond) \
    ::unciv::tests::testAssert(static_cast<bool>(cond), #cond, __FILE__, __LINE__)

/**
 * C++20 port of upstream `com.unciv.testing.TestGame`.
 * Builds self-contained `GameInfo` instances backed by real upstream rulesets
 * for unit and integration tests across every engine subsystem.
 */
class TestGame {
public:
    explicit TestGame(
        models::metadata::BaseRuleset baseRuleset =
            models::metadata::BaseRuleset::Civ_V_Gods_And_Kings);

    logic::GameInfo gameInfo;
    models::ruleset::Ruleset& ruleset;
    logic::map::TileMap& tileMap;

    /** Creates an all-grassland hexagonal map of the given radius and sets transients. */
    void makeHexagonalMap(int radius);

    /** Returns the tile at (x, y) or throws if out of bounds. */
    logic::map::tile::Tile& getTile(const logic::map::HexCoord& position);
    logic::map::tile::Tile& getTile(int x, int y);

    /** Sets base terrain and refreshes tile transients. */
    logic::map::tile::Tile& setTileTerrain(const logic::map::HexCoord& position,
                                           const std::string& baseTerrain);

    /** Sets base terrain + terrain features and refreshes tile transients. */
    logic::map::tile::Tile& setTileTerrainAndFeatures(
        const logic::map::HexCoord& position,
        const std::string& baseTerrain,
        const std::vector<std::string>& features);

    /**
     * Adds a new major civilization with optional custom uniques.
     * Mirrors `TestGame.addCiv(vararg uniques: String, isPlayer: Boolean, cityStateType: CityStateType?)`.
     */
    logic::civilization::Civilization& addCiv(
        const std::vector<std::string>& uniques = {},
        bool isPlayer = false,
        const std::string& preferredNationName = "");

    /** Adds a city for `civ` on `tile` and updates city/civ transients. */
    logic::city::City& addCity(logic::civilization::Civilization& civ,
                               logic::map::tile::Tile& tile,
                               bool initialPopulation = false);

    /** Places a unit by ruleset name for `civ` on `tile`. */
    logic::map::mapunit::MapUnit& addUnit(const std::string& unitName,
                                          logic::civilization::Civilization& civ,
                                          logic::map::tile::Tile& tile);

    /** Adds a building by name to `city` and refreshes city stats. */
    void addBuilding(const std::string& buildingName, logic::city::City& city);

private:
    int objectsCreated_ = 0;
};

} // namespace unciv::tests
