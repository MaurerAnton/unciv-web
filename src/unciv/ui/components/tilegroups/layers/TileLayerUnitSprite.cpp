#include "unciv/ui/components/tilegroups/layers/TileLayerUnitSprite.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::components::tilegroups::layers {

UnitSpriteSlot::UnitSpriteSlot() {
    const TileLayer::RuntimeHooks hooks = TileLayer::getRuntimeHooks();
    if (hooks.createNonTransformGroup) {
        spriteGroup = hooks.createNonTransformGroup();
    }
    if (!spriteGroup) {
        spriteGroup = std::make_shared<NonTransformGroup>();
    }
}

TileLayerUnitSprite::TileLayerUnitSprite(TileGroup& tileGroupRef, float sizeVal)
    : TileLayer(tileGroupRef, sizeVal) {}

std::shared_ptr<UnitSpriteSlot> TileLayerUnitSprite::getSpriteSlot(
    const view::ForeignMapUnitView& unitView) const {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    const bool isCiv = hooks.isUnitCivilian ? hooks.isUnitCivilian(unitView) : false;
    return isCiv ? civilianSlot_ : militarySlot_;
}

std::shared_ptr<UnitSpriteSlot> TileLayerUnitSprite::updateSlot(
    std::shared_ptr<UnitSpriteSlot> currentSlot,
    const view::ForeignMapUnitView* unitView,
    bool isShown) {
    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    const bool showPixelUnits =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.showPixelUnits() : true;

    std::string location;
    std::string nationName;

    if (unitView != nullptr && isShown && showPixelUnits) {
        if (strings != nullptr && hooks.getStringsUnitImageLocation) {
            location = hooks.getStringsUnitImageLocation(*strings, *unitView);
        } else if (strings != nullptr) {
            location = strings->getUnitImageLocation(*unitView);
        }
        if (hooks.getUnitCivName) {
            nationName = hooks.getUnitCivName(*unitView) + "-";
        }
    }

    if (!currentSlot && location.empty()) {
        return nullptr; // No-op - had none, has none
    }
    const std::string combinedKey = nationName + location;
    if (currentSlot && currentSlot->currentImageLocation == combinedKey) {
        return currentSlot; // No-op - had, has
    }

    if (location.empty() || !detail::imageExistsHooked(location)) {
        if (currentSlot && currentSlot->spriteGroup) {
            removeOwnedActor(currentSlot->spriteGroup);
        }
        return nullptr;
    }

    std::shared_ptr<UnitSpriteSlot> slot = currentSlot;
    if (!slot) {
        slot = std::make_shared<UnitSpriteSlot>();
        // Position the container at the tile origin so children use tile-local coords.
        // This keeps spriteGroup visible to viewport culling and preserves the
        // tile-local child positions that WorldMapHolder's animation code relies on.
        slot->spriteGroup->setPosition(tileX, tileY);
        slot->spriteGroup->setSize(size, size);
        addOwnedActor(slot->spriteGroup);
    }
    slot->currentImageLocation = combinedKey;
    slot->spriteGroup->clearChildren();
    slot->spriteGroup->clearActions();
    slot->spriteGroup->clearListeners();

    view::ForeignCivView* civView =
        (unitView != nullptr && hooks.getUnitCiv) ? hooks.getUnitCiv(*unitView) : nullptr;
    const gdx::Color innerColor = (civView != nullptr && hooks.getForeignCivInnerColor)
                                      ? hooks.getForeignCivInnerColor(*civView).cpy()
                                      : gdx::Color::BLACK;
    const gdx::Color outerColor = (civView != nullptr && hooks.getForeignCivOuterColor)
                                      ? hooks.getForeignCivOuterColor(*civView).cpy()
                                      : gdx::Color::WHITE;

    const std::vector<std::optional<gdx::Color>> layerColors = {
        std::nullopt,
        innerColor,
        outerColor
    };
    std::vector<std::shared_ptr<gdx::Image>> pixelUnitImages;
    if (hooks.getLayeredImageColored) {
        pixelUnitImages = hooks.getLayeredImageColored(location, layerColors);
    } else {
        pixelUnitImages = images::ImageGetter::getLayeredImageColored(location, layerColors);
    }

    for (const auto& pixelUnitImage : pixelUnitImages) {
        if (!pixelUnitImage) {
            continue;
        }
        slot->spriteGroup->addActor(pixelUnitImage);
        // tileLocal=true: spriteGroup is already at (tileX, tileY) so children only need
        // the hex-local offset (hexagonImagePosition), not the full absolute position.
        setHexagonSize(pixelUnitImage, std::nullopt, true);
    }
    return slot;
}

void TileLayerUnitSprite::dim() {
    forEachOwnedActor([](gdx::Actor& actor) { actor.getColor().a = 0.5f; });
}

void TileLayerUnitSprite::doUpdate(const view::CivView* viewingCiv) {
    const bool isPixelUnitsEnabled =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.showPixelUnits() : true;
    const bool viewable = isViewable(viewingCiv);

    const bool isCivilianSlotShown = isPixelUnitsEnabled && viewable;
    const bool isMilitarySlotShown = isPixelUnitsEnabled && viewable;

    const TileLayer::RuntimeHooks hooks = getRuntimeHooks();
    view::TileView* tileView =
        hooks.getTileGroupTileView ? hooks.getTileGroupTileView(tileGroup)
                                   : tileGroup.getTileView();

    view::ForeignMapUnitView* civilianUnit =
        (tileView != nullptr && hooks.getTileViewCivilianUnit)
            ? hooks.getTileViewCivilianUnit(*tileView)
            : nullptr;
    view::ForeignMapUnitView* militaryUnit =
        (tileView != nullptr && hooks.getTileViewMilitaryUnit)
            ? hooks.getTileViewMilitaryUnit(*tileView)
            : nullptr;

    civilianSlot_ = updateSlot(civilianSlot_, civilianUnit, isCivilianSlotShown);
    militarySlot_ = updateSlot(militarySlot_, militaryUnit, isMilitarySlotShown);
}

void TileLayerUnitSprite::determineVisibility() {
    setVisible(civilianSlot_ != nullptr || militarySlot_ != nullptr);
}

void TileLayerUnitSprite::reset() {
    if (civilianSlot_ && civilianSlot_->spriteGroup) {
        removeOwnedActor(civilianSlot_->spriteGroup);
    }
    if (militarySlot_ && militarySlot_->spriteGroup) {
        removeOwnedActor(militarySlot_->spriteGroup);
    }
    civilianSlot_.reset();
    militarySlot_.reset();
}

} // namespace unciv::ui::components::tilegroups::layers
