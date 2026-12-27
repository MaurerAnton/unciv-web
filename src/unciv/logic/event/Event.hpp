#pragma once

namespace unciv::logic::event {

/**
 * Base interface for all events dispatched through EventBus.
 *
 * Mirrors com.unciv.logic.event.Event. Subclasses (and intermediate event
 * interfaces, which should inherit virtually from Event when combined in
 * diamond hierarchies) inherit polymorphically so EventBus can dispatch
 * events to listeners of any base or concrete event type.
 */
class Event {
public:
    Event() = default;
    Event(const Event&) = default;
    Event& operator=(const Event&) = default;
    Event(Event&&) noexcept = default;
    Event& operator=(Event&&) noexcept = default;
    virtual ~Event();
};

} // namespace unciv::logic::event
