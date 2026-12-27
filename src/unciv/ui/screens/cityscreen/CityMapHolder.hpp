#pragma once

#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

namespace unciv::ui::screens::cityscreen {

/**
 * Zoomable map viewport container used inside `CityScreen`.
 * Disables pointer enter/exit events and `TileGroupMap` acting/hit-testing while zooming or panning.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityMapHolder` 1:1.
 */
class CityMapHolder : public components::widgets::ZoomableScrollPane {
public:
    CityMapHolder();
    ~CityMapHolder() override = default;

    bool isPanning() const noexcept { return isPanning_; }

private:
    void setupZoomPanListeners();
    void setActHit();

    bool isPanning_ = false;
};

} // namespace unciv::ui::screens::cityscreen
