#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"

#include "gdx/Math.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/CityTileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/WorldTileGroup.hpp"
#include "unciv/ui/components/tilegroups/YieldGroup.hpp"
#include "unciv/ui/components/widgets/ShadowedLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

namespace {

constexpr float kPiFloat = 3.14159265358979323846f;

bool showTileYieldsSetting() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.showTileYields;
    }
    return false;
}

bool showResourcesAndImprovementsSetting() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.showResourcesAndImprovements;
    }
    return true;
}

float tileGroupWidth(const TileLayer::RuntimeHooks& hooks, const TileGroup& group, float fallback) {
    return hooks.getTileGroupWidth ? hooks.getTileGroupWidth(group) : fallback;
}

float tileGroupHeight(const TileLayer::RuntimeHooks& hooks, const TileGroup& group, float fallback) {
    return hooks.getTileGroupHeight ? hooks.getTileGroupHeight(group) : fallback;
}

std::shared_ptr<gdx::Group> createNonTransformGroupHooked(const TileLayer::RuntimeHooks& hooks) {
    if (hooks.createNonTransformGroup) {
        if (auto group = hooks.createNonTransformGroup()) {
            return group;
        }
    }
    return std::make_shared<NonTransformGroup>();
}

std::shared_ptr<gdx::Label> createLabelHooked(const TileLayer::RuntimeHooks& hooks,
                                              const std::string& text,
                                              const gdx::Color& color,
                                              int fontSize,
                                              int alignment = gdx::Align::left) {
    if (hooks.createLabel) {
        if (auto lbl = hooks.createLabel(text, color, fontSize, alignment)) {
            return lbl;
        }
    }
    return extensions::toLabel(text, color, fontSize, alignment);
}

std::shared_ptr<gdx::Actor> createShadowedLabelHooked(const TileLayer::RuntimeHooks& hooks,
                                                      const std::string& text,
                                                      int fontSize,
                                                      const gdx::Color& labelColor,
                                                      const gdx::Color& shadowColor,
                                                      float shadowOffset) {
    if (hooks.createShadowedLabel) {
        if (auto lbl = hooks.createShadowedLabel(text, fontSize, labelColor, shadowColor, shadowOffset)) {
            return lbl;
        }
    }
    return std::make_shared<widgets::ShadowedLabel>(
        text, fontSize, labelColor, shadowColor, true, shadowOffset);
}

void centerActorInParent(gdx::Actor& child, const gdx::Actor& parent) {
    child.setX(parent.getWidth() / 2.0f - child.getWidth() / 2.0f);
    child.setY(parent.getHeight() / 2.0f - child.getHeight() / 2.0f);
}

void attachClickHandlers(const TileLayer::RuntimeHooks& hooks,
                         gdx::Actor& icon,
                         const std::function<void()>& onClickHandler,
                         const std::function<void()>& onDoubleClickHandler) {
    if (onClickHandler) {
        if (hooks.attachOnClick) {
            hooks.attachOnClick(icon, onClickHandler);
        } else {
            icon.addListener(std::make_shared<gdx::ClickListener>(onClickHandler));
        }
    }
    if (onDoubleClickHandler) {
        if (hooks.attachOnDoubleClick) {
            hooks.attachOnDoubleClick(icon, onDoubleClickHandler);
        } else {
            class DoubleClickListener final : public gdx::ClickListener {
            public:
                explicit DoubleClickListener(std::function<void()> cb)
                    : callback_(std::move(cb)) {}

                void clicked(gdx::InputEvent&, float, float) override {
                    if (getTapCount() >= 2 && callback_) {
                        callback_();
                    }
                }

            private:
                std::function<void()> callback_;
            };
            icon.addListener(std::make_shared<DoubleClickListener>(onDoubleClickHandler));
        }
    }
}

} // namespace

// ============================================================================
// TileLayerYield
// ============================================================================

TileLayerYield::TileLayerYield(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

std::shared_ptr<YieldGroup> TileLayerYield::getOrCreateYields() {
    if (!yields_) {
        const auto hooks = getRuntimeHooks();
        if (hooks.createYieldGroup) {
            yields_ = hooks.createYieldGroup();
        } else {
            yields_ = std::make_shared<YieldGroup>();
        }
        if (!yields_) {
            return nullptr;
        }
        std::shared_ptr<gdx::Actor> yieldActor =
            hooks.yieldGroupAsActorShared ? hooks.yieldGroupAsActorShared(yields_)
                                          : std::static_pointer_cast<gdx::Actor>(yields_);
        if (yieldActor) {
            yieldActor->setVisible(false);
            yieldActor->setOrigin(gdx::Align::center);
            yieldActor->setScale(0.7f);
            addOwnedActor(yieldActor);
            // Rough initial Y; updateYieldIcon corrects it once height is known after setStats.
            yieldActor->setY(tileY + tileGroupHeight(hooks, tileGroup, size) * 0.25f);
        }
    }
    return yields_;
}

void TileLayerYield::doUpdate(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    const bool isWorld = hooks.isWorldTileGroup
                             ? hooks.isWorldTileGroup(tileGroup)
                             : (dynamic_cast<const WorldTileGroup*>(&tileGroup) != nullptr);
    const bool showTileYields = isWorld ? showTileYieldsSetting() : true;
    updateYieldIcon(viewingCiv, showTileYields);
}

// JN updating display of tile yields
void TileLayerYield::updateYieldIcon(const view::CivView* viewingCiv, bool show) {
    const auto hooks = getRuntimeHooks();
    const bool isForMapEditorIcon = hooks.isTileGroupForMapEditorIcon
                                        ? hooks.isTileGroupForMapEditorIcon(tileGroup)
                                        : tileGroup.isForMapEditorIcon;
    const bool effectiveVisible =
        show && !isForMapEditorIcon && // don't have a map to calc yields
        viewingCiv != nullptr;         // main menu background

    if (!effectiveVisible) {
        if (yields_) {
            gdx::Actor* actor = hooks.yieldGroupAsActor ? hooks.yieldGroupAsActor(*yields_)
                                                        : static_cast<gdx::Actor*>(yields_.get());
            if (actor != nullptr) {
                actor->setVisible(false);
            }
        }
        return;
    }

    auto y = getOrCreateYields();
    if (!y) {
        return;
    }
    gdx::Actor* yActor = hooks.yieldGroupAsActor ? hooks.yieldGroupAsActor(*y)
                                                 : static_cast<gdx::Actor*>(y.get());
    if (yActor != nullptr) {
        yActor->setVisible(false);
    }

    const view::TileView* tileView =
        hooks.getTileGroupTileView ? hooks.getTileGroupTileView(tileGroup) : tileGroup.getTileView();
    if (tileView != nullptr && hooks.getTileViewStats) {
        const view::CityView* cityView = nullptr;
        if (hooks.isCityTileGroup && hooks.isCityTileGroup(tileGroup)) {
            cityView = hooks.getCityTileGroupCityView ? hooks.getCityTileGroupCityView(tileGroup)
                                                      : nullptr;
        } else if (const auto* cityGroup = dynamic_cast<const CityTileGroup*>(&tileGroup)) {
            cityView = cityGroup->cityView;
        }
        const models::stats::Stats stats = hooks.getTileViewStats(*tileView, viewingCiv, cityView);
        if (hooks.setYieldGroupStats) {
            hooks.setYieldGroupStats(*y, stats);
        } else {
            y->setStats(stats);
        }
    }

    if (yActor != nullptr) {
        yActor->toFront();
        // Centre horizontally; recalculate Y now that height is known after setStats
        const float tileW = tileGroupWidth(hooks, tileGroup, size);
        const float tileH = tileGroupHeight(hooks, tileGroup, size);
        yActor->setX(tileX + (tileW - yActor->getWidth()) / 2.0f);
        yActor->setY(tileY + tileH * 0.25f - yActor->getHeight() / 2.0f);
        yActor->setVisible(true);
    }
}

void TileLayerYield::setYieldVisible(bool visible) {
    const auto hooks = getRuntimeHooks();
    if (yields_) {
        gdx::Actor* actor = hooks.yieldGroupAsActor ? hooks.yieldGroupAsActor(*yields_)
                                                    : static_cast<gdx::Actor*>(yields_.get());
        if (actor != nullptr) {
            actor->setVisible(visible);
        }
    }
    setVisible(visible); // don't try rendering the layer if there's nothing in it
}

void TileLayerYield::dimYields(bool dim) {
    const auto hooks = getRuntimeHooks();
    if (yields_) {
        gdx::Actor* actor = hooks.yieldGroupAsActor ? hooks.yieldGroupAsActor(*yields_)
                                                    : static_cast<gdx::Actor*>(yields_.get());
        if (actor != nullptr) {
            actor->getColor().a = dim ? 0.5f : 1.0f;
        }
    }
}

void TileLayerYield::reset() {
    updateYieldIcon(nullptr, false);
}

void TileLayerYield::determineVisibility() {
    const auto hooks = getRuntimeHooks();
    bool visible = false;
    if (yields_) {
        gdx::Actor* actor = hooks.yieldGroupAsActor ? hooks.yieldGroupAsActor(*yields_)
                                                    : static_cast<gdx::Actor*>(yields_.get());
        if (actor != nullptr) {
            visible = actor->isVisible();
        }
    }
    setVisible(visible);
}

// ============================================================================
// TileLayerResource
// ============================================================================

TileLayerResource::TileLayerResource(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

void TileLayerResource::updateResourceIcon(const view::CivView* viewingCiv,
                                           bool showResourceIcon) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    // This could change on any turn, since resources need certain techs to reveal them
    const bool isForceVisible =
        hooks.isTileViewForceVisible ? hooks.isTileViewForceVisible(*tileView) : false;
    const bool hasViewableResource =
        hooks.getTileViewViewableResource
            ? (hooks.getTileViewViewableResource(*tileView, viewingCiv) != nullptr)
            : false;
    const bool effectiveVisible = showResourceIcon && (isForceVisible || hasViewableResource);

    const std::optional<std::string> tileResource =
        hooks.getTileViewResource ? hooks.getTileViewResource(*tileView) : std::nullopt;
    const int tileResourceAmount =
        hooks.getTileViewResourceAmount ? hooks.getTileViewResourceAmount(*tileView) : 0;

    // If resource has changed (e.g. tech researched) - force new icon next time it's needed
    if (resourceName_ != tileResource || resourceAmount_ != tileResourceAmount) {
        resourceName_ = tileResource;
        resourceAmount_ = tileResourceAmount;
        if (resourceIcon_) {
            removeOwnedActor(resourceIcon_);
            resourceIcon_.reset();
        }
    }

    // Get a fresh Icon if and only if necessary
    if (resourceName_.has_value() && effectiveVisible && !resourceIcon_) {
        std::shared_ptr<gdx::Actor> icon;
        if (hooks.getResourcePortrait) {
            icon = hooks.getResourcePortrait(*resourceName_, 20.0f, resourceAmount_);
        } else {
            icon = images::ImageGetter::getResourcePortrait(*resourceName_, 20.0f, resourceAmount_);
        }
        if (icon) {
            // Centre on tile, offset left and up
            const float tileW = tileGroupWidth(hooks, tileGroup, size);
            const float tileH = tileGroupHeight(hooks, tileGroup, size);
            icon->setX(tileX + (tileW - icon->getWidth()) / 2.0f - 22.0f);
            icon->setY(tileY + (tileH - icon->getHeight()) / 2.0f + 10.0f);
            addOwnedActor(icon);
            resourceIcon_ = std::move(icon);
        }
    }

    if (resourceIcon_) {
        resourceIcon_->setVisible(effectiveVisible);
    }

    if (resourceIcon_) {
        const bool viewable = isViewable(viewingCiv);
        dimResource(!viewable);

        bool ownerMatchesViewer = false;
        if (viewingCiv != nullptr && hooks.getTileViewOwner) {
            if (const view::ForeignCivView* owner = hooks.getTileViewOwner(*tileView)) {
                if (hooks.getForeignCivName && hooks.getCivViewName) {
                    ownerMatchesViewer =
                        hooks.getForeignCivName(*owner) == hooks.getCivViewName(*viewingCiv);
                } else if (hooks.foreignCivEqualsCivView) {
                    ownerMatchesViewer = hooks.foreignCivEqualsCivView(*owner, *viewingCiv);
                }
            }
        }
        const bool providesRes =
            (viewingCiv != nullptr && hooks.tileViewProvidesResources)
                ? hooks.tileViewProvidesResources(*tileView, *viewingCiv)
                : false;
        const bool shouldResourceProvidedBeDisplayed =
            viewingCiv != nullptr && ownerMatchesViewer && providesRes;

        if (shouldResourceProvidedBeDisplayed && !resourceProvidedIcon_) {
            auto group = createNonTransformGroupHooked(hooks);
            group->setSize(12.0f, 12.0f);

            auto blackStar = detail::getImageOrFallback("OtherIcons/Star");
            blackStar->setSize(12.0f, 12.0f);
            blackStar->setColor(gdx::Color::BLACK);
            centerActorInParent(*blackStar, *group);
            group->addActor(blackStar);

            auto goldStar = detail::getImageOrFallback("OtherIcons/Star");
            goldStar->setSize(10.0f, 10.0f);
            goldStar->setColor(gdx::Color::GOLD);
            centerActorInParent(*goldStar, *group);
            group->addActor(goldStar);

            // Slightly extruding out from the resource icon
            group->setPosition(resourceIcon_->getRight() + 3.0f,
                               resourceIcon_->getTop() + 3.0f,
                               gdx::Align::topRight);
            addOwnedActor(group);

            resourceProvidedIcon_ = std::move(group);
        }

        if (!shouldResourceProvidedBeDisplayed && resourceProvidedIcon_) {
            removeOwnedActor(resourceProvidedIcon_);
            resourceProvidedIcon_.reset();
        }
        if (resourceProvidedIcon_) {
            resourceProvidedIcon_->toFront();
            resourceProvidedIcon_->setVisible(effectiveVisible);
        }
    }
}

void TileLayerResource::reset() {
    updateResourceIcon(nullptr, false);
}

void TileLayerResource::dimResource(bool dim) {
    if (resourceIcon_) {
        resourceIcon_->getColor().a = dim ? 0.5f : 1.0f;
    }
}

void TileLayerResource::doUpdate(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    const bool isWorld = hooks.isWorldTileGroup && hooks.isWorldTileGroup(tileGroup);
    const bool showResourcesAndImprovements =
        isWorld ? showResourcesAndImprovementsSetting() : true;

    updateResourceIcon(viewingCiv, showResourcesAndImprovements);
}

void TileLayerResource::determineVisibility() {
    setVisible(resourceIcon_ != nullptr && resourceIcon_->isVisible());
}

// ============================================================================
// TileLayerImprovement
// ============================================================================

TileLayerImprovement::TileLayerImprovement(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

void TileLayerImprovement::doUpdate(const view::CivView* viewingCiv) {
    (void)viewingCiv;
    const auto hooks = getRuntimeHooks();
    const bool isWorld = hooks.isWorldTileGroup && hooks.isWorldTileGroup(tileGroup);
    const bool showResourcesAndImprovements =
        isWorld ? showResourcesAndImprovementsSetting() : true;

    updateImprovementIcon(showResourcesAndImprovements);
    dimImprovement(false);
}

void TileLayerImprovement::dimImprovement(bool dim) {
    if (improvementIcon_) {
        improvementIcon_->getColor().a = dim ? 0.5f : 1.0f;
    }
}

void TileLayerImprovement::updateImprovementIcon(bool show) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    // If improvement has changed, force new icon next time it is needed
    const std::optional<std::string> improvementToShow =
        hooks.getTileViewShownImprovement ? hooks.getTileViewShownImprovement(*tileView)
                                          : std::nullopt;
    const bool isPillaged =
        hooks.isTileViewImprovementPillaged ? hooks.isTileViewImprovementPillaged(*tileView) : false;

    std::optional<std::string> newImprovementPlusPillagedID = std::nullopt;
    if (improvementToShow.has_value()) {
        newImprovementPlusPillagedID =
            isPillaged ? (*improvementToShow + "-Pillaged") : *improvementToShow;
    }

    if (improvementPlusPillagedID_ != newImprovementPlusPillagedID) {
        improvementPlusPillagedID_ = newImprovementPlusPillagedID;
        if (improvementIcon_) {
            removeOwnedActor(improvementIcon_);
            improvementIcon_.reset();
        }
    }

    // Get new icon when needed
    if (improvementPlusPillagedID_.has_value() && show && !improvementIcon_) {
        std::shared_ptr<gdx::Actor> icon;
        if (hooks.getImprovementPortrait) {
            icon = hooks.getImprovementPortrait(*improvementToShow, 20.0f, isPillaged);
        } else {
            icon = images::ImageGetter::getImprovementPortrait(*improvementToShow, 20.0f, isPillaged);
        }
        if (icon) {
            // Centre on tile, offset left and down
            const float tileW = tileGroupWidth(hooks, tileGroup, size);
            const float tileH = tileGroupHeight(hooks, tileGroup, size);
            icon->setX(tileX + (tileW - icon->getWidth()) / 2.0f - 22.0f);
            icon->setY(tileY + (tileH - icon->getHeight()) / 2.0f - 12.0f);
            addOwnedActor(icon);
            improvementIcon_ = std::move(icon);
        }
    }

    if (improvementIcon_) {
        improvementIcon_->setVisible(show);
    }
}

void TileLayerImprovement::determineVisibility() {
    setVisible(improvementIcon_ != nullptr && improvementIcon_->isVisible());
}

void TileLayerImprovement::reset() {
    updateImprovementIcon(false);
}

// ============================================================================
// TileLayerMisc::MapArrow
// ============================================================================

std::shared_ptr<gdx::Image> TileLayerMisc::MapArrow::getArrowImage(
    const std::string& imageName) const {
    const auto hooks = TileLayer::getRuntimeHooks();
    const std::string path = detail::orFallbackHooked(
        strings, [&hooks, &imageName](const TileSetStrings& s) -> std::string {
            const std::string loc =
                hooks.getStringsTileSetLocation ? hooks.getStringsTileSetLocation(s) : std::string{};
            if (hooks.getStringsConcat) {
                return hooks.getStringsConcat(s, {loc, "Arrows/", imageName});
            }
            return loc + "Arrows/" + imageName;
        });
    return detail::getImageOrFallback(path);
}

std::shared_ptr<gdx::Image> TileLayerMisc::MapArrow::getImage() const {
    auto img = getArrowImage(resolvedArrow.imageName);
    if (resolvedArrow.tintColor.has_value() && img) {
        img->setColor(*resolvedArrow.tintColor);
    }
    return img;
}

// ============================================================================
// TileLayerMisc
// ============================================================================

TileLayerMisc::TileLayerMisc(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

void TileLayerMisc::clearArrows() {
    for (const auto& entry : arrows_) {
        for (const auto& actor : entry.second) {
            removeOwnedActor(actor);
        }
    }
    arrows_.clear();
}

void TileLayerMisc::updateArrows() {
    clearArrows();
    const float tileScale = 50.0f * 0.8f; // See notes in updateRoadImages.

    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* ownTileView = hooks.getTileGroupTileView(tileGroup);
    if (ownTileView == nullptr) {
        return;
    }
    const view::TileMapView* tileMapView =
        hooks.getTileViewTileMap ? hooks.getTileViewTileMap(*ownTileView) : nullptr;

    for (const auto& arrowToAdd : arrowsToDraw_) {
        view::TileView* targetTile = arrowToAdd.targetTile;
        if (targetTile == nullptr) {
            continue;
        }
        const gdx::Vector2 targetRelative =
            (tileMapView != nullptr && hooks.getRelativeWorldPosition)
                ? hooks.getRelativeWorldPosition(*tileMapView, *ownTileView, *targetTile)
                : gdx::Vector2::Zero;

        const float targetDistance =
            std::sqrt(targetRelative.x * targetRelative.x + targetRelative.y * targetRelative.y);
        const float targetAngle = std::atan2(targetRelative.y, targetRelative.x);

        auto arrowImage = arrowToAdd.getImage();
        arrowImage->setTouchable(gdx::Touchable::disabled);
        // Arrows originate at tile centre (25, -5 in tile-local); offset by tile origin for absolute.
        arrowImage->setPosition(tileX + 25.0f, tileY - 5.0f);

        arrowImage->setSize(tileScale * targetDistance, 60.0f);
        arrowImage->setOrigin(0.0f, 30.0f);

        arrowImage->setRotation(targetAngle / kPiFloat * 180.0f);

        arrows_[targetTile].push_back(arrowImage);
        addOwnedActor(arrowImage);
    }
}

void TileLayerMisc::updateStartingLocationIcon(bool show) {
    // The starting location icons are visible in map editor only, but this method is also used
    // for the "Show coordinates on tiles" and "Show settler scores" debug options.
    // Calling code makes sure this is only called with show=false for reset, or for non-WorldMap
    // TileGroups, or with a debug option set.
    for (const auto& icon : startingLocationIcons_) {
        removeOwnedActor(icon);
    }
    startingLocationIcons_.clear();

    const auto hooks = getRuntimeHooks();
    const bool isForMapEditorIcon =
        hooks.isTileGroupForMapEditorIcon ? hooks.isTileGroupForMapEditorIcon(tileGroup) : false;
    if (!show || isForMapEditorIcon) {
        return;
    }

    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* ownTileView = hooks.getTileGroupTileView(tileGroup);
    if (ownTileView == nullptr) {
        return;
    }

    const logic::map::HexCoord tilePos =
        hooks.getTileViewPosition ? hooks.getTileViewPosition(*ownTileView)
                                  : logic::map::HexCoord::Zero;
    const float tileW = tileGroupWidth(hooks, tileGroup, size);
    const float tileH = tileGroupHeight(hooks, tileGroup, size);

    // Match upstream `tileGroup.layerMisc.addOwnedActor(...)`, falling back to `this`.
    TileLayerMisc* miscTarget =
        (hooks.getTileGroupLayerMisc != nullptr && hooks.getTileGroupLayerMisc(tileGroup) != nullptr)
            ? hooks.getTileGroupLayerMisc(tileGroup)
            : this;

    if (utils::DebugUtils::SHOW_TILE_COORDS) {
        const std::string label =
            tilePos.toPrettyString() + "{}"; // Prevent tr() from killing the comma
        gdx::Color shadowColor = detail::charcoalColor();
        shadowColor.a = 0.7f;
        auto lbl = createShadowedLabelHooked(
            hooks, label, 14, gdx::Color::FIREBRICK, shadowColor, 0.6f);
        lbl->setX(tileX + (tileW - lbl->getWidth()) / 2.0f + 10.0f);
        lbl->setY(tileY + (tileH - lbl->getHeight()) / 2.0f - 2.0f);
        startingLocationIcons_.push_back(lbl);
        miscTarget->addOwnedActor(lbl);
    }

    if (utils::DebugUtils::SHOW_SETTLER_SCORES) {
        const auto scoreIt = utils::DebugUtils::SETTLER_SCORES.find(utils::HexCoordKey(tilePos));
        if (scoreIt != utils::DebugUtils::SETTLER_SCORES.end()) {
            const int roundedScore = static_cast<int>(std::floor(static_cast<double>(scoreIt->second) + 0.5));
            const std::string labelText = std::to_string(roundedScore);
            auto scoreLabel = createLabelHooked(hooks, labelText, gdx::Color::GOLD, 14);
            scoreLabel->setTouchable(gdx::Touchable::disabled);
            scoreLabel->setOrigin(gdx::Align::center);
            scoreLabel->setX(tileX + (tileW - scoreLabel->getWidth()) / 2.0f + 15.0f);
            scoreLabel->setY(tileY + (tileH - scoreLabel->getHeight()) / 2.0f);
            miscTarget->addOwnedActor(scoreLabel);
            startingLocationIcons_.push_back(std::move(scoreLabel));
        }
    }

    const models::ruleset::Ruleset* ruleset =
        hooks.getTileViewRuleset ? hooks.getTileViewRuleset(*ownTileView) : nullptr;
    const view::TileMapView* tileMapView =
        hooks.getTileViewTileMap ? hooks.getTileViewTileMap(*ownTileView) : nullptr;
    if (ruleset == nullptr || tileMapView == nullptr || !hooks.getStartingLocationNationNames) {
        return;
    }

    // Allow display of up to three nations starting locations on the same tile, rest only as count.
    // Sorted so major get precedence and to make the display deterministic.
    const std::vector<std::string> rawNationNames =
        hooks.getStartingLocationNationNames(*tileMapView, *ownTileView);
    std::vector<std::pair<std::string, const models::ruleset::nation::Nation*>> nations;
    nations.reserve(rawNationNames.size());
    for (const auto& nationName : rawNationNames) {
        if (const auto* nationObj = ruleset->nations.getPtr(nationName)) {
            nations.emplace_back(nationName, nationObj);
        }
    }
    if (nations.empty()) {
        return;
    }

    std::stable_sort(
        nations.begin(), nations.end(),
        [](const auto& lhs, const auto& rhs) {
            const bool lhsCS = lhs.second->isCityState();
            const bool rhsCS = rhs.second->isCityState();
            if (lhsCS != rhsCS) {
                return !lhsCS && rhsCS; // false (major) before true (city-state)
            }
            return lhs.first < rhs.first;
        });

    const std::size_t displayCount = std::min<std::size_t>(nations.size(), 3U);
    float offsetX = static_cast<float>(displayCount - 1U) * 4.0f;
    float offsetY = static_cast<float>(displayCount - 1U) * 2.0f;

    for (std::size_t idx = displayCount; idx > 0U; --idx) {
        const auto& nationPair = nations[idx - 1U];
        std::shared_ptr<gdx::Actor> newNationIcon;
        if (hooks.getNationPortrait) {
            newNationIcon = hooks.getNationPortrait(*nationPair.second, 20.0f);
        } else {
            newNationIcon = images::ImageGetter::getNationPortrait(*nationPair.second, 20.0f);
        }
        if (newNationIcon) {
            newNationIcon->setTouchable(gdx::Touchable::disabled);
            newNationIcon->setSize(20.0f, 20.0f);
            newNationIcon->setX(tileX + (tileW - 20.0f) / 2.0f + offsetX);
            newNationIcon->setY(tileY + (tileH - 20.0f) / 2.0f + offsetY);
            gdx::Color nationColor = gdx::Color::WHITE.cpy();
            nationColor.a = 0.6f;
            newNationIcon->setColor(nationColor);
            miscTarget->addOwnedActor(newNationIcon);
            startingLocationIcons_.push_back(std::move(newNationIcon));
        }
        offsetX -= 8.0f;
        offsetY -= 4.0f;
    }

    // Add a Label with the total count for this tile
    if (nations.size() > 3U) {
        // Tons of locations for this tile - display number in red, behind the top three
        const std::string countText = models::translations::tr(static_cast<int>(nations.size()));

        gdx::Color shadowColor = detail::charcoalColor();
        shadowColor.a = 0.7f;
        auto shadowLabel = createLabelHooked(hooks, countText, shadowColor, 14);
        shadowLabel->setTouchable(gdx::Touchable::disabled);
        shadowLabel->setOrigin(gdx::Align::center);
        shadowLabel->setX(tileX + (tileW - shadowLabel->getWidth()) / 2.0f + 14.4f);
        shadowLabel->setY(tileY + (tileH - shadowLabel->getHeight()) / 2.0f - 9.0f);
        miscTarget->addOwnedActor(shadowLabel);
        startingLocationIcons_.push_back(std::move(shadowLabel));

        auto redLabel = createLabelHooked(hooks, countText, gdx::Color::FIREBRICK, 14);
        redLabel->setTouchable(gdx::Touchable::disabled);
        redLabel->setOrigin(gdx::Align::center);
        redLabel->setX(tileX + (tileW - redLabel->getWidth()) / 2.0f + 14.0f);
        redLabel->setY(tileY + (tileH - redLabel->getHeight()) / 2.0f - 8.4f);
        miscTarget->addOwnedActor(redLabel);
        startingLocationIcons_.push_back(std::move(redLabel));
    }
}

void TileLayerMisc::removeWorkedIcon() {
    if (workedIcon_) {
        removeOwnedActor(workedIcon_);
        workedIcon_.reset();
    }
    determineVisibility();
}

void TileLayerMisc::addWorkedIcon(std::shared_ptr<gdx::Actor> icon) {
    workedIcon_ = std::move(icon);
    if (workedIcon_) {
        const auto hooks = getRuntimeHooks();
        attachClickHandlers(hooks, *workedIcon_, onWorkedIconClick, onWorkedIconDoubleClick);
        addOwnedActor(workedIcon_);
    }
    determineVisibility();
}

void TileLayerMisc::addHexOutline(const gdx::Color& color) {
    if (hexOutlineIcon_) {
        removeOwnedActor(hexOutlineIcon_);
    }
    auto outlineImg = detail::getImageOrFallback("OtherIcons/HexagonOutline");
    outlineImg->setTouchable(gdx::Touchable::disabled);
    setHexagonSize(*outlineImg, 1.0f);
    outlineImg->setColor(color);
    hexOutlineIcon_ = outlineImg;
    addOwnedActor(hexOutlineIcon_);
    hexOutlineIcon_->toBack();
    determineVisibility();
}

void TileLayerMisc::removeHexOutline() {
    if (hexOutlineIcon_) {
        removeOwnedActor(hexOutlineIcon_);
        hexOutlineIcon_.reset();
    }
    determineVisibility();
}

void TileLayerMisc::overlayTerrain(const gdx::Color& color) {
    gdx::Color brightened = detail::brightenColor(color, 0.3f);
    brightened.a = 0.4f;
    overlayTerrainInner(brightened);
}

void TileLayerMisc::overlayTerrain(const gdx::Color& color, float alpha) {
    gdx::Color tinted = color.cpy();
    tinted.a = alpha;
    overlayTerrainInner(tinted);
}

void TileLayerMisc::overlayTerrainInner(const gdx::Color& color) {
    if (!terrainOverlay_) {
        const auto hooks = getRuntimeHooks();
        const std::string hexPath =
            (strings != nullptr && hooks.getStringsHexagon) ? hooks.getStringsHexagon(*strings)
                                                            : std::string{};
        terrainOverlay_ = detail::getImageOrFallback(hexPath);
        terrainOverlay_->setTouchable(gdx::Touchable::disabled);
        setHexagonSize(*terrainOverlay_);
        addOwnedActor(terrainOverlay_);
    }
    terrainOverlay_->setColor(color);
    determineVisibility();
}

void TileLayerMisc::hideTerrainOverlay() {
    if (terrainOverlay_) {
        removeOwnedActor(terrainOverlay_);
        terrainOverlay_.reset();
    }
    determineVisibility();
}

void TileLayerMisc::addArrow(view::TileView& targetTile, ResolvedMapArrow resolvedArrow) {
    const auto hooks = getRuntimeHooks();
    if (hooks.getTileGroupTileView && hooks.getTileViewPosition) {
        if (const view::TileView* ownTileView = hooks.getTileGroupTileView(tileGroup)) {
            if (hooks.getTileViewPosition(targetTile) == hooks.getTileViewPosition(*ownTileView)) {
                return;
            }
        }
    }
    MapArrow arrow;
    arrow.targetTile = &targetTile;
    arrow.resolvedArrow = std::move(resolvedArrow);
    arrow.strings = strings;
    arrowsToDraw_.push_back(std::move(arrow));
}

void TileLayerMisc::addArrow(view::TileView& targetTile, const MapArrowType& type) {
    const auto hooks = getRuntimeHooks();
    if (hooks.resolveMapArrow) {
        addArrow(targetTile, hooks.resolveMapArrow(type));
        return;
    }

    ResolvedMapArrow resolved;
    switch (type.kind()) {
        case MapArrowType::Kind::UnitMovementMemory: {
            const auto& memArrow = static_cast<const UnitMovementMemoryArrow&>(type);
            resolved.imageName = logic::map::mapunit::unitMovementMemoryTypeName(memArrow.type);
            break;
        }
        case MapArrowType::Kind::MiscArrow: {
            const auto& miscArrow = static_cast<const MiscArrowType&>(type);
            resolved.imageName = miscArrowTypesName(miscArrow.type);
            break;
        }
        case MapArrowType::Kind::TintedMapArrow: {
            const auto& tintedArrow = static_cast<const TintedMapArrow&>(type);
            resolved.imageName = "Generic";
            resolved.tintColor = tintedArrow.color;
            break;
        }
    }
    addArrow(targetTile, std::move(resolved));
}

void TileLayerMisc::addArrow(view::TileView& targetTile, UnitMovementMemoryType type) {
    addArrow(targetTile, UnitMovementMemoryArrow(type));
}

void TileLayerMisc::addArrow(view::TileView& targetTile, MiscArrowTypes type) {
    addArrow(targetTile, MiscArrowType(type));
}

void TileLayerMisc::addArrow(view::TileView& targetTile, const MapArrowVariant& type) {
    std::visit(
        [this, &targetTile](const auto& arrow) {
            addArrow(targetTile, arrow);
        },
        type);
}

void TileLayerMisc::resetArrows() {
    arrowsToDraw_.clear();
}

void TileLayerMisc::dimPopulation(bool dim) {
    if (workedIcon_) {
        workedIcon_->getColor().a = dim ? 0.4f : 1.0f;
    }
}

void TileLayerMisc::doUpdate(const view::CivView* viewingCiv) {
    (void)viewingCiv;
    const auto hooks = getRuntimeHooks();
    const bool isWorld = hooks.isWorldTileGroup && hooks.isWorldTileGroup(tileGroup);
    if (!isWorld || utils::DebugUtils::SHOW_TILE_COORDS || utils::DebugUtils::SHOW_SETTLER_SCORES) {
        updateStartingLocationIcon(true);
    }
    updateArrows();
}

void TileLayerMisc::determineVisibility() {
    setVisible(workedIcon_ != nullptr || hexOutlineIcon_ != nullptr || !arrows_.empty() ||
               !startingLocationIcons_.empty() || terrainOverlay_ != nullptr);
}

void TileLayerMisc::reset() {
    updateStartingLocationIcon(false);
    clearArrows();
}

} // namespace unciv::ui::components::tilegroups::layers
