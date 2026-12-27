#pragma once

#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"

#include <functional>

namespace unciv::view {
class CityView;
class ForeignCivView;
} // namespace unciv::view

namespace unciv::ui::components::tilegroups {

/**
 * Interactive state of a tile inside the CityScreen.
 * Mirrors `com.unciv.ui.components.tilegroups.CityTileState` 1:1.
 */
enum class CityTileState {
    NONE,
    WORKABLE,
    PURCHASABLE,
    BLOCKADED
};

/**
 * Runtime hooks supplying `CityView` and `TileView` queries needed by `CityTileGroup`.
 */
struct CityTileGroupHooks {
    /** Mirrors `cityView.viewingCiv()`. */
    std::function<view::CivView*(const view::CityView&)> cityViewingCiv;

    /** Mirrors `tileView.owningCity()?.owningCiv() != cityView.owningCiv()`. */
    std::function<bool(const view::TileView&, const view::CityView&)>
        tileOwnedBySameCivAsCity;

    /** Mirrors `cityView.canBuyTile(tileView)`. */
    std::function<bool(const view::CityView&, const view::TileView&)> cityCanBuyTile;

    /** Mirrors `cityView.getGoldCostOfTile(tileView)`. */
    std::function<int(const view::CityView&, const view::TileView&)> cityGoldCostOfTile;

    /** Mirrors `cityView.owningCivView.hasStatToBuy(stat, price)`. */
    std::function<bool(const view::CityView&, models::stats::Stat, int)>
        cityOwningCivHasStatToBuy;

    /** Mirrors `cityView.isInRange(tileView)`. */
    std::function<bool(const view::CityView&, const view::TileView&)> cityIsInRange;

    /** Mirrors `tileView.isWorked()`. */
    std::function<bool(const view::TileView&)> tileIsWorked;

    /** Mirrors `tileView.getWorkingCity() == cityView`. */
    std::function<bool(const view::TileView&, const view::CityView&)>
        tileWorkingCityEquals;

    /** Mirrors `tileView.isCityCenter()`. */
    std::function<bool(const view::TileView&)> tileIsCityCenter;

    /** Mirrors `tileView.getTileStats(cityView.viewingCiv(), cityView)`. */
    std::function<models::stats::Stats(const view::TileView&,
                                       const view::CivView*,
                                       const view::CityView&)>
        tileGetStats;

    /** Mirrors `tileView.isBlockaded()`. */
    std::function<bool(const view::TileView&)> tileIsBlockaded;

    /** Mirrors `tileView.isLocked()`. */
    std::function<bool(const view::TileView&)> tileIsLocked;

    /** Mirrors `tileView.providesYield()`. */
    std::function<bool(const view::TileView&)> tileProvidesYield;
};

/**
 * TileGroup specialization displayed inside CityScreen showing workable, locked,
 * blockaded, and purchasable tiles with night-mode and spying adjustments.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.CityTileGroup : TileGroup` 1:1.
 */
class CityTileGroup : public TileGroup {
public:
    view::CityView* cityView = nullptr;
    CityTileState tileState = CityTileState::NONE;

    CityTileGroup(view::CityView* cityView,
                  view::TileView* tileView,
                  std::shared_ptr<TileSetStrings> tileSetStrings,
                  bool nightMode,
                  bool isSpying = false);

    CityTileGroup(view::CityView* cityView,
                  view::TileView* tileView,
                  TileSetStrings& tileSetStrings,
                  bool nightMode,
                  bool isSpying = false);

    ~CityTileGroup() override = default;

    static void setCityHooks(CityTileGroupHooks hooks);
    static CityTileGroupHooks getCityHooks();
    static void resetCityHooks();

    void update(view::CivView* viewingCiv = nullptr) override;

private:
    bool nightMode_ = false;
    bool isSpying_ = false;
};

} // namespace unciv::ui::components::tilegroups
