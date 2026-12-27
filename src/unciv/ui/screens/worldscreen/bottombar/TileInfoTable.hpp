#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"
#include "unciv/ui/components/widgets/BasicTileInfo.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>

namespace unciv::ui::screens::worldscreen::bottombar {

/**
 * Draggable world-screen tile inspection pane anchored either above or to the left of the minimap.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.bottombar.TileInfoTable` 1:1.
 */
class TileInfoTable : public components::widgets::BasicTileInfo {
public:
    /**
     * Runtime callbacks decoupling `TileInfoTable` from the not-yet-translated `WorldScreen`,
     * `WorldMapHolder`, and `WorldScreen::minimapWrapper`.
     */
    struct RuntimeHooks {
        /** Upcasts `WorldScreen` to `BaseScreen*` for `BasicTileInfo`'s `parentScreen`. */
        std::function<basescreen::BaseScreen*(WorldScreen& worldScreen)> asBaseScreen;

        /** Mirrors `worldScreen.selectedGameView.civView`. */
        std::function<view::CivView*(WorldScreen& worldScreen)> getSelectedCivView;

        /** Mirrors `worldScreen.game` (falls back to `UncivGame::currentOrNull()`). */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.mapHolder.tileGroups[tileView]`. */
        std::function<components::tilegroups::WorldTileGroup*(
            WorldScreen& worldScreen, const view::TileView& tileView)>
            getTileGroup;

        /** Mirrors `&worldScreen.minimapWrapper`. */
        std::function<gdx::Actor*(const WorldScreen& worldScreen)> getMinimapWrapper;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)> setShouldUpdate;
    };

    // For pick-up by UiElementDocsWriter
    // skinStrings.getUiBackground("WorldScreen/TileInfoTable")
    // skinStrings.getUiBackground("WorldScreen/TileInfoTableBorder")

    explicit TileInfoTable(WorldScreen& worldScreen, view::CivView* civView = nullptr);
    ~TileInfoTable() override = default;

    // Preserve gdx::Actor::setPosition overloads alongside the 0-arg positioning helper.
    using gdx::Actor::setPosition;

    /** Delegates to `worldScreen.game.settings.tileInfoPosition`. */
    models::metadata::GameSettings::WidgetPosition getTileInfoPosition() const;
    void setTileInfoPosition(models::metadata::GameSettings::WidgetPosition newPosition);

    /** Delegates to `worldScreen.game.settings.showMinimap`. */
    bool getShowMinimap() const;

    bool shouldBeVisible(const view::TileView& tileView) const override;
    void addAdditionalContent(gdx::Table& targetTable, const view::TileView& tileView) override;

    /** Positions this table relative to stage edges and `worldScreen.minimapWrapper`. */
    void setPosition();

    /** Returns the bottom Y-coordinate covered by this table or the minimap for notifications layout. */
    float getCoveredNotificationsBottom() const;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class MoveDragListener : public gdx::InputListener {
    public:
        explicit MoveDragListener(TileInfoTable& table);
        ~MoveDragListener() override = default;

        bool isDragging() const noexcept { return dragging_; }

        bool touchDown(gdx::InputEvent& event,
                       float x,
                       float y,
                       int pointer,
                       int button) override;
        void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override;
        void touchUp(gdx::InputEvent& event,
                     float x,
                     float y,
                     int pointer,
                     int button) override;

    private:
        static constexpr float kTapSquareSize = 14.0f;

        TileInfoTable& table_;
        int pressedPointer_ = -1;
        int button_ = gdx::Input::Buttons::LEFT;
        float touchDownX_ = -1.0f;
        float touchDownY_ = -1.0f;
        bool dragging_ = false;
        bool dragged_ = false;
    };

    static basescreen::BaseScreen* resolveBaseScreen(WorldScreen& worldScreen);
    static view::CivView* resolveDefaultCivView(WorldScreen& worldScreen, view::CivView* explicitCivView);

    models::metadata::GameSettings& getSettings() const;
    components::tilegroups::WorldTileGroup* getTileGroup(const view::TileView& tileView) const;
    gdx::Actor* getMinimapWrapper() const;
    void setWorldScreenShouldUpdate(bool shouldUpdate);

    WorldScreen& worldScreen_;
};

} // namespace unciv::ui::screens::worldscreen::bottombar
