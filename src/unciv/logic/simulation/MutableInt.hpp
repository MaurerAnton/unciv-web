#pragma once

#include <iosfwd>
#include <string>

namespace unciv::logic::simulation {

/**
 * Mutable integer box used to accumulate simulation counters in maps without re-hashing.
 *
 * Mirrors `com.unciv.logic.simulation.MutableInt` 1:1.
 */
class MutableInt {
public:
    int value = 0;

    explicit MutableInt(int initialValue = 0) noexcept : value(initialValue) {}

    void inc() noexcept { ++value; }
    int get() const noexcept { return value; }
    void set(int newValue) noexcept { value = newValue; }
    void add(int addend) noexcept { value += addend; }

    /** Returns the localized numeric representation (`value.tr()`). */
    std::string toString() const;

    bool operator==(const MutableInt& other) const noexcept { return value == other.value; }
    bool operator!=(const MutableInt& other) const noexcept { return value != other.value; }
};

std::ostream& operator<<(std::ostream& os, const MutableInt& v);

} // namespace unciv::logic::simulation
