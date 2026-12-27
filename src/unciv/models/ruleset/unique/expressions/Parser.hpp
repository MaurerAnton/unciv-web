#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/expressions/Node.hpp"
#include "unciv/models/ruleset/unique/expressions/Operator.hpp"
#include "unciv/models/ruleset/unique/expressions/Tokenizer.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace unciv::models::ruleset::unique::expressions {

/**
 * Parse and evaluate simple mathematical and countable expressions.
 * - `eval` performs one-off AST construction and evaluation.
 * - `parse` builds the AST without evaluating.
 * - Supports countables as terms enclosed in square brackets.
 *
 * Mirrors `com.unciv.models.ruleset.unique.expressions.Parser`.
 *
 * Current limitations (matching upstream):
 * - Non-alphanumeric tokens are always one Unicode code point.
 * - Numeric constants do not support scientific notation.
 * - Alphanumeric identifiers can only contain Unicode letters, digits, and `_`.
 * - Functions support comma-separated arguments, e.g. `max(a, b, c)`.
 * - Only prefix unary operators are supported.
 */
class Parser {
public:
    //region Exceptions

    /**
     * Parent of all exceptions `parse` can throw.
     * If the exception caught is not a `SyntaxError`, then an Expression Countable
     * should reject the string as not being an expression.
     */
    class ParsingError : public std::runtime_error {
    public:
        ParsingError(std::string msg, int pos);

        std::string message;
        int position;

        virtual bool isSyntaxError() const noexcept { return false; }
        virtual std::shared_ptr<ParsingError> clone() const;
    };

    /**
     * Less severe than `ParsingError`.
     * Allows an Expression Countable to treat the string as a malformed expression candidate.
     */
    class SyntaxError : public ParsingError {
    public:
        SyntaxError(std::string msg, int pos);

        bool isSyntaxError() const noexcept override { return true; }
        std::shared_ptr<ParsingError> clone() const override;
    };

    class UnmatchedBraces : public ParsingError {
    public:
        explicit UnmatchedBraces(int pos);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class EmptyBraces : public ParsingError {
    public:
        explicit EmptyBraces(int pos);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class UnmatchedParentheses : public SyntaxError {
    public:
        UnmatchedParentheses(int pos, const std::string& name);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class UnexpectedToken : public ParsingError {
    public:
        UnexpectedToken(int pos, const Token& expected, const Token& found);
        UnexpectedToken(int pos, std::string_view expectedDesc, std::string_view foundDesc);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class MissingOperand : public SyntaxError {
    public:
        explicit MissingOperand(int pos);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class InvalidConstant : public SyntaxError {
    public:
        InvalidConstant(int pos, const std::string& text);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class UnknownIdentifier : public ParsingError {
    public:
        UnknownIdentifier(int pos, const std::string& text);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class InvalidFunctionArity : public ParsingError {
    public:
        InvalidFunctionArity(int pos,
                             const std::string& functionName,
                             const std::string& expected,
                             int actual);
        std::shared_ptr<ParsingError> clone() const override;
    };

    class EmptyExpression : public ParsingError {
    public:
        EmptyExpression();
        std::shared_ptr<ParsingError> clone() const override;
    };

    //endregion

    /** Parse and evaluate an expression. Supply `context` when evaluating countables. */
    static double eval(std::string_view text, const GameContext* context = nullptr);
    static double eval(std::string_view text, const GameContext& context);
    static double eval(std::string_view text,
                       const GameContext* context,
                       const CountableProvider& provider);
    static double eval(std::string_view text,
                       const GameContext& context,
                       const CountableProvider& provider);

    /** Parse and evaluate an expression using a standalone countable lookup callback. */
    static double evalWithCallback(std::string_view text,
                                   const CountableEvalCallback& countableEvaluator);

    /** Builds the expression AST without evaluating it. */
    static NodePtr parse(std::string_view text, const CountableProvider* provider = nullptr);
    static NodePtr parse(std::string_view text, const CountableProvider& provider);

    /** Returns the debug string description of the parsed AST (visible for testing). */
    static std::string getASTDebugDescription(std::string_view text,
                                              const CountableProvider* provider = nullptr);

private:
    class StartToken;
    class EndToken;
    class StateEngine;
};

} // namespace unciv::models::ruleset::unique::expressions
