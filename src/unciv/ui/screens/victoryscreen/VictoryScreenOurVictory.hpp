#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::victoryscreen {

/**
 * Our status tab showing the viewing civilization's own progress and milestone buttons
 * for every shown victory type.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenOurVictory` 1:1.
 */
class VictoryScreenOurVictory : public gdx::Table,
                                public components::widgets::TabbedPager::IPageExtensions {
public:
    explicit VictoryScreenOurVictory(worldscreen::WorldScreen& worldScreen);
    VictoryScreenOurVictory(worldscreen::WorldScreen& worldScreen,
                            const VictoryScreenContext& ctx);
    ~VictoryScreenOurVictory() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;

private:
    std::shared_ptr<gdx::Table> header_;
    float stageWidth_ = 1280.0f;

    static std::shared_ptr<gdx::Table> getColumn(
        const models::ruleset::Victory& victory,
        logic::civilization::Civilization& playerCiv);
};

} // namespace unciv::ui::screens::victoryscreen
