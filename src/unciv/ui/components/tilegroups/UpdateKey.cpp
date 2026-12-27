#include "unciv/ui/components/tilegroups/UpdateKey.hpp"

namespace unciv::ui::components::tilegroups {

std::int64_t mix(std::int64_t key, int value) noexcept {
    return key * 31 + static_cast<std::int64_t>(value);
}

std::int64_t mix(std::int64_t key, bool value) noexcept {
    return mix(key, value ? 1 : 0);
}

std::int64_t mix(std::int64_t key, std::nullptr_t) noexcept {
    return mix(key, 0);
}

} // namespace unciv::ui::components::tilegroups
