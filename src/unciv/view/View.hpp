#pragma once

#include "unciv/ForwardDecls.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace unciv::view {

/**
 * Type-erased non-template base mirroring Kotlin's `View<*>` check in `View.equals`.
 *
 * Allows any `View<T>` to compare identity against any other `View<U>` and exposes
 * protected `unwrap()` / `unwrapView()` access across the view hierarchy without exposing
 * `wrapped_` outside `View` subclasses.
 */
class ViewBase {
public:
    /**
     * Indicates whether we are really a spectator, "looking in" to the view of another civ.
     * In this case we should not be able to execute any state-changing action.
     */
    bool spectatorMode = false;

    virtual ~ViewBase() = default;

    /** Pointer identity of the wrapped object for cross-instantiation equality/hashing. */
    virtual const void* wrappedIdentity() const noexcept = 0;

    /** Hash code of the wrapped object, matching `wrapped.hashCode()`. */
    virtual std::size_t hashCode() const noexcept = 0;

    /** Structural/identity equality matching `other is View<*> && wrapped == other.wrapped`. */
    bool equals(const ViewBase& other) const noexcept {
        return wrappedIdentity() == other.wrappedIdentity();
    }

    bool operator==(const ViewBase& other) const noexcept { return equals(other); }
    bool operator!=(const ViewBase& other) const noexcept { return !equals(other); }

protected:
    /**
     * The civ we're viewing as.
     * Spectators can either be viewing as themselves (full view permissions) or as another civ,
     * in which case they will "see" only what that civ sees.
     * Null when there is no viewing civilization (e.g. map editor / civilopedia preview).
     */
    logic::civilization::Civilization* viewer_ = nullptr;

    explicit ViewBase(logic::civilization::Civilization* viewerPtr,
                      bool isSpectatorMode = false) noexcept
        : spectatorMode(isSpectatorMode), viewer_(viewerPtr) {}

    ViewBase(const ViewBase&) = default;
    ViewBase& operator=(const ViewBase&) = default;
    ViewBase(ViewBase&&) noexcept = default;
    ViewBase& operator=(ViewBase&&) noexcept = default;

    logic::civilization::Civilization* viewerPtr() const noexcept { return viewer_; }

    /**
     * Lets any `View` subclass read the wrapped object of any other `View<U>` (or any
     * standalone view class implementing `unwrap()` / `unwrapPtr()`), without exposing
     * `wrapped_` itself outside the view hierarchy.
     */
    template <typename ViewT>
    static decltype(auto) unwrapView(const ViewT& other) {
        if constexpr (std::is_base_of_v<ViewBase, ViewT>) {
            return other.wrapped();
        } else {
            return other.unwrap();
        }
    }

    template <typename ViewT>
    static decltype(auto) unwrapView(ViewT& other) {
        if constexpr (std::is_base_of_v<ViewBase, ViewT>) {
            return other.wrapped();
        } else {
            return other.unwrap();
        }
    }

    template <typename ViewT>
    static auto unwrapViewPtr(const ViewT& other) noexcept {
        if constexpr (std::is_base_of_v<ViewBase, ViewT>) {
            return other.wrappedPtr();
        } else {
            return const_cast<std::remove_const_t<std::remove_pointer_t<decltype(other.unwrapPtr())>>*>(
                other.unwrapPtr());
        }
    }

    template <typename ViewT>
    static auto unwrapViewPtr(const ViewT* other) noexcept
        -> decltype(ViewBase::unwrapViewPtr(*other)) {
        return other != nullptr ? ViewBase::unwrapViewPtr(*other) : nullptr;
    }

    template <typename ViewT>
    static auto unwrapViewPtr(ViewT* other) noexcept
        -> decltype(ViewBase::unwrapViewPtr(*other)) {
        return other != nullptr ? ViewBase::unwrapViewPtr(*other) : nullptr;
    }
};

/**
 * A View is the API a player has to the game; it defines allowed behavior for a player.
 * It allows players to access data and functions they have permission to access.
 *
 * Mirrors `com.unciv.view.View<T>` 1:1.
 *
 * Supports both non-owning references/pointers (`T&` / `T*`) and optional shared ownership
 * (`std::shared_ptr<T>`, e.g. for `PathingMapView` or cloned alternative `TileView`s).
 * Equality and hashing compare the underlying wrapped pointer identity, matching Kotlin's
 * reference semantics on game entities.
 */
template <typename T>
class View : public ViewBase {
public:
    using WrappedType = std::remove_pointer_t<T>;

    View(WrappedType& wrappedRef,
         logic::civilization::Civilization* viewerPtr,
         bool isSpectatorMode = false) noexcept
        : ViewBase(viewerPtr, isSpectatorMode), wrapped_(std::addressof(wrappedRef)) {}

    View(WrappedType* wrappedPtr,
         logic::civilization::Civilization* viewerPtr,
         bool isSpectatorMode = false) noexcept
        : ViewBase(viewerPtr, isSpectatorMode), wrapped_(wrappedPtr) {}

    View(std::shared_ptr<WrappedType> ownedWrapped,
         logic::civilization::Civilization* viewerPtr,
         bool isSpectatorMode = false) noexcept
        : ViewBase(viewerPtr, isSpectatorMode),
          ownedWrapped_(std::move(ownedWrapped)),
          wrapped_(ownedWrapped_.get()) {}

    View(const View&) = default;
    View& operator=(const View&) = default;
    View(View&&) noexcept = default;
    View& operator=(View&&) noexcept = default;
    ~View() override = default;

    const void* wrappedIdentity() const noexcept override {
        return static_cast<const void*>(wrapped_);
    }

    std::size_t hashCode() const noexcept override {
        return std::hash<const void*>{}(static_cast<const void*>(wrapped_));
    }

    /** Exact Kotlin equality: `other is View<*> && wrapped == other.wrapped`. */
    bool operator==(const View& other) const noexcept { return wrapped_ == other.wrapped_; }
    bool operator!=(const View& other) const noexcept { return wrapped_ != other.wrapped_; }

    template <typename U>
    bool operator==(const View<U>& other) const noexcept {
        return wrappedIdentity() == other.wrappedIdentity();
    }

    template <typename U>
    bool operator!=(const View<U>& other) const noexcept {
        return !(*this == other);
    }

protected:
    friend class ViewBase;

    /** Optional shared ownership anchor (used for owned `PathingMap` or cloned temporary `Tile`). */
    std::shared_ptr<WrappedType> ownedWrapped_;

    /** Non-owning pointer to the wrapped game-state object (`protected val wrapped: T`). */
    WrappedType* wrapped_ = nullptr;

    /** Direct access to the wrapped object within `View` subclasses (`protected val wrapped: T`). */
    WrappedType& wrapped() const {
        if (wrapped_ == nullptr) {
            throw std::logic_error("View::wrapped is null");
        }
        return *wrapped_;
    }

    WrappedType& wrappedRef() const { return wrapped(); }
    WrappedType* wrappedPtr() const noexcept { return wrapped_; }

    /**
     * Lets any [View] read the wrapped object of any other [View], without exposing
     * [wrapped_] itself outside the hierarchy.
     *
     * Mirrors `@Readonly protected fun <U> View<U>.unwrap(): U = wrapped`.
     */
    template <typename ViewT>
    static decltype(auto) unwrap(const ViewT& other) {
        return ViewBase::unwrapView(other);
    }

    template <typename ViewT>
    static auto unwrapPtr(const ViewT& other) noexcept {
        return ViewBase::unwrapViewPtr(other);
    }

    template <typename ViewT>
    static auto unwrapPtr(const ViewT* other) noexcept {
        return ViewBase::unwrapViewPtr(other);
    }

    virtual logic::civilization::Civilization* getViewerPtr() const noexcept { return viewer_; }
};

/** Hash functor for any `View<T>` based on wrapped identity. */
struct ViewHash {
    std::size_t operator()(const ViewBase& view) const noexcept { return view.hashCode(); }
};

/** Equality functor for any `View<T>` based on wrapped identity. */
struct ViewEqual {
    bool operator()(const ViewBase& lhs, const ViewBase& rhs) const noexcept {
        return lhs.equals(rhs);
    }
};

} // namespace unciv::view

namespace std {

template <typename T>
struct hash<unciv::view::View<T>> {
    std::size_t operator()(const unciv::view::View<T>& view) const noexcept {
        return view.hashCode();
    }
};

} // namespace std
