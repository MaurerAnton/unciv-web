#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

#include <memory>

namespace unciv::ui::screens::mapeditorscreen {

class EditorMapHolder;
class MapEditorMainTabs;

/**
 * Slide-out right-edge drawer holding `MapEditorMainTabs`, with a draggable/clickable
 * handle that smoothly animates between collapsed (`splitAmount = 0f`) and expanded
 * (`splitAmount = 1f`) states while temporarily suspending `EditorMapHolder` listeners.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorToolsDrawer : Table` 1:1.
 */
class MapEditorToolsDrawer : public gdx::Table {
public:
    static constexpr const char* arrowImage = "OtherIcons/BackArrow";
    static constexpr float animationDuration = 0.333f;
    static constexpr float clickEpsilon = 0.001f;

    /**
     * Constructs and attaches a `MapEditorToolsDrawer` to [initStage], mirroring
     * upstream's `MapEditorToolsDrawer(tabs, stage, mapHolder)` init block safely
     * without invoking `shared_from_this()` during construction.
     */
    static std::shared_ptr<MapEditorToolsDrawer> create(
        std::shared_ptr<MapEditorMainTabs> tabs,
        gdx::Stage& initStage,
        EditorMapHolder& mapHolder);

    MapEditorToolsDrawer(std::shared_ptr<MapEditorMainTabs> tabs,
                         gdx::Stage& initStage,
                         EditorMapHolder& mapHolder);
    ~MapEditorToolsDrawer() override = default;

    /** Attaches this drawer and its handle drag/click listener to [initStage]. */
    void attachToStage(gdx::Stage& initStage);

    /** Current expansion ratio in `[0.0f, 1.0f]` (`0` = collapsed, `1` = fully open). */
    float getSplitAmount() const noexcept { return splitAmount_; }
    void setSplitAmount(float value);

    /** Updates arrow icon visibility/rotation and drawer X position for the current `splitAmount`. */
    void reposition();

    float getHandleWidth() const noexcept { return handleWidth_; }
    const std::shared_ptr<gdx::Image>& getArrowIcon() const noexcept { return arrowIcon_; }

private:
    class SplitAmountAction : public components::widgets::ZoomableScrollPane::FloatAction {
    public:
        SplitAmountAction(MapEditorToolsDrawer& drawer, float endAmount);
        ~SplitAmountAction() override = default;

        bool act(float delta) override;

    private:
        MapEditorToolsDrawer& drawer_;
    };

    class DrawerDragListener : public gdx::InputListener {
    public:
        explicit DrawerDragListener(MapEditorToolsDrawer& drawer) : drawer_(drawer) {}
        ~DrawerDragListener() override = default;

        bool touchDown(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
        void touchUp(gdx::InputEvent& event, float x, float y, int pointer, int button) override;
        void touchDragged(gdx::InputEvent& event, float x, float y, int pointer) override;

    private:
        MapEditorToolsDrawer& drawer_;
        int draggingPointer_ = -1;
        float oldSplitAmount_ = -1.0f;
        float lastX_ = 0.0f;
        float handleX_ = 0.0f;
    };

    // Single-use helpers placed together for readability.
    // One is the exact inverse of the other except for clamping.
    float splitAmountToX() const;
    float xToSplitAmount(float x) const;

    EditorMapHolder* mapHolder_ = nullptr;
    float handleWidth_ = 10.0f;
    float arrowSize_ = 10.0f;
    float splitAmount_ = 1.0f;
    std::shared_ptr<gdx::Image> arrowIcon_;
    std::shared_ptr<gdx::EventListener> stageListener_;
    bool attachedToStage_ = false;
};

} // namespace unciv::ui::screens::mapeditorscreen
