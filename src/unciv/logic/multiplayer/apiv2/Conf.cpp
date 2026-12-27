#include "unciv/logic/multiplayer/apiv2/Conf.hpp"

namespace unciv::logic::multiplayer::apiv2 {

static_assert(DEFAULT_LOBBY_MAX_PLAYERS == 32);
static_assert(DEFAULT_WEBSOCKET_PING_FREQUENCY.count() == 15000);
static_assert(DEFAULT_SESSION_TIMEOUT.count() == 900000);
static_assert(DEFAULT_CACHE_EXPIRY.count() == 1800000);
static_assert(DEFAULT_REQUEST_TIMEOUT == 10000LL);
static_assert(DEFAULT_CONNECT_TIMEOUT == 5000LL);
static_assert(DEFAULT_WEBSOCKET_PING_TIMEOUT.count() == 10000);

} // namespace unciv::logic::multiplayer::apiv2
