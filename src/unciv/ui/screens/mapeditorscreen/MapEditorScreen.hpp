#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/mapeditorscreen/EditorMapHolder.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorMainTabs.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorToolsDrawer.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen {
class ZoomButtonPair;
} // namespace unciv::ui::screens::worldscreen

namespace unciv::ui::screens::mapeditorscreen {

/**
 * Full-screen interactive Map Editor hosting the zoomable hex map (`EditorMapHolder`),
 * slide-out tool drawer (`MapEditorToolsDrawer` + `MapEditorMainTabs`), periodic autosave loop,
 * ruleset/world-wrap reconfiguration, overlay image tracing, and Civilopedia/keyboard shortcuts.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorScreen : BaseScreen(), RecreateOnResize` 1:1.
 */
class MapEditorScreen : public basescreen::BaseScreen, public basescreen::RecreateOnResize {
public:
    /**
     * Optional runtime callbacks decoupling `MapEditorScreen` from `worldscreen::ZoomButtonPair`
     * (translated in a separate batch) and optional native overlay texture decoding.
     */
    struct RuntimeHooks {
        /** Mirrors `ZoomButtonPair(newHolder)`. Falls back to a built-in +/- zoom button Table. */
        std::function<std::shared_ptr<gdx::Actor>(EditorMapHolder& mapHolder)>
            createZoomButtonPair;

        /**
         * Mirrors `Texture(overlayFile)` for decoding an arbitrary external image file.
         * Falls back to `ImageGetter::getRuntimeHooks().loadExternalTexture` and header inspection.
         */
        std::function<std::shared_ptr<gdx::Texture>(const gdx::FileHandle& overlayFile)>
            loadOverlayTexture;
    };

    /** The map being edited, with mod list for that map. */
    logic::map::TileMap tileMap;

    /** Flag indicating the map has unsaved changes. */
    bool isDirty = false;

    /** The parameters to use for new maps, and the UI-shown mod list. */
    logic::map::MapParameters newMapParameters;

    /** Ruleset corresponding to [tileMap]'s mod list. */
    models::ruleset::Ruleset ruleset;

    /** Set only by loading a map from file and used only by the mods tab. */
    bool modsTabNeedsRefresh = false;

    /** Set by loading a map or changing ruleset and used only by the edit tabs. */
    bool editTabsNeedRefresh = false;

    /** Set on load, generate, or paint natural wonder - used to refresh wonders for the view tab. */
    bool naturalWondersNeedRefresh = false;

    /** Copy of same field in [tabs::MapEditorOptionsTab]. */
    tabs::MapEditorOptionsTab::TileMatchFuzziness tileMatchFuzziness =
        tabs::MapEditorOptionsTab::TileMatchFuzziness::CompleteMatch;

    // UI
    std::shared_ptr<EditorMapHolder> mapHolder;
    std::shared_ptr<MapEditorMainTabs> tabs;
    std::function<void(logic::map::tile::Tile&)> tileClickHandler;
    std::shared_ptr<components::widgets::UncivTextField> descriptionTextField;

    explicit MapEditorScreen(std::optional<logic::map::TileMap> map = std::nullopt);
    ~MapEditorScreen() override;

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    static void saveDefaultParameters(const logic::map::MapParameters& parameters);

    float getToolsWidth() const;

    void setWorldWrap(bool newValue);

    void enableKeyboardPanningListener(EditorMapHolder* holder = nullptr, bool enable = true);
    void enableKeyboardPanningListener(bool enable);

    components::input::DispatcherVetoer getShortcutDispatcherVetoer() override;

    void loadMap(logic::map::TileMap map,
                 std::optional<models::ruleset::Ruleset> newRuleset = std::nullopt,
                 int selectPage = 0);

    logic::map::TileMap getMapCloneForSave() const;

    void applyRuleset(const models::ruleset::Ruleset& newRuleset,
                      const std::string& newBaseRuleset,
                      const gdx::OrderedSet<std::string>& mods);

    void closeEditor();

    void askIfDirtyForLoad(std::function<void()> action);

    void hideSelection();
    void highlightTile(logic::map::tile::Tile& tile, const gdx::Color& color = gdx::Color::WHITE);
    void updateTile(logic::map::tile::Tile& tile);
    void updateAndHighlight(logic::map::tile::Tile& tile,
                            const gdx::Color& color = gdx::Color::WHITE);

    std::shared_ptr<basescreen::BaseScreen> recreate() override;
    void render(float delta) override;
    void dispose() override;

    void startBackgroundJob(const std::string& name,
                            bool isDaemon,
                            std::function<void(utils::CoroutineScope&)> block);
    void startBackgroundJob(const std::string& name,
                            std::function<void(utils::CoroutineScope&)> block);

    // Overlay image properties (with reactive setters matching Kotlin property setters)
    const std::optional<gdx::FileHandle>& getOverlayFile() const noexcept { return overlayFile_; }
    void setOverlayFile(std::optional<gdx::FileHandle> value);

    float getOverlayAlpha() const noexcept { return overlayAlpha_; }
    void setOverlayAlpha(float value);

    const std::shared_ptr<MapEditorToolsDrawer>& getToolsDrawer() const noexcept {
        return toolsDrawer_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct AutosaveState;

    static logic::map::MapParameters getDefaultParameters();

    void startMapAutosaveLoop();
    void runAutosaveTick();

    void setWorldWrapFixOddWidth(bool newValue);
    void recreateMapHolder(std::function<void()> actionWhileRemoved = {});
    std::shared_ptr<EditorMapHolder> newMapHolder();

    void removeUnitsWithMissingNations(const models::ruleset::Ruleset& forRuleset);

    void askIfDirty(const std::string& question,
                    const std::string& confirmText,
                    bool isConfirmPositive,
                    std::function<void()> action);

    void cancelJobs();

    // Overlay image helpers
    void clearOverlayImages();
    void overlayFileChanged(const std::optional<gdx::FileHandle>& value);
    void overlayAlphaChanged(float value);
    void addOverlayToMapHolder(gdx::Group& newHolderContent);

    std::shared_ptr<gdx::Actor> zoomController_;
    std::shared_ptr<MapEditorToolsDrawer> toolsDrawer_;
    std::vector<std::shared_ptr<components::tilegroups::TileGroup>> highlightedTileGroups_;
    std::shared_ptr<gdx::InputProcessor> screenReaderInputProcessor_;

    // Control of background jobs - cancelled on exit editor or screen resize
    mutable std::mutex jobsMutex_;
    std::deque<utils::Job> jobs_;
    std::shared_ptr<AutosaveState> autosaveState_;
    std::shared_ptr<std::atomic<bool>> aliveToken_;
    bool singleThreadedAutosaveActive_ = false;
    float autosaveElapsedSeconds_ = 0.0f;
    bool disposed_ = false;

    // Overlay image state
    std::shared_ptr<gdx::Image> imageOverlay_;
    std::optional<gdx::FileHandle> overlayFile_;
    float overlayAlpha_ = 0.33f;
};

} // namespace unciv::ui::screens::mapeditorscreen
