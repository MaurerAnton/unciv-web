#pragma once

#include "unciv/UncivGame.hpp"

#include <concepts>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace unciv::ui::crashhandling {

/**
 * Wraps a zero-argument callable so any uncaught exception is routed to
 * `UncivGame::handleUncaughtThrowable`.
 *
 * When an uncaught exception occurs, returns `std::nullopt` (for value or `void` return types,
 * using `std::optional<std::monostate>` for `void`) or `nullptr` (for reference return types).
 * Use `wrapCrashHandlingUnit` for a `void()` wrapper.
 *
 * Mirrors Kotlin:
 *   fun <R> (() -> R).wrapCrashHandling(): () -> R?
 *
 * `UncivStage`, `UncivGame::render`, and `Concurrency` already use crash-handling wrappers
 * around nearly everything that can happen during the lifespan of the Unciv application, so
 * it usually should not be necessary to invoke this manually.
 */
template <typename Fn>
    requires std::invocable<std::decay_t<Fn>&>
auto wrapCrashHandling(Fn&& fn) {
    using DecayedFn = std::decay_t<Fn>;
    using RawResult = std::invoke_result_t<DecayedFn&>;

    auto sharedFn = std::make_shared<DecayedFn>(std::forward<Fn>(fn));

    if constexpr (std::is_void_v<RawResult>) {
        return std::function<std::optional<std::monostate>()>(
            [sharedFn = std::move(sharedFn)]() -> std::optional<std::monostate> {
                try {
                    std::invoke(*sharedFn);
                    return std::monostate{};
                } catch (...) {
                    UncivGame::handleUncaughtThrowable(std::current_exception());
                    return std::nullopt;
                }
            });
    } else if constexpr (std::is_reference_v<RawResult>) {
        using PtrResult = std::add_pointer_t<std::remove_reference_t<RawResult>>;
        return std::function<PtrResult()>(
            [sharedFn = std::move(sharedFn)]() -> PtrResult {
                try {
                    return std::addressof(std::invoke(*sharedFn));
                } catch (...) {
                    UncivGame::handleUncaughtThrowable(std::current_exception());
                    return nullptr;
                }
            });
    } else {
        using Result = std::decay_t<RawResult>;
        return std::function<std::optional<Result>()>(
            [sharedFn = std::move(sharedFn)]() -> std::optional<Result> {
                try {
                    return std::optional<Result>(std::invoke(*sharedFn));
                } catch (...) {
                    UncivGame::handleUncaughtThrowable(std::current_exception());
                    return std::nullopt;
                }
            });
    }
}

/**
 * Convenience specialization wrapping a `std::function<R()>` directly.
 */
template <typename R>
    requires (!std::is_void_v<R>)
std::function<std::optional<R>()> wrapCrashHandling(std::function<R()> fn) {
    auto sharedFn = std::make_shared<std::function<R()>>(std::move(fn));
    return [sharedFn = std::move(sharedFn)]() -> std::optional<R> {
        if (!*sharedFn) {
            return std::nullopt;
        }
        try {
            return std::optional<R>((*sharedFn)());
        } catch (...) {
            UncivGame::handleUncaughtThrowable(std::current_exception());
            return std::nullopt;
        }
    };
}

/**
 * Wraps a `void()` function so any uncaught exception is routed to
 * `UncivGame::handleUncaughtThrowable` without instantiating a new wrapper per invocation.
 *
 * Mirrors Kotlin:
 *   fun (() -> Unit).wrapCrashHandlingUnit(): () -> Unit
 */
inline std::function<void()> wrapCrashHandlingUnit(std::function<void()> fn) {
    auto wrappedReturning = wrapCrashHandling(
        [inner = std::move(fn)]() {
            if (inner) {
                inner();
            }
        });
    // Do not instantiate a new wrapper every time the returned callable is invoked.
    return [wrapped = std::move(wrappedReturning)]() {
        (void)wrapped();
    };
}

/**
 * Non-inline helper delegating to `wrapCrashHandlingUnit` so callers or linkers can
 * take an explicit address in `CrashHandlingExtensions.cpp`.
 */
std::function<void()> wrapCrashHandlingUnitFunction(std::function<void()> fn);

/**
 * Template overload forwarding any zero-argument callable returning `void` (or ignorable result)
 * to `wrapCrashHandlingUnit(std::function<void()>)`.
 */
template <typename Fn>
    requires (std::invocable<std::decay_t<Fn>&> &&
              !std::is_same_v<std::decay_t<Fn>, std::function<void()>>)
std::function<void()> wrapCrashHandlingUnit(Fn&& fn) {
    using DecayedFn = std::decay_t<Fn>;
    auto sharedFn = std::make_shared<DecayedFn>(std::forward<Fn>(fn));
    return wrapCrashHandlingUnit(std::function<void()>(
        [sharedFn = std::move(sharedFn)]() {
            std::invoke(*sharedFn);
        }));
}

} // namespace unciv::ui::crashhandling
