#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"

#include <functional>
#include <memory>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {
class MapEditorViewTab;
class MapEditorGenerateTab;
class MapEditorEditTab;
class MapEditorLoadTab;
class MapEditorSaveTab;
class MapEditorModsTab;
class MapEditorOptionsTab;
} // namespace unciv::ui::screens::mapeditorscreen::tabs

namespace unciv::ui::screens::mapeditorscreen {

class MapEditorScreen;

/**
 * Top-level 7-tab pager hosting the Map Editor's View, Generate, Edit, Load, Save,
 * Mods, and Options tabs with Ctrl-key shortcuts.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorMainTabs : TabbedPager` 1:1.
 * Individual tab widgets live in `ui::screens::mapeditorscreen::tabs` (translated in a
 * separate batch) and are instantiated and operated on through `RuntimeHooks` (with
 * empty Scene2D `gdx::Table` fallbacks when hooks are not yet registered).
 */
class MapEditorMainTabs : public components::widgets::TabbedPager {
public:
    /** Pair returning both the typed tab handle (if registered) and its Scene2D actor. */
    template <typename TabT>
    struct CreatedTab {
        std::shared_ptr<TabT> tab;
        std::shared_ptr<gdx::Actor> actor;
    };

    /**
     * Runtime callbacks bridging `MapEditorMainTabs` (and callers `MapEditorScreen` /
     * `EditorMapHolder`) to the 7 tab classes in `ui::screens::mapeditorscreen::tabs`.
     */
    struct RuntimeHooks {
        std::function<CreatedTab<tabs::MapEditorViewTab>(MapEditorScreen& editorScreen)>
            createViewTab;
        std::function<CreatedTab<tabs::MapEditorGenerateTab>(MapEditorScreen& editorScreen,
                                                             float headerHeight)>
            createGenerateTab;
        std::function<CreatedTab<tabs::MapEditorEditTab>(MapEditorScreen& editorScreen,
                                                         float headerHeight)>
            createEditTab;
        std::function<CreatedTab<tabs::MapEditorLoadTab>(MapEditorScreen& editorScreen,
                                                         float headerHeight)>
            createLoadTab;
        std::function<CreatedTab<tabs::MapEditorSaveTab>(MapEditorScreen& editorScreen,
                                                         float headerHeight)>
            createSaveTab;
        std::function<CreatedTab<tabs::MapEditorModsTab>(MapEditorScreen& editorScreen)>
            createModsTab;
        std::function<CreatedTab<tabs::MapEditorOptionsTab>(MapEditorScreen& editorScreen)>
            createOptionsTab;

        /** Mirrors `load.noMapsAvailable()`. */
        std::function<bool(const tabs::MapEditorLoadTab& loadTab)> loadTabNoMapsAvailable;

        /** Mirrors `generate.selectPage(index)`. */
        std::function<void(tabs::MapEditorGenerateTab& generateTab, int index)>
            generateTabSelectPage;

        /** Mirrors `edit.paintTilesWithBrush(centerTileInfo)`. */
        std::function<void(tabs::MapEditorEditTab& editTab, logic::map::tile::Tile& centerTile)>
            editTabPaintTilesWithBrush;

        /** Mirrors `options.update()`. */
        std::function<void(tabs::MapEditorOptionsTab& optionsTab)> optionsTabUpdate;
    };

    std::shared_ptr<tabs::MapEditorViewTab> view;
    std::shared_ptr<tabs::MapEditorGenerateTab> generate;
    std::shared_ptr<tabs::MapEditorEditTab> edit;
    std::shared_ptr<tabs::MapEditorLoadTab> load;
    std::shared_ptr<tabs::MapEditorSaveTab> save;
    std::shared_ptr<tabs::MapEditorModsTab> mods;
    std::shared_ptr<tabs::MapEditorOptionsTab> options;

    explicit MapEditorMainTabs(MapEditorScreen& editorScreen);
    ~MapEditorMainTabs() override = default;

    /** Selects sub-page [index] on the Generate tab (mirrors `generate.selectPage(index)`). */
    void selectGeneratePage(int index);

    /** Paints tiles around [centerTile] using the Edit tab's active brush. */
    void paintTilesWithBrush(logic::map::tile::Tile& centerTile);

    /** Refreshes the Options tab UI (mirrors `options.update()`). */
    void updateOptionsTab();

    /** Returns `true` if no local or mod maps are currently available for loading. */
    bool isLoadTabNoMapsAvailable() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool fallbackNoMapsAvailable();
};

} // namespace unciv::ui::screens::mapeditorscreen
