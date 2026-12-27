#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/expressions/Node.hpp"
#include "unciv/models/ruleset/unique/expressions/Parser.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

/**
 * Caching mathematical and countable expression evaluator and validator.
 *
 * Mirrors `com.unciv.models.ruleset.unique.expressions.Expressions`.
 * Parses expressions once and caches the resulting AST (or `Parser::ParsingError`)
 * so validation and runtime evaluation avoid repeated tokenization and parsing.
 */
class Expressions {
public:
    /**
     * Error severity mirroring `UniqueType.UniqueParameterErrorSeverity`.
     * Ordinal order matches least-to-most severe upstream ordering.
     */
    enum class ErrorSeverity {
        PossibleFilteringUnique = 0,
        RulesetSpecific = 1,
        RulesetInvariant = 2
    };

    /** Returns true if `parameterText` parses cleanly and all embedded countables are valid in `ruleset`. */
    bool matches(std::string_view parameterText, const Ruleset* ruleset) const;
    bool matches(std::string_view parameterText, const Ruleset& ruleset) const;
    bool matches(std::string_view parameterText,
                 const Ruleset* ruleset,
                 const CountableProvider& provider) const;
    bool matches(std::string_view parameterText,
                 const Ruleset& ruleset,
                 const CountableProvider& provider) const;
    bool matchesWithValidator(std::string_view parameterText,
                              const CountableMatchCallback& countableValidator) const;

    /**
     * Evaluates `parameterText` under `gameContext` and rounds to the nearest integer
     * (using Kotlin `Double.roundToInt()` half-towards-positive-infinity semantics).
     * Returns `std::nullopt` if `parameterText` failed to parse.
     */
    std::optional<int> eval(std::string_view parameterText,
                            const GameContext* gameContext = nullptr) const;
    std::optional<int> eval(std::string_view parameterText, const GameContext& gameContext) const;
    std::optional<int> eval(std::string_view parameterText,
                            const GameContext* gameContext,
                            const CountableProvider& provider) const;
    std::optional<int> eval(std::string_view parameterText,
                            const GameContext& gameContext,
                            const CountableProvider& provider) const;
    std::optional<int> evalWithCallback(std::string_view parameterText,
                                        const CountableEvalCallback& countableEvaluator) const;

    /**
     * Classifies expression validation errors:
     * - Parse failure -> `ErrorSeverity::RulesetInvariant`
     * - Countable validation errors -> `ErrorSeverity::PossibleFilteringUnique`
     * - Valid expression -> `std::nullopt`
     */
    std::optional<ErrorSeverity> getErrorSeverity(std::string_view parameterText,
                                                  const Ruleset* ruleset) const;
    std::optional<ErrorSeverity> getErrorSeverity(std::string_view parameterText,
                                                  const Ruleset& ruleset) const;
    std::optional<ErrorSeverity> getErrorSeverity(std::string_view parameterText,
                                                  const Ruleset* ruleset,
                                                  const CountableProvider& provider) const;
    std::optional<ErrorSeverity> getErrorSeverity(std::string_view parameterText,
                                                  const Ruleset& ruleset,
                                                  const CountableProvider& provider) const;
    std::optional<ErrorSeverity> getErrorSeverityWithValidator(
        std::string_view parameterText,
        const CountableMatchCallback& countableValidator) const;

    /**
     * Converts `getErrorSeverity` into a caller-specified enum (such as `UniqueParameterErrorSeverity`)
     * having matching enumerators `PossibleFilteringUnique`, `RulesetSpecific`, and `RulesetInvariant`.
     */
    template <typename SeverityEnum>
    std::optional<SeverityEnum> getErrorSeverityAs(std::string_view parameterText,
                                                   const Ruleset& ruleset) const {
        const auto severity = getErrorSeverity(parameterText, ruleset);
        if (!severity.has_value()) return std::nullopt;
        switch (*severity) {
            case ErrorSeverity::PossibleFilteringUnique:
                return SeverityEnum::PossibleFilteringUnique;
            case ErrorSeverity::RulesetSpecific:
                return SeverityEnum::RulesetSpecific;
            case ErrorSeverity::RulesetInvariant:
                return SeverityEnum::RulesetInvariant;
        }
        return std::nullopt;
    }

    /** Returns the cached `Parser::ParsingError` for `parameterText`, or nullptr if parsing succeeded. */
    static std::shared_ptr<const Parser::ParsingError> getParsingError(std::string_view parameterText);

    /** Returns countable validation errors for `parameterText` in `ruleset`, or empty if parse failed or valid. */
    static std::vector<std::string> getCountableErrors(std::string_view parameterText,
                                                       const Ruleset* ruleset);
    static std::vector<std::string> getCountableErrors(std::string_view parameterText,
                                                       const Ruleset& ruleset);
    static std::vector<std::string> getCountableErrors(std::string_view parameterText,
                                                       const Ruleset* ruleset,
                                                       const CountableProvider& provider);
    static std::vector<std::string> getCountableErrors(std::string_view parameterText,
                                                       const Ruleset& ruleset,
                                                       const CountableProvider& provider);
    static std::vector<std::string> getCountableErrorsWithValidator(
        std::string_view parameterText,
        const CountableMatchCallback& countableValidator);

    /** Clears the static expression parse cache. */
    static void clearCache();

    /** Mirrors Kotlin `Double.roundToInt()` (half towards +infinity, clamps out-of-range, throws on NaN). */
    static int roundToInt(double value);

private:
    struct ParseResult {
        NodePtr node; // null if there was a parse error
        std::shared_ptr<const Parser::ParsingError> exception;
    };

    static ParseResult parse(std::string_view parameterText);
    static ParseResult parseWithProvider(std::string_view parameterText,
                                         const CountableProvider& provider);
};

} // namespace unciv::models::ruleset::unique::expressions
