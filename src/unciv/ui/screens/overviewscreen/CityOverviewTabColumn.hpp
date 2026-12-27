#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/components/ISortableGridContentProvider.hpp"
#include "unciv/ui/components/widgets/SortableGrid.hpp"
#include "unciv/view/CivView.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Grid column provider base for `CityOverviewTab` that binds `ISortableGridContentProvider`
 * to `SortableGridColumnTraits` and provides a stable column identifier for JSON persistence.
 */
class CityOverviewColumnProvider
    : public components::ISortableGridContentProvider<logic::city::City*, EmpireOverviewScreen*> {
public:
    using BaseProvider =
        components::ISortableGridContentProvider<logic::city::City*, EmpireOverviewScreen*>;
    using GridSortDirection = components::widgets::SortDirection;

    ~CityOverviewColumnProvider() override = default;

    /** Stable serialization identifier (enum name or `"CityWideResourceColumn:<name>"`). */
    virtual std::string columnId() const = 0;

    // PascalCase getter adapters required by `SortableGridColumnTraits`.
    int getAlign() const { return align(); }
    bool getFillX() const { return fillX(); }
    bool getExpandX() const { return expandX(); }
    bool getEqualizeHeight() const { return equalizeHeight(); }
    GridSortDirection getDefaultSort() const { return toGridSortDirection(defaultSort()); }
    std::string getHeaderTip() const { return headerTip(); }
    bool getHeaderTipHideIcons() const { return headerTipHideIcons(); }

    static GridSortDirection toGridSortDirection(components::SortableGridSortDirection dir) noexcept {
        switch (dir) {
            case components::SortableGridSortDirection::None:
                return GridSortDirection::None;
            case components::SortableGridSortDirection::Ascending:
                return GridSortDirection::Ascending;
            case components::SortableGridSortDirection::Descending:
                return GridSortDirection::Descending;
        }
        return GridSortDirection::None;
    }

    static std::string sortDirectionName(GridSortDirection dir);
    static GridSortDirection sortDirectionFromName(std::string_view name);
};

using CityOverviewColumnProviderPtr = std::shared_ptr<CityOverviewColumnProvider>;

/**
 * Defines all behaviour of the `CityOverviewTab` columns through overridable parts.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.CityOverviewTabColumn` 1:1.
 */
class CityOverviewTabColumn : public CityOverviewColumnProvider {
public:
    /**
     * Runtime callbacks decoupling `CityOverviewTabColumn` from the not-yet-translated
     * `CityScreen` and `WorldScreen::selectedGameView`.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `actionContext.game.pushScreen { CityScreen(GUI.getWorldScreen().selectedGameView.getCityView(item)) }`.
         */
        std::function<void(EmpireOverviewScreen& overviewScreen, logic::city::City& city)>
            openCityScreen;
    };

    enum class Kind {
        CityColumn,
        Status,
        ConstructionIcon,
        Construction,
        Population,
        Food,
        Gold,
        Science,
        Production,
        Culture,
        Happiness,
        Faith,
        WLTK,
        Garrison,
        CityDefense,
        Religion
    };

    static constexpr std::size_t KIND_COUNT = 16;

    /**
     * City-Wide Resource Column, representing an individual city-wide resource.
     *
     * Mirrors `CityOverviewTabColumn.CityWideResourceColumn` 1:1.
     */
    class CityWideResourceColumn : public CityOverviewColumnProvider {
    public:
        models::ruleset::tile::TileResource resource;

        explicit CityWideResourceColumn(models::ruleset::tile::TileResource resourceVal);
        ~CityWideResourceColumn() override = default;

        std::string columnId() const override;
        std::string headerTip() const override;
        int align() const override;
        bool fillX() const override;
        bool expandX() const override;
        bool equalizeHeight() const override;
        SortDirection defaultSort() const override;
        std::shared_ptr<gdx::Actor> getHeaderActor(float iconSize) const override;
        int getEntryValue(logic::city::City* const& item) const override;

        /**
         * Retrieve all available city-wide resource columns for [viewingPlayer].
         */
        static std::vector<CityOverviewColumnProviderPtr> getColumns(
            const logic::civilization::Civilization& viewingPlayer);
    };

    ~CityOverviewTabColumn() override = default;

    Kind kind() const noexcept { return kind_; }
    const std::string& name() const;

    std::string columnId() const override;
    std::string headerTip() const override;
    int align() const override;
    bool fillX() const override;
    bool expandX() const override;
    bool equalizeHeight() const override;
    SortDirection defaultSort() const override;
    bool isVisible(const view::CivView& viewingPlayer) const override;
    Comparator getComparator() const override;
    std::shared_ptr<gdx::Actor> getHeaderActor(float iconSize) const override;
    int getEntryValue(logic::city::City* const& item) const override;
    std::shared_ptr<gdx::Actor> getEntryActor(
        logic::city::City* const& item,
        float iconSize,
        EmpireOverviewScreen* const& actionContext) const override;
    std::shared_ptr<gdx::Actor> getTotalsActor(
        const std::vector<logic::city::City*>& items) const override;

    static const std::array<Kind, KIND_COUNT>& kinds();
    static const std::string& kindName(Kind kind);
    static std::optional<Kind> kindFromName(std::string_view name);

    /** Returns the canonical singleton column provider for [kind]. */
    static CityOverviewColumnProviderPtr provider(Kind kind);

    /**
     * Gets a list of all available city overview screen columns (fixed enum columns followed
     * by dynamic `CityWideResourceColumn` entries for [viewingPlayer]).
     */
    static std::vector<CityOverviewColumnProviderPtr> getColumns(
        const logic::civilization::Civilization& viewingPlayer);

    /** Finds a provider by `columnId()` inside [columns], or returns `nullptr` if absent. */
    static CityOverviewColumnProviderPtr findColumnById(
        const std::vector<CityOverviewColumnProviderPtr>& columns,
        std::string_view id);

    /** Text shown for a city's current construction, as on the city button. */
    static std::string getCityProductionText(const logic::city::City& item);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    explicit CityOverviewTabColumn(Kind kindVal);

    Kind kind_;
    std::optional<models::stats::Stat> stat_;
};

} // namespace unciv::ui::screens::overviewscreen
