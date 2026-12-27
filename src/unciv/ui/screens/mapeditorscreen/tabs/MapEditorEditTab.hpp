#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerationRandomness.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Implements the Map Editor Edit tab: brush display, brush size slider (radius 1..5 or floodfill),
 * sub-tab pager for Terrains, Features, Wonders, Resources, Improvements, Rivers, and Starting
 * Locations, plus tile painting, floodfill BFS, normalization/revert, and river from/to spawning.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorEditTab` 1:1.
 */
class MapEditorEditTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    enum class BrushHandlerType {
        None,
        Direct,
        Tile,
        Road,
        River,
        RiverFromTo
    };

    /**
     * Runtime callbacks decoupling `MapEditorEditTab` from not-yet-translated
     * `MapEditorScreen`, `EditorMapHolder`, `ToastPopup`, and `FormattedLine::render`.
     */
    struct RuntimeHooks {
        /** Mirrors `&editorScreen.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const MapEditorScreen&)> getRuleset;

        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `&editorScreen.newMapParameters`. */
        std::function<const logic::map::MapParameters*(const MapEditorScreen&)> getNewMapParameters;

        /** Mirrors `&editorScreen.stage`. */
        std::function<gdx::Stage*(MapEditorScreen&)> getStage;

        /** Mirrors `editorScreen.getToolsWidth()`. */
        std::function<float(const MapEditorScreen&)> getToolsWidth;

        /** Mirrors `editorScreen.openCivilopedia(link)`. */
        std::function<void(MapEditorScreen&, const std::string& link)> openCivilopedia;

        /** Mirrors `editorScreen.editTabsNeedRefresh`. */
        std::function<bool(const MapEditorScreen&)> getEditTabsNeedRefresh;

        /** Mirrors `editorScreen.editTabsNeedRefresh = value`. */
        std::function<void(MapEditorScreen&, bool value)> setEditTabsNeedRefresh;

        /** Mirrors `editorScreen.tileClickHandler = handler`. */
        std::function<void(MapEditorScreen&, std::function<void(logic::map::tile::Tile&)>)>
            setTileClickHandler;

        /** Mirrors `editorScreen.tileMatchFuzziness`. */
        std::function<MapEditorOptionsTab::TileMatchFuzziness(const MapEditorScreen&)>
            getTileMatchFuzziness;

        /** Mirrors `editorScreen.mapHolder.isPanning || editorScreen.mapHolder.isZooming()`. */
        std::function<bool(const MapEditorScreen&)> isMapHolderPanningOrZooming;

        /** Mirrors `editorScreen.hideSelection()`. */
        std::function<void(MapEditorScreen&)> hideSelection;

        /** Mirrors `editorScreen.highlightTile(tile, color)`. */
        std::function<void(MapEditorScreen&, logic::map::tile::Tile&, const gdx::Color&)>
            highlightTile;

        /** Mirrors `editorScreen.updateTile(tile)`. */
        std::function<void(MapEditorScreen&, logic::map::tile::Tile&)> updateTile;

        /** Mirrors `editorScreen.updateAndHighlight(tile, color)`. */
        std::function<void(MapEditorScreen&, logic::map::tile::Tile&, const gdx::Color&)>
            updateAndHighlight;

        /** Mirrors `editorScreen.isDirty = value`. */
        std::function<void(MapEditorScreen&, bool value)> setIsDirty;

        /** Mirrors `editorScreen.naturalWondersNeedRefresh = value`. */
        std::function<void(MapEditorScreen&, bool value)> setNaturalWondersNeedRefresh;

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;

        /** Optional override for `FormattedLine.render(labelWidth)`. */
        std::function<std::shared_ptr<gdx::Actor>(
            const objectdescriptions::FormattedLineData& line, float labelWidth)>
            renderFormattedLine;
    };

    /** Randomness generator used by auto-river and strategic resource brushes. */
    logic::map::mapgenerator::MapGenerationRandomness randomness;

    MapEditorEditTab(MapEditorScreen* editorScreen, float headerHeight);
    ~MapEditorEditTab() override = default;

    /** Brush size: 1..5 means hexagon of radius x, -1 means floodfill. */
    int getBrushSize() const noexcept { return brushSize_; }
    void setBrushSize(int value);

    BrushHandlerType getBrushHandlerType() const noexcept { return brushHandlerType_; }

    /** "Normal" setBrush overload, using named RulesetObject icon. */
    void setBrush(const std::string& name,
                  const std::string& icon,
                  BrushHandlerType handlerType,
                  const std::string& pediaLink,
                  bool isRemove,
                  std::function<void(logic::map::tile::Tile&)> applyAction);

    /** Convenience overload defaulting handlerType=Tile, pediaLink=icon, isRemove=false. */
    void setBrush(const std::string& name,
                  const std::string& icon,
                  std::function<void(logic::map::tile::Tile&)> applyAction);

    /** Convenience overload defaulting pediaLink=icon, isRemove=false. */
    void setBrush(const std::string& name,
                  const std::string& icon,
                  BrushHandlerType handlerType,
                  std::function<void(logic::map::tile::Tile&)> applyAction);

    /** Convenience overload defaulting isRemove=false. */
    void setBrush(const std::string& name,
                  const std::string& icon,
                  BrushHandlerType handlerType,
                  const std::string& pediaLink,
                  std::function<void(logic::map::tile::Tile&)> applyAction);

    /** Helper overload for brushes using icons not existing as RulesetObject. */
    void setBrush(BrushHandlerType handlerType,
                  const std::string& name,
                  std::shared_ptr<gdx::Actor> icon,
                  const std::string& pediaLink,
                  std::function<void(logic::map::tile::Tile&)> applyAction);

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    /** Applies the active brush across the brush radius or floodfill region centered on [tile]. */
    void paintTilesWithBrush(logic::map::tile::Tile& tile);

    const std::shared_ptr<components::widgets::TabbedPager>& getSubTabs() const noexcept {
        return subTabs_;
    }
    const std::shared_ptr<components::widgets::UncivSlider>& getBrushSlider() const noexcept {
        return brushSlider_;
    }
    const std::shared_ptr<gdx::Label>& getBrushLabel() const noexcept { return brushLabel_; }

    static std::string getBrushTip(float value, bool abbreviate = false);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    enum class AllEditSubTabs {
        Terrain = 0,
        TerrainFeatures = 1,
        NaturalWonders = 2,
        Resources = 3,
        Improvements = 4,
        Rivers = 5,
        StartingLocations = 6
        // Units is prepared in MapEditorEditUnitsTab and intentionally omitted here, matching upstream.
    };

    static constexpr std::size_t ALL_EDIT_SUB_TABS_COUNT = 7;

    struct EditSubTabInfo {
        AllEditSubTabs id;
        const char* caption;
        char key;
        const char* icon;
    };

    static const std::array<EditSubTabInfo, ALL_EDIT_SUB_TABS_COUNT>& allEditSubTabInfos();
    std::shared_ptr<gdx::Table> instantiateSubTab(AllEditSubTabs tab,
                                                  const models::ruleset::Ruleset& activeRuleset);

    bool selectPage(int index);
    void linkCivilopedia(gdx::Actor& brushActor, const std::string& link);

    void tileClickHandler(logic::map::tile::Tile& tile);
    void selectRiverFromOrTo(logic::map::tile::Tile& tile);
    void paintRiverFromTo();

    /** Used for starting locations - no temp tile as brushAction needs to access tile.tileMap. */
    void directPaintTile(logic::map::tile::Tile& tile);

    /** Apply brush to a single tile with normalization and similarity revert check. */
    bool paintTile(logic::map::tile::Tile& tile);

    bool isSimilarEnough(const logic::map::tile::Tile& lhs,
                         const logic::map::tile::Tile& rhs) const;

    static void applyFrom(logic::map::tile::Tile& target, const logic::map::tile::Tile& other);

    std::shared_ptr<gdx::Actor> renderBrushLine(
        const objectdescriptions::FormattedLineData& line) const;

    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;

    MapEditorScreen* editorScreen_ = nullptr;

    std::shared_ptr<components::widgets::TabbedPager> subTabs_;
    std::shared_ptr<gdx::Table> brushTable_;
    std::shared_ptr<components::widgets::UncivSlider> brushSlider_;
    std::shared_ptr<gdx::Label> brushLabel_;
    gdx::Cell* brushCell_ = nullptr;

    const models::ruleset::Ruleset* ruleset_ = nullptr;
    models::ruleset::Ruleset fallbackRuleset_;

    BrushHandlerType brushHandlerType_ = BrushHandlerType::None;

    /** Applies the current brush to one tile without validation or transient updates. */
    std::function<void(logic::map::tile::Tile&)> brushAction_;

    int brushSize_ = 1;

    /** Copy of same field in MapEditorOptionsTab. */
    MapEditorOptionsTab::TileMatchFuzziness tileMatchFuzziness_ =
        MapEditorOptionsTab::TileMatchFuzziness::CompleteMatch;

    /** Tile to run a river from (both ends are set with the same tool, so we keep memory). */
    logic::map::tile::Tile* riverStartTile_ = nullptr;
    /** Tile to run a river to. */
    logic::map::tile::Tile* riverEndTile_ = nullptr;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
