#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::newgamescreen {
class MapParametersTable;
} // namespace unciv::ui::screens::newgamescreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Abstract handle bridging `MapParametersTable` until `ui::screens::newgamescreen` is translated.
 */
struct MapParametersTableHandle {
    std::shared_ptr<gdx::Table> table;
    std::function<bool()> getRandomizeSeed;
    std::function<void()> reseed;
    std::function<void()> update;
    std::function<std::shared_ptr<components::widgets::UncivTextField::Integer>()>
        getCustomMapSizeRadius;
    std::function<std::shared_ptr<components::widgets::UncivTextField::Integer>()>
        getCustomMapWidth;
    std::function<std::shared_ptr<components::widgets::UncivTextField::Integer>()>
        getCustomMapHeight;
    std::function<std::shared_ptr<components::widgets::TranslatedSelectBox>()>
        getResourceSelectBox;
};

/**
 * Implements the Map Editor Generate tab, hosting two sub-tabs ("New map" and "Partial")
 * inside a nested `TabbedPager`.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorGenerateTab` 1:1.
 */
class MapEditorGenerateTab : public components::widgets::TabbedPager {
public:
    class MapEditorNewMapTab;
    class MapEditorGenerateStepsTab;

    /**
     * Runtime callbacks decoupling `MapEditorGenerateTab` from not-yet-translated
     * `MapEditorScreen`, `EditorMapHolder`, `MapParametersTable`, `MapEditorMainTabs`,
     * `Popup`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `&editorScreen.newMapParameters`. */
        std::function<logic::map::MapParameters*(MapEditorScreen&)> getNewMapParameters;

        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `&editorScreen.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const MapEditorScreen&)> getRuleset;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `editorScreen.mapHolder.scaleX`. */
        std::function<float(const MapEditorScreen&)> getMapHolderScaleX;

        /** Mirrors `editorScreen.mapHolder.zoom(scale)`. */
        std::function<void(MapEditorScreen&, float scale)> zoomMapHolder;

        /** Mirrors `editorScreen.mapHolder.updateTileGroups()`. */
        std::function<void(MapEditorScreen&)> updateMapHolderTileGroups;

        /** Mirrors `editorScreen.isDirty = value`. */
        std::function<void(MapEditorScreen&, bool value)> setIsDirty;

        /** Mirrors `editorScreen.naturalWondersNeedRefresh = value`. */
        std::function<void(MapEditorScreen&, bool value)> setNaturalWondersNeedRefresh;

        /** Mirrors `editorScreen.loadMap(generatedMap, newRuleset, selectPage)`. */
        std::function<void(MapEditorScreen&,
                           logic::map::TileMap generatedMap,
                           models::ruleset::Ruleset newRuleset,
                           int selectPage)>
            loadMap;

        /** Mirrors `MapEditorScreen.saveDefaultParameters(mapParameters)`. */
        std::function<void(const logic::map::MapParameters& parameters)> saveDefaultParameters;

        /** Mirrors `editorScreen.tabs.mods.updateControls()`. */
        std::function<void(MapEditorScreen&)> updateModsTabControls;

        /** Mirrors `editorScreen.startBackgroundJob(name, isDaemon, block)`. */
        std::function<void(MapEditorScreen&,
                           const std::string& name,
                           bool isDaemon,
                           std::function<void(utils::CoroutineScope&)> block)>
            startBackgroundJob;

        /** Mirrors `MapParametersTable(null, mapParameters, mainType, forMapEditor, sizeChangedCallback)`. */
        std::function<MapParametersTableHandle(logic::map::MapParameters& mapParameters,
                                               const std::string& mapGeneratedMainType,
                                               bool forMapEditor,
                                               std::function<void()> sizeChangedCallback)>
            createMapParametersTable;

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;

        /** Mirrors `Popup(editorScreen).apply { addGoodSizedLabel(msg); row(); addCloseButton(); }.open()`. */
        std::function<void(const std::string& message, MapEditorScreen& screen)> showErrorPopup;
    };

    /**
     * Copies parameters associated with a partial generation [step] from [newParameters] into
     * [actualParameters], mirroring `MapGeneratorSteps.copyParameters`.
     */
    static void copyStepParameters(logic::map::mapgenerator::MapGeneratorSteps step,
                                   const logic::map::MapParameters& newParameters,
                                   logic::map::MapParameters& actualParameters);

    MapEditorGenerateTab(MapEditorScreen* editorScreen, float headerHeight);
    ~MapEditorGenerateTab() override = default;

    const std::shared_ptr<MapEditorNewMapTab>& getNewTab() const noexcept { return newTab_; }
    const std::shared_ptr<MapEditorGenerateStepsTab>& getPartialTab() const noexcept {
        return partialTab_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    friend class MapEditorNewMapTab;
    friend class MapEditorGenerateStepsTab;

    void setButtonsEnabled(bool enable);
    void generate(logic::map::mapgenerator::MapGeneratorSteps step);

    void freshMapCompleted(logic::map::TileMap generatedMap,
                           const logic::map::MapParameters& mapParameters,
                           models::ruleset::Ruleset newRuleset,
                           int selectPage);
    void stepCompleted(logic::map::mapgenerator::MapGeneratorSteps step);

    logic::map::MapParameters& resolveNewMapParameters();
    logic::map::TileMap* resolveTileMap() const;
    const models::ruleset::Ruleset* resolveRuleset() const;
    gdx::Stage* resolveStage() const;
    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;
    void showErrorPopup(const std::string& message) const;
    void startBackgroundJob(const std::string& name,
                            bool isDaemon,
                            std::function<void(utils::CoroutineScope&)> block) const;
    static void saveDefaultParameters(const logic::map::MapParameters& parameters);

    MapEditorScreen* editorScreen_ = nullptr;
    logic::map::MapParameters fallbackNewMapParameters_;
    std::shared_ptr<MapEditorNewMapTab> newTab_;
    std::shared_ptr<MapEditorGenerateStepsTab> partialTab_;
};

/**
 * Full new-map generation sub-tab hosting `MapParametersTable` plus Copy/Paste/Create controls.
 * Mirrors `MapEditorGenerateTab.MapEditorNewMapTab` 1:1.
 */
class MapEditorGenerateTab::MapEditorNewMapTab : public gdx::Table {
public:
    explicit MapEditorNewMapTab(MapEditorGenerateTab& parent);
    ~MapEditorNewMapTab() override = default;

    std::shared_ptr<gdx::TextButton> generateButton;
    MapParametersTableHandle mapParametersTable;

    const std::shared_ptr<gdx::TextButton>& getCopyParametersButton() const noexcept {
        return copyParametersButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getPasteParametersButton() const noexcept {
        return pasteParametersButton_;
    }

    /** Rebuilds all controls bound to `MapEditorScreen.newMapParameters` after replacement. */
    void updateParameterControls();

    /** Applies clipboard JSON parameters onto `newMapParameters`, rolling back on failure. */
    void pasteParameters();

private:
    /** Attaches resource painting sync to the current resource select box after each rebuild. */
    void attachResourceSettingSync();

    MapEditorGenerateTab& parent_;
    std::shared_ptr<gdx::TextButton> copyParametersButton_;
    std::shared_ptr<gdx::TextButton> pasteParametersButton_;
};

/**
 * Partial single-step generator sub-tab allowing individual `MapGeneratorSteps` to run on the
 * currently loaded map.
 * Mirrors `MapEditorGenerateTab.MapEditorGenerateStepsTab` 1:1.
 */
class MapEditorGenerateTab::MapEditorGenerateStepsTab : public gdx::Table {
public:
    explicit MapEditorGenerateStepsTab(MapEditorGenerateTab& parent);
    ~MapEditorGenerateStepsTab() override = default;

    std::shared_ptr<gdx::TextButton> generateButton;

    logic::map::mapgenerator::MapGeneratorSteps getChoice() const noexcept { return choice_; }

private:
    MapEditorGenerateTab& parent_;
    ButtonGroup<gdx::CheckBox> optionGroup_;
    logic::map::mapgenerator::MapGeneratorSteps choice_ =
        logic::map::mapgenerator::MapGeneratorSteps::None;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
