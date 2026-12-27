#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {
class MapEditorScreen;
} // namespace unciv::ui::screens::mapeditorscreen

namespace unciv::ui::screens::mapeditorscreen::tabs {

/**
 * Implements the Map Editor View tab: map parameters expander, map statistics (area, water%,
 * impassable%, continents), map description field, Natural Wonders & Starting Locations
 * jump-to expanders, clicked-tile info readout (description, stats, starting locations,
 * continent highlighting, strategic/positive resource abundance slider), and exit button.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.tabs.MapEditorViewTab` 1:1.
 */
class MapEditorViewTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Runtime callbacks decoupling `MapEditorViewTab` from not-yet-translated
     * `MapEditorScreen`, `EditorMapHolder`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `&editorScreen.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const MapEditorScreen&)> getRuleset;

        /** Mirrors `&editorScreen.tileMap`. */
        std::function<logic::map::TileMap*(MapEditorScreen&)> getTileMap;

        /** Mirrors `editorScreen.getToolsWidth()`. */
        std::function<float(const MapEditorScreen&)> getToolsWidth;

        /** Mirrors `editorScreen.descriptionTextField`. */
        std::function<std::shared_ptr<components::widgets::UncivTextField>(MapEditorScreen&)>
            getDescriptionTextField;

        /** Mirrors `editorScreen.naturalWondersNeedRefresh`. */
        std::function<bool(const MapEditorScreen&)> getNaturalWondersNeedRefresh;

        /** Mirrors `editorScreen.naturalWondersNeedRefresh = value`. */
        std::function<void(MapEditorScreen&, bool value)> setNaturalWondersNeedRefresh;

        /** Mirrors `editorScreen.tileClickHandler = handler`. */
        std::function<void(MapEditorScreen&, std::function<void(logic::map::tile::Tile&)>)>
            setTileClickHandler;

        /** Mirrors `editorScreen.hideSelection()`. */
        std::function<void(MapEditorScreen&)> hideSelection;

        /** Mirrors `editorScreen.highlightTile(tile, color)`. */
        std::function<void(MapEditorScreen&, logic::map::tile::Tile&, const gdx::Color&)>
            highlightTile;

        /** Mirrors `editorScreen.updateTile(tile)`. */
        std::function<void(MapEditorScreen&, logic::map::tile::Tile&)> updateTile;

        /** Mirrors `editorScreen.isDirty = value`. */
        std::function<void(MapEditorScreen&, bool value)> setIsDirty;

        /** Mirrors `editorScreen.openCivilopedia(link)`. */
        std::function<void(MapEditorScreen&, const std::string& link)> openCivilopedia;

        /** Mirrors `editorScreen.closeEditor()`. */
        std::function<void(MapEditorScreen&)> closeEditor;

        /** Mirrors `editorScreen.mapHolder.setCenterPosition(pos, blink = blink)`. */
        std::function<void(MapEditorScreen&, const logic::map::HexCoord& position, bool blink)>
            setMapCenterPosition;

        /** Mirrors `ToastPopup(message, editorScreen, timeMs)`. */
        std::function<void(const std::string& message, MapEditorScreen& screen, std::int64_t timeMs)>
            showToast;
    };

    explicit MapEditorViewTab(MapEditorScreen* editorScreen);
    ~MapEditorViewTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    void tileClickHandler(logic::map::tile::Tile& tile);

    const models::Counter<std::string>& getNaturalWonders() const noexcept {
        return naturalWonders_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void createMockCiv(const models::ruleset::Ruleset& ruleset);
    void updateMockCiv(const models::ruleset::Ruleset& ruleset);

    void update();

    void scrollToWonder(const std::string& name);
    void scrollToStartOfNation(const std::string& name);
    void scrollToNextTileOf(const std::vector<logic::map::tile::Tile*>& tiles);

    std::string getTileStartingLocationSummary(const logic::map::TileMap& tileMap,
                                               const logic::map::tile::Tile& tile) const;
    std::vector<std::pair<std::string, int>> getStartingLocationSummary(
        const logic::map::TileMap& tileMap) const;

    const models::ruleset::Ruleset& resolveRuleset() const;
    logic::map::TileMap* resolveTileMap() const;
    void showToast(const std::string& message, std::int64_t timeMs = 2000) const;

    MapEditorScreen* editorScreen_ = nullptr;
    models::ruleset::Ruleset fallbackRuleset_;

    gdx::Cell* tileDataCell_ = nullptr;
    std::unique_ptr<logic::GameInfo> mockGameInfo_;
    std::shared_ptr<logic::civilization::Civilization> mockCiv_;
    const models::ruleset::Ruleset* lastMockRuleset_ = nullptr;

    models::Counter<std::string> naturalWonders_;
    /** Click-locating items with several instances: round robin, global index for simplicity. */
    int roundRobinIndex_ = 0;
    models::metadata::LocaleCollator collator_;
    float labelWidth_ = 360.0f;
};

} // namespace unciv::ui::screens::mapeditorscreen::tabs
