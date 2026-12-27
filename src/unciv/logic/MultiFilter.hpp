#pragma once

#include <concepts>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace unciv::logic {

/**
 * Boolean expression evaluator supporting `and` (`{filter1} {filter2}...`) and
 * `not` (`non-[filter]`) combinators on top of single-term filter predicates.
 *
 * Mirrors `com.unciv.logic.MultiFilter` 1:1.
 */
class MultiFilter {
public:
    /**
     * Implements `and` and `not` logic on top of [filterFunction].
     *
     * Syntax:
     * - `and`: `{filter1} {filter2}`... (can repeat as needed)
     * - `not`: `non-[filter]`
     *
     * @param input The complex filtering term.
     * @param filterFunction The single-term filter predicate (accepting `std::string_view` or `const std::string&`).
     * @param forUniqueValidityTests Inverts the `non-[filter]` test because Unique validity checks
     *        verify filter syntax rather than actual runtime matching.
     */
    template <typename FilterFn>
        requires (std::invocable<FilterFn&, std::string_view> ||
                  std::invocable<FilterFn&, const std::string&>)
    static bool multiFilter(std::string_view input,
                            FilterFn&& filterFunction,
                            bool forUniqueValidityTests = false) {
        using FnRef = std::remove_reference_t<FilterFn>;
        auto invoker = [](void* ctx, std::string_view term) -> bool {
            auto& fn = *static_cast<FnRef*>(ctx);
            if constexpr (std::invocable<FnRef&, std::string_view>) {
                return static_cast<bool>(std::invoke(fn, term));
            } else {
                const std::string owned(term);
                return static_cast<bool>(std::invoke(fn, owned));
            }
        };
        return multiFilterImpl(input, invoker, &filterFunction, forUniqueValidityTests);
    }

    /**
     * Flattens [input] into all underlying leaf single-filter terms in evaluation order,
     * stripping `{...} {...}` and `non-[...]` wrappers recursively.
     */
    static std::vector<std::string> getAllSingleFilters(std::string_view input);

    /** Returns true if [input] has the `{filter1} {filter2}` conjunction form. */
    static bool isAnd(std::string_view input) noexcept;

    /** Splits an `and` filter expression `{a} {b}` into its top-level sub-filter strings. */
    static std::vector<std::string> getAndFilters(std::string_view input);

    /** Returns true if [input] has the `non-[filter]` negation form. */
    static bool isNot(std::string_view input) noexcept;

    /** Strips the surrounding `non-[` prefix and `]` suffix when both are present. */
    static std::string getNotFilter(std::string_view input);

private:
    static constexpr char andPrefixChar = '{';
    static constexpr std::string_view andPrefix = "{";
    static constexpr std::string_view andSeparator = "} {";
    static constexpr char andSuffixChar = '}';
    static constexpr std::string_view andSuffix = "}";
    static constexpr std::string_view notPrefix = "non-[";
    static constexpr char notSuffixChar = ']';
    static constexpr std::string_view notSuffix = "]";

    using InvokeCallback = bool (*)(void*, std::string_view);

    static bool multiFilterImpl(std::string_view input,
                                InvokeCallback invoke,
                                void* context,
                                bool forUniqueValidityTests);
};

} // namespace unciv::logic
