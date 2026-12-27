#include "unciv/ui/screens/worldscreen/minimap/Minimap.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/ui/components/input/ActivationListener.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/worldscreen/minimap/MinimapTileUtil.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::worldscreen::minimap {

namespace {

std::mutex& minimapHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Minimap::RuntimeHooks& minimapHooksSlot() {
    static Minimap::RuntimeHooks hooks;
    return hooks;
}

Minimap::RuntimeHooks currentMinimapHooks() {
    std::lock_guard<std::mutex> lock(minimapHooksMutex());
    return minimapHooksSlot();
}

void mulRect(gdx::Rectangle& rect, const gdx::Vector2& factor) {
    rect.set(rect.x * factor.x,
             rect.y * factor.y,
             rect.width * factor.x,
             rect.height * factor.y);
}

void setActorViewport(gdx::Actor& actor, const gdx::Rectangle& rect) {
    actor.setX(rect.x);
    actor.setY(rect.y);
    actor.setWidth(rect.width);
    actor.setHeight(rect.height);
}

} // namespace

// ============================================================================
// TileLayerGroup
// ============================================================================

void TileLayerGroup::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    components::NonTransformGroup::draw(batch, parentAlpha);
}

// ============================================================================
// Minimap RuntimeHooks
// ============================================================================

void Minimap::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(minimapHooksMutex());
    minimapHooksSlot() = std::move(hooks);
}

Minimap::RuntimeHooks Minimap::getRuntimeHooks() {
    return currentMinimapHooks();
}

void Minimap::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(minimapHooksMutex());
    minimapHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Minimap
// ============================================================================

Minimap::Minimap(worldmap::WorldMapHolder& mapHolderRef,
                 int minimapSize,
                 logic::civilization::Civilization* civInfo)
    : mapHolder(mapHolderRef),
      civInfo_(civInfo),
      tileLayer_(std::make_shared<TileLayerGroup>()),
      borderLayer_(std::make_shared<components::NonTransformGroup>()),
      cityLayer_(std::make_shared<components::NonTransformGroup>()),
      exploredRegion_(
          (civInfo != nullptr && civInfo->isHuman()) ? &civInfo->exploredRegion : nullptr),
      aliveToken_(std::make_shared<bool>(true)) {
    // Set fixed minimap size
    const gdx::Vector2 stageMinimapSize = calcMinimapSize(minimapSize);
    setSize(stageMinimapSize.x, stageMinimapSize.y);

    // Calculate max tileSize to fit in minimap
    tileSize_ = calcTileSize(stageMinimapSize);
    minimapTiles_ = createMinimapTiles(tileSize_);

    const gdx::Rectangle tileExtension =
        MinimapTileUtil::spreadOutMinimapTiles(*tileLayer_, minimapTiles_, tileSize_);
    // There are tiles "below the zero",
    // so we zero out the starting position of the whole board so they will be displayed as well
    tileLayer_->setSize(getWidth(), getHeight());

    // Center tiles in minimap holder
    tileMapWidth_ = tileExtension.width;
    tileMapHeight_ = tileExtension.height;
    const float padX = (stageMinimapSize.x - tileMapWidth_) * 0.5f - tileExtension.x;
    const float padY = (stageMinimapSize.y - tileMapHeight_) * 0.5f - tileExtension.y;
    for (const auto& group : tileLayer_->getChildren()) {
        if (group) {
            group->moveBy(padX, padY);
        }
    }

    addActor(tileLayer_);
    addActor(borderLayer_);
    addActor(cityLayer_);

    auto scrollIndicatorLayer = std::make_shared<gdx::Group>();
    scrollIndicatorLayer->setTouchable(gdx::Touchable::disabled); // Do not block!
    scrollIndicatorLayer->setSize(getWidth(), getHeight());
    scrollPositionIndicators_ = createScrollPositionIndicators();
    for (const auto& indicator : scrollPositionIndicators_) {
        scrollIndicatorLayer->addActor(indicator);
    }
    addActor(scrollIndicatorLayer);

    const auto hooks = currentMinimapHooks();
    if (hooks.setOnViewportChangedListener) {
        auto alive = aliveToken_;
        hooks.setOnViewportChangedListener(
            mapHolder,
            [this, alive](float worldWidth,
                          float worldHeight,
                          const gdx::Rectangle& worldViewport) {
                if (!*alive) {
                    return;
                }
                updateScrollPosition(worldWidth, worldHeight, worldViewport);
            });
    }
    addClickListener();

    // This would belong in MinimapHolder::rebuild, not here, but we assume single consumer.
    // To make this academically clean, one would need to allow parallel Minimap instances,
    // which could use a version counter instead of a flag to decouple them.
    // Only then the call would really need to move there.
    if (exploredRegion_ != nullptr) {
        exploredRegion_->markMinimapUpdated();
    }
}

Minimap::~Minimap() {
    if (aliveToken_) {
        *aliveToken_ = false;
    }
}

logic::map::TileMap* Minimap::getTileMap() const {
    const auto hooks = currentMinimapHooks();
    if (hooks.getTileMap) {
        return hooks.getTileMap(mapHolder);
    }
    return nullptr;
}

gdx::Stage* Minimap::getWorldScreenStage() const {
    const auto hooks = currentMinimapHooks();
    if (hooks.getWorldScreenStage) {
        return hooks.getWorldScreenStage(mapHolder);
    }
    return nullptr;
}

bool Minimap::isContinuousScrollingX() const {
    const auto hooks = currentMinimapHooks();
    if (hooks.isContinuousScrollingX) {
        return hooks.isContinuousScrollingX(mapHolder);
    }
    return false;
}

void Minimap::setMapCenterPosition(const logic::map::HexCoord& position) {
    const auto hooks = currentMinimapHooks();
    if (hooks.setCenterPosition) {
        hooks.setCenterPosition(mapHolder, position);
    }
}

float Minimap::calcTileSize(const gdx::Vector2& minimapSize) const {
    float height = 0.0f;
    float width = 0.0f;

    if (exploredRegion_ != nullptr && !exploredRegion_->isEmpty()) {
        height = static_cast<float>(exploredRegion_->getHeight());
        width = static_cast<float>(exploredRegion_->getWidth());
    } else if (const auto* tileMap = getTileMap()) {
        const auto& mapParameters = tileMap->mapParameters;
        if (mapParameters.shape != logic::map::MapShape::rectangular) {
            const float diameter = static_cast<float>(mapParameters.mapSize.radius) * 2.0f + 1.0f;
            height = diameter;
            width = diameter;
        } else {
            height = static_cast<float>(mapParameters.mapSize.height);
            width = static_cast<float>(mapParameters.mapSize.width);
        }
    }

    const float result = std::min(
        // 1.5 - padding, hex height = sqrt(3) / 2 * d / 2 -> d = height / sqrt(3) * 2 * 2
        minimapSize.y / (height + 1.5f) / std::sqrt(3.0f) * 4.0f,
        // 0.5 - padding, hex width = 0.75 * d -> d = width / 0.75
        minimapSize.x / (width + 0.5f) / 0.75f);

    return result;
}

float Minimap::calcMinTileSize(int minimapSize) const {
    const auto* tileMap = getTileMap();
    if (tileMap == nullptr) {
        return 0.0f;
    }

    // Support rectangular maps with extreme aspect ratios by scaling to the larger coordinate
    // with a slight weighting to make the bounding box 4:3
    const auto& mapParameters = tileMap->mapParameters;
    int effectiveRadius = 0;
    if (mapParameters.shape != logic::map::MapShape::rectangular) {
        effectiveRadius = mapParameters.mapSize.radius;
    } else {
        const logic::map::MapSize hugeSize = logic::map::MapSize::Huge();
        effectiveRadius = std::max(
                              mapParameters.mapSize.height,
                              mapParameters.mapSize.width * 3 / 4) *
                          hugeSize.radius / hugeSize.height;
    }
    if (effectiveRadius == 0) {
        return 0.0f;
    }

    const int mapSizePercent =
        minimapSize < 22 ? (minimapSize + 9) : (minimapSize * 5 - 75);
    const gdx::Stage* worldStage = getWorldScreenStage();
    const float smallerWorldDimension =
        worldStage != nullptr ? std::min(worldStage->getWidth(), worldStage->getHeight()) : 0.0f;
    return smallerWorldDimension * static_cast<float>(mapSizePercent) / 100.0f /
           static_cast<float>(effectiveRadius);
}

int Minimap::getClosestMinimapSize(const gdx::Vector2& targetSize, bool touchInside) const {
    constexpr int maxSize = 30;
    for (int size = 0; size <= maxSize; ++size) {
        const gdx::Vector2 calculatedSize = calcMinimapSize(size);
        if (touchInside && (calculatedSize.x > targetSize.x || calculatedSize.y > targetSize.y)) {
            return std::clamp(size - 1, 0, maxSize);
        }
        if (!touchInside && calculatedSize.x > targetSize.x && calculatedSize.y > targetSize.y) {
            return size;
        }
    }
    return maxSize;
}

gdx::Vector2 Minimap::calcMinimapSize(int minimapSize) const {
    const float minimapTileSize = calcMinTileSize(minimapSize);
    float height = 0.0f;
    float width = 0.0f;
    bool worldWrap = false;

    if (const auto* tileMap = getTileMap()) {
        const auto& mapParameters = tileMap->mapParameters;
        worldWrap = mapParameters.worldWrap;
        if (mapParameters.shape != logic::map::MapShape::rectangular) {
            const float diameter = static_cast<float>(mapParameters.mapSize.radius) * 2.0f + 1.0f;
            height = diameter;
            width = diameter;
        } else {
            height = static_cast<float>(mapParameters.mapSize.height);
            width = static_cast<float>(mapParameters.mapSize.width);
        }
    }

    // hex height = sqrt(3) / 2 * d / 2, number of rows = mapDiameter * 2
    height *= minimapTileSize * std::sqrt(3.0f) * 0.5f;
    // hex width = 0.75 * d
    width = worldWrap ? ((width - 1.0f) * minimapTileSize * 0.75f)
                      : (width * minimapTileSize * 0.75f);

    return gdx::Vector2(width, height);
}

std::vector<std::shared_ptr<images::ClippingImage>> Minimap::createScrollPositionIndicators() const {
    // If we are continuous scrolling (world wrap), add another 2 scrollPositionIndicators which
    // get drawn at proper offsets to simulate looping
    const int indicatorAmount = isContinuousScrollingX() ? 3 : 1;

    std::vector<std::shared_ptr<images::ClippingImage>> indicators;
    indicators.reserve(static_cast<std::size_t>(indicatorAmount));
    for (int i = 0; i < indicatorAmount; ++i) {
        auto indicator = std::make_shared<images::ClippingImage>(
            images::ImageGetter::getDrawable("OtherIcons/Camera"));
        indicator->setTouchable(gdx::Touchable::disabled);
        indicators.push_back(std::move(indicator));
    }
    return indicators;
}

std::vector<MinimapTile> Minimap::createMinimapTiles(float tileSize) const {
    auto* tileMap = getTileMap();
    if (tileMap == nullptr) {
        return {};
    }

    std::vector<MinimapTile> tiles;
    tiles.reserve(tileMap->tileList.size() / 5); // at most 4 resizes
    const auto& mapParameters = tileMap->mapParameters;
    const float pad = mapParameters.shape != logic::map::MapShape::rectangular
        ? (static_cast<float>(mapParameters.mapSize.radius) * tileSize * 1.5f)
        : ((static_cast<float>(mapParameters.mapSize.width) - 1.0f) * tileSize * 0.75f);
    const float leftSide = exploredRegion_ != nullptr
        ? exploredRegion_->getMinimapLeft(tileSize)
        : -std::numeric_limits<float>::max();

    for (const auto& tilePtr : tileMap->values()) {
        if (!tilePtr) {
            continue;
        }
        logic::map::tile::Tile& tileInfo = *tilePtr;
        if (civInfo_ != nullptr && !civInfo_->exploredRegion.isPositionInRegion(tileInfo.position)) {
            continue;
        }
        MinimapTile minimapTile(tileInfo, tileSize);
        if (minimapTile.image && minimapTile.image->getX() < leftSide) {
            minimapTile.image->setX(minimapTile.image->getX() + pad);
        }
        tiles.push_back(std::move(minimapTile));
    }
    return tiles;
}

void Minimap::addClickListener() {
    // Single listener on the Minimap instead of one per MinimapTile - same approach as WorldMapHolder
    std::unordered_map<const gdx::Image*, logic::map::tile::Tile*> imageToTile;
    imageToTile.reserve(minimapTiles_.size());
    for (auto& minimapTile : minimapTiles_) {
        if (minimapTile.image) {
            imageToTile.emplace(minimapTile.image.get(), &minimapTile.tile);
        }
    }

    class MinimapTapListener final : public components::input::UncivActorGestureListener {
    public:
        MinimapTapListener(
            Minimap& minimapRef,
            std::unordered_map<const gdx::Image*, logic::map::tile::Tile*> imageMap)
            : minimap_(minimapRef), imageToTile_(std::move(imageMap)) {}

        void tap(gdx::InputEvent* event, float x, float y, int count, int button) override {
            (void)event;
            (void)count;
            (void)button;
            // tileLayer is at (0,0) with no transform so Minimap coordinates == tileLayer coordinates
            if (!minimap_.tileLayer_) {
                return;
            }
            auto* image = dynamic_cast<gdx::Image*>(minimap_.tileLayer_->hit(x, y, true));
            if (image == nullptr) {
                return;
            }
            const auto it = imageToTile_.find(image);
            if (it == imageToTile_.end() || it->second == nullptr) {
                return;
            }
            minimap_.setMapCenterPosition(it->second->position);
        }

    private:
        Minimap& minimap_;
        std::unordered_map<const gdx::Image*, logic::map::tile::Tile*> imageToTile_;
    };

    addListener(std::make_shared<MinimapTapListener>(*this, std::move(imageToTile)));
}

void Minimap::updateScrollPosition(float worldWidth,
                                   float worldHeight,
                                   const gdx::Rectangle& worldViewport) {
    if (scrollPositionIndicators_.empty() || !tileLayer_) {
        return;
    }

    gdx::Vector2 worldToMiniFactor;
    gdx::Rectangle miniViewport(worldViewport); // It gets mutated

    if (exploredRegion_ != nullptr) {
        if (exploredRegion_->shouldRecalculateCoords()) {
            exploredRegion_->calculateStageCoords(worldWidth, worldHeight);
        }

        const gdx::Rectangle& exploredRectangle = exploredRegion_->getRectangle();
        worldToMiniFactor = gdx::Vector2(
            exploredRectangle.width != 0.0f ? (tileMapWidth_ / exploredRectangle.width) : 0.0f,
            exploredRectangle.height != 0.0f ? (tileMapHeight_ / exploredRectangle.height) : 0.0f);
        miniViewport.x -= exploredRectangle.x;
        miniViewport.y -= exploredRectangle.y;
    } else {
        worldToMiniFactor = gdx::Vector2(
            worldWidth != 0.0f ? (tileLayer_->getWidth() / worldWidth) : 0.0f,
            worldHeight != 0.0f ? (tileLayer_->getHeight() / worldHeight) : 0.0f);
    }

    mulRect(miniViewport, worldToMiniFactor);
    miniViewport.x += (tileLayer_->getWidth() - tileMapWidth_) * 0.5f;
    miniViewport.y += (tileLayer_->getHeight() - tileMapHeight_) * 0.5f;
    // This _could_ place parts of the 'camera' icon outside the minimap if it were a standard
    // Image, thus the ClippingImage helper class
    setActorViewport(*scrollPositionIndicators_[0], miniViewport);

    // If world wrap enabled, draw another 2 viewports at proper offset to simulate wrapping
    if (scrollPositionIndicators_.size() != 1 && scrollPositionIndicators_.size() >= 3) {
        const float offset = worldWidth * worldToMiniFactor.x;
        miniViewport.x -= offset;
        setActorViewport(*scrollPositionIndicators_[1], miniViewport);
        miniViewport.x += offset * 2.0f;
        setActorViewport(*scrollPositionIndicators_[2], miniViewport);
    }
}

void Minimap::update(logic::civilization::Civilization& viewingCiv) {
    for (auto& minimapTile : minimapTiles_) {
        logic::map::tile::Tile& tileInfo = minimapTile.tile;
        logic::civilization::Civilization* currentOwner = tileInfo.getOwner();
        const bool ownerChanged = minimapTile.owningCiv != currentOwner;
        if (ownerChanged) {
            minimapTile.owningCiv = currentOwner;
        }

        const bool shouldBeUnrevealed = !viewingCiv.hasExplored(tileInfo) && !viewingCiv.isSpectator;
        const bool revealStatusChanged = minimapTile.isUnrevealed() != shouldBeUnrevealed;
        if (revealStatusChanged || ownerChanged) {
            minimapTile.updateColor(shouldBeUnrevealed);
        }

        // If owner didn't change, neither city circle nor borders can have changed
        if (shouldBeUnrevealed || !ownerChanged) {
            continue;
        }

        if (tileInfo.isCityCenter() && cityLayer_) {
            minimapTile.updateCityCircle().updateActorsIn(*cityLayer_);
        }

        if (borderLayer_) {
            minimapTile.updateBorders().updateActorsIn(*borderLayer_);
        }
    }
}

void Minimap::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    components::NonTransformGroup::draw(batch, parentAlpha);
}

} // namespace unciv::ui::screens::worldscreen::minimap
