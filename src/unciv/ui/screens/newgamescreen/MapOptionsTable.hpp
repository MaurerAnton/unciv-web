#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/screens/newgamescreen/MapFileSelectTable.hpp"
#include "unciv/ui/screens/newgamescreen/MapParametersTable.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::newgamescreen {

class NewGameScreen;
class ScenarioSelectTable;

/**
 * Container table on `NewGameScreen` allowing the player to choose between generated maps,
 * randomly generated maps, saved/mod custom maps, and scenarios.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.MapOptionsTable` 1:1.
 */
class MapOptionsTable : public gdx::Table {
public:
    /**
     * Value view mirroring `ScenarioSelectTable.ScenarioData` until `ScenarioSelectTable`
     * is translated in its own batch.
     */
    struct ScenarioSelection {
        std::string name;
        gdx::FileHandle file;
        /** Optional type-erased pointer to the underlying `ScenarioSelectTable::ScenarioData`. */
        std::shared_ptr<void> nativeScenarioData;
    };

    /**
     * Runtime hooks decoupling `MapOptionsTable` from not-yet-translated
     * `NewGameScreen`, `ScenarioSelectTable`, and `BaseScreen::skinStrings`.
     */
    struct RuntimeHooks {
        /** Mirrors `&newGameScreen.gameSetupInfo`. */
        std::function<models::metadata::GameSetupInfo*(NewGameScreen& screen)> getGameSetupInfo;

        /** Mirrors `newGameScreen.game.files.getScenarioFiles().any()`. */
        std::function<bool(const NewGameScreen& screen)> hasScenarioFiles;

        /** Mirrors `newGameScreen.lockTables()`. */
        std::function<void(NewGameScreen& screen)> lockTables;

        /** Mirrors `newGameScreen.unlockTables()`. */
        std::function<void(NewGameScreen& screen)> unlockTables;

        /** Mirrors `newGameScreen.updateTables()`. */
        std::function<void(NewGameScreen& screen)> updateTables;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `ScenarioSelectTable(newGameScreen)`. */
        std::function<std::shared_ptr<gdx::Table>(NewGameScreen& screen)> createScenarioSelectTable;

        /** Mirrors `scenarioOptionsTable.selectScenario()`. */
        std::function<void(gdx::Table& scenarioTable)> selectScenario;

        /** Mirrors `scenarioOptionsTable.selectedScenario`. */
        std::function<std::optional<ScenarioSelection>(const gdx::Table& scenarioTable)>
            getSelectedScenario;
    };

    std::shared_ptr<MapParametersTable> generatedMapOptionsTable;
    std::shared_ptr<components::widgets::TranslatedSelectBox> mapTypeSelectBox;

    explicit MapOptionsTable(NewGameScreen* newGameScreen);
    explicit MapOptionsTable(NewGameScreen& newGameScreen);
    ~MapOptionsTable() override = default;

    std::optional<ScenarioSelection> getSelectedScenario() const;

    void cancelBackgroundJobs();
    void refreshExampleMap();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    logic::map::MapParameters& resolveMapParameters();
    void updateOnMapTypeChange();

    NewGameScreen* newGameScreen_ = nullptr;
    std::shared_ptr<logic::map::MapParameters> ownedMapParameters_;
    logic::map::MapParameters* mapParameters_ = nullptr;

    std::shared_ptr<gdx::Table> mapTypeSpecificTable_;
    std::shared_ptr<MapParametersTable> randomMapOptionsTable_;
    std::shared_ptr<MapFileSelectTable> savedMapOptionsTable_;
    std::shared_ptr<gdx::Table> scenarioOptionsTable_;
};

} // namespace unciv::ui::screens::newgamescreen
