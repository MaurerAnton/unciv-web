#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstddef>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::civilization {
enum class PlayerType;
namespace diplomacy {
enum class DiplomacyFlags;
enum class DiplomaticModifiers;
} // namespace diplomacy
} // namespace unciv::logic::civilization

namespace unciv::logic::map::mapunit::actions {
enum class UnitActionType;
} // namespace unciv::logic::map::mapunit::actions

namespace unciv::models {
enum class UnitActionType;
} // namespace unciv::models

namespace unciv::ui::screens::devconsole {

class DevConsolePopup;

/** An exception representing a minor user error in `DevConsolePopup` input. */
class ConsoleHintException : public std::exception {
public:
    std::string hint;

    explicit ConsoleHintException(std::string hintValue);
    ~ConsoleHintException() override = default;

    const char* what() const noexcept override;
};

/** An exception representing a user error in `DevConsolePopup` input. */
class ConsoleErrorException : public std::exception {
public:
    std::string error;

    explicit ConsoleErrorException(std::string errorValue);
    ~ConsoleErrorException() override = default;

    const char* what() const noexcept override;
};

/** An exception representing a user error in `DevConsolePopup` input involving a Unique text. */
class ConsoleUniqueErrorException : public ConsoleErrorException {
public:
    explicit ConsoleUniqueErrorException(std::string errorValue);
    ~ConsoleUniqueErrorException() override = default;
};

/** Trait supplying enum names, safe parsing, and Kotlin simpleName for `CliInput::enumValue`. */
template <typename EnumT>
struct CliEnumTraits;

/** Trait supplying Kotlin simpleName for `INamed` types used with `CliInput::find`. */
template <typename T>
struct CliTypeNameTraits {
    static std::string typeName() { return "Object"; }
};

/** Internal bridge resolving `console.gameInfo->ruleset.allRulesetObjects()` without header cycle. */
std::vector<const models::ruleset::IRulesetObject*> getAllRulesetObjectsForCliInput(
    const DevConsolePopup& console);

/**
 * Represents the method used to convert/display ruleset object (or other) names in console input.
 * - Method 1 (Dashed): lowercase and spaces replaced with `-`: `mechanized-infantry`.
 * - Method 2 (Quoted): titlecased first character, collapsed whitespace, presented with quotes:
 *   `"Mechanized Infantry"`, `"Ship of the Line"`.
 * - Supports open quoting (missing closing quote) for autocomplete.
 * - Supports method-agnostic comparison with other instances or strings.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.CliInput` 1:1.
 */
class CliInput {
public:
    enum class Method {
        Dashed,
        Quoted
    };

    static constexpr Method methodOr(Method lhs, Method rhs) noexcept {
        return (lhs == Method::Dashed && rhs == Method::Dashed) ? Method::Dashed : Method::Quoted;
    }

    static constexpr Method methodAnd(Method lhs, Method rhs) noexcept {
        return (lhs == Method::Quoted && rhs == Method::Quoted) ? Method::Quoted : Method::Dashed;
    }

    /** 'type': Dashed (lowercased with dashes) or Quoted (titlecased with quotes). */
    Method method = Method::Dashed;

    /** 'massaged' parameter text. */
    std::string content;

    explicit CliInput(std::string parameter, std::optional<Method> methodValue = std::nullopt);

    CliInput(const CliInput&) = default;
    CliInput& operator=(const CliInput&) = default;
    CliInput(CliInput&&) noexcept = default;
    CliInput& operator=(CliInput&&) noexcept = default;
    ~CliInput() = default;

    std::string toString() const;

    /**
     * Comparison for two `CliInput` instances:
     * - Two Dashed instances compare `content` directly.
     * - Two Quoted instances compare `content` case-insensitively.
     * - Mixed methods convert the Quoted side to Dashed representation.
     */
    int compareTo(const CliInput& other) const;

    /** Test equality for `this` with another `CliInput` or a `std::string_view` (case-insensitive). */
    bool equals(const CliInput& other) const;
    bool equals(std::string_view other) const;

    bool operator==(const CliInput& other) const { return equals(other); }
    bool operator!=(const CliInput& other) const { return !equals(other); }
    bool operator<(const CliInput& other) const { return compareTo(other) < 0; }
    bool operator<=(const CliInput& other) const { return compareTo(other) <= 0; }
    bool operator>(const CliInput& other) const { return compareTo(other) > 0; }
    bool operator>=(const CliInput& other) const { return compareTo(other) >= 0; }

    std::size_t hashCode() const;

    /** Returns an equivalent instance with the specified method. */
    CliInput toMethod(Method targetMethod) const;

    int compareTo(std::string_view other) const;
    int compareTo(std::string_view other, Method targetMethod) const;

    /** Similar to `equals`/`compareTo` in `method` treatment, checking common prefix only. */
    bool startsWith(const CliInput& other) const;

    bool isEmpty() const noexcept { return content.empty(); }
    bool isNotEmpty() const noexcept { return !content.empty(); }

    /** Length of the original parameter, for autocomplete replacing. */
    int originalLength() const noexcept { return static_cast<int>(original_.size()); }

    /** Original parameter with any outer quotes removed, for activatetrigger parameters. */
    std::string originalUnquoted() const;

    /** Parses `this` parameter as an Int number. Throws `ConsoleErrorException` on failure. */
    int toInt() const;

    /** Parses `this` parameter as a Float number. Throws `ConsoleErrorException` on failure. */
    float toFloat() const;

    /** Parses `this` parameter as a strict Boolean (`"true"` or `"false"`). */
    bool toBoolean() const;

    /** Parses `this` parameter as the name of a `Stat`. */
    models::stats::Stat toStat() const;

    /** Finds an enum instance of type `EnumT` whose name equals `this` parameter. */
    template <typename EnumT>
    std::optional<EnumT> enumValueOrNull() const {
        for (const std::string& enumName : CliEnumTraits<EnumT>::names()) {
            if (equals(enumName)) {
                return CliEnumTraits<EnumT>::safeValueOf(enumName);
            }
        }
        return std::nullopt;
    }

    /** Finds an enum instance of type `EnumT` whose name equals `this`, or throws `ConsoleErrorException`. */
    template <typename EnumT>
    EnumT enumValue() const {
        if (const auto found = enumValueOrNull<EnumT>(); found.has_value()) {
            return *found;
        }
        const std::vector<std::string> allNames = CliEnumTraits<EnumT>::names();
        throw ConsoleErrorException(
            "'" + toString() + "' is not a valid " + CliEnumTraits<EnumT>::typeName() +
            ". Options are: " + gdx::str::join(allNames, ", ", "[", "]") + ".");
    }

    /** Finds the first string entry that equals `this` parameter. */
    std::optional<std::string> findOrNull(const std::vector<std::string>& options) const;

    /** Finds the first string entry that equals `this` parameter, or throws `ConsoleErrorException`. */
    std::string find(const std::vector<std::string>& options, const std::string& typeName) const;

    /** Finds the first map value whose `name` equals `this` parameter (returns stable pointer). */
    template <typename T>
    const T* findOrNull(const gdx::OrderedMap<std::string, T>& options) const {
        for (const auto& [key, value] : options) {
            (void)key;
            if (equals(value.name)) {
                return &value;
            }
        }
        return nullptr;
    }

    /** Finds the first map value whose `name` equals `this`, or throws `ConsoleErrorException`. */
    template <typename T>
    const T& find(const gdx::OrderedMap<std::string, T>& options) const {
        if (const T* found = findOrNull(options)) {
            return *found;
        }
        std::vector<std::string> names;
        names.reserve(options.size());
        for (const auto& [key, value] : options) {
            (void)key;
            names.push_back(value.name);
        }
        throw ConsoleErrorException(
            "'" + toString() + "' is not a valid " + CliTypeNameTraits<T>::typeName() +
            ". Options are: " + joinStringsLimited(names) + ".");
    }

    /** Finds the first pointer entry whose `name` equals `this` parameter. */
    template <typename T>
    const T* findOrNull(const std::vector<const T*>& options) const {
        for (const T* value : options) {
            if (value != nullptr && equals(value->name)) {
                return value;
            }
        }
        return nullptr;
    }

    /** Finds the first pointer entry whose `name` equals `this`, or throws `ConsoleErrorException`. */
    template <typename T>
    const T& find(const std::vector<const T*>& options) const {
        if (const T* found = findOrNull(options)) {
            return *found;
        }
        std::vector<std::string> names;
        names.reserve(options.size());
        for (const T* value : options) {
            if (value != nullptr) {
                names.push_back(value->name);
            }
        }
        throw ConsoleErrorException(
            "'" + toString() + "' is not a valid " + CliTypeNameTraits<T>::typeName() +
            ". Options are: " + joinStringsLimited(names) + ".");
    }

    /** Finds the first pointer entry in an OrderedSet whose `name` equals `this` parameter. */
    template <typename T>
    const T* findOrNull(const gdx::OrderedSet<const T*>& options) const {
        for (const T* value : options) {
            if (value != nullptr && equals(value->name)) {
                return value;
            }
        }
        return nullptr;
    }

    /** Finds the first pointer entry in an OrderedSet whose `name` equals `this`, or throws. */
    template <typename T>
    const T& find(const gdx::OrderedSet<const T*>& options) const {
        if (const T* found = findOrNull(options)) {
            return *found;
        }
        std::vector<std::string> names;
        names.reserve(options.size());
        for (const T* value : options) {
            if (value != nullptr) {
                names.push_back(value->name);
            }
        }
        throw ConsoleErrorException(
            "'" + toString() + "' is not a valid " + CliTypeNameTraits<T>::typeName() +
            ". Options are: " + joinStringsLimited(names) + ".");
    }

    /**
     * Representation to include in strings that will pass through tr(), e.g. for notifications:
     * - Dashed input is returned as `[content]`.
     * - Quoted input is returned as `"[originalUnquoted]"` (quotes outside brackets).
     */
    std::string toStringAsPlaceholder() const;

    // --- Companion utilities ---

    static const CliInput& empty();

    static std::vector<CliInput> splitToCliInput(std::string_view input);

    static const CliInput& orEmpty(const CliInput* input);
    static const CliInput& orEmpty(const std::optional<CliInput>& input);

    /**
     * Finds ruleset objects of type `T` whose name matches `param`.
     * Mirrors `DevConsolePopup.findCliInput<T>(param)`.
     */
    template <typename T>
    static const T* findCliInput(const DevConsolePopup& console, const CliInput& param) {
        const auto allObjects = getAllRulesetObjectsForCliInput(console);
        for (const models::ruleset::IRulesetObject* obj : allObjects) {
            if (const auto* typed = dynamic_cast<const T*>(obj)) {
                if (param.equals(typed->name)) {
                    return typed;
                }
            }
        }
        return nullptr;
    }

    /**
     * Gets the string to replace the last parameter `lastWord` with from `allOptions`.
     * Mirrors `CliInput.getAutocompleteString`.
     */
    static std::optional<std::string> getAutocompleteString(
        const CliInput& lastWord,
        const std::vector<CliInput>& allOptions,
        DevConsolePopup& console);

    static std::optional<std::string> getAutocompleteString(
        const CliInput& lastWord,
        const std::vector<std::string>& allOptions,
        DevConsolePopup& console);

    static std::optional<std::string> getAutocompleteString(
        const CliInput& lastWord,
        const gdx::OrderedSet<std::string>& allOptions,
        DevConsolePopup& console);

    /** Joins strings with `limit` and truncation summary `"... (N not shown)"`. */
    static std::string joinStringsLimited(const std::vector<std::string>& items,
                                          std::string_view separator = ", ",
                                          std::string_view prefix = "",
                                          std::string_view postfix = "",
                                          std::size_t limit = 42);

private:
    std::string getAutocompleteStringImpl(Method paramMethod,
                                          std::optional<int> upTo = std::nullopt,
                                          std::string_view toAppend = "") const;

    std::string getDashedRepresentation() const;

    static bool hasLeadingQuote(std::string_view s) noexcept;
    static std::string removeOuterQuotes(std::string_view s);
    static std::string toDashedRepresentation(std::string_view s);
    static std::string toQuotedRepresentation(std::string_view s);

    /** Original unmassaged parameter text. */
    std::string original_;
};

constexpr CliInput::Method operator|(CliInput::Method lhs, CliInput::Method rhs) noexcept {
    return CliInput::methodOr(lhs, rhs);
}

constexpr CliInput::Method operator&(CliInput::Method lhs, CliInput::Method rhs) noexcept {
    return CliInput::methodAnd(lhs, rhs);
}

// Type-name trait specializations for ruleset/game types used in console commands.
template <>
struct CliTypeNameTraits<models::ruleset::tile::TileImprovement> {
    static std::string typeName() { return "TileImprovement"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::tile::Terrain> {
    static std::string typeName() { return "Terrain"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::tile::TileResource> {
    static std::string typeName() { return "TileResource"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::unit::BaseUnit> {
    static std::string typeName() { return "BaseUnit"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::unit::Promotion> {
    static std::string typeName() { return "Promotion"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::Quest> {
    static std::string typeName() { return "Quest"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::nation::Nation> {
    static std::string typeName() { return "Nation"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::nation::Difficulty> {
    static std::string typeName() { return "Difficulty"; }
};

template <>
struct CliTypeNameTraits<logic::city::City> {
    static std::string typeName() { return "City"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::Policy> {
    static std::string typeName() { return "Policy"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::tech::Technology> {
    static std::string typeName() { return "Technology"; }
};

template <>
struct CliTypeNameTraits<models::ruleset::Building> {
    static std::string typeName() { return "Building"; }
};

// Enum traits specializations (methods defined in CliInput.cpp).
template <>
struct CliEnumTraits<models::stats::Stat> {
    static std::vector<std::string> names();
    static std::optional<models::stats::Stat> safeValueOf(std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<logic::civilization::PlayerType> {
    static std::vector<std::string> names();
    static std::optional<logic::civilization::PlayerType> safeValueOf(std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<logic::civilization::diplomacy::DiplomacyFlags> {
    static std::vector<std::string> names();
    static std::optional<logic::civilization::diplomacy::DiplomacyFlags> safeValueOf(
        std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<logic::civilization::diplomacy::DiplomaticModifiers> {
    static std::vector<std::string> names();
    static std::optional<logic::civilization::diplomacy::DiplomaticModifiers> safeValueOf(
        std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<logic::map::mapgenerator::RiverGenerator::RiverDirections> {
    static std::vector<std::string> names();
    static std::optional<logic::map::mapgenerator::RiverGenerator::RiverDirections> safeValueOf(
        std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<logic::map::mapunit::actions::UnitActionType> {
    static std::vector<std::string> names();
    static std::optional<logic::map::mapunit::actions::UnitActionType> safeValueOf(
        std::string_view name);
    static std::string typeName();
};

template <>
struct CliEnumTraits<models::UnitActionType> {
    static std::vector<std::string> names();
    static std::optional<models::UnitActionType> safeValueOf(std::string_view name);
    static std::string typeName();
};

} // namespace unciv::ui::screens::devconsole

namespace std {

template <>
struct hash<unciv::ui::screens::devconsole::CliInput> {
    std::size_t operator()(const unciv::ui::screens::devconsole::CliInput& input) const noexcept {
        return input.hashCode();
    }
};

} // namespace std
