#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/ISortableGridContentProvider.hpp"
#include "unciv/ui/components/widgets/SortableGrid.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTabHelpers.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

class UnitOverviewTab;

/**
 * Column definitions for `UnitOverviewTab`'s `SortableGrid`.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.UnitOverviewTabColumn` 1:1 in exact order.
 */
enum class UnitOverviewTabColumn {
    Name,
    EditName,
    Action,
    Strength,
    RangedStrength,
    Movement,
    ClosestCity,
    Promotions,
    Upgrade,
    Health,
    XP
};

inline constexpr std::size_t UNIT_OVERVIEW_TAB_COLUMN_COUNT = 11;

/**
 * Concrete `ISortableGridContentProvider` implementation and companion helpers for
 * `UnitOverviewTabColumn`, mirroring the Kotlin enum class methods and
 * `companion object : UnitOverviewTabHelpers()`.
 */
class UnitOverviewTabColumnProvider
    : public components::ISortableGridContentProvider<view::MapUnitView, UnitOverviewTab*>,
      public UnitOverviewTabHelpers {
public:
    using BaseProvider =
        components::ISortableGridContentProvider<view::MapUnitView, UnitOverviewTab*>;
    using WidgetSortDirection = components::widgets::SortDirection;

    UnitOverviewTabColumnProvider(UnitOverviewTabColumn columnValue,
                                  std::string nameValue,
                                  std::optional<std::string> headerLabelValue = std::nullopt,
                                  std::string headerTipValue = "",
                                  bool isNumericValue = false);
    ~UnitOverviewTabColumnProvider() override = default;

    UnitOverviewTabColumn column() const noexcept { return column_; }
    const std::string& name() const noexcept { return name_; }

    // --- ISortableGridContentProvider overrides ---
    std::string headerTip() const override { return headerTip_; }
    bool headerTipHideIcons() const override { return false; }
    int align() const override { return gdx::Align::center; }
    bool fillX() const override { return column_ == UnitOverviewTabColumn::Name; }
    bool expandX() const override { return false; }
    bool equalizeHeight() const override { return false; }
    SortDirection defaultSort() const override;
    bool isVisible(const view::CivView& viewingPlayer) const override;

    std::optional<std::string> getEntryString(const view::MapUnitView& item) const;

    std::shared_ptr<gdx::Actor> getHeaderActor(float iconSize) const override;
    int getEntryValue(const view::MapUnitView& item) const override;
    std::shared_ptr<gdx::Actor> getEntryActor(
        const view::MapUnitView& item,
        float iconSize,
        UnitOverviewTab* const& actionContext) const override;
    Comparator getComparator() const override;
    std::shared_ptr<gdx::Actor> getTotalsActor(
        const std::vector<view::MapUnitView>& items) const override;

    // --- Convenience getters compatible with SortableGridColumnTraits ---
    int getAlign() const { return align(); }
    bool getFillX() const { return fillX(); }
    bool getExpandX() const { return expandX(); }
    bool getEqualizeHeight() const { return equalizeHeight(); }
    WidgetSortDirection getDefaultSort() const;
    std::string getHeaderTip() const { return headerTip(); }
    bool getHeaderTipHideIcons() const { return headerTipHideIcons(); }

    // --- Companion lookups ---
    static const std::array<UnitOverviewTabColumn, UNIT_OVERVIEW_TAB_COLUMN_COUNT>& entries();
    static std::vector<UnitOverviewTabColumn> entriesVector();
    static const UnitOverviewTabColumnProvider& forColumn(UnitOverviewTabColumn col);
    static const std::string& columnName(UnitOverviewTabColumn col);
    static std::optional<UnitOverviewTabColumn> safeValueOf(std::string_view name);

private:
    static std::optional<view::TileView> getClosestCityTile(const view::MapUnitView& item);

    UnitOverviewTabColumn column_;
    std::string name_;
    std::optional<std::string> headerLabel_;
    std::string headerTip_;
    bool isNumeric_ = false;
};

} // namespace unciv::ui::screens::overviewscreen

namespace unciv::ui::components::widgets {

/**
 * Specialization allowing `SortableGrid<view::MapUnitView, UnitOverviewTab*, UnitOverviewTabColumn>`
 * to use `UnitOverviewTabColumn` directly as its column type `CT`, mirroring Kotlin 1:1.
 */
template <>
struct SortableGridColumnTraits<
    screens::overviewscreen::UnitOverviewTabColumn,
    view::MapUnitView,
    screens::overviewscreen::UnitOverviewTab*> {
    using Column = screens::overviewscreen::UnitOverviewTabColumn;
    using Provider = screens::overviewscreen::UnitOverviewTabColumnProvider;

    static bool isVisible(Column col, const view::CivView* viewingPlayer) {
        return viewingPlayer == nullptr ? true : Provider::forColumn(col).isVisible(*viewingPlayer);
    }
    static int align(Column col) { return Provider::forColumn(col).getAlign(); }
    static bool fillX(Column col) { return Provider::forColumn(col).getFillX(); }
    static bool expandX(Column col) { return Provider::forColumn(col).getExpandX(); }
    static bool equalizeHeight(Column col) { return Provider::forColumn(col).getEqualizeHeight(); }
    static SortDirection defaultSort(Column col) {
        return Provider::forColumn(col).getDefaultSort();
    }
    static std::string headerTip(Column col) { return Provider::forColumn(col).getHeaderTip(); }
    static bool headerTipHideIcons(Column col) {
        return Provider::forColumn(col).getHeaderTipHideIcons();
    }
    static std::function<int(const view::MapUnitView&, const view::MapUnitView&)> getComparator(
        Column col) {
        return Provider::forColumn(col).getComparator();
    }
    static std::shared_ptr<gdx::Actor> getHeaderActor(Column col, float iconSize) {
        return Provider::forColumn(col).getHeaderActor(iconSize);
    }
    static std::shared_ptr<gdx::Actor> getEntryActor(
        Column col,
        const view::MapUnitView& item,
        float iconSize,
        screens::overviewscreen::UnitOverviewTab* actionContext) {
        return Provider::forColumn(col).getEntryActor(item, iconSize, actionContext);
    }
    static std::shared_ptr<gdx::Actor> getTotalsActor(
        Column col,
        const std::vector<view::MapUnitView>& items) {
        return Provider::forColumn(col).getTotalsActor(items);
    }
};

} // namespace unciv::ui::components::widgets
