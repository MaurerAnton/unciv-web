#include "unciv/logic/MultiFilter.hpp"

namespace unciv::logic {

namespace {

std::string_view removeSurroundingView(std::string_view input,
                                       std::string_view prefix,
                                       std::string_view suffix) noexcept {
    if (input.size() >= prefix.size() + suffix.size() &&
        input.substr(0, prefix.size()) == prefix &&
        input.substr(input.size() - suffix.size()) == suffix) {
        return input.substr(prefix.size(), input.size() - prefix.size() - suffix.size());
    }
    return input;
}

void collectSingleFilters(std::string_view input, std::vector<std::string>& out) {
    if (MultiFilter::isAnd(input)) {
        const std::string_view inner = removeSurroundingView(input, "{", "}");
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find("} {", pos);
            if (next == std::string_view::npos) {
                collectSingleFilters(inner.substr(pos), out);
                break;
            }
            collectSingleFilters(inner.substr(pos, next - pos), out);
            pos = next + 3;
        }
        return;
    }

    if (MultiFilter::isNot(input)) {
        // Simply remove "non" syntax.
        const std::string_view inner = removeSurroundingView(input, "non-[", "]");
        collectSingleFilters(inner, out);
        return;
    }

    out.emplace_back(input);
}

} // namespace

bool MultiFilter::multiFilterImpl(std::string_view input,
                                  InvokeCallback invoke,
                                  void* context,
                                  bool forUniqueValidityTests) {
    if (isAnd(input)) {
        const std::string_view inner = removeSurroundingView(input, andPrefix, andSuffix);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(andSeparator, pos);
            if (next == std::string_view::npos) {
                return multiFilterImpl(inner.substr(pos), invoke, context, forUniqueValidityTests);
            }
            if (!multiFilterImpl(inner.substr(pos, next - pos), invoke, context,
                                 forUniqueValidityTests)) {
                return false;
            }
            pos = next + andSeparator.size();
        }
    }

    if (isNot(input)) {
        const std::string_view inner = removeSurroundingView(input, notPrefix, notSuffix);
        const bool internalResult = multiFilterImpl(inner, invoke, context, forUniqueValidityTests);
        return forUniqueValidityTests ? internalResult : !internalResult;
    }

    return invoke(context, input);
}

std::vector<std::string> MultiFilter::getAllSingleFilters(std::string_view input) {
    std::vector<std::string> result;
    collectSingleFilters(input, result);
    return result;
}

bool MultiFilter::isAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == andPrefixChar &&
           input.back() == andSuffixChar &&
           input.find(andSeparator) != std::string_view::npos;
}

std::vector<std::string> MultiFilter::getAndFilters(std::string_view input) {
    const std::string_view inner = removeSurroundingView(input, andPrefix, andSuffix);
    std::vector<std::string> result;
    std::size_t pos = 0;
    while (true) {
        const std::size_t next = inner.find(andSeparator, pos);
        if (next == std::string_view::npos) {
            result.emplace_back(inner.substr(pos));
            break;
        }
        result.emplace_back(inner.substr(pos, next - pos));
        pos = next + andSeparator.size();
    }
    return result;
}

bool MultiFilter::isNot(std::string_view input) noexcept {
    return !input.empty() &&
           input.back() == notSuffixChar &&
           input.size() >= notPrefix.size() &&
           input.substr(0, notPrefix.size()) == notPrefix;
}

std::string MultiFilter::getNotFilter(std::string_view input) {
    return std::string(removeSurroundingView(input, notPrefix, notSuffix));
}

} // namespace unciv::logic
