#pragma once

#include "unciv/ForwardDecls.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

class UnaryOperator;
class BinaryOperator;

/**
 * Resolved countable entry handle bridging the expressions package to `Countables`.
 * Mirrors a matched `Countables` enum constant capable of evaluating against a `GameContext`.
 */
struct ResolvedCountable {
    std::function<std::optional<int>(std::string_view parameterText, const GameContext* context)> eval;
};

/**
 * Runtime hooks decoupling the expressions package from `Countables`, `GameContext`, and `Ruleset`.
 *
 * Bridges the two upstream integration points:
 * - `Countables.getMatching(parameterText, ruleset)` (with `ruleset == nullptr` for ruleset-invariant matching)
 * - `context.gameInfo?.ruleset` (extracting the active `Ruleset` pointer from a `GameContext`)
 */
struct CountableProvider {
    std::function<std::optional<ResolvedCountable>(std::string_view parameterText, const Ruleset* ruleset)>
        getMatching;
    std::function<const Ruleset*(const GameContext* context)> getRulesetFromContext;
};

/** Direct countable evaluation callback for standalone evaluation without a full `GameContext`/`Ruleset`. */
using CountableEvalCallback = std::function<std::optional<double>(std::string_view countableText)>;

/** Direct countable validation callback for standalone error checking without a `Ruleset`. */
using CountableMatchCallback = std::function<bool(std::string_view countableText)>;

/** Registers the active global `CountableProvider` (mirrors static `Countables` dispatch). */
void setCountableProvider(CountableProvider provider);

/** Returns a copy of the currently registered global `CountableProvider`. */
CountableProvider getCountableProvider();

/** Clears the registered global `CountableProvider`. */
void clearCountableProvider();

/** Monotonically increasing generation counter incremented whenever the global provider changes. */
std::uint64_t countableProviderGeneration() noexcept;

/**
 * Base token interface produced by `Tokenizer` and consumed by `Parser`.
 *
 * Possible concrete token types:
 * - `Operator::Parentheses` (conforms to `Operator` for convenience)
 * - `Operator` (unary, binary, unary-or-binary, function, named constant)
 * - `Node::Constant`
 * - `Node::Countable`
 * - `CommaToken` - argument separator in function calls
 */
class Token {
public:
    virtual ~Token() = default;

    virtual bool canBeUnary() const noexcept;
    virtual bool canBeBinary() const noexcept;

    /**
     * Fetches the unary operator representation of this token.
     * Throws `std::logic_error` if this token cannot be used as a unary operator.
     */
    virtual const UnaryOperator& fetchUnaryOperator() const;

    /**
     * Fetches the binary operator representation of this token.
     * Throws `std::logic_error` if this token cannot be used as a binary operator.
     */
    virtual const BinaryOperator& fetchBinaryOperator() const;

    virtual std::string toString() const = 0;
};

using TokenPtr = std::shared_ptr<const Token>;

/** Argument separator token `,` in function calls (mirrors `Tokenizer.Comma`). */
class CommaToken final : public virtual Token {
public:
    std::string toString() const override;

    static const CommaToken& instance();
    static const TokenPtr& sharedInstance();

private:
    CommaToken() = default;
};

/**
 * Expression tokenizer splitting UTF-8 expression strings into raw `(position, text)` spans
 * and converting them into typed `Token` instances.
 *
 * Mirrors `com.unciv.models.ruleset.unique.expressions.Tokenizer`.
 */
class Tokenizer {
public:
    using Token = expressions::Token;
    using Comma = CommaToken;

    /**
     * Lazy UTF-8 character scanner mirroring Kotlin's `String.tokenize(): Sequence<Pair<Int, String>>`.
     * Produces tokens on demand so parser errors on earlier tokens take precedence over later scanner errors.
     */
    class RawTokenIterator {
    public:
        explicit RawTokenIterator(std::string_view text);

        bool hasNext();
        std::pair<int, std::string> next();
        std::vector<std::pair<int, std::string>> toVector();

    private:
        void advance();

        std::string text_;
        std::size_t pos_ = 0;
        int firstIdentifierPosition_ = -1;
        int firstNumberPosition_ = -1;
        int openingBracePosition_ = -1;
        int braceNestingLevel_ = 0;
        bool finished_ = false;
        std::optional<std::pair<int, std::string>> buffered_;
    };

    /**
     * Lazy token stream mirroring Kotlin's `text.tokenize().map { it.toToken() }`.
     */
    class TokenIterator {
    public:
        explicit TokenIterator(std::string_view text, const CountableProvider* provider = nullptr);

        bool hasNext();
        std::pair<int, TokenPtr> next();
        std::vector<std::pair<int, TokenPtr>> toVector();

    private:
        RawTokenIterator raw_;
        const CountableProvider* provider_ = nullptr;
    };

    /** Creates a lazy raw token scanner over `text`. */
    static RawTokenIterator tokenize(std::string_view text);

    /** Eagerly scans all raw `(position, text)` tokens from `text`. */
    static std::vector<std::pair<int, std::string>> tokenizeToVector(std::string_view text);

    /** Creates a lazy typed `Token` stream over `text`. */
    static TokenIterator tokenizeToTokens(std::string_view text, const CountableProvider* provider = nullptr);

    /** Converts a raw `(position, text)` token pair into a typed `(position, TokenPtr)` pair. */
    static std::pair<int, TokenPtr> toToken(const std::pair<int, std::string>& rawToken,
                                            const CountableProvider* provider = nullptr);

    /** Converts a raw `(position, text)` token span into a typed `(position, TokenPtr)` pair. */
    static std::pair<int, TokenPtr> toToken(int position,
                                            std::string_view text,
                                            const CountableProvider* provider = nullptr);

    // Character classification helpers decoupled from locale-dependent std::ctype.
    static bool isNumberLiteral(char32_t cp) noexcept;
    static bool isIdentifierStart(char32_t cp) noexcept;
    static bool isIdentifierContinuation(char32_t cp) noexcept;
    static bool isWhitespace(char32_t cp) noexcept;

    /** Locale-independent parser for decimal numeric literals over `{'.', '0'..'9'}`. */
    static std::optional<double> parseDoubleLiteral(std::string_view text);
};

} // namespace unciv::models::ruleset::unique::expressions
