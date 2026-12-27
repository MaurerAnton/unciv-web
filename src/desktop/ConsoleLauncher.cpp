#include "desktop/ConsoleLauncher.hpp"

#include "desktop/DesktopLogBackend.hpp"
#include "gdx/Gdx.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/simulation/Simulation.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/skins/SkinCache.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/utils/Log.hpp"

#include <memory>
#include <stdexcept>
#include <utility>

namespace unciv::app::desktop {

void ConsoleLauncher::main(const std::vector<std::string>& args) {
    run(args);
}

void ConsoleLauncher::run(const std::vector<std::string>& args) {
    (void)args;

    gdx::Gdx::initialize(true);
    logic::GameInfo::registerRuntimeHooks();
    logic::map::MapParameters::registerIntegrationHooks();
    logic::files::UncivFiles::registerRuntimeHooks();

    utils::Log::setBackend(std::make_shared<DesktopLogBackend>());

    UncivGame game(true);
    UncivGame::setCurrent(game);

    models::metadata::GameSettings consoleSettings;
    consoleSettings.showTutorials = false;
    consoleSettings.turnsBetweenAutosaves = 10000;
    UncivGame::current().setSettings(std::move(consoleSettings));

    models::ruleset::RulesetCache::instance().loadRulesets(true);
    models::tilesets::TileSetCache::instance().loadTileSetConfigs(true);
    models::skins::SkinCache::instance().loadSkinConfigs(true);

    runSimulation();
}

void ConsoleLauncher::runSimulation() {
    const std::string baseRulesetName =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
    models::ruleset::Ruleset* rulesetPtr =
        models::ruleset::RulesetCache::instance().get(baseRulesetName);
    if (rulesetPtr == nullptr) {
        throw std::runtime_error("Base ruleset not found in RulesetCache: " + baseRulesetName);
    }
    models::ruleset::Ruleset& ruleset = *rulesetPtr;

    // These names need PascalCase if applied in-game for testing
    // (e.g. if (civInfo.civName == "SimulationCiv2")).
    models::ruleset::nation::Nation simulationNation1;
    simulationNation1.name = Constants::simulationCiv1;
    ruleset.nations.insertOrAssign(Constants::simulationCiv1, simulationNation1);

    models::ruleset::nation::Nation simulationNation2;
    simulationNation2.name = Constants::simulationCiv2;
    ruleset.nations.insertOrAssign(Constants::simulationCiv2, simulationNation2);

    models::metadata::GameParameters gameParameters =
        getGameParameters({simulationNation1, simulationNation2});

    // Set the Spectator nation transient from the ruleset.
    if (!gameParameters.players.empty()) {
        models::metadata::Player& lastPlayer = gameParameters.players.back();
        const auto it = ruleset.nations.find(lastPlayer.chosenCiv);
        if (it == ruleset.nations.end()) {
            throw std::out_of_range("Nation not found in ruleset: " + lastPlayer.chosenCiv);
        }
        lastPlayer.setNationTransient(
            std::make_shared<models::ruleset::nation::Nation>(it->second));
    }

    const logic::map::MapParameters mapParameters = getMapParameters();
    auto mapParamsPtr = std::make_shared<logic::map::MapParameters>(mapParameters);
    models::metadata::GameSetupInfo gameSetupInfo(
        std::move(gameParameters), std::move(mapParamsPtr), mapParameters.toJson());

    std::shared_ptr<logic::GameInfo> newGame =
        logic::GameStarter::startNewGameShared(std::move(gameSetupInfo));
    newGame->gameParameters.victoryTypes = newGame->ruleset.victories.keys();
    UncivGame::current().gameInfo = newGame;

    // Unless the effect size is very large, a large number of games is typically needed
    // to obtain a statistically significant result.
    logic::simulation::Simulation simulation(*newGame, 500, 8);
    simulation.start();
}

logic::map::MapParameters ConsoleLauncher::getMapParameters() {
    logic::map::MapParameters params;
    params.mapSize = logic::map::MapSize::Tiny();
    params.noRuins = true;
    params.noNaturalWonders = true;
    params.legendaryStart = true;
    params.strategicBalance = true; // pretty much standard for multiplayer
    params.mirroring = logic::map::MirroringType::aroundCenterTile;
    params.waterThreshold -= 0.1f; // prevents mirrored continent from splitting in two
    return params;
}

models::metadata::GameParameters ConsoleLauncher::getGameParameters(
    const std::vector<models::ruleset::nation::Nation>& civilizations) {
    models::metadata::GameParameters params;
    // Prince has little happiness to expand, leading to slow games and few domination victories.
    params.difficulty = "King";
    params.numberOfCityStates = 0;
    params.speed = models::ruleset::Speed::DEFAULT;
    params.noBarbarians = true;
    params.players.clear();
    params.players.reserve(civilizations.size() + 1);
    for (const models::ruleset::nation::Nation& nation : civilizations) {
        params.players.emplace_back(
            std::make_shared<models::ruleset::nation::Nation>(nation),
            nation.name,
            models::metadata::PlayerType::AI);
    }
    params.players.emplace_back(std::string(Constants::spectator),
                                models::metadata::PlayerType::Human);
    return params;
}

} // namespace unciv::app::desktop
