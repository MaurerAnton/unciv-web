#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"

#include <utility>

namespace unciv::logic::multiplayer::apiv2 {

UncivNetworkException::UncivNetworkException(std::exception_ptr cause)
    : unciv::logic::UncivShowableException("An unexpected network error occurred.", std::move(cause)) {}

UncivNetworkException::UncivNetworkException(std::string text, std::exception_ptr cause)
    : unciv::logic::UncivShowableException(std::move(text), std::move(cause)) {}

} // namespace unciv::logic::multiplayer::apiv2
