#pragma once

#include "unciv/logic/UncivExceptions.hpp"

#include <concepts>
#include <exception>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * Subclass of [UncivShowableException] indicating network errors
 * (timeout, connection refused, serialization issues, and so on).
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.UncivNetworkException` 1:1.
 */
class UncivNetworkException : public unciv::logic::UncivShowableException {
public:
    explicit UncivNetworkException(std::exception_ptr cause);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception> &&
                 (!std::same_as<std::decay_t<ExceptionT>, UncivNetworkException>)
    explicit UncivNetworkException(const ExceptionT& cause)
        : UncivNetworkException(std::make_exception_ptr(cause)) {}

    UncivNetworkException(std::string text, std::exception_ptr cause = nullptr);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception> &&
                 (!std::same_as<std::decay_t<ExceptionT>, UncivNetworkException>)
    UncivNetworkException(std::string text, const ExceptionT& cause)
        : UncivNetworkException(std::move(text), std::make_exception_ptr(cause)) {}

    UncivNetworkException(const UncivNetworkException&) = default;
    UncivNetworkException& operator=(const UncivNetworkException&) = default;
    UncivNetworkException(UncivNetworkException&&) noexcept = default;
    UncivNetworkException& operator=(UncivNetworkException&&) noexcept = default;
    ~UncivNetworkException() noexcept override = default;
};

} // namespace unciv::logic::multiplayer::apiv2
