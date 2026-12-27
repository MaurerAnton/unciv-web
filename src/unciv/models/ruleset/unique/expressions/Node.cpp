#include "unciv/models/ruleset/unique/expressions/Node.hpp"

#include "unciv/models/ruleset/unique/expressions/Operator.hpp"

#include <cmath>
#include <cstddef>
#include <iomanip>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

namespace {

std::string formatDoubleKotlin(double value) {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value < 0.0 ? "-Infinity" : "Infinity";
    if (value == 0.0) {
        return std::signbit(value) ? "-0.0" : "0.0";
    }

    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(15) << value;
    std::string result = oss.str();

    // JVM/Kotlin Double.toString appends ".0" for whole numbers without exponent notation.
    if (result.find('.') == std::string::npos &&
        result.find('e') == std::string::npos &&
        result.find('E') == std::string::npos) {
        result += ".0";
    }
    return result;
}

CountableProvider resolveActiveProvider(const CountableProvider* provider) {
    if (provider != nullptr) return *provider;
    return getCountableProvider();
}

} // namespace

// ============================================================================
// Node::Constant
// ============================================================================

double Node::Constant::eval(const GameContext* /*context*/,
                            const CountableProvider* /*provider*/) const {
    return value();
}

std::vector<std::string> Node::Constant::getErrors(const Ruleset* /*ruleset*/,
                                                   const CountableProvider* /*provider*/) const {
    return {};
}

double Node::Constant::evalWithCallback(
    const CountableEvalCallback& /*countableEvaluator*/) const {
    return value();
}

std::vector<std::string> Node::Constant::getErrorsWithValidator(
    const CountableMatchCallback& /*countableValidator*/) const {
    return {};
}

// ============================================================================
// Node::NumericConstant
// ============================================================================

Node::NumericConstant::NumericConstant(double val) noexcept
    : value_(val) {}

std::string Node::NumericConstant::toString() const {
    return formatDoubleKotlin(value_);
}

// ============================================================================
// Node::UnaryOperation
// ============================================================================

Node::UnaryOperation::UnaryOperation(const UnaryOperator& op, NodePtr operand)
    : operator_(&op), operand_(std::move(operand)) {}

double Node::UnaryOperation::eval(const GameContext* context,
                                  const CountableProvider* provider) const {
    return operator_->apply(operand_->eval(context, provider));
}

std::vector<std::string> Node::UnaryOperation::getErrors(const Ruleset* ruleset,
                                                         const CountableProvider* provider) const {
    return operand_->getErrors(ruleset, provider);
}

double Node::UnaryOperation::evalWithCallback(
    const CountableEvalCallback& countableEvaluator) const {
    return operator_->apply(operand_->evalWithCallback(countableEvaluator));
}

std::vector<std::string> Node::UnaryOperation::getErrorsWithValidator(
    const CountableMatchCallback& countableValidator) const {
    return operand_->getErrorsWithValidator(countableValidator);
}

std::string Node::UnaryOperation::toString() const {
    return "(" + operator_->toString() + " " + operand_->toString() + ")";
}

// ============================================================================
// Node::BinaryOperation
// ============================================================================

Node::BinaryOperation::BinaryOperation(const BinaryOperator& op, NodePtr left, NodePtr right)
    : operator_(&op), left_(std::move(left)), right_(std::move(right)) {}

double Node::BinaryOperation::eval(const GameContext* context,
                                   const CountableProvider* provider) const {
    return operator_->apply(left_->eval(context, provider), right_->eval(context, provider));
}

std::vector<std::string> Node::BinaryOperation::getErrors(const Ruleset* ruleset,
                                                          const CountableProvider* provider) const {
    std::vector<std::string> leftErrors = left_->getErrors(ruleset, provider);
    std::vector<std::string> rightErrors = right_->getErrors(ruleset, provider);
    leftErrors.reserve(leftErrors.size() + rightErrors.size());
    for (auto& err : rightErrors) {
        leftErrors.push_back(std::move(err));
    }
    return leftErrors;
}

double Node::BinaryOperation::evalWithCallback(
    const CountableEvalCallback& countableEvaluator) const {
    return operator_->apply(left_->evalWithCallback(countableEvaluator),
                            right_->evalWithCallback(countableEvaluator));
}

std::vector<std::string> Node::BinaryOperation::getErrorsWithValidator(
    const CountableMatchCallback& countableValidator) const {
    std::vector<std::string> leftErrors = left_->getErrorsWithValidator(countableValidator);
    std::vector<std::string> rightErrors = right_->getErrorsWithValidator(countableValidator);
    leftErrors.reserve(leftErrors.size() + rightErrors.size());
    for (auto& err : rightErrors) {
        leftErrors.push_back(std::move(err));
    }
    return leftErrors;
}

std::string Node::BinaryOperation::toString() const {
    return "(" + left_->toString() + " " + operator_->toString() + " " + right_->toString() + ")";
}

// ============================================================================
// Node::Countable
// ============================================================================

Node::Countable::Countable(std::string parameterText,
                           std::optional<ResolvedCountable> rulesetInvariantCountable)
    : parameterText_(std::move(parameterText)),
      rulesetInvariantCountable_(std::move(rulesetInvariantCountable)) {}

double Node::Countable::eval(const GameContext* context,
                             const CountableProvider* provider) const {
    const CountableProvider activeProvider = resolveActiveProvider(provider);
    const Ruleset* ruleset = activeProvider.getRulesetFromContext
                                 ? activeProvider.getRulesetFromContext(context)
                                 : nullptr;
    if (ruleset == nullptr) {
        // Graceful fallback so unexpected missing game context never crashes a running game.
        return 0.0;
    }

    const std::optional<ResolvedCountable> countable = getCountable(ruleset, activeProvider);
    if (!countable.has_value() || !countable->eval) {
        return 0.0;
    }

    const std::optional<int> result = countable->eval(parameterText_, context);
    return result.has_value() ? static_cast<double>(*result) : 0.0;
}

std::optional<ResolvedCountable> Node::Countable::getCountable(
    const Ruleset* ruleset, const CountableProvider& activeProvider) const {
    if (rulesetInvariantCountable_.has_value()) {
        return rulesetInvariantCountable_;
    }
    if (activeProvider.getMatching) {
        return activeProvider.getMatching(parameterText_, ruleset);
    }
    return std::nullopt;
}

std::vector<std::string> Node::Countable::getErrors(const Ruleset* ruleset,
                                                    const CountableProvider* provider) const {
    const CountableProvider activeProvider = resolveActiveProvider(provider);
    if (!getCountable(ruleset, activeProvider).has_value()) {
        return {"Unknown countable: " + parameterText_};
    }
    return {};
}

double Node::Countable::evalWithCallback(const CountableEvalCallback& countableEvaluator) const {
    if (!countableEvaluator) return 0.0;
    const std::optional<double> result = countableEvaluator(parameterText_);
    return result.has_value() ? *result : 0.0;
}

std::vector<std::string> Node::Countable::getErrorsWithValidator(
    const CountableMatchCallback& countableValidator) const {
    if (rulesetInvariantCountable_.has_value()) {
        return {};
    }
    if (!countableValidator || !countableValidator(parameterText_)) {
        return {"Unknown countable: " + parameterText_};
    }
    return {};
}

std::string Node::Countable::toString() const {
    return "[Countable: " + parameterText_ + "]";
}

// ============================================================================
// Node::FunctionCall
// ============================================================================

Node::FunctionCall::FunctionCall(const FunctionOperator& fn, std::vector<NodePtr> arguments)
    : function_(&fn), arguments_(std::move(arguments)) {}

double Node::FunctionCall::eval(const GameContext* context,
                                const CountableProvider* provider) const {
    std::vector<double> evaluatedArgs;
    evaluatedArgs.reserve(arguments_.size());
    for (const auto& arg : arguments_) {
        evaluatedArgs.push_back(arg->eval(context, provider));
    }
    return function_->apply(evaluatedArgs);
}

std::vector<std::string> Node::FunctionCall::getErrors(const Ruleset* ruleset,
                                                       const CountableProvider* provider) const {
    std::vector<std::string> errors;
    for (const auto& arg : arguments_) {
        std::vector<std::string> argErrors = arg->getErrors(ruleset, provider);
        for (auto& err : argErrors) {
            errors.push_back(std::move(err));
        }
    }
    return errors;
}

double Node::FunctionCall::evalWithCallback(
    const CountableEvalCallback& countableEvaluator) const {
    std::vector<double> evaluatedArgs;
    evaluatedArgs.reserve(arguments_.size());
    for (const auto& arg : arguments_) {
        evaluatedArgs.push_back(arg->evalWithCallback(countableEvaluator));
    }
    return function_->apply(evaluatedArgs);
}

std::vector<std::string> Node::FunctionCall::getErrorsWithValidator(
    const CountableMatchCallback& countableValidator) const {
    std::vector<std::string> errors;
    for (const auto& arg : arguments_) {
        std::vector<std::string> argErrors = arg->getErrorsWithValidator(countableValidator);
        for (auto& err : argErrors) {
            errors.push_back(std::move(err));
        }
    }
    return errors;
}

std::string Node::FunctionCall::toString() const {
    std::string out = "[FunctionCall: " + function_->symbol() + "(";
    for (std::size_t i = 0; i < arguments_.size(); ++i) {
        if (i > 0) out += ", ";
        out += arguments_[i]->toString();
    }
    out += ")]";
    return out;
}

} // namespace unciv::models::ruleset::unique::expressions
