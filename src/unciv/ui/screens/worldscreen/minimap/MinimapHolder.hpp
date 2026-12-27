#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/worldscreen/minimap/MapOverlayToggleButton.hpp"
#include "unciv/ui/screens/worldscreen/minimap/Minimap.hpp"

#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {
class WorldMapHolder;
} // namespace unciv::ui::screens::worldscreen::worldmap

namespace unciv::ui::screens::worldscreen::minimap {

/**
 * Container table holding the `Minimap`, its framed background, corner resize handle,
 * maximize/reduce toggle button, drag-to-resize listener, and map overlay toggle buttons.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.minimap.MinimapHolder` 1:1.
 */
class MinimapHolder : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `MinimapHolder` from the not-yet-translated
     * `WorldMapHolder` and `WorldScreen`.
     */
    struct RuntimeHooks {
        /** Mirrors `mapHolder.worldScreen`. */
        std::function<WorldScreen*(worldmap::WorldMapHolder& mapHolder)> getWorldScreen;

        /** Mirrors `worldScreen.selectedGameView.spectatorMode`. */
        std::function<bool(const WorldScreen& worldScreen)> isSpectatorMode;

        /** Mirrors `worldScreen.game` (falls back to `UncivGame::currentOrNull()`). */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `mapHolder.onViewportChanged()`. */
        std::function<void(worldmap::WorldMapHolder& mapHolder)> onViewportChanged;
    };

    /**
     * Drag listener allowing the user to drag-resize the minimap interactively.
     * Mirrors `MinimapHolder.ResizeDragListener : DragListener()`.
     */
    class ResizeDragListener : public gdx::InputListener {
    public:
        logic::civilization::Civilization* civInfo = nullptr;

        ResizeDragListener(MinimapHolder& holder, logic::civilization::Civilization* civInfo);
        ~ResizeDragListener() override = default;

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

        MinimapHolder& holder_;
        int pressedPointer_ = -1;
        int button_ = gdx::Input::Buttons::LEFT;
        float touchDownX_ = -1.0f;
        float touchDownY_ = -1.0f;
        bool dragging_ = false;
        bool dragged_ = false;
    };

    worldmap::WorldMapHolder& mapHolder;
    std::shared_ptr<Minimap> minimap;

    /** Button, next to the minimap, to toggle the unit movement map overlay. */
    std::shared_ptr<MapOverlayToggleButton> movementsImageButton;
    /** Button, next to the minimap, to toggle the tile yield map overlay. */
    std::shared_ptr<MapOverlayToggleButton> yieldImageButton;
    /** Button, next to the minimap, to toggle the worked tiles map overlay. */
    std::shared_ptr<MapOverlayToggleButton> populationImageButton;
    /** Button, next to the minimap, to toggle the resource icons map overlay. */
    std::shared_ptr<MapOverlayToggleButton> resourceImageButton;
    /** Button, next to the minimap, to toggle the pixel improvements map overlay. */
    std::shared_ptr<MapOverlayToggleButton> improvementsImageButton;

    std::vector<std::shared_ptr<MapOverlayToggleButton>> buttons;

    explicit MinimapHolder(worldmap::WorldMapHolder& mapHolder);
    ~MinimapHolder() override;

    void update(logic::civilization::Civilization& civInfo);

    // For debugging purposes
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    gdx::Actor* hit(float x, float y, bool touchable) override;
    void act(float delta) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void rebuildIfStale(logic::civilization::Civilization& civInfo);
    void rebuild(logic::civilization::Civilization* civInfo);
    void rebuildAndUpdateMap(logic::civilization::Civilization* civInfo);
    std::shared_ptr<gdx::Actor> getMaximizeToggleButton(logic::civilization::Civilization* civInfo,
                                                        int alignment);
    std::shared_ptr<gdx::Image> getCornerHandleIcon() const;
    bool shouldShowMapButtons() const;
    std::shared_ptr<gdx::Table> getWrappedMinimap() const;

    /**
     * @return Layout table for the little green map overlay toggle buttons, shown to the left of
     *         the minimap.
     */
    std::shared_ptr<gdx::Group> getToggleIcons(float minimapHeight) const;

    bool isSpectatorMode() const;
    models::metadata::GameSettings& getSettings() const;
    void notifyViewportChanged();

    WorldScreen* worldScreen_ = nullptr;
    int minimapSize_ = std::numeric_limits<int>::min();
    bool maximized_ = false;
    bool lastCutoutSetting_ = false;
    std::shared_ptr<bool> aliveToken_;
};

} // namespace unciv::ui::screens::worldscreen::minimap
