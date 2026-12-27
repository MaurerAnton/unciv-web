#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
class MapEditorFilesScroll;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Abstract handle bridging `MapEditorFilesScroll` until its sibling file in
 * `ui::screens::mapeditorscreen` is translated.
 */
struct MapEditorFilesScrollHandle {
    std::shared_ptr<gdx::ScrollPane> widget;
    std::function<void()> updateMaps;
    std::function<bool()> noMapsAvailable;
};

/**
 * Creates a standalone `MapEditorFilesScroll` fallback mirroring `MapEditorFilesScroll.kt`
 * (local maps sorted by lastModified descending + optional mod maps grouped under gray headers).
 */
MapEditorFilesScrollHandle createFallbackMapEditorFilesScroll(
    float initWidth,
    bool includeMods,
    std::function<void(const gdx::FileHandle&)> selectAction,
    std::function<void(const gdx::FileHandle&)> doubleClickAction);

/**
 * Implements the Map Editor Load tab: scrollable map list (local + mod maps), load/delete
 * buttons with keyboard shortcuts (`RETURN`/`DEL`), background map loading with deprecated
 * ruleset migration, missing-mod validation, and incompatibility cleanup.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorLoadTab` 1:1.
 */
class MapEditorLoadTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Runtime callbacks decoupling `MapEditorLoadTab` from not-yet-translated
     * `MapEditorScreen`, `MapEditorFilesScroll`, `ConfirmPopup`, `LoadingPopup`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `editorScreen.getToolsWidth()`. */
        std::function<float(const MapEditorScreen&)> getToolsWidth;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `editorScreen.askIfDirtyForLoad(action)`. */
        std::function<void(MapEditorScreen&, std::function<void()> action)> askIfDirtyForLoad;

        /** Mirrors `editorScreen.startBackgroundJob(name, isDaemon, block)`. */
        std::function<void(MapEditorScreen&,
                           const std::string& name,
                           bool isDaemon,
                           std::function<void(utils::CoroutineScope&)> block)>
            startBackgroundJob;

        /** Mirrors `editorScreen.enableKeyboardPanningListener(enable)`. */
        std::function<void(MapEditorScreen&, bool enable)> enableKeyboardPanningListener;

        /** Mirrors `editorScreen.loadMap(map, ruleset)`. */
        std::function<void(MapEditorScreen&,
                           logic::map::TileMap map,
                           models::ruleset::Ruleset ruleset)>
            loadMap;

        /** Mirrors `MapEditorFilesScroll(initWidth, includeMods, selectAction, doubleClickAction)`. */
        std::function<MapEditorFilesScrollHandle(
            float initWidth,
            bool includeMods,
            std::function<void(const gdx::FileHandle&)> selectAction,
            std::function<void(const gdx::FileHandle&)> doubleClickAction)>
            createFilesScroll;

        /** Mirrors `ConfirmPopup(screen, question, confirmText, action = action).open()`. */
        std::function<void(MapEditorScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> action)>
            showConfirmPopup;

        /**
         * Mirrors `LoadingPopup(editorScreen)` and returns a closer callback (`popup.close()`).
         */
        std::function<std::function<void()>(MapEditorScreen& screen)> openLoadingPopup;

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;
    };

    MapEditorLoadTab(MapEditorScreen* editorScreen, float headerHeight);
    ~MapEditorLoadTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    bool noMapsAvailable() const;

    const std::shared_ptr<gdx::TextButton>& getLoadButton() const noexcept { return loadButton_; }
    const std::shared_ptr<gdx::TextButton>& getDeleteButton() const noexcept {
        return deleteButton_;
    }
    const std::optional<gdx::FileHandle>& getChosenMap() const noexcept { return chosenMap_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void loadHandler(const gdx::FileHandle& mapFile);
    void deleteHandler();
    void selectFile(std::optional<gdx::FileHandle> file);
    void loaderThread(utils::CoroutineScope& scope, const gdx::FileHandle& mapFile);

    gdx::Stage* resolveStage() const;
    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;

    MapEditorScreen* editorScreen_ = nullptr;
    MapEditorFilesScrollHandle mapFiles_;
    std::shared_ptr<gdx::TextButton> loadButton_;
    std::shared_ptr<gdx::TextButton> deleteButton_;
    std::optional<gdx::FileHandle> chosenMap_;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
