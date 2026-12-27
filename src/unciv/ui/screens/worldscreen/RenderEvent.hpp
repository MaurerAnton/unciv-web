#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Event.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::worldscreen {

/**
 * Renders an [models::ruleset::Event] for `AlertPopup` or a floating tutorial task on `WorldScreen`.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.RenderEvent` 1:1.
 */
class RenderEvent : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `RenderEvent` from the not-yet-translated `WorldScreen`
     * definition (`gameInfo`, `stage.width`, and `openCivilopedia`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const WorldScreen& worldScreen)>
            getWorldScreenGameInfo;

        /** Mirrors `worldScreen.stage.width`. */
        std::function<float(const WorldScreen& worldScreen)> getWorldScreenStageWidth;

        /** Mirrors `worldScreen.openCivilopedia(link)`. */
        std::function<void(WorldScreen& worldScreen, const std::string& link)>
            openWorldScreenCivilopedia;
    };

    WorldScreen& worldScreen;
    logic::map::mapunit::MapUnit* unit = nullptr;

    /**
     * Width the texts wrap to - an upper limit rather than a size:
     * `WrappableLabel::optimizePrefWidth` can bring a label below it, and a child that cannot
     * wrap at all makes the result wider.
     *
     * Fixed at construction because it is baked into child `WrappableLabel` preferred widths.
     * To change this width, build a new `RenderEvent`.
     */
    const float labelWidth;

    std::function<void(const models::ruleset::EventChoice&)> onChoice;

    bool isValid = false;

    /** Full constructor mirroring `RenderEvent(event, worldScreen, unit, labelWidth, onChoice)`. */
    RenderEvent(const models::ruleset::Event& event,
                WorldScreen& worldScreenRef,
                logic::map::mapunit::MapUnit* unitPtr,
                float labelWidthVal,
                std::function<void(const models::ruleset::EventChoice&)> onChoiceCb);

    /** Convenience overload defaulting `labelWidth` to `worldScreen.stage.width * 0.5f`. */
    RenderEvent(const models::ruleset::Event& event,
                WorldScreen& worldScreenRef,
                logic::map::mapunit::MapUnit* unitPtr,
                std::function<void(const models::ruleset::EventChoice&)> onChoiceCb);

    /** Convenience overload defaulting `unit` to `nullptr` and `labelWidth` to `worldScreen.stage.width * 0.5f`. */
    RenderEvent(const models::ruleset::Event& event,
                WorldScreen& worldScreenRef,
                std::function<void(const models::ruleset::EventChoice&)> onChoiceCb);

    /** Convenience overload defaulting `unit` to `nullptr` with an explicit `labelWidth`. */
    RenderEvent(const models::ruleset::Event& event,
                WorldScreen& worldScreenRef,
                float labelWidthVal,
                std::function<void(const models::ruleset::EventChoice&)> onChoiceCb);

    ~RenderEvent() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void addChoice(const models::ruleset::EventChoice& choice);
    void openCivilopedia(const std::string& link);

    static std::shared_ptr<logic::GameInfo> resolveGameInfo(const WorldScreen& ws);
    static float resolveDefaultLabelWidth(const WorldScreen& ws);
    static void dispatchOpenCivilopedia(WorldScreen& ws, const std::string& link);
};

} // namespace unciv::ui::screens::worldscreen
