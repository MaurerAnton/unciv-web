#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorLoadTab.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Implements the Map Editor Save tab: map name field (100-char max, path-separator filter),
 * local map list scroll pane, save/delete/exit buttons with shortcuts (`RETURN`/`DEL`),
 * and background saving with continent reassignment.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorSaveTab` 1:1.
 */
class MapEditorSaveTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Runtime callbacks decoupling `MapEditorSaveTab` from not-yet-translated
     * `MapEditorScreen`, `MapEditorFilesScroll`, `ConfirmPopup`, `Popup`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `editorScreen.getToolsWidth()`. */
        std::function<float(const MapEditorScreen&)> getToolsWidth;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `editorScreen.descriptionTextField.text`. */
        std::function<std::string(const MapEditorScreen&)> getDescriptionText;

        /** Mirrors `editorScreen.getMapCloneForSave()`. */
        std::function<logic::map::TileMap(MapEditorScreen&)> getMapCloneForSave;

        /** Mirrors `editorScreen.isDirty = value`. */
        std::function<void(MapEditorScreen&, bool value)> setIsDirty;

        /** Mirrors `editorScreen.closeEditor()`. */
        std::function<void(MapEditorScreen&)> closeEditor;

        /** Mirrors `editorScreen.enableKeyboardPanningListener(enable)`. */
        std::function<void(MapEditorScreen&, bool enable)> enableKeyboardPanningListener;

        /** Mirrors `editorScreen.startBackgroundJob(name, isDaemon, block)`. */
        std::function<void(MapEditorScreen&,
                           const std::string& name,
                           bool isDaemon,
                           std::function<void(utils::CoroutineScope&)> block)>
            startBackgroundJob;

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

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;

        /**
         * Mirrors:
         * `Popup(editorScreen).apply { addGoodSizedLabel(message).row(); addCloseButton(); open(force) }`.
         */
        std::function<void(const std::string& message, MapEditorScreen& screen, bool force)>
            showErrorPopup;
    };

    MapEditorSaveTab(MapEditorScreen* editorScreen, float headerHeight);
    ~MapEditorSaveTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    const std::shared_ptr<gdx::TextButton>& getSaveButton() const noexcept { return saveButton_; }
    const std::shared_ptr<gdx::TextButton>& getDeleteButton() const noexcept {
        return deleteButton_;
    }
    const std::shared_ptr<gdx::TextButton>& getQuitButton() const noexcept { return quitButton_; }
    const std::shared_ptr<components::widgets::UncivTextField>& getMapNameTextField() const noexcept {
        return mapNameTextField_;
    }
    const std::optional<gdx::FileHandle>& getChosenMap() const noexcept { return chosenMap_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void setSaveButton(bool enabled);
    void saveHandler(const std::optional<gdx::FileHandle>& mapFile = std::nullopt);
    void deleteHandler();
    void selectFile(std::optional<gdx::FileHandle> file);
    void saverThread(utils::CoroutineScope& scope, const std::string& mapName);

    gdx::Stage* resolveStage() const;
    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;

    MapEditorScreen* editorScreen_ = nullptr;
    MapEditorFilesScrollHandle mapFiles_;
    std::shared_ptr<gdx::TextButton> saveButton_;
    std::shared_ptr<gdx::TextButton> deleteButton_;
    std::shared_ptr<gdx::TextButton> quitButton_;
    std::shared_ptr<components::widgets::UncivTextField> mapNameTextField_;
    std::optional<gdx::FileHandle> chosenMap_;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
