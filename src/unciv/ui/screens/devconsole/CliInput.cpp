#include "unciv/ui/screens/devconsole/CliInput.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <utility>

namespace unciv::ui::screens::devconsole {

namespace {

bool isRegexWhitespace(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\x0B' || ch == '\f' || ch == '\r';
}

char toUpperAscii(char ch) noexcept {
    if (ch >= 'a' && ch <= 'z') {
        return static_cast<char>(ch - ('a' - 'A'));
    }
    return ch;
}

int compareStrings(std::string_view lhs, std::string_view rhs) noexcept {
    const int cmp = lhs.compare(rhs);
    if (cmp < 0) return -1;
    if (cmp > 0) return 1;
    return 0;
}

int compareStringsIgnoreCase(std::string_view lhs, std::string_view rhs) {
    return compareStrings(gdx::str::toLower(lhs), gdx::str::toLower(rhs));
}

} // namespace

// --- Console Exceptions ---

ConsoleHintException::ConsoleHintException(std::string hintValue)
    : hint(std::move(hintValue)) {}

const char* ConsoleHintException::what() const noexcept {
    return hint.c_str();
}

ConsoleErrorException::ConsoleErrorException(std::string errorValue)
    : error(std::move(errorValue)) {}

const char* ConsoleErrorException::what() const noexcept {
    return error.c_str();
}

ConsoleUniqueErrorException::ConsoleUniqueErrorException(std::string errorValue)
    : ConsoleErrorException(std::move(errorValue)) {}

// --- Ruleset lookup bridge ---

std::vector<const models::ruleset::IRulesetObject*> getAllRulesetObjectsForCliInput(
    const DevConsolePopup& console) {
    if (console.gameInfo == nullptr) {
        return {};
    }
    return console.gameInfo->ruleset.allRulesetObjects();
}

// --- Enum traits specializations ---

std::vector<std::string> CliEnumTraits<models::stats::Stat>::names() {
    std::vector<std::string> out;
    const auto& entries = models::stats::StatUtil::entries();
    out.reserve(entries.size());
    for (const models::stats::Stat s : entries) {
        out.push_back(models::stats::StatUtil::name(s));
    }
    return out;
}

std::optional<models::stats::Stat> CliEnumTraits<models::stats::Stat>::safeValueOf(
    std::string_view name) {
    return models::stats::StatUtil::safeValueOf(name);
}

std::string CliEnumTraits<models::stats::Stat>::typeName() {
    return "Stat";
}

std::vector<std::string> CliEnumTraits<logic::civilization::PlayerType>::names() {
    std::vector<std::string> out;
    const auto& entries = logic::civilization::PlayerTypeUtil::entries();
    out.reserve(entries.size());
    for (const auto entry : entries) {
        out.push_back(logic::civilization::PlayerTypeUtil::name(entry));
    }
    return out;
}

std::optional<logic::civilization::PlayerType>
CliEnumTraits<logic::civilization::PlayerType>::safeValueOf(std::string_view name) {
    return logic::civilization::PlayerTypeUtil::safeValueOf(name);
}

std::string CliEnumTraits<logic::civilization::PlayerType>::typeName() {
    return "PlayerType";
}

std::vector<std::string> CliEnumTraits<logic::civilization::diplomacy::DiplomacyFlags>::names() {
    std::vector<std::string> out;
    const auto& entries = logic::civilization::diplomacy::DiplomacyFlagsUtil::entries();
    out.reserve(entries.size());
    for (const auto entry : entries) {
        out.push_back(logic::civilization::diplomacy::DiplomacyFlagsUtil::name(entry));
    }
    return out;
}

std::optional<logic::civilization::diplomacy::DiplomacyFlags>
CliEnumTraits<logic::civilization::diplomacy::DiplomacyFlags>::safeValueOf(std::string_view name) {
    return logic::civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(name);
}

std::string CliEnumTraits<logic::civilization::diplomacy::DiplomacyFlags>::typeName() {
    return "DiplomacyFlags";
}

std::vector<std::string>
CliEnumTraits<logic::civilization::diplomacy::DiplomaticModifiers>::names() {
    std::vector<std::string> out;
    const auto& entries = logic::civilization::diplomacy::DiplomaticModifiersUtil::entries();
    out.reserve(entries.size());
    for (const auto entry : entries) {
        out.push_back(logic::civilization::diplomacy::DiplomaticModifiersUtil::name(entry));
    }
    return out;
}

std::optional<logic::civilization::diplomacy::DiplomaticModifiers>
CliEnumTraits<logic::civilization::diplomacy::DiplomaticModifiers>::safeValueOf(
    std::string_view name) {
    return logic::civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(name);
}

std::string CliEnumTraits<logic::civilization::diplomacy::DiplomaticModifiers>::typeName() {
    return "DiplomaticModifiers";
}

std::vector<std::string>
CliEnumTraits<logic::map::mapgenerator::RiverGenerator::RiverDirections>::names() {
    return logic::map::mapgenerator::RiverGenerator::riverDirectionNames();
}

std::optional<logic::map::mapgenerator::RiverGenerator::RiverDirections>
CliEnumTraits<logic::map::mapgenerator::RiverGenerator::RiverDirections>::safeValueOf(
    std::string_view name) {
    return logic::map::mapgenerator::RiverGenerator::riverDirectionSafeValueOf(name);
}

std::string CliEnumTraits<logic::map::mapgenerator::RiverGenerator::RiverDirections>::typeName() {
    return "RiverDirections";
}

std::vector<std::string> CliEnumTraits<logic::map::mapunit::actions::UnitActionType>::names() {
    std::vector<std::string> out;
    const auto& entries = logic::map::mapunit::actions::UnitActionTypeUtil::entries();
    out.reserve(entries.size());
    for (const auto entry : entries) {
        out.push_back(logic::map::mapunit::actions::UnitActionTypeUtil::name(entry));
    }
    return out;
}

std::optional<logic::map::mapunit::actions::UnitActionType>
CliEnumTraits<logic::map::mapunit::actions::UnitActionType>::safeValueOf(std::string_view name) {
    return logic::map::mapunit::actions::UnitActionTypeUtil::safeValueOf(name);
}

std::string CliEnumTraits<logic::map::mapunit::actions::UnitActionType>::typeName() {
    return "UnitActionType";
}

std::vector<std::string> CliEnumTraits<models::UnitActionType>::names() {
    std::vector<std::string> out;
    const auto& entries = models::UnitActionTypeUtil::entries();
    out.reserve(entries.size());
    for (const auto entry : entries) {
        out.push_back(models::UnitActionTypeUtil::name(entry));
    }
    return out;
}

std::optional<models::UnitActionType> CliEnumTraits<models::UnitActionType>::safeValueOf(
    std::string_view name) {
    return models::UnitActionTypeUtil::safeValueOf(name);
}

std::string CliEnumTraits<models::UnitActionType>::typeName() {
    return "UnitActionType";
}

// --- CliInput ---

CliInput::CliInput(std::string parameter, std::optional<Method> methodValue)
    : method(methodValue.value_or(hasLeadingQuote(parameter) ? Method::Quoted : Method::Dashed)),
      content(method == Method::Dashed ? toDashedRepresentation(parameter)
                                       : toQuotedRepresentation(parameter)),
      original_(std::move(parameter)) {}

std::string CliInput::toString() const {
    if (method == Method::Dashed) {
        return content;
    }
    return "\"" + content + "\"";
}

int CliInput::compareTo(const CliInput& other) const {
    if (method == Method::Dashed && other.method == Method::Dashed) {
        return compareStrings(content, other.content);
    }
    if (method == Method::Quoted && other.method == Method::Quoted) {
        return compareStringsIgnoreCase(content, other.content);
    }
    if (method == Method::Dashed) {
        return compareStrings(content, toDashedRepresentation(other.original_));
    }
    return compareStrings(toDashedRepresentation(original_), other.content);
}

bool CliInput::equals(const CliInput& other) const {
    if (this == &other) {
        return true;
    }
    return compareTo(other) == 0;
}

bool CliInput::equals(std::string_view other) const {
    std::string stripped = gdx::str::replaceAll(other, "[", "");
    stripped = gdx::str::replaceAll(stripped, "]", "");
    return compareTo(stripped, method) == 0;
}

std::size_t CliInput::hashCode() const {
    return std::hash<std::string>{}(getDashedRepresentation());
}

std::string CliInput::getAutocompleteStringImpl(Method paramMethod,
                                                std::optional<int> upTo,
                                                std::string_view toAppend) const {
    const int requested = upTo.value_or(static_cast<int>(content.size()));
    if (paramMethod == Method::Dashed && method == Method::Dashed) {
        const int limit = std::max(0, std::min(requested, static_cast<int>(content.size())));
        return content.substr(0, static_cast<std::size_t>(limit)) + std::string(toAppend);
    }
    const std::string source =
        (method == Method::Quoted) ? content : toQuotedRepresentation(original_);
    const int limit = std::max(0, std::min(requested, static_cast<int>(source.size())));
    const std::string suffix = toAppend.empty() ? std::string() : ("\"" + std::string(toAppend));
    return "\"" + source.substr(0, static_cast<std::size_t>(limit)) + suffix;
}

std::string CliInput::getDashedRepresentation() const {
    if (method == Method::Dashed) {
        return content;
    }
    return toDashedRepresentation(original_);
}

CliInput CliInput::toMethod(Method targetMethod) const {
    if (method == targetMethod) {
        return *this;
    }
    return CliInput(original_, targetMethod);
}

int CliInput::compareTo(std::string_view other) const {
    return compareTo(other, method);
}

int CliInput::compareTo(std::string_view other, Method targetMethod) const {
    return compareTo(CliInput(std::string(other), targetMethod));
}

bool CliInput::startsWith(const CliInput& other) const {
    if (method == Method::Dashed && other.method == Method::Dashed) {
        return gdx::str::startsWith(content, other.content);
    }
    if (method == Method::Quoted && other.method == Method::Quoted) {
        return gdx::str::startsWith(content, other.content, true);
    }
    if (method == Method::Dashed) {
        return gdx::str::startsWith(content, toDashedRepresentation(other.original_));
    }
    return gdx::str::startsWith(toDashedRepresentation(original_), other.content);
}

std::string CliInput::originalUnquoted() const {
    return removeOuterQuotes(original_);
}

int CliInput::toInt() const {
    if (const auto value = gdx::str::toIntOrNull(content); value.has_value()) {
        return *value;
    }
    throw ConsoleErrorException("'" + toString() + "' is not a valid number.");
}

float CliInput::toFloat() const {
    if (const auto value = gdx::str::toFloatOrNull(content); value.has_value()) {
        return *value;
    }
    throw ConsoleErrorException("'" + toString() + "' is not a valid number.");
}

bool CliInput::toBoolean() const {
    if (content == "true") {
        return true;
    }
    if (content == "false") {
        return false;
    }
    throw ConsoleErrorException("'" + toString() + "' is not a valid boolean value.");
}

models::stats::Stat CliInput::toStat() const {
    if (const auto found = enumValueOrNull<models::stats::Stat>(); found.has_value()) {
        return *found;
    }
    throw ConsoleErrorException("'" + toString() + "' is not an acceptable Stat.");
}

std::optional<std::string> CliInput::findOrNull(const std::vector<std::string>& options) const {
    for (const std::string& option : options) {
        if (equals(option)) {
            return option;
        }
    }
    return std::nullopt;
}

std::string CliInput::find(const std::vector<std::string>& options,
                           const std::string& typeName) const {
    if (const auto found = findOrNull(options); found.has_value()) {
        return *found;
    }
    throw ConsoleErrorException(
        "'" + toString() + "' is not a valid " + typeName +
        ". Options are: " + joinStringsLimited(options));
}

std::string CliInput::toStringAsPlaceholder() const {
    if (method == Method::Dashed) {
        return "[" + content + "]";
    }
    return "\"[" + originalUnquoted() + "]\"";
}

const CliInput& CliInput::empty() {
    static const CliInput kEmpty("");
    return kEmpty;
}

bool CliInput::hasLeadingQuote(std::string_view s) noexcept {
    return !s.empty() && s.front() == '"';
}

std::string CliInput::removeOuterQuotes(std::string_view s) {
    const std::string noPrefix = gdx::str::removePrefix(s, "\"");
    return gdx::str::removeSuffix(noPrefix, "\"");
}

std::string CliInput::toDashedRepresentation(std::string_view s) {
    return gdx::str::replaceAll(gdx::str::toLower(removeOuterQuotes(s)), " ", "-");
}

std::string CliInput::toQuotedRepresentation(std::string_view s) {
    std::string out;
    out.reserve(s.size());

    std::size_t start = 0;
    bool foundNonQuote = false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '"') {
            start = i;
            foundNonQuote = true;
            break;
        }
    }

    std::size_t end = 0;
    if (foundNonQuote) {
        for (std::size_t i = s.size(); i > 0; --i) {
            if (s[i - 1] != '"') {
                end = i;
                break;
            }
        }
    }

    if (end > start) {
        out.push_back(toUpperAscii(s[start]));
        if (end > start + 1) {
            // Mirror `substring(start + 1, end).replace(Regex("(?<=\\s)\\s+"), "")`.
            bool prevWasWhitespace = false;
            for (std::size_t i = start + 1; i < end; ++i) {
                const char ch = s[i];
                const bool isWs = isRegexWhitespace(ch);
                if (isWs && prevWasWhitespace) {
                    continue;
                }
                out.push_back(ch);
                prevWasWhitespace = isWs;
            }
        }
    }

    return out;
}

std::vector<CliInput> CliInput::splitToCliInput(std::string_view input) {
    // Mirrors Regex: `"[^"]+(?:"|$)|\S+|(?:(?<=\s)$)`
    std::vector<CliInput> result;
    const std::size_t len = input.size();
    std::size_t pos = 0;

    while (pos <= len) {
        if (pos < len && input[pos] == '"' && pos + 1 < len && input[pos + 1] != '"') {
            const std::size_t start = pos;
            ++pos;
            while (pos < len && input[pos] != '"') {
                ++pos;
            }
            if (pos < len) {
                ++pos; // include closing quote if present
            }
            result.emplace_back(std::string(input.substr(start, pos - start)));
            continue;
        }
        if (pos < len && !isRegexWhitespace(input[pos])) {
            const std::size_t start = pos;
            while (pos < len && !isRegexWhitespace(input[pos])) {
                ++pos;
            }
            result.emplace_back(std::string(input.substr(start, pos - start)));
            continue;
        }
        if (pos == len && pos > 0 && isRegexWhitespace(input[pos - 1])) {
            result.emplace_back("");
            break;
        }
        ++pos;
    }

    return result;
}

const CliInput& CliInput::orEmpty(const CliInput* input) {
    return input != nullptr ? *input : empty();
}

const CliInput& CliInput::orEmpty(const std::optional<CliInput>& input) {
    return input.has_value() ? *input : empty();
}

std::optional<std::string> CliInput::getAutocompleteString(
    const CliInput& lastWord,
    const std::vector<CliInput>& allOptions,
    DevConsolePopup& console) {
    console.showResponse(std::nullopt, gdx::Color::WHITE);

    std::vector<CliInput> matchingOptions;
    for (const CliInput& option : allOptions) {
        if (option.startsWith(lastWord)) {
            matchingOptions.push_back(option);
        }
    }

    if (matchingOptions.empty()) {
        return std::nullopt;
    }
    if (matchingOptions.size() == 1) {
        return matchingOptions.front().getAutocompleteStringImpl(
            lastWord.method, std::nullopt, " ");
    }

    const Method showMethod = methodOr(lastWord.method, matchingOptions.front().method);
    std::vector<CliInput> displayOptions;
    displayOptions.reserve(matchingOptions.size());
    for (const CliInput& option : matchingOptions) {
        displayOptions.push_back(option.toMethod(showMethod));
    }
    std::stable_sort(displayOptions.begin(),
                     displayOptions.end(),
                     [](const CliInput& lhs, const CliInput& rhs) {
                         return lhs.content < rhs.content;
                     });

    std::vector<std::string> displayStrings;
    displayStrings.reserve(displayOptions.size());
    for (const CliInput& option : displayOptions) {
        displayStrings.push_back(option.toString());
    }

    const std::string message =
        joinStringsLimited(displayStrings, ", ", "Matching completions: ");
    gdx::Color hintColor = gdx::Color::LIME.cpy();
    hintColor.lerp(gdx::Color::OLIVE, 0.5f);
    console.showResponse(message, hintColor);

    const CliInput& firstOption = matchingOptions.front();
    const std::string firstDashed = firstOption.getDashedRepresentation();

    std::vector<std::string> dashedOptions;
    dashedOptions.reserve(matchingOptions.size());
    for (const CliInput& option : matchingOptions) {
        dashedOptions.push_back(option.getDashedRepresentation());
    }

    for (std::size_t index = 0; index < firstDashed.size(); ++index) {
        const char ch = firstDashed[index];
        bool diverges = false;
        for (const std::string& candidate : dashedOptions) {
            if (candidate.size() <= index || candidate[index] != ch) {
                diverges = true;
                break;
            }
        }
        if (diverges) {
            return firstOption.getAutocompleteStringImpl(
                lastWord.method, static_cast<int>(index), "");
        }
    }

    // Do not add space, e.g. found drill-i and user might want drill-ii
    return firstOption.getAutocompleteStringImpl(lastWord.method, std::nullopt, "");
}

std::optional<std::string> CliInput::getAutocompleteString(
    const CliInput& lastWord,
    const std::vector<std::string>& allOptions,
    DevConsolePopup& console) {
    std::vector<CliInput> converted;
    converted.reserve(allOptions.size());
    for (const std::string& option : allOptions) {
        converted.emplace_back(option);
    }
    return getAutocompleteString(lastWord, converted, console);
}

std::optional<std::string> CliInput::getAutocompleteString(
    const CliInput& lastWord,
    const gdx::OrderedSet<std::string>& allOptions,
    DevConsolePopup& console) {
    std::vector<CliInput> converted;
    converted.reserve(allOptions.size());
    for (const std::string& option : allOptions) {
        converted.emplace_back(option);
    }
    return getAutocompleteString(lastWord, converted, console);
}

std::string CliInput::joinStringsLimited(const std::vector<std::string>& items,
                                         std::string_view separator,
                                         std::string_view prefix,
                                         std::string_view postfix,
                                         std::size_t limit) {
    std::string out(prefix);
    const std::size_t count = items.size();
    const std::size_t toEmit = std::min(count, limit);
    for (std::size_t i = 0; i < toEmit; ++i) {
        if (i > 0) {
            out.append(separator);
        }
        out.append(items[i]);
    }
    if (count > limit) {
        if (toEmit > 0) {
            out.append(separator);
        }
        out.append("... (");
        out.append(std::to_string(count - limit));
        out.append(" not shown)");
    }
    out.append(postfix);
    return out;
}

} // namespace unciv::ui::screens::devconsole
