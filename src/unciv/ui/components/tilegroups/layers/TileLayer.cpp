#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/layers/TileMapLayer.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <mutex>
#include <utility>

namespace unciv::ui::components::tilegroups::layers {

namespace {

std::mutex& tileLayerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileLayer::RuntimeHooks& tileLayerHooksSlot() {
    static TileLayer::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void TileLayer::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileLayerHooksMutex());
    tileLayerHooksSlot() = std::move(hooks);
}

TileLayer::RuntimeHooks TileLayer::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileLayerHooksMutex());
    return tileLayerHooksSlot();
}

void TileLayer::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileLayerHooksMutex());
    tileLayerHooksSlot() = RuntimeHooks{};
}

TileLayer::TileLayer(TileGroup& tileGroupRef, float layerSize)
    : tileGroup(tileGroupRef), size(layerSize) {
    const auto hooks = getRuntimeHooks();
    if (hooks.getTileGroupStrings) {
        strings = hooks.getTileGroupStrings(tileGroup);
    } else {
        strings = tileGroup.tileSetStrings.get();
    }
}

void TileLayer::setVisible(bool value) {
    if (isVisible_ == value) {
        return;
    }
    isVisible_ = value;
    forEachOwnedActor([value](gdx::Actor& actor) {
        actor.setVisible(value);
    });
}

std::vector<std::shared_ptr<gdx::Actor>>& TileLayer::ownedActors() {
    if (!ownedActors_) {
        ownedActors_ = std::make_unique<std::vector<std::shared_ptr<gdx::Actor>>>();
    }
    return *ownedActors_;
}

void TileLayer::addOwnedActor(std::shared_ptr<gdx::Actor> actor) {
    if (!actor) {
        return;
    }
    ownedActors().push_back(actor);
    // If the layer is already registered in a TileMapLayer, forward there.
    // Otherwise, add directly to the TileGroup so standalone displays work
    // (map-editor icon previews, Civilopedia entries, etc.).
    if (parentMapLayer != nullptr) {
        parentMapLayer->addActor(std::move(actor));
    } else {
        const auto hooks = getRuntimeHooks();
        if (hooks.addActorToTileGroup) {
            hooks.addActorToTileGroup(tileGroup, std::move(actor));
        } else {
            tileGroup.addActor(std::move(actor));
        }
    }
}

void TileLayer::removeOwnedActor(gdx::Actor* actor) {
    if (!ownedActors_ || actor == nullptr) {
        return;
    }
    auto it = std::find_if(
        ownedActors_->begin(), ownedActors_->end(),
        [actor](const std::shared_ptr<gdx::Actor>& item) { return item.get() == actor; });
    if (it == ownedActors_->end()) {
        return;
    }
    std::shared_ptr<gdx::Actor> removed = std::move(*it);
    ownedActors_->erase(it);
    // parentMapLayer handles removal when attached; actor.remove() handles the
    // standalone case where the actor lives directly under tileGroup.
    if (parentMapLayer != nullptr) {
        parentMapLayer->removeActor(removed.get());
    } else if (removed) {
        removed->remove();
    }
}

void TileLayer::removeOwnedActor(const std::shared_ptr<gdx::Actor>& actor) {
    removeOwnedActor(actor.get());
}

gdx::Image& TileLayer::setHexagonSize(gdx::Image& image,
                                      std::optional<float> scale,
                                      bool tileLocal) const {
    const auto hooks = getRuntimeHooks();

    const float hexImageWidth = hooks.getTileGroupHexagonImageWidth
                                    ? hooks.getTileGroupHexagonImageWidth(tileGroup)
                                    : tileGroup.hexagonImageWidth;
    const float hexOriginX = hooks.getTileGroupHexagonImageOriginX
                                 ? hooks.getTileGroupHexagonImageOriginX(tileGroup)
                                 : tileGroup.hexagonImageOriginX;
    const float hexOriginY = hooks.getTileGroupHexagonImageOriginY
                                 ? hooks.getTileGroupHexagonImageOriginY(tileGroup)
                                 : tileGroup.hexagonImageOriginY;
    const std::pair<float, float> hexPos =
        hooks.getTileGroupHexagonImagePosition
            ? hooks.getTileGroupHexagonImagePosition(tileGroup)
            : tileGroup.hexagonImagePosition;

    const float currentWidth = image.getWidth();
    const float currentHeight = image.getHeight();
    const float newHeight =
        (currentWidth != 0.0f) ? (currentHeight * hexImageWidth / currentWidth) : currentHeight;

    image.setSize(hexImageWidth, newHeight);
    image.setOrigin(hexOriginX, hexOriginY);

    const float baseX = tileLocal ? 0.0f : tileX;
    const float baseY = tileLocal ? 0.0f : tileY;
    image.setX(baseX + hexPos.first);
    image.setY(baseY + hexPos.second);

    float resolvedScale = 1.0f;
    if (scale.has_value()) {
        resolvedScale = *scale;
    } else {
        const auto& cache = models::tilesets::TileSetCache::instance();
        if (const auto* currentTileSet = cache.get(cache.getCurrentTileSetName())) {
            resolvedScale = currentTileSet->config.tileScale;
        }
    }
    image.setScale(resolvedScale);
    return image;
}

std::shared_ptr<gdx::Image> TileLayer::setHexagonSize(std::shared_ptr<gdx::Image> image,
                                                      std::optional<float> scale,
                                                      bool tileLocal) const {
    if (image) {
        setHexagonSize(*image, scale, tileLocal);
    }
    return image;
}

bool TileLayer::isViewable(const view::CivView* viewingCiv) const {
    if (viewingCiv == nullptr) {
        return true;
    }
    const auto hooks = getRuntimeHooks();
    if (hooks.isTileGroupViewable) {
        return hooks.isTileGroupViewable(tileGroup, *viewingCiv);
    }
    return tileGroup.isViewable(*viewingCiv);
}

void TileLayer::update(const view::CivView* viewingCiv) {
    const std::optional<std::int64_t> key = getUpdateKey(viewingCiv);
    if (!key.has_value() || !lastUpdateKey_.has_value() || *key != *lastUpdateKey_) {
        doUpdate(viewingCiv);
        lastUpdateKey_ = key;
    }
    determineVisibility();
}

void TileLayer::determineVisibility() {
    setVisible(hasOwnedActors());
}

void TileLayer::attachTo(TileMapLayerBase& mapLayer, float x, float y) {
    tileX = x;
    tileY = y;
    parentMapLayer = &mapLayer;
    if (!ownedActors_) {
        return;
    }
    for (const auto& actor : *ownedActors_) {
        if (!actor) {
            continue;
        }
        actor->setX(actor->getX() + x);
        actor->setY(actor->getY() + y);
        mapLayer.addActor(actor);
    }
}

namespace detail {

std::int32_t javaStringHash(const std::string& text) noexcept {
    std::uint32_t h = 0U;
    for (unsigned char ch : text) {
        h = h * 31U + static_cast<std::uint32_t>(ch);
    }
    return static_cast<std::int32_t>(h);
}

gdx::Color brightenColor(const gdx::Color& color, float t) {
    gdx::Color result = color.cpy();
    const float lightness = std::max({result.r, result.g, result.b});
    if (lightness <= 0.0f) {
        // Pure black: avoid 0/0 NaN; preserve deterministic behavior.
        const float v = gdx::MathUtils::clamp(t, 0.0f, 1.0f);
        return gdx::Color(v, v, v, result.a);
    }
    const float targetRatio = (lightness + t * (1.0f - lightness)) / lightness;
    result.mul(targetRatio);
    return result;
}

std::shared_ptr<gdx::Image> getImageOrFallback(const std::string& fileName) {
    const auto hooks = TileLayer::getRuntimeHooks();
    if (hooks.getImage) {
        if (auto img = hooks.getImage(fileName)) {
            return img;
        }
    }
    if (auto img = images::ImageGetter::getImage(fileName)) {
        return img;
    }
    auto img = std::make_shared<gdx::Image>();
    img->setName(fileName);
    return img;
}

bool imageExistsHooked(const std::string& fileName) {
    const auto hooks = TileLayer::getRuntimeHooks();
    if (hooks.imageExists) {
        return hooks.imageExists(fileName);
    }
    return images::ImageGetter::imageExists(fileName);
}

std::string orFallbackHooked(const TileSetStrings* strings,
                             const std::function<std::string(const TileSetStrings&)>& selector) {
    if (strings == nullptr || !selector) {
        return {};
    }
    const auto hooks = TileLayer::getRuntimeHooks();
    if (hooks.stringsOrFallback) {
        return hooks.stringsOrFallback(*strings, selector);
    }
    return selector(*strings);
}

std::size_t TileViewPtrHash::operator()(const view::TileView* tileView) const noexcept {
    if (tileView == nullptr) {
        return 0U;
    }
    const auto hooks = TileLayer::getRuntimeHooks();
    if (hooks.getTileViewIdentityHash) {
        return hooks.getTileViewIdentityHash(*tileView);
    }
    if (hooks.getTileViewPosition) {
        return std::hash<logic::map::HexCoord>{}(hooks.getTileViewPosition(*tileView));
    }
    return std::hash<const view::TileView*>{}(tileView);
}

bool TileViewPtrEqual::operator()(const view::TileView* lhs,
                                  const view::TileView* rhs) const noexcept {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    const auto hooks = TileLayer::getRuntimeHooks();
    if (hooks.tileViewsEqual) {
        return hooks.tileViewsEqual(*lhs, *rhs);
    }
    if (hooks.getTileViewPosition) {
        return hooks.getTileViewPosition(*lhs) == hooks.getTileViewPosition(*rhs);
    }
    return false;
}

} // namespace detail

} // namespace unciv::ui::components::tilegroups::layers
