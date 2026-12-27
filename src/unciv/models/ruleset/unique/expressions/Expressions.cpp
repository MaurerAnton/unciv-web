#include "unciv/models/ruleset/unique/expressions/Expressions.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

namespace {

struct ExpressionsCacheState {
    std::mutex mutex;
    std::uint64_t providerGeneration = 0;
    std::unordered_map<std::string, std::pair<NodePtr, std::shared_ptr<const Parser::ParsingError>>>
        entries;
};

ExpressionsCacheState& cacheState() {
    static ExpressionsCacheState state;
    return state;
}

} // namespace

// ============================================================================
// Rounding helper mirroring Kotlin Double.roundToInt()
// ============================================================================

int Expressions::roundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    constexpr int maxInt = (std::numeric_limits<int>::max)();
    constexpr int minInt = (std::numeric_limits<int>::min)();
    if (value >= static_cast<double>(maxInt)) {
        return maxInt;
    }
    if (value <= static_cast<double>(minInt)) {
        return minInt;
    }
    // Half-towards-+infinity rounding matching JVM Math.round(double) / Kotlin Double.roundToInt(),
    // while avoiding precision drift for values like 0.49999999999999994.
    const double floored = std::floor(value);
    const double frac = value - floored;
    if (frac >= 0.5) {
        return static_cast<int>(floored) + 1;
    }
    return static_cast<int>(floored);
}

// ============================================================================
// Cached parsing (companion)
// ============================================================================

Expressions::ParseResult Expressions::parse(std::string_view parameterText) {
    const std::uint64_t currentGen = countableProviderGeneration();
    const std::string key(parameterText);

    {
        auto& state = cacheState();
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.providerGeneration != currentGen) {
            state.entries.clear();
            state.providerGeneration = currentGen;
        }
        const auto it = state.entries.find(key);
        if (it != state.entries.end()) {
            return ParseResult{it->second.first, it->second.second};
        }
    }

    ParseResult computed;
    try {
        computed.node = Parser::parse(parameterText);
    } catch (const Parser::ParsingError& ex) {
        computed.exception = ex.clone();
    }

    {
        auto& state = cacheState();
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.providerGeneration == currentGen) {
            const auto [it, inserted] = state.entries.try_emplace(
                key, computed.node, computed.exception);
            (void)inserted;
            return ParseResult{it->second.first, it->second.second};
        }
    }

    return computed;
}

Expressions::ParseResult Expressions::parseWithProvider(std::string_view parameterText,
                                                        const CountableProvider& provider) {
    ParseResult result;
    try {
        result.node = Parser::parse(parameterText, provider);
    } catch (const Parser::ParsingError& ex) {
        result.exception = ex.clone();
    }
    return result;
}

void Expressions::clearCache() {
    auto& state = cacheState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.entries.clear();
    state.providerGeneration = countableProviderGeneration();
}

std::shared_ptr<const Parser::ParsingError> Expressions::getParsingError(
    std::string_view parameterText) {
    return parse(parameterText).exception;
}

std::vector<std::string> Expressions::getCountableErrors(std::string_view parameterText,
                                                         const Ruleset* ruleset) {
    const ParseResult parseResult = parse(parameterText);
    if (parseResult.node == nullptr) return {};
    return parseResult.node->getErrors(ruleset);
}

std::vector<std::string> Expressions::getCountableErrors(std::string_view parameterText,
                                                         const Ruleset& ruleset) {
    return getCountableErrors(parameterText, &ruleset);
}

std::vector<std::string> Expressions::getCountableErrors(std::string_view parameterText,
                                                         const Ruleset* ruleset,
                                                         const CountableProvider& provider) {
    const ParseResult parseResult = parseWithProvider(parameterText, provider);
    if (parseResult.node == nullptr) return {};
    return parseResult.node->getErrors(ruleset, provider);
}

std::vector<std::string> Expressions::getCountableErrors(std::string_view parameterText,
                                                         const Ruleset& ruleset,
                                                         const CountableProvider& provider) {
    return getCountableErrors(parameterText, &ruleset, provider);
}

std::vector<std::string> Expressions::getCountableErrorsWithValidator(
    std::string_view parameterText, const CountableMatchCallback& countableValidator) {
    const ParseResult parseResult = parse(parameterText);
    if (parseResult.node == nullptr) return {};
    return parseResult.node->getErrorsWithValidator(countableValidator);
}

// ============================================================================
// Instance methods
// ============================================================================

bool Expressions::matches(std::string_view parameterText, const Ruleset* ruleset) const {
    const ParseResult parseResult = parse(parameterText);
    return parseResult.node != nullptr && parseResult.node->getErrors(ruleset).empty();
}

bool Expressions::matches(std::string_view parameterText, const Ruleset& ruleset) const {
    return matches(parameterText, &ruleset);
}

bool Expressions::matches(std::string_view parameterText,
                          const Ruleset* ruleset,
                          const CountableProvider& provider) const {
    const ParseResult parseResult = parseWithProvider(parameterText, provider);
    return parseResult.node != nullptr && parseResult.node->getErrors(ruleset, provider).empty();
}

bool Expressions::matches(std::string_view parameterText,
                          const Ruleset& ruleset,
                          const CountableProvider& provider) const {
    return matches(parameterText, &ruleset, provider);
}

bool Expressions::matchesWithValidator(std::string_view parameterText,
                                       const CountableMatchCallback& countableValidator) const {
    const ParseResult parseResult = parse(parameterText);
    return parseResult.node != nullptr &&
           parseResult.node->getErrorsWithValidator(countableValidator).empty();
}

std::optional<int> Expressions::eval(std::string_view parameterText,
                                     const GameContext* gameContext) const {
    const NodePtr node = parse(parameterText).node;
    if (node == nullptr) return std::nullopt;
    return roundToInt(node->eval(gameContext));
}

std::optional<int> Expressions::eval(std::string_view parameterText,
                                     const GameContext& gameContext) const {
    return eval(parameterText, &gameContext);
}

std::optional<int> Expressions::eval(std::string_view parameterText,
                                     const GameContext* gameContext,
                                     const CountableProvider& provider) const {
    const NodePtr node = parseWithProvider(parameterText, provider).node;
    if (node == nullptr) return std::nullopt;
    return roundToInt(node->eval(gameContext, provider));
}

std::optional<int> Expressions::eval(std::string_view parameterText,
                                     const GameContext& gameContext,
                                     const CountableProvider& provider) const {
    return eval(parameterText, &gameContext, provider);
}

std::optional<int> Expressions::evalWithCallback(
    std::string_view parameterText, const CountableEvalCallback& countableEvaluator) const {
    const NodePtr node = parse(parameterText).node;
    if (node == nullptr) return std::nullopt;
    return roundToInt(node->evalWithCallback(countableEvaluator));
}

std::optional<Expressions::ErrorSeverity> Expressions::getErrorSeverity(
    std::string_view parameterText, const Ruleset* ruleset) const {
    const ParseResult parseResult = parse(parameterText);
    if (parseResult.node == nullptr) {
        return ErrorSeverity::RulesetInvariant;
    }
    if (!parseResult.node->getErrors(ruleset).empty()) {
        return ErrorSeverity::PossibleFilteringUnique;
    }
    return std::nullopt;
}

std::optional<Expressions::ErrorSeverity> Expressions::getErrorSeverity(
    std::string_view parameterText, const Ruleset& ruleset) const {
    return getErrorSeverity(parameterText, &ruleset);
}

std::optional<Expressions::ErrorSeverity> Expressions::getErrorSeverity(
    std::string_view parameterText,
    const Ruleset* ruleset,
    const CountableProvider& provider) const {
    const ParseResult parseResult = parseWithProvider(parameterText, provider);
    if (parseResult.node == nullptr) {
        return ErrorSeverity::RulesetInvariant;
    }
    if (!parseResult.node->getErrors(ruleset, provider).empty()) {
        return ErrorSeverity::PossibleFilteringUnique;
    }
    return std::nullopt;
}

std::optional<Expressions::ErrorSeverity> Expressions::getErrorSeverity(
    std::string_view parameterText,
    const Ruleset& ruleset,
    const CountableProvider& provider) const {
    return getErrorSeverity(parameterText, &ruleset, provider);
}

std::optional<Expressions::ErrorSeverity> Expressions::getErrorSeverityWithValidator(
    std::string_view parameterText, const CountableMatchCallback& countableValidator) const {
    const ParseResult parseResult = parse(parameterText);
    if (parseResult.node == nullptr) {
        return ErrorSeverity::RulesetInvariant;
    }
    if (!parseResult.node->getErrorsWithValidator(countableValidator).empty()) {
        return ErrorSeverity::PossibleFilteringUnique;
    }
    return std::nullopt;
}

} // namespace unciv::models::ruleset::unique::expressions
