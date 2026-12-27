#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/ui/components/widgets/SortableGrid.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTabColumn.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <memory>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Supplies the Unit sub-table for the Empire Overview, combining the `UnitSupplyTable`
 * header widget with a `SortableGrid` over the civilization's units.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.UnitOverviewTab` 1:1.
 */
class UnitOverviewTab : public gdx::Table,
                        public components::widgets::TabbedPager::IPageExtensions {
public:
    using GridType = components::widgets::SortableGrid<
        view::MapUnitView,
        UnitOverviewTab*,
        UnitOverviewTabColumn>;
    using SortDirection = components::widgets::SortDirection;

    /** Persistable sorting state (plus transient scroll position) mirroring `UnitTabPersistableData`. */
    class UnitTabPersistableData : public models::metadata::OverviewTabPersistableData,
                                   public GridType::ISortState {
    public:
        // Transient scroll position, intentionally omitted from JSON serialization
        std::optional<float> scrollY = std::nullopt;

        UnitOverviewTabColumn sortedBy = UnitOverviewTabColumn::Name;
        SortDirection direction = SortDirection::None;

        UnitTabPersistableData() = default;
        UnitTabPersistableData(UnitOverviewTabColumn sortColumn, SortDirection sortDirection)
            : sortedBy(sortColumn), direction(sortDirection) {}
        ~UnitTabPersistableData() override = default;

        // GridType::ISortState overrides
        UnitOverviewTabColumn getSortedBy() const override { return sortedBy; }
        void setSortedBy(UnitOverviewTabColumn column) override { sortedBy = column; }
        SortDirection getDirection() const override { return direction; }
        void setDirection(SortDirection dir) override { direction = dir; }

        // OverviewTabPersistableData overrides
        bool isEmpty() const override {
            return sortedBy == UnitOverviewTabColumn::Name &&
                   direction != SortDirection::Descending;
        }
        nlohmann::json toJson() const override;
        void readFromJson(const nlohmann::json& j) override;
        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
        bool equals(const models::metadata::OverviewTabPersistableData& other) const override;
    };

    view::CivView viewingPlayer;
    EmpireOverviewScreen* overviewScreen = nullptr;
    logic::GameInfo* gameInfo = nullptr;
    std::shared_ptr<UnitTabPersistableData> persistableData;

    UnitOverviewTab(
        view::CivView viewingPlayerView,
        EmpireOverviewScreen* screen,
        std::shared_ptr<models::metadata::OverviewTabPersistableData> persistedData = nullptr);
    ~UnitOverviewTab() override = default;

    std::shared_ptr<gdx::Actor> getFixedContent() override;
    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

    void update(bool unitsChanged = false);

    virtual std::optional<float> select(const std::string& selection);

    const std::shared_ptr<GridType>& getGrid() const noexcept { return grid_; }

private:
    class BlinkRepeatAction;

    void removeBlinkAction();
    float resolveStageWidth() const;

    std::shared_ptr<gdx::Table> fixedContent_;
    std::shared_ptr<BlinkRepeatAction> blinkAction_;
    std::weak_ptr<gdx::Actor> blinkActor_;
    std::shared_ptr<GridType> grid_;
};

} // namespace unciv::ui::screens::overviewscreen
