#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

class NewGameScreen;

/**
 * Widget displaying a selector for available scenario save files and syncing the
 * selected scenario's players, base ruleset, and mods into [NewGameScreen].
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.ScenarioSelectTable` 1:1.
 */
class ScenarioSelectTable : public gdx::Table {
public:
    struct ScenarioData {
        std::string name;
        gdx::FileHandle file;
        std::optional<logic::GameInfoPreview> preview = std::nullopt;

        ScenarioData() = default;
        ScenarioData(std::string scenarioName, gdx::FileHandle scenarioFile)
            : name(std::move(scenarioName)), file(std::move(scenarioFile)) {}
    };

    gdx::OrderedMap<std::string, ScenarioData> scenarios;
    std::optional<ScenarioData> selectedScenario = std::nullopt;

    explicit ScenarioSelectTable(NewGameScreen& newGameScreen);
    ~ScenarioSelectTable() override;

    void selectScenario();

    const std::shared_ptr<components::widgets::TranslatedSelectBox>& getScenarioSelectBox() const noexcept {
        return scenarioSelectBox_;
    }

private:
    void createScenarioSelectBox(
        const std::vector<std::pair<gdx::FileHandle, const models::ruleset::Ruleset*>>& scenarioFiles);

    std::optional<logic::GameInfoPreview> getCachedPreview(ScenarioData& scenarioData);

    NewGameScreen* newGameScreen_ = nullptr;
    std::shared_ptr<components::widgets::TranslatedSelectBox> scenarioSelectBox_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::newgamescreen
