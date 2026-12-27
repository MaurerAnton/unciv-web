#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/OnClickListener.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/screens/victoryscreen/LineChart.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * Charts tab displaying historical statistics for major civilizations with civilization
 * selector buttons, metric dropdown, and interactive zoomable [LineChart].
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenCharts` 1:1.
 */
class VictoryScreenCharts : public gdx::Table,
                            public components::widgets::TabbedPager::IPageExtensions {
public:
    explicit VictoryScreenCharts(worldscreen::WorldScreen& worldScreen);
    VictoryScreenCharts(worldscreen::WorldScreen& worldScreen,
                        const VictoryScreenContext& ctx);
    ~VictoryScreenCharts() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

private:
    void update();
    void updateControls();
    void updateChart();
    std::vector<DataPoint<int>> getLineChartData(victoryscreen::RankingType rankingType) const;

    std::shared_ptr<logic::GameInfo> gameInfo_;
    victoryscreen::RankingType rankingType_ = victoryscreen::RankingType::Score;
    logic::civilization::Civilization* selectedCiv_ = nullptr;
    logic::civilization::Civilization* viewingCiv_ = nullptr;

    std::shared_ptr<components::widgets::TranslatedSelectBox> rankingTypeSelect_;
    std::shared_ptr<gdx::Table> civButtonsTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> civButtonsScroll_;
    std::shared_ptr<gdx::Table> controlsColumn_;
    std::shared_ptr<gdx::Image> markerIcon_;

    std::shared_ptr<LineChart> lineChart_;
    std::shared_ptr<components::input::OnClickListener> onChartClick_;

    /** If `std::nullopt`, no zoom; otherwise zoomed to this turn range. */
    std::optional<IntRange> zoomAtX_;
};

} // namespace unciv::ui::screens::victoryscreen
