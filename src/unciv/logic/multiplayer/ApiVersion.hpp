#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/UncivKtor.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer {

/**
 * Determines the version of a remote multiplayer server API implementation.
 *
 * - `APIv0` references DropBox (no additional server features).
 * - `APIv1` references the built-in UncivServer implementation and compatible servers
 *   exposing `/isalive` (with optional `ServerFeatureSet` JSON).
 * - `APIv2` references the extended REST + WebSocket API exposing `/api/version`.
 *
 * Mirrors `com.unciv.logic.multiplayer.ApiVersion` 1:1.
 */
enum class ApiVersion {
    APIv0,
    APIv1,
    APIv2
};

inline constexpr std::size_t API_VERSION_COUNT = 3;

/**
 * Companion utilities, server auto-detection, and serialization helpers for [ApiVersion].
 *
 * Mirrors `com.unciv.logic.multiplayer.ApiVersion.Companion` 1:1.
 */
class ApiVersionUtil {
public:
    /** Mirrors `apiv2.DEFAULT_CONNECT_TIMEOUT` (5000 ms). */
    static constexpr std::int64_t DEFAULT_CONNECT_TIMEOUT_MS = 5000;

    /**
     * Optional runtime hooks allowing higher layers (e.g. `apiv2::UncivNetworkException`
     * or custom HTTP transports) to customize detection without circular dependencies.
     */
    struct RuntimeHooks {
        /**
         * Invoked when `detect(..., suppress = false)` fails due to a network error.
         * Should throw the appropriate network exception (e.g. `apiv2::UncivNetworkException`).
         * When unset, `detect` throws `logic::UncivShowableException`.
         */
        std::function<void(std::exception_ptr cause)> throwNetworkException;

        /**
         * Optional direct HTTP transport override for `detect`.
         * When unset, `detect` executes through a dedicated `logic::HttpClient`
         * backed by `UncivKtor::executeSingleHop` / `gdx::Gdx::net()`.
         */
        logic::UncivKtor::HttpTransport httpTransport;
    };

    static const std::array<ApiVersion, API_VERSION_COUNT>& entries();
    static const std::array<ApiVersion, API_VERSION_COUNT>& values();
    static const std::string& name(ApiVersion version);
    static int ordinal(ApiVersion version) noexcept;
    static ApiVersion valueOf(std::string_view versionName);
    static std::optional<ApiVersion> safeValueOf(std::string_view versionName);
    static bool isValid(std::string_view versionName);
    static const gdx::OrderedSet<std::string>& names();

    /**
     * Checks the remote server API version by probing [baseUrl] without side-effects.
     *
     * 1. Returns `ApiVersion::APIv0` immediately if [baseUrl] equals
     *    `Constants::dropboxMultiplayerServer`.
     * 2. Probes `GET /isalive`. On 2xx whose body starts with `"true"` or deserializes
     *    as `ServerFeatureSet`, returns `ApiVersion::APIv1`.
     * 3. Probes `GET /api/version`. On 2xx whose body deserializes as `VersionResponse`
     *    (`{"version": <int>}`), returns `ApiVersion::APIv2`.
     * 4. On network failures, suppresses and returns `std::nullopt` when [suppress] is true,
     *    or throws a network exception when [suppress] is false.
     */
    static std::optional<ApiVersion> detect(
        const std::string& baseUrl,
        bool suppress = true,
        std::optional<std::int64_t> timeout = std::nullopt);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static nlohmann::json toJson(ApiVersion version);
    static ApiVersion fromJson(const nlohmann::json& j);
};

/** Convenience free-function alias for `ApiVersionUtil::detect`. */
std::optional<ApiVersion> detectApiVersion(
    const std::string& baseUrl,
    bool suppress = true,
    std::optional<std::int64_t> timeout = std::nullopt);

std::ostream& operator<<(std::ostream& os, ApiVersion version);
void to_json(nlohmann::json& j, ApiVersion version);
void from_json(const nlohmann::json& j, ApiVersion& version);

} // namespace unciv::logic::multiplayer
