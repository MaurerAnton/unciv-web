#include "unciv/utils/StringExtensions.hpp"

namespace unciv::utils {

std::optional<UUID> toUUIDOrNull(std::string_view str) noexcept {
    return UUID::tryFromString(str);
}

bool isUUID(std::string_view str) noexcept {
    return toUUIDOrNull(str).has_value();
}

bool isRunFromJar() noexcept {
#ifdef UNCIV_DIST_BUILD
    return true;
#else
    return false;
#endif
}

} // namespace unciv::utils
