#pragma once

#include "unciv/models/ruleset/unique/expressions/Node.hpp"
#include "unciv/models/ruleset/unique/expressions/Tokenizer.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

class UnaryOperator;
class BinaryOperator;
class UnaryOrBinaryOperator;
class FunctionOperator;

/** Inclusive integer range mirroring Kotlin's `IntRange` for function arity checks. */
struct IntRange {
    int first = 0;
    int last = 0;

    constexpr bool contains(int value) const noexcept {
        return value >= first && value <= last;
    }

    constexpr bool operator==(const IntRange& other) const noexcept = default;
};

/**
 * Sealed operator hierarchy for mathematical expression parsing and evaluation.
 *
 * Mirrors `com.unciv.models.ruleset.unique.expressions.Operator`.
 */
class Operator : public virtual Token {
public:
    virtual const std::string& symbol() const noexcept = 0;

    // Nested interface aliases matching Kotlin `Operator.*` notation.
    using Unary = UnaryOperator;
    using Binary = BinaryOperator;
    using UnaryOrBinary = UnaryOrBinaryOperator;
    using Function = FunctionOperator;

    // Nested operator registries mirroring Kotlin `Operator.*` enum classes.
    struct UnaryOperators;
    struct BinaryOperators;
    struct UnaryOrBinaryOperators;
    struct Functions;
    struct NamedConstants;
    struct Parentheses;

    /** Looks up an operator by its exact symbol (e.g. "+", "-", U+221A radical, "max", "pi", "("). */
    static std::shared_ptr<const Operator> of(std::string_view symbol);

    /** Returns all registered operators in canonical Kotlin declaration order. */
    static std::vector<std::shared_ptr<const Operator>> allEntries();
};

/** Prefix unary operator interface (mirrors `Operator.Unary`). */
class UnaryOperator : public Operator {
public:
    using Implementation = std::function<double(double)>;

    virtual double apply(double operand) const = 0;
    virtual const Implementation& implementation() const noexcept = 0;

    bool canBeUnary() const noexcept override { return true; }
    const UnaryOperator& fetchUnaryOperator() const override { return *this; }
};

/** Infix binary operator interface (mirrors `Operator.Binary`). */
class BinaryOperator : public Operator {
public:
    using Implementation = std::function<double(double, double)>;

    /** Higher numbers are evaluated first. */
    virtual int precedence() const noexcept = 0;
    virtual bool isLeftAssociative() const noexcept = 0;
    virtual double apply(double left, double right) const = 0;
    virtual const Implementation& implementation() const noexcept = 0;

    bool canBeBinary() const noexcept override { return true; }
    const BinaryOperator& fetchBinaryOperator() const override { return *this; }
};

/** Ambiguous operator usable as either prefix unary or infix binary (mirrors `Operator.UnaryOrBinary`). */
class UnaryOrBinaryOperator : public Operator {
public:
    virtual const UnaryOperator& unary() const noexcept = 0;
    virtual const BinaryOperator& binary() const noexcept = 0;

    bool canBeUnary() const noexcept override { return true; }
    bool canBeBinary() const noexcept override { return true; }
    const UnaryOperator& fetchUnaryOperator() const override { return unary(); }
    const BinaryOperator& fetchBinaryOperator() const override { return binary(); }
};

/** Function operator interface accepting comma-separated arguments (mirrors `Operator.Function`). */
class FunctionOperator : public Operator {
public:
    using Implementation = std::function<double(const std::vector<double>&)>;

    /** Number of arguments the function accepts - can be a range for variadic functions. */
    virtual IntRange arityRange() const noexcept = 0;
    virtual double apply(const std::vector<double>& args) const = 0;
    virtual const Implementation& implementation() const noexcept = 0;
};

/** Concrete entry for `Operator::UnaryOperators`. */
class UnaryOperatorEntry final : public UnaryOperator {
public:
    UnaryOperatorEntry(std::string name,
                       std::string symbol,
                       Implementation implementation,
                       std::string description);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    const std::string& description() const noexcept { return description_; }
    double apply(double operand) const override { return implementation_(operand); }
    const Implementation& implementation() const noexcept override { return implementation_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
    Implementation implementation_;
    std::string description_;
};

/** Concrete entry for `Operator::BinaryOperators`. */
class BinaryOperatorEntry final : public BinaryOperator {
public:
    BinaryOperatorEntry(std::string name,
                        std::string symbol,
                        int precedence,
                        bool isLeftAssociative,
                        Implementation implementation);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    int precedence() const noexcept override { return precedence_; }
    bool isLeftAssociative() const noexcept override { return isLeftAssociative_; }
    double apply(double left, double right) const override { return implementation_(left, right); }
    const Implementation& implementation() const noexcept override { return implementation_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
    int precedence_;
    bool isLeftAssociative_;
    Implementation implementation_;
};

/** Concrete entry for `Operator::UnaryOrBinaryOperators`. */
class UnaryOrBinaryOperatorEntry final : public UnaryOrBinaryOperator {
public:
    UnaryOrBinaryOperatorEntry(std::string name,
                               std::string symbol,
                               const UnaryOperator& unaryOp,
                               const BinaryOperator& binaryOp);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    const UnaryOperator& unary() const noexcept override { return *unary_; }
    const BinaryOperator& binary() const noexcept override { return *binary_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
    const UnaryOperator* unary_;
    const BinaryOperator* binary_;
};

/** Concrete entry for `Operator::Functions`. */
class FunctionOperatorEntry final : public FunctionOperator {
public:
    FunctionOperatorEntry(std::string name,
                          std::string symbol,
                          IntRange arityRange,
                          Implementation implementation);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    IntRange arityRange() const noexcept override { return arityRange_; }
    double apply(const std::vector<double>& args) const override { return implementation_(args); }
    const Implementation& implementation() const noexcept override { return implementation_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
    IntRange arityRange_;
    Implementation implementation_;
};

/** Concrete entry for `Operator::NamedConstants` implementing both `Node::Constant` and `Operator`. */
class NamedConstantEntry final : public Node::Constant, public Operator {
public:
    NamedConstantEntry(std::string name, std::string symbol, double val);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    double value() const noexcept override { return value_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
    double value_;
};

/** Concrete entry for `Operator::Parentheses`. */
class ParenthesisEntry final : public Operator {
public:
    ParenthesisEntry(std::string name, std::string symbol);

    const std::string& name() const noexcept { return name_; }
    const std::string& symbol() const noexcept override { return symbol_; }
    std::string toString() const override { return symbol_; }

private:
    std::string name_;
    std::string symbol_;
};

/** Mirrors `Operator.UnaryOperators` enum entries in declaration order. */
struct Operator::UnaryOperators {
    using Entry = UnaryOperatorEntry;

    static const UnaryOperatorEntry& Negation();
    static const UnaryOperatorEntry& Ciel();
    static const UnaryOperatorEntry& Abs();
    static const UnaryOperatorEntry& Sqrt2();
    static const UnaryOperatorEntry& Floor();
    static const UnaryOperatorEntry& Ceil();

    static const std::array<const UnaryOperatorEntry*, 6>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

/** Mirrors `Operator.BinaryOperators` enum entries in declaration order. */
struct Operator::BinaryOperators {
    using Entry = BinaryOperatorEntry;

    static const BinaryOperatorEntry& Addition();
    static const BinaryOperatorEntry& Subtraction();
    static const BinaryOperatorEntry& Multiplication();
    static const BinaryOperatorEntry& Division();
    static const BinaryOperatorEntry& Remainder();
    static const BinaryOperatorEntry& Exponent();

    static const std::array<const BinaryOperatorEntry*, 6>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

/** Mirrors `Operator.UnaryOrBinaryOperators` enum entries in declaration order. */
struct Operator::UnaryOrBinaryOperators {
    using Entry = UnaryOrBinaryOperatorEntry;

    static const UnaryOrBinaryOperatorEntry& Minus();

    static const std::array<const UnaryOrBinaryOperatorEntry*, 1>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

/** Mirrors `Operator.Functions` enum entries in declaration order. */
struct Operator::Functions {
    using Entry = FunctionOperatorEntry;

    static const FunctionOperatorEntry& Max();
    static const FunctionOperatorEntry& Min();

    static const std::array<const FunctionOperatorEntry*, 2>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

/** Mirrors `Operator.NamedConstants` enum entries in declaration order. */
struct Operator::NamedConstants {
    using Entry = NamedConstantEntry;

    static constexpr double PI_VALUE = 3.14159265358979323846;
    static constexpr double E_VALUE = 2.71828182845904523536;

    static const NamedConstantEntry& Pi();
    static const NamedConstantEntry& Pi2();
    static const NamedConstantEntry& Euler();

    static const std::array<const NamedConstantEntry*, 3>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

/** Mirrors `Operator.Parentheses` enum entries in declaration order. */
struct Operator::Parentheses {
    using Entry = ParenthesisEntry;

    static const ParenthesisEntry& Opening();
    static const ParenthesisEntry& Closing();

    static const std::array<const ParenthesisEntry*, 2>& entries();
    static const std::vector<std::shared_ptr<const Operator>>& sharedEntries();
};

} // namespace unciv::models::ruleset::unique::expressions
