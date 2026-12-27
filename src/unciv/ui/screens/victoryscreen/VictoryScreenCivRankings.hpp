#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::victoryscreen {

/**
 * Rankings tab showing every major civilization sorted by each enabled [RankingType].
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenCivRankings` 1:1.
 */
class VictoryScreenCivRankings : public gdx::Table,
                                 public components::widgets::TabbedPager::IPageExtensions {
public:
    explicit VictoryScreenCivRankings(worldscreen::WorldScreen& worldScreen);
    VictoryScreenCivRankings(worldscreen::WorldScreen& worldScreen,
                             const VictoryScreenContext& ctx);
    ~VictoryScreenCivRankings() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;

private:
    std::shared_ptr<gdx::Table> header_;
};

} // namespace unciv::ui::screens::victoryscreen
