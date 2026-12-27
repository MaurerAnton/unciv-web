#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/view/GameBasedView.hpp"

#include <memory>

namespace unciv::view {

/**
 * Base class for [GameBasedView]s that represent something owned by a specific civ
 * (a city, a unit, a spy, etc.).
 *
 * Mirrors `com.unciv.view.OwnedView<T>` 1:1.
 */
template <typename T>
class OwnedView : public GameBasedView<T> {
public:
    using WrappedType = typename GameBasedView<T>::WrappedType;

    OwnedView(WrappedType& wrappedRef,
              logic::civilization::Civilization& viewerRef,
              bool isSpectatorMode,
              GameView& gameViewRef) noexcept
        : GameBasedView<T>(wrappedRef, viewerRef, isSpectatorMode, gameViewRef) {}

    OwnedView(WrappedType* wrappedPtr,
              logic::civilization::Civilization* viewerPtr,
              bool isSpectatorMode,
              GameView* gameViewPtr) noexcept
        : GameBasedView<T>(wrappedPtr, viewerPtr, isSpectatorMode, gameViewPtr) {}

    OwnedView(std::shared_ptr<WrappedType> ownedWrapped,
              logic::civilization::Civilization& viewerRef,
              bool isSpectatorMode,
              GameView& gameViewRef) noexcept
        : GameBasedView<T>(std::move(ownedWrapped), viewerRef, isSpectatorMode, gameViewRef) {}

    OwnedView(WrappedType& wrappedRef,
              logic::civilization::Civilization& viewerRef,
              GameView& gameViewRef) noexcept
        : GameBasedView<T>(wrappedRef, viewerRef, false, gameViewRef) {}

    OwnedView(const OwnedView&) = default;
    OwnedView& operator=(const OwnedView&) = default;
    OwnedView(OwnedView&&) noexcept = default;
    OwnedView& operator=(OwnedView&&) noexcept = default;
    ~OwnedView() override = default;

    /**
     * Returns the owning civilization of the wrapped entity.
     * Mirrors `@Readonly internal abstract fun owner(): Civilization`.
     */
    virtual logic::civilization::Civilization& owner() const = 0;

    /**
     * Returns `true` iff the wrapped entity is owned by the viewer civilization
     * (reference identity `owner() === viewer`).
     * Mirrors `@Readonly fun isOwnedByViewer(): Boolean = owner() === viewer`.
     */
    bool isOwnedByViewer() const noexcept {
        return this->viewer_ != nullptr && std::addressof(owner()) == this->viewer_;
    }
};

} // namespace unciv::view
