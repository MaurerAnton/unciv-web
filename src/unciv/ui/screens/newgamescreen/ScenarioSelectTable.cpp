#include "unciv/ui/screens/newgamescreen/ScenarioSelectTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/newgamescreen/NewGameScreen.hpp"
#include "unciv/ui/screens/newgamescreen/PlayerPickerTable.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

ScenarioSelectTable::ScenarioSelectTable(NewGameScreen& newGameScreen)
    : gdx::Table(),
      newGameScreen_(&newGameScreen) {
    if (!newGameScreen_->game || !newGameScreen_->game->files) {
        return;
    }

    // Only the first so it's fast
    const auto initialFiles = newGameScreen_->game->files->getScenarioFiles();
    if (!initialFiles.empty()) {
        createScenarioSelectBox({initialFiles.front()});
        std::shared_ptr<std::atomic<bool>> alive = alive_;
        NewGameScreen* screenPtr = newGameScreen_;
        utils::Concurrency::run([this, alive, screenPtr]() {
            if (!alive->load() || !screenPtr->game || !screenPtr->game->files) {
                return;
            }
            const auto scenarioFiles = screenPtr->game->files->getScenarioFiles();
            utils::Concurrency::runOnGLThread([this, alive, scenarioFiles]() {
                if (!alive->load()) {
                    return;
                }
                createScenarioSelectBox(scenarioFiles);
            });
        });
    }
}

ScenarioSelectTable::~ScenarioSelectTable() {
    alive_->store(false);
}

void ScenarioSelectTable::createScenarioSelectBox(
    const std::vector<std::pair<gdx::FileHandle, const models::ruleset::Ruleset*>>& scenarioFiles) {
    for (const auto& [file, rulesetPtr] : scenarioFiles) {
        (void)rulesetPtr;
        const std::string fileName = file.name();
        scenarios.insertOrAssign(fileName, ScenarioData(fileName, file));
    }

    if (scenarios.empty()) {
        clearChildren();
        scenarioSelectBox_.reset();
        return;
    }

    std::vector<std::string> sortedKeys = scenarios.keys();
    const std::string defaultKey = sortedKeys.front();
    std::sort(sortedKeys.begin(), sortedKeys.end());

    scenarioSelectBox_ =
        std::make_shared<components::widgets::TranslatedSelectBox>(sortedKeys, defaultKey);
    components::input::onChange(*scenarioSelectBox_, [this](gdx::ChangeEvent*) {
        selectScenario();
    });

    clearChildren();
    add(scenarioSelectBox_);
}

void ScenarioSelectTable::selectScenario() {
    if (!scenarioSelectBox_ || !newGameScreen_) {
        return;
    }
    const auto selectedOpt = scenarioSelectBox_->getSelected();
    if (!selectedOpt.has_value()) {
        return;
    }
    ScenarioData* scenarioPtr = scenarios.getPtr(selectedOpt->value);
    if (scenarioPtr == nullptr) {
        return;
    }

    const std::optional<logic::GameInfoPreview> preloadOpt = getCachedPreview(*scenarioPtr);
    if (!preloadOpt.has_value()) {
        return;
    }

    std::vector<models::metadata::Player> filteredPlayers = preloadOpt->gameParameters.players;
    filteredPlayers.erase(
        std::remove_if(filteredPlayers.begin(),
                       filteredPlayers.end(),
                       [](const models::metadata::Player& p) {
                           return p.chosenCiv == Constants::spectator;
                       }),
        filteredPlayers.end());

    newGameScreen_->gameSetupInfo.gameParameters.players = std::move(filteredPlayers);
    newGameScreen_->gameSetupInfo.gameParameters.baseRuleset =
        preloadOpt->gameParameters.baseRuleset;
    newGameScreen_->gameSetupInfo.gameParameters.mods = preloadOpt->gameParameters.mods;
    newGameScreen_->tryUpdateRuleset(true);
    if (newGameScreen_->playerPickerTable) {
        newGameScreen_->playerPickerTable->update();
    }
    selectedScenario = *scenarioPtr;
}

std::optional<logic::GameInfoPreview> ScenarioSelectTable::getCachedPreview(
    ScenarioData& scenarioData) {
    if (!scenarioData.preview.has_value() && newGameScreen_ && newGameScreen_->game &&
        newGameScreen_->game->files) {
        try {
            scenarioData.preview =
                newGameScreen_->game->files->loadGamePreviewFromFile(scenarioData.file);
        } catch (const unciv::json::SerializationException&) {
            newGameScreen_->showToast("Scenario file [" + scenarioData.file.name() + "] is invalid.");
        }
    }
    return scenarioData.preview;
}

} // namespace unciv::ui::screens::newgamescreen
