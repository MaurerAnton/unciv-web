#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace unciv::ui::components::input {

/** Callback invoked when an actor activation fires. Mirrors Kotlin `typealias ActivationAction = () -> Unit`. */
using ActivationAction = std::function<void()>;

/**
 * Maps each [ActivationTypes] entry to an ordered list of [ActivationAction] callbacks
 * together with the [models::UncivSound] played on activation.
 *
 * Mirrors `com.unciv.ui.components.input.ActivationActionMap` 1:1.
 */
class ActivationActionMap {
public:
    /**
     * Ordered list of activation callbacks sharing an activation sound.
     * Mirrors `ActivationActionMap.ActivationActionList`.
     */
    class ActivationActionList {
    public:
        explicit ActivationActionList(models::UncivSound activationSound = models::UncivSound::Silent)
            : sound(std::move(activationSound)) {}

        models::UncivSound sound;

        void add(ActivationAction action) {
            if (action) {
                actions_.push_back(std::move(action));
            }
        }

        bool isEmpty() const noexcept { return actions_.empty(); }
        bool isNotEmpty() const noexcept { return !actions_.empty(); }
        std::size_t size() const noexcept { return actions_.size(); }
        void clear() { actions_.clear(); }

        std::vector<ActivationAction> toList() const { return actions_; }
        const std::vector<ActivationAction>& items() const noexcept { return actions_; }
        std::vector<ActivationAction>& items() noexcept { return actions_; }

        auto begin() noexcept { return actions_.begin(); }
        auto end() noexcept { return actions_.end(); }
        auto begin() const noexcept { return actions_.begin(); }
        auto end() const noexcept { return actions_.end(); }

    private:
        std::vector<ActivationAction> actions_;
    };

    using MapType = gdx::OrderedMap<ActivationTypes, ActivationActionList>;
    using iterator = MapType::iterator;
    using const_iterator = MapType::const_iterator;

    ActivationActionMap() = default;

    /**
     * Registers [action] for [type] (and, unless [noEquivalence] is true, all equivalent
     * activation types such as Tap <-> Keystroke and Longpress <-> RightClick).
     */
    void add(ActivationTypes type,
             const models::UncivSound& sound,
             bool noEquivalence = false,
             ActivationAction action = nullptr);

    /** Removes all activation actions registered under [type]. */
    void clear(ActivationTypes type);

    /**
     * Removes all activation actions registered under [type] and, unless [noEquivalence]
     * is true, all equivalent activation types.
     */
    void clear(ActivationTypes type, bool noEquivalence);

    /** Removes all gesture-based activation actions (`ActivationTypesUtil::gestures()`). */
    void clearGestures();

    /** Removes all entries from the map. */
    void clearAll() { map_.clear(); }

    /** Returns true if any registered [ActivationTypes] entry has at least one action. */
    bool isNotEmpty() const;

    /** Returns true if no registered [ActivationTypes] entry has any action. */
    bool isEmpty() const { return !isNotEmpty(); }

    bool containsKey(ActivationTypes type) const { return map_.contains(type); }

    ActivationActionList* get(ActivationTypes type) { return map_.getPtr(type); }
    const ActivationActionList* get(ActivationTypes type) const { return map_.getPtr(type); }

    const ActivationActionList* operator[](ActivationTypes type) const { return get(type); }
    ActivationActionList* operator[](ActivationTypes type) { return get(type); }

    /**
     * Plays the associated sound (on the GL thread if not [models::UncivSound::Silent]) and
     * invokes a snapshot copy of all callbacks registered for [type].
     *
     * @return `true` if at least one action was registered and executed, `false` otherwise.
     */
    bool activate(ActivationTypes type);

    iterator begin() { return map_.begin(); }
    iterator end() { return map_.end(); }
    const_iterator begin() const { return map_.begin(); }
    const_iterator end() const { return map_.end(); }

private:
    ActivationActionList& getOrPut(ActivationTypes type, const models::UncivSound& sound);

    MapType map_;
};

} // namespace unciv::ui::components::input
