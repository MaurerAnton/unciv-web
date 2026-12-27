#include "unciv/ui/components/tilegroups/layers/TileLayerCityButton.hpp"

#include "unciv/utils/DebugUtils.hpp"

#include <memory>

namespace unciv::ui::components::tilegroups::layers {

TileLayerCityButton::TileLayerCityButton(TileGroup& tileGroupRef, float sizeVal)
    : TileLayer(tileGroupRef, sizeVal) {}

void TileLayerCityButton::moveUp() {
    if (!cityButton_) {
        return;
    }
    const auto hooks = getRuntimeHooks();
    if (hooks.moveCityButtonUp) {
        hooks.moveCityButtonUp(*cityButton_);
    }
}

void TileLayerCityButton::moveDown() {
    if (!cityButton_) {
        return;
    }
    const auto hooks = getRuntimeHooks();
    if (hooks.moveCityButtonDown) {
        hooks.moveCityButtonDown(*cityButton_);
    }
}

void TileLayerCityButton::setButtonTransform(bool isTransform) {
    if (cityButtonWrapper_) {
        cityButtonWrapper_->setTransform(isTransform);
    }
}

void TileLayerCityButton::setButtonScale(float scale) {
    if (cityButtonWrapper_) {
        cityButtonWrapper_->setScale(scale);
    }
}

void TileLayerCityButton::doUpdate(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.isWorldTileGroup || !hooks.isWorldTileGroup(tileGroup)) {
        return;
    }
    if (!hooks.getTileGroupTileView || !hooks.getTileViewOwningCity || !hooks.isTileViewCityCenter) {
        return;
    }

    view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    view::ForeignCityView* cityView = hooks.getTileViewOwningCity(*tileView);

    // There used to be a city here but it was razed
    if (cityView == nullptr && cityButtonWrapper_ != nullptr) {
        removeOwnedActor(cityButtonWrapper_);
        cityButtonWrapper_.reset();
        cityButton_.reset();
    }

    if (viewingCiv == nullptr) {
        return;
    }
    if (cityView == nullptr || !hooks.isTileViewCityCenter(*tileView)) {
        return;
    }

    // Create wrapper + city button if not yet present
    if (!cityButton_) {
        if (!hooks.createCityButton) {
            return;
        }
        auto createdButton = hooks.createCityButton(*cityView, tileGroup);
        if (!createdButton) {
            return;
        }
        std::shared_ptr<gdx::Actor> buttonActor =
            hooks.cityButtonAsActorShared ? hooks.cityButtonAsActorShared(createdButton) : nullptr;

        cityButtonWrapper_ = std::make_shared<gdx::Group>();
        cityButtonWrapper_->setTransform(false);
        cityButtonWrapper_->setTouchable(gdx::Touchable::childrenOnly);
        cityButtonWrapper_->setPosition(tileX, tileY);
        cityButtonWrapper_->setOrigin(size / 2.0f, size / 2.0f);

        if (buttonActor) {
            cityButtonWrapper_->addActor(std::move(buttonActor));
        }
        cityButton_ = std::move(createdButton);
        addOwnedActor(cityButtonWrapper_);
    }

    if (cityButton_ && hooks.updateCityButton) {
        hooks.updateCityButton(*cityButton_, utils::DebugUtils::VISIBLE_MAP || isViewable(viewingCiv));
    }
}

void TileLayerCityButton::determineVisibility() {
    setVisible(cityButton_ != nullptr);
}

} // namespace unciv::ui::components::tilegroups::layers
