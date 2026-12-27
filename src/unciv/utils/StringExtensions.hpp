#pragma once

#include "unciv/utils/Randomness.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace unciv::utils {

/**
 * Tries to convert a string to a valid UUID and returns std::nullopt upon failure.
 */
std::optional<UUID> toUUIDOrNull(std::string_view str) noexcept;

/**
 * Checks if a string is a valid UUID.
 */
bool isUUID(std::string_view str) noexcept;

/**
 * Determines whether the application is running from a packaged release distribution
 * (mirrors JVM package specificationVersion check for desktop:dist JAR builds).
 * Native C++ / WebAssembly builds return false unless compiled with UNCIV_DIST_BUILD.
 */
bool isRunFromJar() noexcept;

template <typename T>
inline bool isRunFromJar(const T& obj) noexcept {
    (void)obj;
    return isRunFromJar();
}

} // namespace unciv::utils
