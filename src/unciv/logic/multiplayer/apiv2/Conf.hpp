#pragma once

#include "gdx/KotlinCompat.hpp"

#include <chrono>
#include <cstdint>

namespace unciv::logic::multiplayer::apiv2 {

/** Name of the session cookie returned and expected by the server. */
inline constexpr const char* SESSION_COOKIE_NAME = "id";

/** Default value for max number of players in a lobby if no other value is set. */
inline constexpr int DEFAULT_LOBBY_MAX_PLAYERS = 32;

/** Default ping frequency for outgoing WebSocket connection in seconds. */
inline constexpr gdx::Duration DEFAULT_WEBSOCKET_PING_FREQUENCY =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(15));

/** Default session timeout expected from multiplayer servers (unreliable). */
inline constexpr gdx::Duration DEFAULT_SESSION_TIMEOUT =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(15));

/** Default cache expiry timeout to indicate that certain data needs to be re-fetched. */
inline constexpr gdx::Duration DEFAULT_CACHE_EXPIRY =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(30));

/** Default timeout for a single request (milliseconds). */
inline constexpr std::int64_t DEFAULT_REQUEST_TIMEOUT = 10000LL;

/** Default timeout for connecting to a remote server (milliseconds). */
inline constexpr std::int64_t DEFAULT_CONNECT_TIMEOUT = 5000LL;

/** Default timeout for a single WebSocket PING-PONG roundtrip. */
inline constexpr gdx::Duration DEFAULT_WEBSOCKET_PING_TIMEOUT =
    std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(10));

} // namespace unciv::logic::multiplayer::apiv2
