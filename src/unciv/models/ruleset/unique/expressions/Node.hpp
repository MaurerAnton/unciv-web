#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/expressions/Tokenizer.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

class UnaryOperator;
class BinaryOperator;
class FunctionOperator;

/**
 * Abstract Syntax Tree (AST) node interface for parsed mathematical and countable expressions.
 *
 * Mirrors `com.unciv.models.ruleset.unique.expressions.Node`.
 */
class Node {
public:
    virtual ~Node() = default;

    /** Evaluates this node against `context`, using `provider` (or the global provider if null). */
    virtual double eval(const GameContext* context, const CountableProvider* provider) const = 0;

    /** Validates countables in this subtree against `ruleset`, using `provider` (or the global provider if null). */
    virtual std::vector<std::string> getErrors(const Ruleset* ruleset,
                                               const CountableProvider* provider) const = 0;

    /** Standalone evaluation using a direct countable lookup callback (no `GameContext`/`Ruleset` required). */
    virtual double evalWithCallback(const CountableEvalCallback& countableEvaluator) const = 0;

    /** Standalone validation using a direct countable existence predicate (no `Ruleset` required). */
    virtual std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const = 0;

    /** Debug string representation of this AST node. */
    virtual std::string toString() const = 0;

    // Convenience overloads mirroring Kotlin `Node.eval(context)` and `Node.getErrors(ruleset)`.
    double eval(const GameContext* context = nullptr) const {
        return eval(context, nullptr);
    }
    double eval(const GameContext& context) const {
        return eval(&context, nullptr);
    }
    double eval(const GameContext* context, const CountableProvider& provider) const {
        return eval(context, &provider);
    }
    double eval(const GameContext& context, const CountableProvider& provider) const {
        return eval(&context, &provider);
    }

    std::vector<std::string> getErrors(const Ruleset* ruleset) const {
        return getErrors(ruleset, nullptr);
    }
    std::vector<std::string> getErrors(const Ruleset& ruleset) const {
        return getErrors(&ruleset, nullptr);
    }
    std::vector<std::string> getErrors(const Ruleset* ruleset, const CountableProvider& provider) const {
        return getErrors(ruleset, &provider);
    }
    std::vector<std::string> getErrors(const Ruleset& ruleset, const CountableProvider& provider) const {
        return getErrors(&ruleset, &provider);
    }

    // Nested AST node classes mirroring Kotlin `Node.*`.
    class Constant;
    class NumericConstant;
    class UnaryOperation;
    class BinaryOperation;
    class Countable;
    class FunctionCall;
};

using NodePtr = std::shared_ptr<const Node>;

/** Constant value node that is also directly usable as a `Token` (mirrors `Node.Constant`). */
class Node::Constant : public Node, public virtual Token {
public:
    using Node::eval;
    using Node::getErrors;

    virtual double value() const noexcept = 0;

    double eval(const GameContext* context, const CountableProvider* provider) const override;
    std::vector<std::string> getErrors(const Ruleset* ruleset,
                                       const CountableProvider* provider) const override;
    double evalWithCallback(const CountableEvalCallback& countableEvaluator) const override;
    std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const override;
};

/** Literal floating-point numeric constant (mirrors `Node.NumericConstant`). */
class Node::NumericConstant final : public Node::Constant {
public:
    explicit NumericConstant(double val) noexcept;

    double value() const noexcept override { return value_; }
    std::string toString() const override;

private:
    double value_;
};

/** Prefix unary operation node (mirrors `Node.UnaryOperation`). */
class Node::UnaryOperation final : public Node {
public:
    using Node::eval;
    using Node::getErrors;

    UnaryOperation(const UnaryOperator& op, NodePtr operand);

    const UnaryOperator& operatorRef() const noexcept { return *operator_; }
    const NodePtr& operand() const noexcept { return operand_; }

    double eval(const GameContext* context, const CountableProvider* provider) const override;
    std::vector<std::string> getErrors(const Ruleset* ruleset,
                                       const CountableProvider* provider) const override;
    double evalWithCallback(const CountableEvalCallback& countableEvaluator) const override;
    std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const override;
    std::string toString() const override;

private:
    const UnaryOperator* operator_;
    NodePtr operand_;
};

/** Infix binary operation node (mirrors `Node.BinaryOperation`). */
class Node::BinaryOperation final : public Node {
public:
    using Node::eval;
    using Node::getErrors;

    BinaryOperation(const BinaryOperator& op, NodePtr left, NodePtr right);

    const BinaryOperator& operatorRef() const noexcept { return *operator_; }
    const NodePtr& left() const noexcept { return left_; }
    const NodePtr& right() const noexcept { return right_; }

    double eval(const GameContext* context, const CountableProvider* provider) const override;
    std::vector<std::string> getErrors(const Ruleset* ruleset,
                                       const CountableProvider* provider) const override;
    double evalWithCallback(const CountableEvalCallback& countableEvaluator) const override;
    std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const override;
    std::string toString() const override;

private:
    const BinaryOperator* operator_;
    NodePtr left_;
    NodePtr right_;
};

/**
 * Countable reference node representing `[countable]` in an expression (mirrors `Node.Countable`).
 * Caches a ruleset-invariant countable match when detected at tokenization time.
 */
class Node::Countable final : public Node, public virtual Token {
public:
    using Node::eval;
    using Node::getErrors;

    explicit Countable(std::string parameterText,
                       std::optional<ResolvedCountable> rulesetInvariantCountable = std::nullopt);

    const std::string& parameterText() const noexcept { return parameterText_; }
    bool hasRulesetInvariantCountable() const noexcept { return rulesetInvariantCountable_.has_value(); }

    double eval(const GameContext* context, const CountableProvider* provider) const override;
    std::vector<std::string> getErrors(const Ruleset* ruleset,
                                       const CountableProvider* provider) const override;
    double evalWithCallback(const CountableEvalCallback& countableEvaluator) const override;
    std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const override;
    std::string toString() const override;

private:
    std::optional<ResolvedCountable> getCountable(const Ruleset* ruleset,
                                                  const CountableProvider& activeProvider) const;

    std::string parameterText_;
    std::optional<ResolvedCountable> rulesetInvariantCountable_;
};

/** Variadic or fixed-arity function call node (mirrors `Node.FunctionCall`). */
class Node::FunctionCall final : public Node {
public:
    using Node::eval;
    using Node::getErrors;

    FunctionCall(const FunctionOperator& fn, std::vector<NodePtr> arguments);

    const FunctionOperator& functionRef() const noexcept { return *function_; }
    const std::vector<NodePtr>& arguments() const noexcept { return arguments_; }

    double eval(const GameContext* context, const CountableProvider* provider) const override;
    std::vector<std::string> getErrors(const Ruleset* ruleset,
                                       const CountableProvider* provider) const override;
    double evalWithCallback(const CountableEvalCallback& countableEvaluator) const override;
    std::vector<std::string> getErrorsWithValidator(
        const CountableMatchCallback& countableValidator) const override;
    std::string toString() const override;

private:
    const FunctionOperator* function_;
    std::vector<NodePtr> arguments_;
};

} // namespace unciv::models::ruleset::unique::expressions
