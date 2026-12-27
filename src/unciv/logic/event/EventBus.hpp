#pragma once

#include "unciv/logic/event/Event.hpp"

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::event {

class EventReceiver;

/**
 * The heart of the event system. Significant game events are sent and received here.
 *
 * Mirrors com.unciv.logic.event.EventBus.
 *
 * Use EventBus::send(...) to dispatch events and EventReceiver::receive<T>(...)
 * to subscribe to events of type T and any subclass of T.
 *
 * Only use this for events that are relevant to a wide variety of modules or
 * significantly affect game state (e.g. multiplayer updates, viewport changes).
 * Dispatch events from the main/render thread for predictable ordering.
 */
class EventBus {
    friend class ::unciv::logic::event::EventReceiver;

public:
    /** Alias matching Kotlin's nested EventBus.EventReceiver qualification. */
    using EventReceiver = ::unciv::logic::event::EventReceiver;

    using ErasedEventHandler = std::function<void(const Event&)>;
    using ErasedEventFilter = std::function<bool(const Event&)>;
    using TypeMatcher = std::function<bool(const Event&)>;

    EventBus() = delete;

    /**
     * Dispatches an event to all active listeners whose subscribed event type
     * matches the runtime type of the event or any of its base classes/interfaces,
     * notifying each matching listener at most once if its optional filter passes.
     */
    template <typename T = Event>
        requires std::derived_from<std::remove_cvref_t<T>, Event>
    static void send(const T& event) {
        sendImpl(static_cast<const Event&>(event));
    }

    /**
     * Explicitly registers an inheritance edge Derived -> Base in the event
     * hierarchy table. Automatic polymorphic dispatch via RTTI/dynamic_cast
     * already handles all public inheritance hierarchies (including multi-level
     * and virtual/diamond inheritance) without requiring explicit registration.
     */
    template <typename Derived, typename Base>
        requires std::derived_from<Derived, Base> && std::derived_from<Base, Event>
    static void registerSuperClass() {
        registerSuperClassImpl(std::type_index(typeid(Derived)), std::type_index(typeid(Base)));
    }

    /** Removes all registered listener references and superclass cache entries. */
    static void clear();

    /** Prunes expired listeners and returns the count of currently active listeners. */
    static std::size_t activeListenerCount();

private:
    static void sendImpl(const Event& event);

    static void registerListener(std::type_index eventType,
                                 TypeMatcher matcher,
                                 const std::shared_ptr<ErasedEventHandler>& eventHandler,
                                 const std::shared_ptr<ErasedEventFilter>& filter);

    static void registerSuperClassImpl(std::type_index derivedType, std::type_index baseType);

    static void cleanUp(
        const std::unordered_map<std::type_index, std::vector<std::shared_ptr<ErasedEventHandler>>>&
            eventHandlers);
};

/**
 * Used to receive events from EventBus while owning listener lifetimes.
 *
 * Mirrors com.unciv.logic.event.EventBus.EventReceiver.
 *
 * EventBus stores std::weak_ptr references to handlers and filters owned by
 * EventReceiver. Calling stopReceiving() immediately unregisters all listeners;
 * destroying the EventReceiver also deterministically calls stopReceiving() and
 * releases all owned listener references so no stale callbacks can ever fire.
 */
class EventReceiver {
public:
    EventReceiver() = default;
    ~EventReceiver();

    EventReceiver(const EventReceiver&) = delete;
    EventReceiver& operator=(const EventReceiver&) = delete;

    EventReceiver(EventReceiver&& other) noexcept;
    EventReceiver& operator=(EventReceiver&& other) noexcept;

    /**
     * Subscribes to events of type T and all subclasses of T without a filter.
     * The handler may accept either (const T&) or no arguments ().
     */
    template <typename T, typename Handler>
        requires std::derived_from<T, Event> &&
                 (std::invocable<std::decay_t<Handler>&, const T&> ||
                  std::invocable<std::decay_t<Handler>&>)
    void receive(Handler&& eventHandler) {
        if constexpr (std::same_as<std::decay_t<Handler>, std::function<void(const T&)>> ||
                      std::same_as<std::decay_t<Handler>, std::function<void()>>) {
            if (!eventHandler) return;
        }
        if constexpr (std::is_pointer_v<std::decay_t<Handler>>) {
            if (eventHandler == nullptr) return;
        }

        auto handlerPtr = makeHandler<T>(std::forward<Handler>(eventHandler));
        registerOwned<T>(std::move(handlerPtr), nullptr);
    }

    /**
     * Subscribes to events of type T and all subclasses of T with an explicit
     * null filter, mirroring Kotlin's filter: ((T) -> Boolean)? = null.
     */
    template <typename T, typename Handler>
        requires std::derived_from<T, Event> &&
                 (std::invocable<std::decay_t<Handler>&, const T&> ||
                  std::invocable<std::decay_t<Handler>&>)
    void receive(std::nullptr_t, Handler&& eventHandler) {
        receive<T>(std::forward<Handler>(eventHandler));
    }

    /**
     * Subscribes to events of type T and all subclasses of T with a predicate filter.
     * The filter receives (const T&) and returns bool; the handler may accept
     * either (const T&) or no arguments ().
     */
    template <typename T, typename Filter, typename Handler>
        requires std::derived_from<T, Event> &&
                 std::predicate<std::decay_t<Filter>&, const T&> &&
                 (std::invocable<std::decay_t<Handler>&, const T&> ||
                  std::invocable<std::decay_t<Handler>&>)
    void receive(Filter&& filter, Handler&& eventHandler) {
        if constexpr (std::same_as<std::decay_t<Filter>, std::function<bool(const T&)>>) {
            if (!filter) {
                receive<T>(std::forward<Handler>(eventHandler));
                return;
            }
        }
        if constexpr (std::is_pointer_v<std::decay_t<Filter>>) {
            if (filter == nullptr) {
                receive<T>(std::forward<Handler>(eventHandler));
                return;
            }
        }

        if constexpr (std::same_as<std::decay_t<Handler>, std::function<void(const T&)>> ||
                      std::same_as<std::decay_t<Handler>, std::function<void()>>) {
            if (!eventHandler) return;
        }
        if constexpr (std::is_pointer_v<std::decay_t<Handler>>) {
            if (eventHandler == nullptr) return;
        }

        auto filterPtr = std::make_shared<EventBus::ErasedEventFilter>(
            [pred = std::forward<Filter>(filter)](const Event& event) mutable -> bool {
                const T* typed = dynamic_cast<const T*>(&event);
                if (!typed) return false;
                return static_cast<bool>(pred(*typed));
            });

        auto handlerPtr = makeHandler<T>(std::forward<Handler>(eventHandler));
        registerOwned<T>(std::move(handlerPtr), std::move(filterPtr));
    }

    /** Stops receiving all events and cleans up all registered listeners on EventBus. */
    void stopReceiving();

    std::size_t handlerCount() const noexcept;
    std::size_t filterCount() const noexcept { return filters_.size(); }

    const std::unordered_map<std::type_index,
                             std::vector<std::shared_ptr<EventBus::ErasedEventHandler>>>&
    eventHandlers() const noexcept {
        return eventHandlers_;
    }

    const std::vector<std::shared_ptr<EventBus::ErasedEventFilter>>& filters() const noexcept {
        return filters_;
    }

private:
    template <typename T, typename Handler>
    static std::shared_ptr<EventBus::ErasedEventHandler> makeHandler(Handler&& eventHandler) {
        return std::make_shared<EventBus::ErasedEventHandler>(
            [fn = std::forward<Handler>(eventHandler)](const Event& event) mutable {
                const T* typed = dynamic_cast<const T*>(&event);
                if (!typed) return;
                if constexpr (std::invocable<std::decay_t<Handler>&, const T&>) {
                    fn(*typed);
                } else {
                    fn();
                }
            });
    }

    template <typename T>
    void registerOwned(std::shared_ptr<EventBus::ErasedEventHandler> handlerPtr,
                       std::shared_ptr<EventBus::ErasedEventFilter> filterPtr) {
        const std::type_index eventType(typeid(T));
        if (filterPtr) {
            filters_.push_back(filterPtr);
        }
        eventHandlers_[eventType].push_back(handlerPtr);

        EventBus::registerListener(
            eventType,
            [](const Event& event) -> bool { return dynamic_cast<const T*>(&event) != nullptr; },
            handlerPtr,
            filterPtr);
    }

    std::unordered_map<std::type_index, std::vector<std::shared_ptr<EventBus::ErasedEventHandler>>>
        eventHandlers_;
    std::vector<std::shared_ptr<EventBus::ErasedEventFilter>> filters_;
};

} // namespace unciv::logic::event
