#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/screenreader/ScreenReaderUi.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

std::mutex& zoomableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ZoomableScrollPane::RuntimeHooks& zoomableHooksSlot() {
    static ZoomableScrollPane::RuntimeHooks hooks;
    return hooks;
}

float keyboardPanningDeltaTime() {
    const ZoomableScrollPane::RuntimeHooks hooks = ZoomableScrollPane::getRuntimeHooks();
    if (hooks.getKeyboardPanningDeltaTime) {
        const float dt = hooks.getKeyboardPanningDeltaTime();
        if (dt > 0.0f) {
            return dt;
        }
    }
    return ZoomableScrollPane::kKeyboardPanningDeltaTime;
}

gdx::Rectangle& addInAllDirections(gdx::Rectangle& rect,
                                   float xDirectionIncrease,
                                   float yDirectionIncrease) noexcept {
    rect.x -= xDirectionIncrease;
    rect.y -= yDirectionIncrease;
    rect.width += xDirectionIncrease * 2.0f;
    rect.height += yDirectionIncrease * 2.0f;
    return rect;
}

} // namespace

// --- RuntimeHooks ---

void ZoomableScrollPane::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(zoomableHooksMutex());
    zoomableHooksSlot() = std::move(hooks);
}

ZoomableScrollPane::RuntimeHooks ZoomableScrollPane::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(zoomableHooksMutex());
    return zoomableHooksSlot();
}

void ZoomableScrollPane::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(zoomableHooksMutex());
    zoomableHooksSlot() = RuntimeHooks{};
}

gdx::Interpolation ZoomableScrollPane::fastSlowInterpolation() {
    // In LibGDX Interpolation.java, `fastSlow = pow2Out`.
    return gdx::Interpolation::pow2Out;
}

// --- TemporalAction ---

ZoomableScrollPane::TemporalAction::TemporalAction(float durationSeconds,
                                                   gdx::Interpolation interp)
    : duration_(durationSeconds), interpolation_(std::move(interp)) {}

bool ZoomableScrollPane::TemporalAction::act(float delta) {
    if (complete_) {
        return true;
    }
    if (!began_) {
        begin();
        began_ = true;
    }
    time_ += delta;
    complete_ = time_ >= duration_;
    float percent = 1.0f;
    if (!complete_) {
        percent = duration_ > 0.0f ? (time_ / duration_) : 1.0f;
        percent = interpolation_.apply(percent);
    }
    update(reverse_ ? (1.0f - percent) : percent);
    if (complete_) {
        end();
    }
    return complete_;
}

void ZoomableScrollPane::TemporalAction::finish() {
    time_ = duration_;
}

void ZoomableScrollPane::TemporalAction::restart() {
    time_ = 0.0f;
    began_ = false;
    complete_ = false;
}

// --- FloatAction ---

ZoomableScrollPane::FloatAction::FloatAction(float startValue,
                                             float endValue,
                                             float durationSeconds,
                                             gdx::Interpolation interp)
    : TemporalAction(durationSeconds, std::move(interp)),
      start_(startValue),
      end_(endValue),
      value_(startValue) {}

void ZoomableScrollPane::FloatAction::begin() {
    value_ = start_;
}

void ZoomableScrollPane::FloatAction::update(float percent) {
    if (percent == 0.0f) {
        value_ = start_;
    } else if (percent == 1.0f) {
        value_ = end_;
    } else {
        value_ = start_ + (end_ - start_) * percent;
    }
}

// --- ActorGestureListener ---

bool ZoomableScrollPane::ActorGestureListener::touchDown(gdx::InputEvent& event,
                                                         float x,
                                                         float y,
                                                         int pointer,
                                                         int button) {
    (void)event;
    if (pointer != 0) {
        return false;
    }
    tracking_ = true;
    panning_ = false;
    activePointer_ = pointer;
    activeButton_ = button;
    lastX_ = x;
    lastY_ = y;
    return true;
}

void ZoomableScrollPane::ActorGestureListener::touchDragged(gdx::InputEvent& event,
                                                            float x,
                                                            float y,
                                                            int pointer) {
    if (!tracking_ || pointer != activePointer_) {
        return;
    }
    const float dx = x - lastX_;
    const float dy = y - lastY_;
    lastX_ = x;
    lastY_ = y;
    panning_ = true;
    pan(event, x, y, dx, dy);
}

void ZoomableScrollPane::ActorGestureListener::touchUp(gdx::InputEvent& event,
                                                       float x,
                                                       float y,
                                                       int pointer,
                                                       int button) {
    if (!tracking_ || pointer != activePointer_) {
        return;
    }
    const bool wasPanning = panning_;
    tracking_ = false;
    panning_ = false;
    activePointer_ = -1;
    if (wasPanning) {
        panStop(&event, x, y, pointer, button);
    }
}

// --- ZoomGestureBase ---

ZoomableScrollPane::ZoomGestureBase::ZoomGestureBase(float halfTapSquareSize,
                                                     float tapCountInterval,
                                                     float longPressDuration,
                                                     float maxFlingDelay,
                                                     std::function<gdx::Vector2()> stageSize)
    : halfTapSquareSize_(halfTapSquareSize),
      tapCountInterval_(tapCountInterval),
      longPressDuration_(longPressDuration),
      maxFlingDelay_(maxFlingDelay),
      stageSize_(std::move(stageSize)) {}

ZoomableScrollPane::ZoomGestureBase::ZoomGestureBase(std::function<gdx::Vector2()> stageSize)
    : ZoomGestureBase(20.0f,
                      0.4f,
                      1.1f,
                      static_cast<float>(std::numeric_limits<int>::max()),
                      std::move(stageSize)) {}

bool ZoomableScrollPane::ZoomGestureBase::handle(gdx::Event& event) {
    auto* inputEvent = dynamic_cast<gdx::InputEvent*>(&event);
    if (inputEvent == nullptr) {
        return false;
    }

    switch (inputEvent->type) {
        case gdx::InputEvent::Type::touchDown:
            handleTouchDown(inputEvent->stageX, inputEvent->stageY, inputEvent->pointer);
            return true;
        case gdx::InputEvent::Type::touchUp:
            if (inputEvent->cancelled) {
                resetDetector();
                return false;
            }
            handleTouchUp(inputEvent->pointer);
            return true;
        case gdx::InputEvent::Type::touchDragged:
            handleTouchDragged(inputEvent->stageX, inputEvent->stageY, inputEvent->pointer);
            return true;
        case gdx::InputEvent::Type::scrolled:
            return scrolled(inputEvent->scrollAmountX, inputEvent->scrollAmountY);
        default:
            return false;
    }
}

void ZoomableScrollPane::ZoomGestureBase::resetDetector() {
    if (pinching_) {
        pinching_ = false;
        lastFocus_.reset();
        pinchStop();
    }
    pointer0_.active = false;
    pointer1_.active = false;
    lastFocus_.reset();
    lastDistance_ = 0.0f;
}

void ZoomableScrollPane::ZoomGestureBase::handleTouchDown(float stageX, float stageY, int pointer) {
    if (pointer == 0) {
        pointer0_.active = true;
        pointer0_.initialPos.set(stageX, stageY);
        pointer0_.currentPos.set(stageX, stageY);
    } else if (pointer == 1) {
        pointer1_.active = true;
        pointer1_.initialPos.set(stageX, stageY);
        pointer1_.currentPos.set(stageX, stageY);
    }
    if (pointer0_.active && pointer1_.active) {
        pointer0_.initialPos = pointer0_.currentPos;
        pointer1_.initialPos = pointer1_.currentPos;
        lastFocus_.reset();
        lastDistance_ = 0.0f;
    }
}

void ZoomableScrollPane::ZoomGestureBase::handleTouchDragged(float stageX, float stageY, int pointer) {
    if (pointer == 0 && pointer0_.active) {
        pointer0_.currentPos.set(stageX, stageY);
    } else if (pointer == 1 && pointer1_.active) {
        pointer1_.currentPos.set(stageX, stageY);
    } else {
        return;
    }

    if (!(pointer0_.active && pointer1_.active)) {
        return;
    }

    if (!lastFocus_.has_value()) {
        lastFocus_ = pointer0_.initialPos.cpy().add(pointer1_.initialPos).scl(0.5f);
        lastDistance_ = pointer0_.initialPos.dst(pointer1_.initialPos);
    }

    const gdx::Vector2 currentFocus =
        pointer0_.currentPos.cpy().add(pointer1_.currentPos).scl(0.5f);
    gdx::Vector2 translation = currentFocus.cpy().sub(*lastFocus_);
    lastFocus_ = currentFocus.cpy();

    const float currentDistance = pointer0_.currentPos.dst(pointer1_.currentPos);
    const float scaleChange = (lastDistance_ > 0.0f) ? (currentDistance / lastDistance_) : 1.0f;
    lastDistance_ = currentDistance;

    const gdx::Vector2 stageDims = stageSize_ ? stageSize_() : gdx::Vector2::Zero;
    const float dx = (stageDims.x * 0.5f - currentFocus.x) * (scaleChange - 1.0f);
    const float dy = (stageDims.y * 0.5f - currentFocus.y) * (scaleChange - 1.0f);
    translation.add(dx, dy);

    pinching_ = true;
    pinch(translation, scaleChange);
}

void ZoomableScrollPane::ZoomGestureBase::handleTouchUp(int pointer) {
    if (pointer == 0) {
        pointer0_.active = false;
    } else if (pointer == 1) {
        pointer1_.active = false;
    }
    if (pinching_ && !(pointer0_.active && pointer1_.active)) {
        pinching_ = false;
        lastFocus_.reset();
        pinchStop();
    }
}

// --- ZoomListener::ZoomAction ---

ZoomableScrollPane::ZoomListener::ZoomAction::ZoomAction(ZoomListener& listener)
    : TemporalAction(0.3f, ZoomableScrollPane::fastSlowInterpolation()),
      listener_(listener) {}

void ZoomableScrollPane::ZoomListener::ZoomAction::begin() {
    listener_.isZooming = true;
}

void ZoomableScrollPane::ZoomListener::ZoomAction::end() {
    listener_.zoomAction_.reset();
    listener_.isZooming = false;
}

void ZoomableScrollPane::ZoomListener::ZoomAction::update(float percent) {
    currentZoom = gdx::MathUtils::lerp(startingZoom, finishingZoom, percent);
    listener_.owner_.zoom(currentZoom);
}

// --- ZoomListener ---

ZoomableScrollPane::ZoomListener::ZoomListener(ZoomableScrollPane& owner)
    : ZoomGestureBase([&owner]() -> gdx::Vector2 {
          if (gdx::Stage* stg = owner.getStage()) {
              return gdx::Vector2(stg->getWidth(), stg->getHeight());
          }
          return gdx::Vector2(owner.getWidth(), owner.getHeight());
      }),
      owner_(owner) {}

void ZoomableScrollPane::ZoomListener::zoomOut(float zoomMultiplier) {
    if (owner_.getScaleX() <= owner_.minZoom) {
        if (zoomAction_) {
            zoomAction_->finish();
        }
        return;
    }

    if (zoomAction_) {
        zoomAction_->startingZoom = zoomAction_->currentZoom;
        zoomAction_->finishingZoom *= zoomMultiplier;
        zoomAction_->restart();
    } else {
        zoomAction_ = std::make_shared<ZoomAction>(*this);
        zoomAction_->startingZoom = owner_.getScaleX();
        zoomAction_->finishingZoom = owner_.getScaleX() * zoomMultiplier;
        owner_.addAction(zoomAction_);
    }
}

void ZoomableScrollPane::ZoomListener::zoomIn(float zoomMultiplier) {
    if (owner_.getScaleX() >= owner_.maxZoom) {
        if (zoomAction_) {
            zoomAction_->finish();
        }
        return;
    }

    if (zoomAction_) {
        zoomAction_->startingZoom = zoomAction_->currentZoom;
        zoomAction_->finishingZoom /= zoomMultiplier;
        zoomAction_->restart();
    } else {
        zoomAction_ = std::make_shared<ZoomAction>(*this);
        zoomAction_->startingZoom = owner_.getScaleX();
        zoomAction_->finishingZoom = owner_.getScaleX() / zoomMultiplier;
        owner_.addAction(zoomAction_);
    }
}

void ZoomableScrollPane::ZoomListener::pinch(const gdx::Vector2& translation, float scaleChange) {
    if (!isZooming) {
        isZooming = true;
        if (owner_.onZoomStartListener) {
            owner_.onZoomStartListener();
        }
    }
    const float sx = owner_.getScaleX() != 0.0f ? owner_.getScaleX() : 1.0f;
    const float sy = owner_.getScaleY() != 0.0f ? owner_.getScaleY() : 1.0f;
    owner_.scrollTo(owner_.getScrollX() - translation.x / sx,
                    owner_.getScrollY() + translation.y / sy,
                    true);
    owner_.zoom(owner_.getScaleX() * scaleChange);
}

void ZoomableScrollPane::ZoomListener::pinchStop() {
    isZooming = false;
    if (owner_.onZoomStopListener) {
        owner_.onZoomStopListener();
    }
}

bool ZoomableScrollPane::ZoomListener::scrolled(float amountX, float amountY) {
    if (amountX > 0.0f || amountY > 0.0f) {
        zoomOut();
    } else {
        zoomIn();
    }
    return true;
}

// --- FlickScrollListener ---

ZoomableScrollPane::FlickScrollListener::FlickScrollListener(ZoomableScrollPane& owner)
    : owner_(owner) {}

void ZoomableScrollPane::FlickScrollListener::pan(gdx::InputEvent& event,
                                                  float x,
                                                  float y,
                                                  float deltaX,
                                                  float deltaY) {
    (void)event;
    (void)x;
    (void)y;
    if (!isPanning_) {
        isPanning_ = true;
        if (owner_.onPanStartListener) {
            owner_.onPanStartListener();
        }
    }
    owner_.setScrollbarsVisible(true);
    owner_.setScrollX(owner_.restrictX(deltaX));
    owner_.setScrollY(owner_.restrictY(deltaY));
    // clamp() call is omitted here, matching upstream behavior.
}

void ZoomableScrollPane::FlickScrollListener::panStop(gdx::InputEvent* event,
                                                      float x,
                                                      float y,
                                                      int pointer,
                                                      int button) {
    (void)event;
    (void)x;
    (void)y;
    (void)pointer;
    (void)button;
    if (owner_.zoomListener_ && owner_.zoomListener_->isZooming) {
        owner_.zoomListener_->isZooming = false;
    }
    isPanning_ = false;
    if (owner_.onPanStopListener) {
        owner_.onPanStopListener();
    }
}

// --- ScrollToAction ---

ZoomableScrollPane::ScrollToAction::ScrollToAction(ZoomableScrollPane& zoomableScrollPane)
    : FloatAction(0.0f, 1.0f, 0.4f),
      zoomableScrollPane_(zoomableScrollPane),
      originalScrollX_(zoomableScrollPane.getScrollX()),
      originalScrollY_(zoomableScrollPane.getScrollY()) {}

void ZoomableScrollPane::ScrollToAction::update(float percent) {
    if (!zoomableScrollPane_.scrollingTo_.has_value()) {
        return;
    }
    const gdx::Vector2& target = *zoomableScrollPane_.scrollingTo_;
    zoomableScrollPane_.setScrollX(target.x * percent + originalScrollX_ * (1.0f - percent));
    zoomableScrollPane_.setScrollY(target.y * percent + originalScrollY_ * (1.0f - percent));
    zoomableScrollPane_.updateVisualScroll();
}

// --- ZoomableScrollPane ---

ZoomableScrollPane::ZoomableScrollPane(float extraCullingX,
                                       float extraCullingY,
                                       float minZoomValue,
                                       std::optional<float> maxZoomValue)
    : gdx::ScrollPane(std::make_shared<gdx::Group>()),
      minZoom(minZoomValue),
      maxZoom(maxZoomValue.value_or(1.0f / minZoomValue)),
      extraCullingX_(extraCullingX),
      extraCullingY_(extraCullingY),
      zoomListener_(std::make_shared<ZoomListener>(*this)) {
    flickScrollListener_ = std::make_shared<FlickScrollListener>(*this);
    addListener(flickScrollListener_);
    addListener(zoomListener_);

    // Mirrors `semantics(hidden = true)` (maps have thousands of tiles and navigate separately).
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setActorSemanticsHidden) {
        hooks.setActorSemanticsHidden(*this, true);
    } else {
        screenreader::ScreenReaderSemantics patch;
        patch.hidden = true;
        screenreader::ScreenReaderUi::setSemantics(*this, patch);
    }
}

ZoomableScrollPane::ZoomableScrollPane(float extraCullingX,
                                       float extraCullingY,
                                       float minZoomValue,
                                       float maxZoomValue)
    : ZoomableScrollPane(
          extraCullingX,
          extraCullingY,
          minZoomValue,
          maxZoomValue > 0.0f ? std::optional<float>(maxZoomValue) : std::nullopt) {}

void ZoomableScrollPane::reloadMaxZoom() {
    if (UncivGame::isCurrentInitialized()) {
        maxZoom = UncivGame::current().settings.maxWorldZoomOut;
        minZoom = 1.0f / maxZoom;
    }

    // Since normally min isn't reached exactly, only powers of 0.8.
    if (getScaleX() < minZoom) {
        zoom(1.0f);
    }
}

std::shared_ptr<gdx::Group> ZoomableScrollPane::getWrapperGroup() const {
    return std::dynamic_pointer_cast<gdx::Group>(gdx::ScrollPane::getActor());
}

std::shared_ptr<gdx::Actor> ZoomableScrollPane::getActor() const {
    auto group = getWrapperGroup();
    if (!group || !group->hasChildren()) {
        return nullptr;
    }
    return group->getChildren().front();
}

void ZoomableScrollPane::setActor(std::shared_ptr<gdx::Actor> content) {
    auto group = getWrapperGroup();
    if (group != nullptr) {
        group->clearChildren();
        if (content) {
            group->addActor(std::move(content));
        }
        updatePadding();
    } else {
        gdx::ScrollPane::setActor(std::move(content));
    }
}

void ZoomableScrollPane::scrollX(float pixelsX) {
    gdx::ScrollPane::setScrollX(pixelsX);
    updateCulling();
    onViewportChanged();
}

void ZoomableScrollPane::setScrollX(float pixels) {
    float result = pixels;

    if (continuousScrollingX) {
        const float maxXVal = getMaxX();
        if (maxXVal > 0.0f) {
            if (result < 0.0f) {
                result += maxXVal;
            } else if (result > maxXVal) {
                result -= maxXVal;
            }
        }
    }

    scrollX(result);
}

void ZoomableScrollPane::scrollY(float pixelsY) {
    gdx::ScrollPane::setScrollY(pixelsY);
    updateCulling();
    onViewportChanged();
}

void ZoomableScrollPane::setScrollY(float pixels) {
    scrollY(pixels);
}

void ZoomableScrollPane::setWidth(float w) {
    const bool changed = !gdx::MathUtils::isEqual(getWidth(), w);
    gdx::ScrollPane::setWidth(w);
    if (changed) {
        sizeChanged();
    }
}

void ZoomableScrollPane::setHeight(float h) {
    const bool changed = !gdx::MathUtils::isEqual(getHeight(), h);
    gdx::ScrollPane::setHeight(h);
    if (changed) {
        sizeChanged();
    }
}

void ZoomableScrollPane::setSize(float w, float h) {
    const bool changed =
        !gdx::MathUtils::isEqual(getWidth(), w) || !gdx::MathUtils::isEqual(getHeight(), h);
    gdx::ScrollPane::setSize(w, h);
    if (changed) {
        sizeChanged();
    }
}

void ZoomableScrollPane::setBounds(float x, float y, float w, float h) {
    const bool changed =
        !gdx::MathUtils::isEqual(getWidth(), w) || !gdx::MathUtils::isEqual(getHeight(), h);
    gdx::ScrollPane::setBounds(x, y, w, h);
    if (changed) {
        sizeChanged();
    }
}

void ZoomableScrollPane::sizeChanged() {
    updatePadding();
    invalidate();
    updateCulling();
}

void ZoomableScrollPane::updatePadding() {
    auto content = getActor();
    if (!content) {
        return;
    }
    auto wrapper = getWrapperGroup();
    if (!wrapper) {
        return;
    }
    // Padding is always [dimension / 2] so the center of the scrollPane can reach the very edge.
    const float hPad = horizontalPadding();
    const float vPad = verticalPadding();
    content->setX(hPad);
    content->setY(vPad);
    wrapper->setWidth(content->getWidth() + hPad * 2.0f);
    wrapper->setHeight(content->getHeight() + vPad * 2.0f);
}

void ZoomableScrollPane::updateCulling() {
    auto content = getActor();
    if (!content) {
        return;
    }
    auto cullableGroup = std::dynamic_pointer_cast<gdx::Group>(content);
    if (!cullableGroup) {
        return;
    }

    gdx::Rectangle vp = getViewport();
    addInAllDirections(vp, extraCullingX_, extraCullingY_);
    cullableGroup->setCullingArea(vp);
}

void ZoomableScrollPane::zoom(float zoomScale) {
    const float newZoom = gdx::MathUtils::clamp(zoomScale, minZoom, maxZoom);
    const float oldZoomX = getScaleX();
    const float oldZoomY = getScaleY();

    if (newZoom == oldZoomX) {
        return;
    }

    const float newWidth = getWidth() * oldZoomX / newZoom;
    const float newHeight = getHeight() * oldZoomY / newZoom;

    // Keep the visual pane size unchanged by compensating width/height inversely with scale.
    setScale(newZoom);
    setSize(newWidth, newHeight);

    onViewportChanged();
}

void ZoomableScrollPane::zoomIn(bool immediate) {
    if (immediate) {
        zoom(getScaleX() / 0.8f);
    } else if (zoomListener_) {
        zoomListener_->zoomIn(0.8f);
    }
}

void ZoomableScrollPane::zoomOut(bool immediate) {
    if (immediate) {
        zoom(getScaleX() * 0.8f);
    } else if (zoomListener_) {
        zoomListener_->zoomOut(0.8f);
    }
}

bool ZoomableScrollPane::isZooming() const noexcept {
    return zoomListener_ != nullptr && zoomListener_->isZooming;
}

void ZoomableScrollPane::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (isAutoScrollEnabled && gdx::Gdx::isInitialized() && !gdx::Gdx::input().isTouched()) {
        if (gdx::Stage* stg = getStage()) {
            const auto vp = stg->getViewport();
            if (vp) {
                const int posX = gdx::Gdx::input().getX();
                const int posY = gdx::Gdx::input().getY(); // Viewport coord: goes down, unlike world coords

                int deltaX = 0;
                if (posX <= 2) {
                    deltaX = 1;
                } else if (posX >= vp->getScreenWidth() - 2) {
                    deltaX = -1;
                }

                int deltaY = 0;
                if (posY <= 6) {
                    deltaY = -1;
                } else if (posY >= vp->getScreenHeight() - 6) {
                    deltaY = 1;
                }

                if (deltaX != 0 || deltaY != 0) {
                    // Empirical factor matching WASD keyboard panning feel.
                    const float relativeSpeed =
                        gdx::Gdx::graphics().getDeltaTime() / keyboardPanningDeltaTime() * 0.3f;
                    doKeyOrMousePanning(static_cast<float>(deltaX) * relativeSpeed,
                                        static_cast<float>(deltaY) * relativeSpeed);
                }
            }
        }
    }
    gdx::ScrollPane::draw(batch, parentAlpha);
}

float ZoomableScrollPane::restrictX(float deltaX) const {
    return getScrollX() - deltaX;
}

float ZoomableScrollPane::restrictY(float deltaY) const {
    return getScrollY() + deltaY;
}

void ZoomableScrollPane::doKeyOrMousePanning(float deltaX, float deltaY) {
    if (deltaX == 0.0f && deltaY == 0.0f) {
        return;
    }
    const float sx = getScaleX() != 0.0f ? getScaleX() : 1.0f;
    const float amountToMove = mapPanningSpeed / sx;
    setScrollX(restrictX(deltaX * amountToMove));
    setScrollY(restrictY(deltaY * amountToMove));
    updateVisualScroll();
}

std::shared_ptr<ZoomableScrollPane::ActorGestureListener>
ZoomableScrollPane::getFlickScrollListener() {
    return std::make_shared<FlickScrollListener>(*this);
}

void ZoomableScrollPane::removeAction(const std::shared_ptr<gdx::Action>& action) {
    if (!action) {
        return;
    }
    actions_.erase(std::remove(actions_.begin(), actions_.end(), action), actions_.end());
    if (scrollingAction_ == action) {
        scrollingAction_.reset();
    }
}

bool ZoomableScrollPane::isScrolling() const {
    if (!scrollingAction_) {
        return false;
    }
    return std::any_of(actions_.begin(),
                       actions_.end(),
                       [this](const std::shared_ptr<gdx::Action>& a) {
                           return a == scrollingAction_;
                       });
}

gdx::Vector2 ZoomableScrollPane::scrollingDestination() const {
    if (isScrolling() && scrollingTo_.has_value()) {
        return *scrollingTo_;
    }
    return gdx::Vector2(getScrollX(), getScrollY());
}

bool ZoomableScrollPane::scrollTo(float x, float y, bool immediately) {
    if (scrollingDestination() == gdx::Vector2(x, y)) {
        return false;
    }

    removeAction(scrollingAction_);

    if (immediately) {
        setScrollX(x);
        setScrollY(y);
        updateVisualScroll();
    } else {
        scrollingTo_ = gdx::Vector2(x, y);
        auto action = std::make_shared<ScrollToAction>(*this);
        action->setInterpolation(gdx::Interpolation::sine);
        addAction(action);
        scrollingAction_ = action;
    }

    return true;
}

void ZoomableScrollPane::getViewport(gdx::Rectangle& rect) const {
    const float viewportFromLeft = getScrollX();
    // In the default coordinate system, y origin is at the bottom, whereas scrollY is from top.
    const float viewportFromBottom = getMaxY() - getScrollY();
    rect.x = viewportFromLeft - horizontalPadding();
    rect.y = viewportFromBottom - verticalPadding();
    rect.width = getWidth();
    rect.height = getHeight();
}

gdx::Rectangle ZoomableScrollPane::getViewport() const {
    gdx::Rectangle rect;
    getViewport(rect);
    return rect;
}

float ZoomableScrollPane::getMaxX() const {
    auto wrapper = getWrapperGroup();
    if (!wrapper) {
        return gdx::ScrollPane::getMaxX();
    }
    return std::max(0.0f, wrapper->getWidth() - getWidth());
}

float ZoomableScrollPane::getMaxY() const {
    auto wrapper = getWrapperGroup();
    if (!wrapper) {
        return gdx::ScrollPane::getMaxY();
    }
    return std::max(0.0f, wrapper->getHeight() - getHeight());
}

void ZoomableScrollPane::onViewportChanged() {
    if (onViewportChangedListener) {
        onViewportChangedListener(getMaxX(), getMaxY(), getViewport());
    }
}

void ZoomableScrollPane::act(float delta) {
    gdx::ScrollPane::act(delta);
    if (scrollingAction_ && !isScrolling()) {
        scrollingAction_.reset();
    }
}

} // namespace unciv::ui::components::widgets
