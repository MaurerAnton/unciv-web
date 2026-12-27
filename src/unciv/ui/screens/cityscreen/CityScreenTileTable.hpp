#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/BasicTileInfo.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/TileView.hpp"

#include <optional>
#include <string>

namespace unciv::ui::screens::cityscreen {

class CityScreen;

/**
 * Tile details panel at the bottom-right of `CityScreen`, extending `BasicTileInfo` with
 * buy-tile button (plus ring-buy context menu), owner/worker city links, lock/unlock button,
 * and jump-to-city navigation.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityScreenTileTable` 1:1.
 */
class CityScreenTileTable : public components::widgets::BasicTileInfo {
public:
    view::CityView cityView;

    explicit CityScreenTileTable(CityScreen& cityScreenRef);
    CityScreenTileTable(CityScreen& cityScreenRef, view::CityView cityViewVal);
    ~CityScreenTileTable() override = default;

    view::CityView* getCityView() const override {
        return const_cast<view::CityView*>(&cityView);
    }

    void addAdditionalContent(gdx::Table& targetTable,
                              const view::TileView& tileView) override;

private:
    class TileBuyMenu;

    void addBuyTileButton(gdx::Table& targetTable, const view::TileView& tileView);
    void addLockOrUnlockButton(gdx::Table& targetTable,
                               const view::TileView& tileView,
                               const std::string& label,
                               bool (view::CityView::*action)(const view::TileView&));
    void addClickableCityReference(gdx::Table& targetTable,
                                   const std::optional<view::ForeignCityView>& otherCity,
                                   const std::string& ref);
    void jumpToCity(view::CityView otherCityView);

    CityScreen& cityScreen_;
};

} // namespace unciv::ui::screens::cityscreen
