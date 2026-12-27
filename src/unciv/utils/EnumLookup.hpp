#pragma once

#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::utils {

/**
 * Immutable lookup table mapping string keys to enum values in insertion order.
 * Mirrors com.unciv.utils.EnumLookup<E>.
 */
template <typename E>
class EnumLookup {
    static_assert(std::is_enum_v<E>, "EnumLookup requires an enum type");

public:
    using KeyFn = std::function<std::string(E)>;

    EnumLookup() = default;

    template <typename Container>
    EnumLookup(const Container& values, KeyFn keyFn) {
        for (const auto& value : values) {
            valuesAsMap_.insertOrAssign(keyFn(value), value);
        }
    }

    EnumLookup(std::initializer_list<E> values, KeyFn keyFn) {
        for (const auto& value : values) {
            valuesAsMap_.insertOrAssign(keyFn(value), value);
        }
    }

    EnumLookup(std::initializer_list<std::pair<std::string, E>> entries) {
        for (const auto& entry : entries) {
            valuesAsMap_.insertOrAssign(entry.first, entry.second);
        }
    }

    virtual ~EnumLookup() = default;

    /** Returns the enum constant matching name, or std::nullopt if absent. */
    std::optional<E> safeValueOf(std::string_view name) const {
        const E* ptr = valuesAsMap_.getPtr(std::string(name));
        if (ptr == nullptr) return std::nullopt;
        return *ptr;
    }

    /** Returns true if name is a valid key in this lookup table. */
    bool isValid(std::string_view name) const {
        return valuesAsMap_.contains(std::string(name));
    }

    /** Returns all registered key names in insertion order. */
    std::vector<std::string> names() const {
        return valuesAsMap_.keys();
    }

    /** Returns all registered enum values in insertion order. */
    std::vector<E> values() const {
        return valuesAsMap_.values();
    }

    /** Returns the underlying insertion-order-preserving map. */
    const gdx::OrderedMap<std::string, E>& asMap() const noexcept {
        return valuesAsMap_;
    }

    std::size_t size() const noexcept {
        return valuesAsMap_.size();
    }

private:
    gdx::OrderedMap<std::string, E> valuesAsMap_;
};

} // namespace unciv::utils
