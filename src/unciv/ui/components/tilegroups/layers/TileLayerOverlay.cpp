#include "unciv/ui/components/tilegroups/layers/TileLayerOverlay.hpp"

#include "unciv/models/ruleset/tile/TileImprovement.hpp"

#include <optional>
#include <string>

namespace unciv::ui::components::tilegroups::layers {

TileLayerOverlay::TileLayerOverlay(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

std::shared_ptr<gdx::Image> TileLayerOverlay::getHighlight() const {
    const auto hooks = getRuntimeHooks();
    const std::string path =
        (strings != nullptr && hooks.getStringsHighlight) ? hooks.getStringsHighlight(*strings)
                                                          : std::string{};
    return setHexagonSize(detail::getImageOrFallback(path));
}

std::shared_ptr<gdx::Image> TileLayerOverlay::getCrosshair() const {
    const auto hooks = getRuntimeHooks();
    const std::string path =
        (strings != nullptr && hooks.getStringsCrosshair) ? hooks.getStringsCrosshair(*strings)
                                                          : std::string{};
    return setHexagonSize(detail::getImageOrFallback(path));
}

std::shared_ptr<gdx::Image> TileLayerOverlay::getGoodCityLocationIndicator() const {
    return setHexagonSize(detail::getImageOrFallback("OtherIcons/Cities"), 0.25f);
}

std::shared_ptr<gdx::Image> TileLayerOverlay::getFog() const {
    const auto hooks = getRuntimeHooks();
    const std::string path =
        (strings != nullptr && hooks.getStringsCrosshatchHexagon)
            ? hooks.getStringsCrosshatchHexagon(*strings)
            : std::string{};
    auto img = setHexagonSize(detail::getImageOrFallback(path));
    gdx::Color fogColor = gdx::Color::WHITE.cpy();
    fogColor.a = 0.2f;
    img->setColor(fogColor);
    return img;
}

std::shared_ptr<gdx::Image> TileLayerOverlay::getUnexplored() const {
    const auto hooks = getRuntimeHooks();
    const std::string path =
        (strings != nullptr && hooks.getStringsUnexploredTile)
            ? hooks.getStringsUnexploredTile(*strings)
            : std::string{};
    return setHexagonSize(detail::getImageOrFallback(path));
}

void TileLayerOverlay::showCrosshair(float alpha) {
    if (crosshair_ == nullptr) {
        crosshair_ = getCrosshair();
        addOwnedActor(crosshair_);
        determineVisibility();
    }
    if (crosshair_ != nullptr) {
        crosshair_->getColor().a = alpha;
    }
}

void TileLayerOverlay::hideCrosshair() {
    if (crosshair_ == nullptr) {
        return;
    }
    removeOwnedActor(crosshair_);
    crosshair_.reset();
    determineVisibility();
}

void TileLayerOverlay::showHighlight(const gdx::Color& color, float alpha) {
    if (highlight_ == nullptr) {
        highlight_ = getHighlight();
        addOwnedActor(highlight_);
        determineVisibility();
    }
    if (highlight_ != nullptr) {
        gdx::Color tinted = color.cpy();
        tinted.a = alpha;
        highlight_->setColor(tinted);
    }
}

void TileLayerOverlay::hideHighlight() {
    if (highlight_ == nullptr) {
        return;
    }
    removeOwnedActor(highlight_);
    highlight_.reset();
    determineVisibility();
}

void TileLayerOverlay::showGoodCityLocationIndicator() {
    if (goodCityLocationIndicator_ != nullptr) {
        return;
    }
    goodCityLocationIndicator_ = getGoodCityLocationIndicator();
    addOwnedActor(goodCityLocationIndicator_);
    determineVisibility();
}

void TileLayerOverlay::hideGoodCityLocationIndicator() {
    if (goodCityLocationIndicator_ == nullptr) {
        return;
    }
    removeOwnedActor(goodCityLocationIndicator_);
    goodCityLocationIndicator_.reset();
    determineVisibility();
}

void TileLayerOverlay::reset() {
    hideHighlight();
    hideCrosshair();
    hideGoodCityLocationIndicator();
    determineVisibility();
}

void TileLayerOverlay::doUpdate(const view::CivView* viewingCiv) {
    const bool viewable = isViewable(viewingCiv);

    setFog(viewable);

    if (viewingCiv == nullptr) {
        return;
    }

    setUnexplored(*viewingCiv);

    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    const models::ruleset::Ruleset* ruleset =
        hooks.getTileViewRuleset ? hooks.getTileViewRuleset(*tileView) : nullptr;
    const std::optional<std::string> shownImprovement =
        hooks.getTileViewShownImprovement ? hooks.getTileViewShownImprovement(*tileView)
                                          : std::nullopt;

    if (ruleset != nullptr && shownImprovement.has_value()) {
        const models::ruleset::tile::TileImprovement* improvement =
            ruleset->tileImprovements.getPtr(*shownImprovement);
        const bool hasExplored =
            hooks.civViewHasExplored ? hooks.civViewHasExplored(*viewingCiv, *tileView) : false;
        if (improvement != nullptr && improvement->isBarbarianCampEquivalent() && hasExplored) {
            showHighlight(gdx::Color::RED);
        }
    }
}

void TileLayerOverlay::setUnexplored(const view::CivView& viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    const bool hasExplored =
        hooks.civViewHasExplored ? hooks.civViewHasExplored(viewingCiv, *tileView) : false;
    const bool unexploredShouldBeVisible = !hasExplored;
    const bool unexploredIsVisible = (unexplored_ != nullptr);

    const std::string unexploredPath =
        (strings != nullptr && hooks.getStringsUnexploredTile)
            ? hooks.getStringsUnexploredTile(*strings)
            : std::string{};

    if (unexploredIsVisible && !unexploredShouldBeVisible) {
        removeOwnedActor(unexplored_);
        unexplored_.reset();
        determineVisibility();
    } else if (!unexploredIsVisible && unexploredShouldBeVisible &&
               detail::imageExistsHooked(unexploredPath)) {
        unexplored_ = getUnexplored();
        addOwnedActor(unexplored_);
        determineVisibility();
    }
}

void TileLayerOverlay::setFog(bool isViewable) {
    const bool fogShouldBeVisible = !isViewable;
    const bool fogIsVisible = (fog_ != nullptr);
    if (fogIsVisible && !fogShouldBeVisible) {
        removeOwnedActor(fog_);
        fog_.reset();
        determineVisibility();
    } else if (!fogIsVisible && fogShouldBeVisible) {
        fog_ = getFog();
        addOwnedActor(fog_);
        determineVisibility();
    }
}

void TileLayerOverlay::determineVisibility() {
    setVisible(fog_ != nullptr || unexplored_ != nullptr || highlight_ != nullptr ||
               crosshair_ != nullptr || goodCityLocationIndicator_ != nullptr);
}

} // namespace unciv::ui::components::tilegroups::layers
