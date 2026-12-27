#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/SortableGrid.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/overviewscreen/CityOverviewTabColumn.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <memory>
#include <string>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::overviewscreen {

/**
 * Provides the Cities tab for Empire Overview.
 *
 * Uses `SortableGrid`, so all actual content implementation is in `CityOverviewTabColumn`.
 * Mirrors `com.unciv.ui.screens.overviewscreen.CityOverviewTab` 1:1.
 */
class CityOverviewTab : public EmpireOverviewTab {
public:
    using CityGrid = components::widgets::SortableGrid<
        logic::city::City*,
        EmpireOverviewScreen*,
        CityOverviewColumnProviderPtr>;

    /**
     * Persisted sort column and direction for the Cities tab.
     *
     * Mirrors `CityOverviewTab.CityTabPersistableData` 1:1.
     */
    class CityTabPersistableData : public EmpireOverviewTabPersistableData,
                                   public CityGrid::ISortState {
    public:
        CityOverviewColumnProviderPtr sortedBy;
        CityGrid::SortDirection direction = CityGrid::SortDirection::None;

        CityTabPersistableData();
        ~CityTabPersistableData() override = default;

        CityOverviewColumnProviderPtr getSortedBy() const override;
        void setSortedBy(CityOverviewColumnProviderPtr column) override;
        CityGrid::SortDirection getDirection() const override;
        void setDirection(CityGrid::SortDirection dir) override;

        bool isEmpty() const override;

        nlohmann::json toJson() const override;
        void readFromJson(const nlohmann::json& j) override;
        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
        bool equals(const models::metadata::OverviewTabPersistableData& other) const override;

        /** Reconciles a serialized dynamic column ID (if any) against live tab [columns]. */
        void resolvePendingColumn(const std::vector<CityOverviewColumnProviderPtr>& columns);

        static std::shared_ptr<CityTabPersistableData> fromJson(const nlohmann::json& j);

    private:
        std::string pendingSortedById_;
    };

    std::shared_ptr<CityTabPersistableData> cityPersistableData;

    CityOverviewTab(view::CivView viewingPlayerArg,
                    EmpireOverviewScreen& overviewScreenRef,
                    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData = nullptr);
    ~CityOverviewTab() override = default;

    std::shared_ptr<gdx::Actor> getFixedContent() override;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;

private:
    std::shared_ptr<CityGrid> grid_;
};

} // namespace unciv::ui::screens::overviewscreen
