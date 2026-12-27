#include "unciv/models/Counter.hpp"

#include <cstdint>
#include <string>

namespace unciv::models::detail {

int extractCounterJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        // LibGDX can serialize Counter values as floats; truncate toward zero like Kotlin .toInt().
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        const std::string s = elem.get<std::string>();
        if (auto asInt = gdx::str::toIntOrNull(s)) {
            return *asInt;
        }
        if (auto asDouble = gdx::str::toDoubleOrNull(s)) {
            return static_cast<int>(*asDouble);
        }
        return 0;
    }
    if (elem.is_object() && elem.contains("value")) {
        // Legacy LibGDX HashMap serialization wraps entries in {"class": ..., "value": n}.
        return extractCounterJsonInt(elem["value"]);
    }
    return 0;
}

} // namespace unciv::models::detail
