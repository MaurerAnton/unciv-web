#include "unciv/models/ruleset/unique/expressions/Operator.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

namespace {

std::shared_ptr<const Operator> makeNonOwningOperatorPtr(const Operator& op) {
    return std::shared_ptr<const Operator>(&op, [](const Operator*) {});
}

// Mirrors Kotlin Iterable<Double>.maxOrNull() ?: 0.0 (propagates NaN).
double maxOrZero(const std::vector<double>& args) noexcept {
    if (args.empty()) return 0.0;
    double best = args[0];
    if (std::isnan(best)) return best;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const double v = args[i];
        if (std::isnan(v)) return v;
        if (best < v) best = v;
    }
    return best;
}

// Mirrors Kotlin Iterable<Double>.minOrNull() ?: 0.0 (propagates NaN).
double minOrZero(const std::vector<double>& args) noexcept {
    if (args.empty()) return 0.0;
    double best = args[0];
    if (std::isnan(best)) return best;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const double v = args[i];
        if (std::isnan(v)) return v;
        if (best > v) best = v;
    }
    return best;
}

} // namespace

// ============================================================================
// Entry constructors
// ============================================================================

UnaryOperatorEntry::UnaryOperatorEntry(std::string name,
                                       std::string symbol,
                                       Implementation implementation,
                                       std::string description)
    : name_(std::move(name)),
      symbol_(std::move(symbol)),
      implementation_(std::move(implementation)),
      description_(std::move(description)) {}

BinaryOperatorEntry::BinaryOperatorEntry(std::string name,
                                         std::string symbol,
                                         int precedence,
                                         bool isLeftAssociative,
                                         Implementation implementation)
    : name_(std::move(name)),
      symbol_(std::move(symbol)),
      precedence_(precedence),
      isLeftAssociative_(isLeftAssociative),
      implementation_(std::move(implementation)) {}

UnaryOrBinaryOperatorEntry::UnaryOrBinaryOperatorEntry(std::string name,
                                                       std::string symbol,
                                                       const UnaryOperator& unaryOp,
                                                       const BinaryOperator& binaryOp)
    : name_(std::move(name)),
      symbol_(std::move(symbol)),
      unary_(&unaryOp),
      binary_(&binaryOp) {}

FunctionOperatorEntry::FunctionOperatorEntry(std::string name,
                                             std::string symbol,
                                             IntRange arityRange,
                                             Implementation implementation)
    : name_(std::move(name)),
      symbol_(std::move(symbol)),
      arityRange_(arityRange),
      implementation_(std::move(implementation)) {}

NamedConstantEntry::NamedConstantEntry(std::string name, std::string symbol, double val)
    : name_(std::move(name)),
      symbol_(std::move(symbol)),
      value_(val) {}

ParenthesisEntry::ParenthesisEntry(std::string name, std::string symbol)
    : name_(std::move(name)),
      symbol_(std::move(symbol)) {}

// ============================================================================
// Operator::UnaryOperators
// ============================================================================

const UnaryOperatorEntry& Operator::UnaryOperators::Negation() {
    static const UnaryOperatorEntry entry(
        "Negation", "-", [](double operand) { return -operand; }, "negation");
    return entry;
}

const UnaryOperatorEntry& Operator::UnaryOperators::Ciel() {
    // Explicit UTF-8 bytes for U+221A (square root radical) to remain codepage-independent on MSVC.
    static const UnaryOperatorEntry entry(
        "Ciel", "\xE2\x88\x9A", [](double operand) { return std::sqrt(operand); }, "square root");
    return entry;
}

const UnaryOperatorEntry& Operator::UnaryOperators::Abs() {
    static const UnaryOperatorEntry entry(
        "Abs", "abs", [](double operand) { return std::fabs(operand); },
        "absolute value - turns negative into positive");
    return entry;
}

const UnaryOperatorEntry& Operator::UnaryOperators::Sqrt2() {
    static const UnaryOperatorEntry entry(
        "Sqrt2", "sqrt", [](double operand) { return std::sqrt(operand); }, "square root");
    return entry;
}

const UnaryOperatorEntry& Operator::UnaryOperators::Floor() {
    static const UnaryOperatorEntry entry(
        "Floor", "floor", [](double operand) { return std::floor(operand); }, "round down");
    return entry;
}

const UnaryOperatorEntry& Operator::UnaryOperators::Ceil() {
    static const UnaryOperatorEntry entry(
        "Ceil", "ceil", [](double operand) { return std::ceil(operand); }, "round up");
    return entry;
}

const std::array<const UnaryOperatorEntry*, 6>& Operator::UnaryOperators::entries() {
    static const std::array<const UnaryOperatorEntry*, 6> all = {
        &Negation(), &Ciel(), &Abs(), &Sqrt2(), &Floor(), &Ceil()
    };
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::UnaryOperators::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = [] {
        std::vector<std::shared_ptr<const Operator>> v;
        v.reserve(entries().size());
        for (const auto* entry : entries()) {
            v.push_back(makeNonOwningOperatorPtr(*entry));
        }
        return v;
    }();
    return all;
}

// ============================================================================
// Operator::BinaryOperators
// ============================================================================

const BinaryOperatorEntry& Operator::BinaryOperators::Addition() {
    static const BinaryOperatorEntry entry(
        "Addition", "+", 2, true, [](double left, double right) { return left + right; });
    return entry;
}

const BinaryOperatorEntry& Operator::BinaryOperators::Subtraction() {
    static const BinaryOperatorEntry entry(
        "Subtraction", "-", 2, true, [](double left, double right) { return left - right; });
    return entry;
}

const BinaryOperatorEntry& Operator::BinaryOperators::Multiplication() {
    static const BinaryOperatorEntry entry(
        "Multiplication", "*", 3, true, [](double left, double right) { return left * right; });
    return entry;
}

const BinaryOperatorEntry& Operator::BinaryOperators::Division() {
    static const BinaryOperatorEntry entry(
        "Division", "/", 3, true,
        [](double left, double right) { return right == 0.0 ? 0.0 : left / right; });
    return entry;
}

const BinaryOperatorEntry& Operator::BinaryOperators::Remainder() {
    // True mathematical modulo, always non-negative for positive divisor (matches upstream).
    static const BinaryOperatorEntry entry(
        "Remainder", "%", 3, true, [](double left, double right) {
            return std::fmod(std::fmod(left, right) + right, right);
        });
    return entry;
}

const BinaryOperatorEntry& Operator::BinaryOperators::Exponent() {
    static const BinaryOperatorEntry entry(
        "Exponent", "^", 4, false, [](double left, double right) { return std::pow(left, right); });
    return entry;
}

const std::array<const BinaryOperatorEntry*, 6>& Operator::BinaryOperators::entries() {
    static const std::array<const BinaryOperatorEntry*, 6> all = {
        &Addition(), &Subtraction(), &Multiplication(), &Division(), &Remainder(), &Exponent()
    };
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::BinaryOperators::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = [] {
        std::vector<std::shared_ptr<const Operator>> v;
        v.reserve(entries().size());
        for (const auto* entry : entries()) {
            v.push_back(makeNonOwningOperatorPtr(*entry));
        }
        return v;
    }();
    return all;
}

// ============================================================================
// Operator::UnaryOrBinaryOperators
// ============================================================================

const UnaryOrBinaryOperatorEntry& Operator::UnaryOrBinaryOperators::Minus() {
    static const UnaryOrBinaryOperatorEntry entry(
        "Minus", "-", UnaryOperators::Negation(), BinaryOperators::Subtraction());
    return entry;
}

const std::array<const UnaryOrBinaryOperatorEntry*, 1>& Operator::UnaryOrBinaryOperators::entries() {
    static const std::array<const UnaryOrBinaryOperatorEntry*, 1> all = {&Minus()};
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::UnaryOrBinaryOperators::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = {
        makeNonOwningOperatorPtr(Minus())
    };
    return all;
}

// ============================================================================
// Operator::Functions
// ============================================================================

const FunctionOperatorEntry& Operator::Functions::Max() {
    static const FunctionOperatorEntry entry(
        "Max", "max", IntRange{2, (std::numeric_limits<int>::max)()}, maxOrZero);
    return entry;
}

const FunctionOperatorEntry& Operator::Functions::Min() {
    static const FunctionOperatorEntry entry(
        "Min", "min", IntRange{2, (std::numeric_limits<int>::max)()}, minOrZero);
    return entry;
}

const std::array<const FunctionOperatorEntry*, 2>& Operator::Functions::entries() {
    static const std::array<const FunctionOperatorEntry*, 2> all = {&Max(), &Min()};
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::Functions::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = {
        makeNonOwningOperatorPtr(Max()),
        makeNonOwningOperatorPtr(Min())
    };
    return all;
}

// ============================================================================
// Operator::NamedConstants
// ============================================================================

const NamedConstantEntry& Operator::NamedConstants::Pi() {
    static const NamedConstantEntry entry("Pi", "pi", PI_VALUE);
    return entry;
}

const NamedConstantEntry& Operator::NamedConstants::Pi2() {
    // Explicit UTF-8 bytes for U+03C0 (Greek small letter pi) to remain codepage-independent on MSVC.
    static const NamedConstantEntry entry("Pi2", "\xCF\x80", PI_VALUE);
    return entry;
}

const NamedConstantEntry& Operator::NamedConstants::Euler() {
    static const NamedConstantEntry entry("Euler", "e", E_VALUE);
    return entry;
}

const std::array<const NamedConstantEntry*, 3>& Operator::NamedConstants::entries() {
    static const std::array<const NamedConstantEntry*, 3> all = {&Pi(), &Pi2(), &Euler()};
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::NamedConstants::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = {
        makeNonOwningOperatorPtr(Pi()),
        makeNonOwningOperatorPtr(Pi2()),
        makeNonOwningOperatorPtr(Euler())
    };
    return all;
}

// ============================================================================
// Operator::Parentheses
// ============================================================================

const ParenthesisEntry& Operator::Parentheses::Opening() {
    static const ParenthesisEntry entry("Opening", "(");
    return entry;
}

const ParenthesisEntry& Operator::Parentheses::Closing() {
    static const ParenthesisEntry entry("Closing", ")");
    return entry;
}

const std::array<const ParenthesisEntry*, 2>& Operator::Parentheses::entries() {
    static const std::array<const ParenthesisEntry*, 2> all = {&Opening(), &Closing()};
    return all;
}

const std::vector<std::shared_ptr<const Operator>>& Operator::Parentheses::sharedEntries() {
    static const std::vector<std::shared_ptr<const Operator>> all = {
        makeNonOwningOperatorPtr(Opening()),
        makeNonOwningOperatorPtr(Closing())
    };
    return all;
}

// ============================================================================
// Operator companion lookup
// ============================================================================

std::vector<std::shared_ptr<const Operator>> Operator::allEntries() {
    std::vector<std::shared_ptr<const Operator>> result;
    const auto appendAll = [&result](const std::vector<std::shared_ptr<const Operator>>& source) {
        result.insert(result.end(), source.begin(), source.end());
    };
    appendAll(UnaryOperators::sharedEntries());
    appendAll(BinaryOperators::sharedEntries());
    appendAll(UnaryOrBinaryOperators::sharedEntries()); // Overwrites '-' from Unary/Binary in cache
    appendAll(Functions::sharedEntries());
    appendAll(NamedConstants::sharedEntries());
    appendAll(Parentheses::sharedEntries());
    return result;
}

std::shared_ptr<const Operator> Operator::of(std::string_view symbol) {
    static const std::unordered_map<std::string, std::shared_ptr<const Operator>> cache = [] {
        std::unordered_map<std::string, std::shared_ptr<const Operator>> map;
        for (const auto& entry : allEntries()) {
            // Overwrite semantics intentionally mirror Kotlin's Sequence.associateBy { it.symbol }.
            map[entry->symbol()] = entry;
        }
        return map;
    }();

    const auto it = cache.find(std::string(symbol));
    if (it == cache.end()) return nullptr;
    return it->second;
}

} // namespace unciv::models::ruleset::unique::expressions
