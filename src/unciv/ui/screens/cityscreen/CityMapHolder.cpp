#include "unciv/ui/screens/cityscreen/CityMapHolder.hpp"

#include "unciv/ui/components/tilegroups/CityTileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"

namespace unciv::ui::screens::cityscreen {

CityMapHolder::CityMapHolder()
    : components::widgets::ZoomableScrollPane(20.0f, 20.0f) {
    setupZoomPanListeners();
}

void CityMapHolder::setupZoomPanListeners() {
    onPanStartListener = [this]() {
        isPanning_ = true;
        setActHit();
    };
    onPanStopListener = [this]() {
        isPanning_ = false;
        setActHit();
    };
    onZoomStartListener = [this]() { setActHit(); };
    onZoomStopListener = [this]() { setActHit(); };
}

void CityMapHolder::setActHit() {
    const bool isEnabled = !isZooming() && !isPanning_;
    if (auto* uncivStage = dynamic_cast<basescreen::UncivStage*>(getStage())) {
        uncivStage->performPointerEnterExitEvents = isEnabled;
    }

    const auto contentActor = getActor();
    if (!contentActor) {
        return;
    }

    if (auto* cityMap =
            dynamic_cast<components::tilegroups::TileGroupMap<
                components::tilegroups::CityTileGroup>*>(contentActor.get())) {
        cityMap->shouldAct = isEnabled;
        cityMap->shouldHit = isEnabled;
    } else if (auto* genericMap =
                   dynamic_cast<components::tilegroups::TileGroupMap<
                       components::tilegroups::TileGroup>*>(contentActor.get())) {
        genericMap->shouldAct = isEnabled;
        genericMap->shouldHit = isEnabled;
    }
}

} // namespace unciv::ui::screens::cityscreen
