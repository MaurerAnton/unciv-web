#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/view/View.hpp"

#include <memory>
#include <stdexcept>

namespace unciv::view {

class GameView;

/**
 * Base class for [View]s that always know their [viewer] civilization and owning [gameView].
 *
 * Mirrors `com.unciv.view.GameBasedView<T>` 1:1.
 */
template <typename T>
class GameBasedView : public View<T> {
public:
    using WrappedType = typename View<T>::WrappedType;

    GameBasedView(WrappedType& wrappedRef,
                  logic::civilization::Civilization& viewerRef,
                  bool isSpectatorMode,
                  GameView& gameViewRef) noexcept
        : View<T>(wrappedRef, std::addressof(viewerRef), isSpectatorMode),
          gameView_(std::addressof(gameViewRef)) {}

    GameBasedView(WrappedType* wrappedPtr,
                  logic::civilization::Civilization* viewerPtr,
                  bool isSpectatorMode,
                  GameView* gameViewPtr) noexcept
        : View<T>(wrappedPtr, viewerPtr, isSpectatorMode), gameView_(gameViewPtr) {}

    GameBasedView(std::shared_ptr<WrappedType> ownedWrapped,
                  logic::civilization::Civilization& viewerRef,
                  bool isSpectatorMode,
                  GameView& gameViewRef) noexcept
        : View<T>(std::move(ownedWrapped), std::addressof(viewerRef), isSpectatorMode),
          gameView_(std::addressof(gameViewRef)) {}

    GameBasedView(WrappedType& wrappedRef,
                  logic::civilization::Civilization& viewerRef,
                  GameView& gameViewRef) noexcept
        : GameBasedView(wrappedRef, viewerRef, false, gameViewRef) {}

    GameBasedView(const GameBasedView&) = default;
    GameBasedView& operator=(const GameBasedView&) = default;
    GameBasedView(GameBasedView&&) noexcept = default;
    GameBasedView& operator=(GameBasedView&&) noexcept = default;
    ~GameBasedView() override = default;

    /** Returns the parent [GameView] reference (`open val gameView: GameView`). */
    virtual GameView& gameView() const {
        if (gameView_ == nullptr) {
            throw std::logic_error("GameBasedView::gameView is null");
        }
        return *gameView_;
    }

    virtual GameView& getGameView() const { return gameView(); }
    GameView* gameViewPtr() const noexcept { return gameView_; }
    GameView* getGameViewPtr() const noexcept { return gameView_; }

protected:
    /** Non-null viewer civilization (`override val viewer: Civilization`). */
    logic::civilization::Civilization& viewer() const {
        if (this->viewer_ == nullptr) {
            throw std::logic_error("GameBasedView::viewer is null");
        }
        return *this->viewer_;
    }

    logic::civilization::Civilization* viewerPtr() const noexcept { return this->viewer_; }

    GameView* gameView_ = nullptr;
};

} // namespace unciv::view
