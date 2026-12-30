#include "TestGame.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

#include "gdx/Gdx.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"
#include "unciv/models/translations/Translations.hpp"

namespace unciv::tests {

namespace {

std::string locateAssetsDirectory() {
    namespace fs = std::filesystem;
    const std::vector<std::string> candidates = {
        "assets",
        "../assets",
        "../../assets",
        "../../../assets",
        "../../../../assets",
    };
    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(fs::path(candidate) / "jsons" / "Civ V - Vanilla" / "Units.json", ec)) {
            return fs::weakly_canonical(candidate, ec).string();
        }
    }
    return "assets";
}

} // namespace

void testAssert(bool condition, const char* expr, const char* file, int line) {
    if (!condition) {
        std::cerr << "[FAIL] Assertion failed: " << expr
                  << " at " << file << ":" << line << std::endl;
        std::exit(1);
    }
}

void ensureTestEnvironment() {
    static bool initialized = false;
    if (initialized) {
        return;
    }

    gdx::Gdx::initialize(/*headless=*/true);
    gdx::Gdx::files().setInternalRoot(locateAssetsDirectory());

    logic::GameInfo::registerRuntimeHooks();
    models::ruleset::unique::CountablesUtil::registerRuntimeIntegration();

    if (!UncivGame::isCurrentInitialized()) {
        static auto testGameInstance = std::make_shared<UncivGame>(/*isConsoleMode=*/true);
        UncivGame::setCurrent(testGameInstance.get());
    }

    auto& cache = models::ruleset::RulesetCache::instance();
    if (!cache.containsKey(models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla)) ||
        !cache.containsKey(models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK))) {
        cache.loadRulesets(/*consoleMode=*/true, /*noMods=*/true);
    }

    initialized = true;
}

TestGame::TestGame(models::metadata::BaseRuleset baseRuleset)
    : gameInfo(),
      ruleset(gameInfo.ruleset),
      tileMap(gameInfo.tileMap) {
    ensureTestEnvironment();

    const std::string& rulesetName = models::metadata::fullName(baseRuleset);
    const auto* cached = models::ruleset::RulesetCache::instance().get(rulesetName);
    if (cached == nullptr) {
        throw std::runtime_error("TestGame: failed to load ruleset '" + rulesetName + "'");
    }

    gameInfo.ruleset = cached->clone();
    gameInfo.gameParameters.baseRuleset = rulesetName;
    gameInfo.difficulty = "Prince";
    gameInfo.gameParameters.difficulty = "Prince";
    gameInfo.gameParameters.speed = "Standard";
    if (const auto* diff = gameInfo.ruleset.difficulties.getPtr("Prince")) {
        gameInfo.difficultyObject = *diff;
    }
    if (const auto* spd = gameInfo.ruleset.speeds.getPtr("Standard")) {
        gameInfo.speed = *spd;
    }
}

void TestGame::makeHexagonalMap(int radius) {
    gameInfo.tileMap = logic::map::TileMap(radius, gameInfo.ruleset, /*worldWrap=*/false);
    gameInfo.tileMap.gameInfo = &gameInfo;
    gameInfo.tileMap.setTransients(gameInfo.ruleset);
    gameInfo.setTransients();
}

logic::map::tile::Tile& TestGame::getTile(const logic::map::HexCoord& position) {
    return gameInfo.tileMap.get(position);
}

logic::map::tile::Tile& TestGame::getTile(int x, int y) {
    return gameInfo.tileMap.get(x, y);
}

logic::map::tile::Tile& TestGame::setTileTerrain(const logic::map::HexCoord& position,
                                                 const std::string& baseTerrain) {
    auto& tile = getTile(position);
    const auto* terrain = gameInfo.ruleset.terrains.getPtr(baseTerrain);
    if (terrain != nullptr) {
        tile.setBaseTerrain(*terrain);
    } else {
        tile.baseTerrain = baseTerrain;
    }
    tile.setTransients();
    return tile;
}

logic::map::tile::Tile& TestGame::setTileTerrainAndFeatures(
    const logic::map::HexCoord& position,
    const std::string& baseTerrain,
    const std::vector<std::string>& features) {
    auto& tile = setTileTerrain(position, baseTerrain);
    tile.setTerrainFeatures(features);
    tile.setTransients();
    return tile;
}

logic::civilization::Civilization& TestGame::addCiv(
    const std::vector<std::string>& uniques,
    bool isPlayer,
    const std::string& preferredNationName) {
    const std::string civName =
        preferredNationName.empty()
            ? ("Civ" + std::to_string(++objectsCreated_))
            : preferredNationName;

    models::ruleset::nation::Nation nation;
    if (const auto* existing = gameInfo.ruleset.nations.getPtr(civName)) {
        nation = *existing;
    } else {
        nation.name = civName;
        nation.leaderName = "Leader " + civName;
        nation.cities = {
            civName + " Capital",
            civName + " City 2",
            civName + " City 3",
            civName + " City 4",
            civName + " City 5"
        };
    }
    for (const auto& u : uniques) {
        nation.uniques.push_back(u);
    }
    gameInfo.ruleset.nations.put(nation.name, nation);

    auto civ = std::make_shared<logic::civilization::Civilization>(nation.name);
    civ->civID = nation.name;
    civ->playerType = isPlayer
        ? logic::civilization::PlayerType::Human
        : logic::civilization::PlayerType::AI;
    civ->gameInfo = &gameInfo;
    civ->setNation(*gameInfo.ruleset.nations.getPtr(nation.name));
    civ->setTransients();
    civ->cache.updateState();
    civ->cache.updateViewableTiles();

    gameInfo.civilizations.push_back(civ);
    if (gameInfo.currentPlayer.empty() || isPlayer) {
        gameInfo.currentPlayer = civ->civID;
    }
    if (!gameInfo.tileMap.values().empty()) {
        gameInfo.setTransients();
    }
    return *civ;
}

logic::city::City& TestGame::addCity(logic::civilization::Civilization& civ,
                                     logic::map::tile::Tile& tile,
                                     bool initialPopulation) {
    auto& city = civ.addCity(tile.position);
    if (initialPopulation && city.population.population < 1) {
        city.population.setPopulation(1);
    }
    city.cityStats.update();
    civ.cache.updateCivResources();
    civ.cache.updateSightAndResources();
    return city;
}

logic::map::mapunit::MapUnit& TestGame::addUnit(const std::string& unitName,
                                                logic::civilization::Civilization& civ,
                                                logic::map::tile::Tile& tile) {
    auto* unit = civ.units.placeUnitNearTile(tile.position, unitName);
    if (unit == nullptr) {
        throw std::runtime_error("TestGame::addUnit failed to place unit '" + unitName + "'");
    }
    unit->currentMovement = static_cast<float>(unit->getMaxMovement());
    return *unit;
}

void TestGame::addBuilding(const std::string& buildingName, logic::city::City& city) {
    city.cityConstructions.addBuilding(buildingName);
    city.cityStats.update();
}

} // namespace unciv::tests
