#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/screens/victoryscreen/ReplayMap.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::victoryscreen {

/**
 * Replay tab rendering a historical turn-by-turn minimap replay with year label,
 * turn slider, and animated play/pause controls.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenReplay` 1:1.
 */
class VictoryScreenReplay : public gdx::Table,
                            public components::widgets::TabbedPager::IPageExtensions {
public:
    explicit VictoryScreenReplay(worldscreen::WorldScreen& worldScreen);
    VictoryScreenReplay(worldscreen::WorldScreen& worldScreen,
                        const VictoryScreenContext& ctx);
    ~VictoryScreenReplay() override = default;

    void act(float delta) override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;

    bool isTimerActive() const noexcept { return timerActive_; }

private:
    void togglePause();
    void restartTimer();
    void resetTimer();
    void tickTimer();
    void sliderChanged(float value);
    void updateReplayTable(int turn);

    std::shared_ptr<logic::GameInfo> gameInfo_;
    int finalTurn_ = 0;

    std::shared_ptr<gdx::Table> header_;
    std::shared_ptr<gdx::Label> yearLabel_;
    std::shared_ptr<components::widgets::UncivSlider> slider_;
    std::shared_ptr<ReplayMap> replayMap_;
    std::shared_ptr<gdx::Image> playImage_;
    std::shared_ptr<gdx::Image> pauseImage_;
    std::shared_ptr<gdx::Container> playPauseButton_;

    // Frame-driven timer mirroring LibGDX `Timer.schedule(task, 0.0f, 0.1f, repeat)`.
    bool timerActive_ = false;
    bool firstTickPending_ = false;
    int nextTurn_ = 0;
    float timerAccumulator_ = 0.0f;
};

} // namespace unciv::ui::screens::victoryscreen
