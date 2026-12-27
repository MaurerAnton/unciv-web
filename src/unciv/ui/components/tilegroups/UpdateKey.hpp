#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>

namespace unciv::ui::components::tilegroups {

namespace detail {

template <typename T>
struct IsStdOptional : std::false_type {};

template <typename U>
struct IsStdOptional<std::optional<U>> : std::true_type {};

template <typename T>
inline constexpr bool is_std_optional_v = IsStdOptional<std::decay_t<T>>::value;

} // namespace detail

// Helpers for building a cheap change-detection hash of everything an update reads.
// Mirrors `com.unciv.ui.components.tilegroups.UpdateKey`.

/** Mixes a 32-bit integer into a running 64-bit hash key (`key * 31 + value`). */
std::int64_t mix(std::int64_t key, int value) noexcept;

/** Mixes a boolean (`1` if true, `0` if false) into a running 64-bit hash key. */
std::int64_t mix(std::int64_t key, bool value) noexcept;

/** Mixes a `std::nullptr_t` (contributes `0`) into a running 64-bit hash key. */
std::int64_t mix(std::int64_t key, std::nullptr_t) noexcept;

/** Mixes a pointer's identity hash (0 if null) into a running 64-bit hash key. */
template <typename T>
std::int64_t mix(std::int64_t key, const T* value) noexcept {
    if (value == nullptr) {
        return mix(key, 0);
    }
    return mix(key, static_cast<int>(std::hash<const T*>{}(value)));
}

/** Mixes any hashable non-bool/non-int/non-pointer/non-optional value into a 64-bit hash key. */
template <typename T>
    requires (!std::is_same_v<std::decay_t<T>, int> &&
              !std::is_same_v<std::decay_t<T>, bool> &&
              !std::is_same_v<std::decay_t<T>, std::nullptr_t> &&
              !std::is_pointer_v<std::decay_t<T>> &&
              !detail::is_std_optional_v<T>)
std::int64_t mix(std::int64_t key, const T& value) {
    return mix(key, static_cast<int>(std::hash<std::decay_t<T>>{}(value)));
}

/** Mixes an optional value (`0` if empty, otherwise mixes the contained value). */
template <typename T>
std::int64_t mix(std::int64_t key, const std::optional<T>& value) {
    if (!value.has_value()) {
        return mix(key, 0);
    }
    return mix(key, *value);
}

/**
 * Fluent builder accumulating a change-detection hash key via chained `.mix(...)` calls,
 * mirroring Kotlin's `1L.mix(a).mix(b)...` extension-method chains.
 */
class UpdateKeyBuilder {
public:
    explicit constexpr UpdateKeyBuilder(std::int64_t initial = 0) noexcept : key_(initial) {}

    template <typename T>
    UpdateKeyBuilder& mix(const T& value) {
        key_ = tilegroups::mix(key_, value);
        return *this;
    }

    constexpr std::int64_t value() const noexcept { return key_; }
    explicit constexpr operator std::int64_t() const noexcept { return key_; }

private:
    std::int64_t key_ = 0;
};

} // namespace unciv::ui::components::tilegroups
