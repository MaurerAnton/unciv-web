#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/newgamescreen/IPreviousScreen.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

class NewGameScreen;

/**
 * Table for editing `MapParameters`.
 *
 * Used both in the New Game screen and the Map Editor screen.
 * `forMapEditor` controls whether `MapType::empty`, mirroring, resource richness,
 * and seed randomization controls are shown (never enabled in New Game).
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.MapParametersTable` 1:1.
 */
class MapParametersTable : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `MapParametersTable` from not-yet-translated
     * `NewGameScreen`, `BaseScreen`, and `victoryscreen::LoadMapPreview`.
     */
    struct RuntimeHooks {
        /** Mirrors `(previousScreen as? NewGameScreen)?.getColumnWidth()`. */
        std::function<std::optional<float>(const IPreviousScreen* previousScreen)>
            getNewGameScreenColumnWidth;

        /** Mirrors `previousScreen is NewGameScreen`. */
        std::function<bool(const IPreviousScreen* previousScreen)> isNewGameScreen;

        /** Mirrors `newGameScreen.getColumnWidth()` when constructed directly with `NewGameScreen*`. */
        std::function<std::optional<float>(const NewGameScreen* screen)>
            getColumnWidthFromNewGameScreen;

        /** Mirrors `&newGameScreen.ruleset` when constructed directly with `NewGameScreen*`. */
        std::function<const models::ruleset::Ruleset*(const NewGameScreen* screen)>
            getRulesetFromNewGameScreen;

        /** Mirrors `LoadMapPreview(exampleMap, maxMapSize, maxMapSize)`. */
        std::function<std::shared_ptr<gdx::Group>(
            const logic::map::TileMap& map, float maxWidth, float maxHeight)>
            createLoadMapPreview;

        /** Mirrors `UncivGame.Current.screen?.stage?.width`. */
        std::function<std::optional<float>()> getCurrentScreenStageWidth;
    };

    static constexpr const char* LARGE_MAP_WARNING =
        "This is a large map - may cause latency issues";
    static constexpr const char* VERY_LARGE_MAP_WARNING =
        "This is a very large map - may cause Out Of Memory crashes";
    static constexpr int LARGE_MAP_TILES = 4000;
    static constexpr int VERY_LARGE_MAP_TILES = 16000;

    // Accessed from outside the class to read and write values,
    // namely from MapOptionsTable, NewMapScreen, and NewGameScreen.
    std::shared_ptr<components::widgets::TranslatedSelectBox> mapTypeSelectBox;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapSizeRadius;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapWidth;
    std::shared_ptr<components::widgets::UncivTextField::Integer> customMapHeight;
    std::shared_ptr<components::widgets::TranslatedSelectBox> resourceSelectBox;
    std::shared_ptr<components::widgets::TranslatedSelectBox> mirrorSelectBox;

    /** Used only in map editor (`forMapEditor == true`). */
    bool randomizeSeed = true;

    MapParametersTable(IPreviousScreen* previousScreen,
                       logic::map::MapParameters& mapParameters,
                       std::string mapGeneratedMainType,
                       bool forMapEditor = false,
                       std::function<void()> sizeChangedCallback = nullptr);

    MapParametersTable(NewGameScreen* newGameScreen,
                       logic::map::MapParameters& mapParameters,
                       std::string mapGeneratedMainType,
                       bool forMapEditor = false,
                       std::function<void()> sizeChangedCallback = nullptr);

    ~MapParametersTable() override;

    void update();
    void reseed();

    /**
     * For `MapGeneratedMainType::randomGenerated`: sets `mapParameters.type` to a valid value
     * respecting the currently enabled map type checkboxes, since no checkbox is ticked on activation.
     */
    void activateRandomMapType();

    void generateExampleMap();
    void cancelBackgroundJobs();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float resolveColumnWidth() const;
    models::ruleset::Ruleset resolveExampleRuleset() const;

    void addMapShapeSelectBox();
    void addMapTypeSelectBox();
    void addWorldSizeTable();
    void addHexagonalSizeTable();
    void updateHexagonalWarnings();
    void addRectangularSizeTable();
    void updateRectangularWarnings();
    void updateWorldSizeTable();
    void addResourceSelectBox();
    void addMirrorSelectBox();

    void addNoRuinsCheckbox(gdx::Table& target);
    void addNoNaturalWondersCheckbox(gdx::Table& target);
    void addWorldWrapCheckbox(gdx::Table& target);
    void addStrategicBalanceCheckbox(gdx::Table& target);
    void addLegendaryStartCheckbox(gdx::Table& target);
    void addWrappedCheckBoxes();
    void addAdvancedSettings();
    void addAdvancedControls(gdx::Table& table);

    IPreviousScreen* previousScreen_ = nullptr;
    NewGameScreen* newGameScreen_ = nullptr;
    logic::map::MapParameters* mapParameters_ = nullptr;
    std::string mapGeneratedMainType_;
    bool forMapEditor_ = false;
    std::function<void()> sizeChangedCallback_;

    std::shared_ptr<components::widgets::TranslatedSelectBox> worldSizeSelectBox_;
    std::shared_ptr<gdx::Table> customWorldSizeTable_;
    std::shared_ptr<gdx::Table> hexagonalSizeTable_;
    std::shared_ptr<gdx::Table> rectangularSizeTable_;
    std::shared_ptr<gdx::CheckBox> noRuinsCheckbox_;
    std::shared_ptr<gdx::CheckBox> noNaturalWondersCheckbox_;
    std::shared_ptr<gdx::CheckBox> worldWrapCheckbox_;
    std::shared_ptr<gdx::CheckBox> legendaryStartCheckbox_;
    std::shared_ptr<gdx::CheckBox> strategicBalanceCheckbox_;
    std::shared_ptr<components::widgets::UncivTextField::Numeric> seedTextField_;

    gdx::OrderedSet<std::string> mapShapesOptionsValues_;
    gdx::OrderedSet<std::string> mapTypesOptionsValues_;
    bool mapTypesOptionsInitialized_ = false;
    gdx::OrderedSet<std::string> mapSizesOptionsValues_;
    gdx::OrderedSet<std::string> mapResourcesOptionsValues_;

    // Preview is shrunk to 65% of column width so Width/Height fields and warnings stay visible
    float maxMapSize_ = 0.0f;
    std::shared_ptr<gdx::Table> mapTypeExample_;
    std::optional<utils::Job> exampleMapJob_;
    std::atomic<int> exampleMapGeneration_{0};

    // Keep references and settings value getters of the advanced sliders for reset-to-defaults
    std::vector<std::pair<std::shared_ptr<components::widgets::UncivSlider>, std::function<float()>>>
        advancedSliders_;

    std::shared_ptr<gdx::Label> hexWarningLabel_;
    std::shared_ptr<gdx::Label> rectWarningLabel_;

    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::newgamescreen
