#include "unciv/models/ruleset/unique/expressions/Parser.hpp"

#include "gdx/KotlinCompat.hpp"

#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

// ============================================================================
// Exception hierarchy (mirrors Parser.* exception classes 1:1)
// ============================================================================

Parser::ParsingError::ParsingError(std::string msg, int pos)
    : std::runtime_error(msg), message(std::move(msg)), position(pos) {}

std::shared_ptr<Parser::ParsingError> Parser::ParsingError::clone() const {
    return std::make_shared<ParsingError>(*this);
}

Parser::SyntaxError::SyntaxError(std::string msg, int pos)
    : ParsingError(std::move(msg), pos) {}

std::shared_ptr<Parser::ParsingError> Parser::SyntaxError::clone() const {
    return std::make_shared<SyntaxError>(*this);
}

Parser::UnmatchedBraces::UnmatchedBraces(int pos)
    : ParsingError("Unmatched square braces", pos) {}

std::shared_ptr<Parser::ParsingError> Parser::UnmatchedBraces::clone() const {
    return std::make_shared<UnmatchedBraces>(*this);
}

Parser::EmptyBraces::EmptyBraces(int pos)
    : ParsingError("Empty square braces", pos) {}

std::shared_ptr<Parser::ParsingError> Parser::EmptyBraces::clone() const {
    return std::make_shared<EmptyBraces>(*this);
}

Parser::UnmatchedParentheses::UnmatchedParentheses(int pos, const std::string& name)
    : SyntaxError("Unmatched " + name + " parenthesis", pos) {}

std::shared_ptr<Parser::ParsingError> Parser::UnmatchedParentheses::clone() const {
    return std::make_shared<UnmatchedParentheses>(*this);
}

Parser::UnexpectedToken::UnexpectedToken(int pos, const Token& expected, const Token& found)
    : ParsingError("Unexpected token: " + found.toString() + " instead of " + expected.toString(),
                   pos) {}

Parser::UnexpectedToken::UnexpectedToken(int pos,
                                         std::string_view expectedDesc,
                                         std::string_view foundDesc)
    : ParsingError("Unexpected token: " + std::string(foundDesc) + " instead of " +
                       std::string(expectedDesc),
                   pos) {}

std::shared_ptr<Parser::ParsingError> Parser::UnexpectedToken::clone() const {
    return std::make_shared<UnexpectedToken>(*this);
}

Parser::MissingOperand::MissingOperand(int pos)
    : SyntaxError("Missing operand", pos) {}

std::shared_ptr<Parser::ParsingError> Parser::MissingOperand::clone() const {
    return std::make_shared<MissingOperand>(*this);
}

Parser::InvalidConstant::InvalidConstant(int pos, const std::string& text)
    : SyntaxError("Invalid constant: " + text, pos) {}

std::shared_ptr<Parser::ParsingError> Parser::InvalidConstant::clone() const {
    return std::make_shared<InvalidConstant>(*this);
}

Parser::UnknownIdentifier::UnknownIdentifier(int pos, const std::string& text)
    : ParsingError("Unknown identifier: \"" + text + "\"", pos) {}

std::shared_ptr<Parser::ParsingError> Parser::UnknownIdentifier::clone() const {
    return std::make_shared<UnknownIdentifier>(*this);
}

Parser::InvalidFunctionArity::InvalidFunctionArity(int pos,
                                                   const std::string& functionName,
                                                   const std::string& expected,
                                                   int actual)
    : ParsingError("Function " + functionName + " at position " + std::to_string(pos) +
                       " should get " + expected + " arguments, got " + std::to_string(actual),
                   pos) {}

std::shared_ptr<Parser::ParsingError> Parser::InvalidFunctionArity::clone() const {
    return std::make_shared<InvalidFunctionArity>(*this);
}

Parser::EmptyExpression::EmptyExpression()
    : ParsingError("Empty expression", 0) {}

std::shared_ptr<Parser::ParsingError> Parser::EmptyExpression::clone() const {
    return std::make_shared<EmptyExpression>(*this);
}

// ============================================================================
// Sentinel tokens: StartToken & EndToken
// ============================================================================

/** Marker for beginning of the expression. */
class Parser::StartToken final : public virtual Token {
public:
    std::string toString() const override { return "start of expression"; }

    static const StartToken& instance() {
        static const StartToken singleton;
        return singleton;
    }

    static const TokenPtr& sharedInstance() {
        static const TokenPtr ptr(&instance(), [](const Token*) {});
        return ptr;
    }

private:
    StartToken() = default;
};

/** Marker for end of the expression. */
class Parser::EndToken final : public virtual Token {
public:
    std::string toString() const override { return "end of expression"; }

    static const EndToken& instance() {
        static const EndToken singleton;
        return singleton;
    }

    static const TokenPtr& sharedInstance() {
        static const TokenPtr ptr(&instance(), [](const Token*) {});
        return ptr;
    }

private:
    EndToken() = default;
};

// ============================================================================
// Pratt / precedence-climbing recursive-descent StateEngine
// ============================================================================

class Parser::StateEngine {
public:
    explicit StateEngine(Tokenizer::TokenIterator input)
        : currentToken_(StartToken::sharedInstance()),
          iterator_(std::move(input)) {}

    NodePtr buildAST() {
        NodePtr node = expression();
        expect(EndToken::instance());
        return node;
    }

private:
    void expect(const Token& expected) const {
        if (currentToken_.get() == &expected) return;
        if (&expected == &Operator::Parentheses::Closing() &&
            currentToken_.get() == &EndToken::instance()) {
            throw UnmatchedParentheses(currentPosition_,
                                       gdx::str::toLower(Operator::Parentheses::Opening().name()));
        }
        if (&expected == &EndToken::instance() &&
            currentToken_.get() == &Operator::Parentheses::Closing()) {
            throw UnmatchedParentheses(currentPosition_,
                                       gdx::str::toLower(Operator::Parentheses::Closing().name()));
        }
        throw UnexpectedToken(currentPosition_, expected, *currentToken_);
    }

    void next() {
        if (currentToken_.get() == &Operator::Parentheses::Opening()) {
            ++openParenthesesCount_;
        } else if (currentToken_.get() == &Operator::Parentheses::Closing()) {
            if (openParenthesesCount_ == 0) {
                throw UnmatchedParentheses(
                    currentPosition_,
                    gdx::str::toLower(Operator::Parentheses::Closing().name()));
            }
            --openParenthesesCount_;
        }
        if (iterator_.hasNext()) {
            auto [position, token] = iterator_.next();
            currentToken_ = std::move(token);
            currentPosition_ = position;
        } else {
            currentToken_ = EndToken::sharedInstance();
        }
    }

    NodePtr handleUnary() {
        const UnaryOperator& op = currentToken_->fetchUnaryOperator();
        next();
        return std::make_shared<Node::UnaryOperation>(op, fetchOperand());
    }

    NodePtr handleFunction(const FunctionOperator& function) {
        const int functionPosition = currentPosition_;
        next(); // consume function name
        expect(Operator::Parentheses::Opening());
        next(); // consume '('

        std::vector<NodePtr> arguments;
        // Parse first argument
        arguments.push_back(expression());

        // Parse additional arguments separated by commas
        while (currentToken_.get() == &Tokenizer::Comma::instance()) {
            next(); // consume ','
            arguments.push_back(expression());
        }

        expect(Operator::Parentheses::Closing());
        next(); // consume ')'

        // Check arity range
        const IntRange expectedRange = function.arityRange();
        const int argCount = static_cast<int>(arguments.size());
        if (!expectedRange.contains(argCount)) {
            std::string expectedDesc;
            if (expectedRange.last == (std::numeric_limits<int>::max)()) {
                expectedDesc = std::to_string(expectedRange.first) + " arguments and up";
            } else if (expectedRange.first == expectedRange.last) {
                expectedDesc = std::to_string(expectedRange.first) + " argument" +
                               (expectedRange.first == 1 ? "" : "s");
            } else {
                expectedDesc = std::to_string(expectedRange.first) + "-" +
                               std::to_string(expectedRange.last) + " arguments";
            }
            throw InvalidFunctionArity(functionPosition, function.symbol(), expectedDesc, argCount);
        }

        return std::make_shared<Node::FunctionCall>(function, std::move(arguments));
    }

    /**
     * Parses an infix expression where each operator bound into this subtree has
     * precedence >= `minPrecedence`. Left-associative operators climb with
     * `precedence + 1`, while right-associative operators recurse with `precedence`.
     */
    NodePtr expression(int minPrecedence = 0) {
        NodePtr result = fetchOperand();
        while (currentToken_->canBeBinary()) {
            const BinaryOperator& op = currentToken_->fetchBinaryOperator();
            if (op.precedence() < minPrecedence) break;
            next();
            const int newPrecedence =
                op.isLeftAssociative() ? op.precedence() + 1 : op.precedence();
            NodePtr right = expression(newPrecedence);
            result = std::make_shared<Node::BinaryOperation>(
                op, std::move(result), std::move(right));
        }
        return result;
    }

    NodePtr fetchOperand() {
        if (currentToken_.get() == &StartToken::instance()) next();
        if (currentToken_->canBeUnary()) {
            return handleUnary();
        }
        if (const auto* funcOp = dynamic_cast<const FunctionOperator*>(currentToken_.get())) {
            return handleFunction(*funcOp);
        }
        if (currentToken_.get() == &Operator::Parentheses::Opening()) {
            next();
            NodePtr node = expression();
            expect(Operator::Parentheses::Closing());
            next();
            return node;
        }
        if (dynamic_cast<const Node::Constant*>(currentToken_.get()) != nullptr ||
            dynamic_cast<const Node::Countable*>(currentToken_.get()) != nullptr) {
            NodePtr node = std::dynamic_pointer_cast<const Node>(currentToken_);
            next();
            return node;
        }
        throw MissingOperand(currentPosition_);
    }

    TokenPtr currentToken_;
    int currentPosition_ = 0;
    Tokenizer::TokenIterator iterator_;
    int openParenthesesCount_ = 0;
};

// ============================================================================
// Parser static entry points
// ============================================================================

double Parser::eval(std::string_view text, const GameContext* context) {
    return parse(text)->eval(context);
}

double Parser::eval(std::string_view text, const GameContext& context) {
    return parse(text)->eval(context);
}

double Parser::eval(std::string_view text,
                    const GameContext* context,
                    const CountableProvider& provider) {
    return parse(text, &provider)->eval(context, provider);
}

double Parser::eval(std::string_view text,
                    const GameContext& context,
                    const CountableProvider& provider) {
    return parse(text, &provider)->eval(context, provider);
}

double Parser::evalWithCallback(std::string_view text,
                                const CountableEvalCallback& countableEvaluator) {
    return parse(text)->evalWithCallback(countableEvaluator);
}

NodePtr Parser::parse(std::string_view text, const CountableProvider* provider) {
    StateEngine engine(Tokenizer::tokenizeToTokens(text, provider));
    return engine.buildAST();
}

NodePtr Parser::parse(std::string_view text, const CountableProvider& provider) {
    return parse(text, &provider);
}

std::string Parser::getASTDebugDescription(std::string_view text,
                                           const CountableProvider* provider) {
    return parse(text, provider)->toString();
}

} // namespace unciv::models::ruleset::unique::expressions
