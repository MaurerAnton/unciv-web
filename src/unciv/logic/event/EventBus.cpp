#include "unciv/logic/event/EventBus.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <unordered_set>

namespace unciv::logic::event {

namespace {

/**
 * Strong-reference snapshot of a listener pair created during dispatch so that
 * handlers and filters cannot expire while being evaluated and invoked.
 * Mirrors EventBus.kt's private EventListener<T>.
 */
struct EventListener {
    std::shared_ptr<EventBus::ErasedEventHandler> eventHandler;
    std::shared_ptr<EventBus::ErasedEventFilter> filter;
};

/**
 * Weak-reference storage kept by EventBus to allow automatic cleanup when the
 * owning EventReceiver releases or destroys its listeners.
 * Mirrors EventBus.kt's private EventListenerWeakReference<T>.
 */
struct EventListenerWeakReference {
    std::weak_ptr<EventBus::ErasedEventHandler> eventHandler;
    std::weak_ptr<EventBus::ErasedEventFilter> filter;
};

struct ListenerBucket {
    EventBus::TypeMatcher matches;
    std::vector<EventListenerWeakReference> listeners;
};

struct EventBusState {
    std::mutex mutex;
    std::unordered_map<std::type_index, ListenerBucket> listeners;
    std::unordered_map<std::type_index, std::vector<std::type_index>> explicitSuperClasses;

    EventBusState() = default;
    ~EventBusState() { isDestroyed().store(true, std::memory_order_release); }

    static std::atomic<bool>& isDestroyed() {
        static std::atomic<bool> destroyed{false};
        return destroyed;
    }
};

EventBusState& busState() {
    static auto* state = new EventBusState();
    return *state;
}

void collectExplicitSuperClasses(
    const std::unordered_map<std::type_index, std::vector<std::type_index>>& superMap,
    std::type_index current,
    std::unordered_set<std::type_index>& visited,
    std::vector<std::type_index>& out) {
    auto it = superMap.find(current);
    if (it == superMap.end()) return;
    for (const auto& baseType : it->second) {
        if (visited.insert(baseType).second) {
            collectExplicitSuperClasses(superMap, baseType, visited, out);
            out.push_back(baseType);
        }
    }
}

/**
 * Determines all registered event class buckets that should be notified when
 * an instance of the given runtime event is dispatched (base classes/interfaces
 * first, followed by the concrete event class).
 * Mirrors EventBus.kt's getClassesToListenTo / getSuperClasses.
 */
std::vector<std::type_index> getClassesToListenTo(const EventBusState& state, const Event& event) {
    const std::type_index runtimeType(typeid(event));
    std::vector<std::type_index> classes;
    std::unordered_set<std::type_index> seen;

    // 1. Add explicitly registered superclasses (depth-first, base-most first).
    collectExplicitSuperClasses(state.explicitSuperClasses, runtimeType, seen, classes);

    // 2. Discover any active listener bucket whose subscribed type is a base
    //    class or interface of the runtime event via polymorphic dynamic_cast.
    for (const auto& [bucketType, bucket] : state.listeners) {
        if (bucketType == runtimeType) continue;
        if (seen.contains(bucketType)) continue;
        if (bucket.matches && bucket.matches(event)) {
            seen.insert(bucketType);
            classes.push_back(bucketType);
        }
    }

    // 3. Always include the concrete runtime event class itself last,
    //    matching Kotlin's `getSuperClasses(eventClass) + eventClass`.
    if (seen.insert(runtimeType).second) {
        classes.push_back(runtimeType);
    }

    return classes;
}

/**
 * Removes all expired weak listener references from a bucket and returns
 * strong snapshots of the listeners that are still active.
 * Mirrors EventBus.kt's updateActiveListeners.
 */
std::vector<EventListener> updateActiveListeners(ListenerBucket& bucket) {
    std::vector<EventListener> active;
    active.reserve(bucket.listeners.size());

    auto it = bucket.listeners.begin();
    while (it != bucket.listeners.end()) {
        auto lockedHandler = it->eventHandler.lock();
        if (!lockedHandler) {
            // Handler expired; prune to prevent weak-listener memory leaks.
            it = bucket.listeners.erase(it);
        } else {
            active.push_back(EventListener{std::move(lockedHandler), it->filter.lock()});
            ++it;
        }
    }

    return active;
}

/**
 * Collects a deduplicated, insertion-ordered list of active listeners across
 * all matching event class buckets. Mirrors EventBus.kt's getListeners.
 */
std::vector<EventListener> getListeners(EventBusState& state, const Event& event) {
    const std::vector<std::type_index> classesToListenTo = getClassesToListenTo(state, event);

    std::vector<EventListener> result;
    std::unordered_set<const EventBus::ErasedEventHandler*> seenHandlers;

    for (const auto& classToListenTo : classesToListenTo) {
        auto bucketIt = state.listeners.find(classToListenTo);
        if (bucketIt == state.listeners.end()) continue;

        std::vector<EventListener> active = updateActiveListeners(bucketIt->second);
        for (auto& listener : active) {
            if (seenHandlers.insert(listener.eventHandler.get()).second) {
                result.push_back(std::move(listener));
            }
        }
        if (bucketIt->second.listeners.empty()) {
            state.listeners.erase(bucketIt);
        }
    }

    return result;
}

} // namespace

// --- EventBus ---

void EventBus::sendImpl(const Event& event) {
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return;

    std::vector<EventListener> eventListeners;
    {
        auto& state = busState();
        std::lock_guard<std::mutex> lock(state.mutex);
        eventListeners = getListeners(state, event);
    }

    // Invoke handlers outside the mutex so listeners may safely call send(),
    // receive(), or stopReceiving() re-entrantly without deadlock.
    for (const auto& listener : eventListeners) {
        if (!listener.filter || (*listener.filter)(event)) {
            (*listener.eventHandler)(event);
        }
    }
}

void EventBus::registerListener(std::type_index eventType,
                                TypeMatcher matcher,
                                const std::shared_ptr<ErasedEventHandler>& eventHandler,
                                const std::shared_ptr<ErasedEventFilter>& filter) {
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return;
    auto& state = busState();
    std::lock_guard<std::mutex> lock(state.mutex);
    auto& bucket = state.listeners[eventType];
    if (!bucket.matches) {
        bucket.matches = std::move(matcher);
    }
    bucket.listeners.push_back(EventListenerWeakReference{eventHandler, filter});
}

void EventBus::registerSuperClassImpl(std::type_index derivedType, std::type_index baseType) {
    if (derivedType == baseType) return;
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return;
    auto& state = busState();
    std::lock_guard<std::mutex> lock(state.mutex);
    auto& supers = state.explicitSuperClasses[derivedType];
    if (std::find(supers.begin(), supers.end(), baseType) == supers.end()) {
        supers.push_back(baseType);
    }
}

void EventBus::cleanUp(
    const std::unordered_map<std::type_index, std::vector<std::shared_ptr<ErasedEventHandler>>>&
        eventHandlers) {
    if (eventHandlers.empty()) return;
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return;

    auto& state = busState();
    std::lock_guard<std::mutex> lock(state.mutex);

    for (const auto& [eventType, toRemove] : eventHandlers) {
        auto bucketIt = state.listeners.find(eventType);
        if (bucketIt == state.listeners.end()) continue;

        std::unordered_set<const ErasedEventHandler*> removeSet;
        removeSet.reserve(toRemove.size());
        for (const auto& ptr : toRemove) {
            if (ptr) removeSet.insert(ptr.get());
        }

        auto& registered = bucketIt->second.listeners;
        registered.erase(
            std::remove_if(registered.begin(), registered.end(),
                           [&removeSet](const EventListenerWeakReference& ref) {
                               auto locked = ref.eventHandler.lock();
                               return !locked || removeSet.contains(locked.get());
                           }),
            registered.end());

        if (registered.empty()) {
            state.listeners.erase(bucketIt);
        }
    }
}

void EventBus::clear() {
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return;
    auto& state = busState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.listeners.clear();
    state.explicitSuperClasses.clear();
}

std::size_t EventBus::activeListenerCount() {
    if (EventBusState::isDestroyed().load(std::memory_order_acquire)) return 0;
    auto& state = busState();
    std::lock_guard<std::mutex> lock(state.mutex);
    std::size_t total = 0;
    for (auto it = state.listeners.begin(); it != state.listeners.end();) {
        auto active = updateActiveListeners(it->second);
        total += active.size();
        if (it->second.listeners.empty()) {
            it = state.listeners.erase(it);
        } else {
            ++it;
        }
    }
    return total;
}

// --- EventReceiver ---

EventReceiver::~EventReceiver() {
    stopReceiving();
}

EventReceiver::EventReceiver(EventReceiver&& other) noexcept
    : eventHandlers_(std::move(other.eventHandlers_)), filters_(std::move(other.filters_)) {
    other.eventHandlers_.clear();
    other.filters_.clear();
}

EventReceiver& EventReceiver::operator=(EventReceiver&& other) noexcept {
    if (this == &other) return *this;
    stopReceiving();
    eventHandlers_ = std::move(other.eventHandlers_);
    filters_ = std::move(other.filters_);
    other.eventHandlers_.clear();
    other.filters_.clear();
    return *this;
}

void EventReceiver::stopReceiving() {
    EventBus::cleanUp(eventHandlers_);
    eventHandlers_.clear();
    filters_.clear();
}

std::size_t EventReceiver::handlerCount() const noexcept {
    std::size_t total = 0;
    for (const auto& [typeKey, list] : eventHandlers_) {
        (void)typeKey;
        total += list.size();
    }
    return total;
}

} // namespace unciv::logic::event
