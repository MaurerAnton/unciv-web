#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::validation {

/**
 * Severity levels for ruleset validation errors.
 * Declaration order is significant: higher ordinals represent more severe errors
 * and support ordering comparisons (`>=`, `>`, `max`, descending sort).
 *
 * Mirrors `com.unciv.models.ruleset.validation.RulesetErrorSeverity` 1:1.
 */
enum class RulesetErrorSeverity {
    /** Only appears in mod checker - used for possible misspellings, etc. */
    OK,
    /** Only appears in mod checker. */
    WarningOptionsOnly,
    Warning,
    /** Only appears in mod checker. */
    ErrorOptionsOnly,
    Error
};

inline constexpr std::size_t RULESET_ERROR_SEVERITY_COUNT = 5;

/** Static metadata describing a [RulesetErrorSeverity] enumerator. */
struct RulesetErrorSeverityMetadata {
    RulesetErrorSeverity severity = RulesetErrorSeverity::OK;
    std::string name;
    gdx::Color color = gdx::Color::GREEN;
    std::string iconName;
};

/**
 * Companion utilities and metadata lookups for [RulesetErrorSeverity].
 */
class RulesetErrorSeverityUtil {
public:
    /** All [RulesetErrorSeverity] entries in canonical declaration order. */
    static const std::array<RulesetErrorSeverity, RULESET_ERROR_SEVERITY_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<RulesetErrorSeverity, RULESET_ERROR_SEVERITY_COUNT>& values();

    /** Returns full static metadata for [severity]. */
    static const RulesetErrorSeverityMetadata& metadata(RulesetErrorSeverity severity);

    /** Canonical Kotlin enum constant name (e.g. "OK", "WarningOptionsOnly", "Error"). */
    static const std::string& name(RulesetErrorSeverity severity);

    /** Display color associated with [severity] (`RulesetErrorSeverity.color`). */
    static const gdx::Color& color(RulesetErrorSeverity severity);

    /** UI icon path associated with [severity] (`RulesetErrorSeverity.iconName`). */
    static const std::string& iconName(RulesetErrorSeverity severity);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static RulesetErrorSeverity valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<RulesetErrorSeverity> safeValueOf(std::string_view enumName);

    /** Returns true iff [enumName] matches a canonical [RulesetErrorSeverity] name. */
    static bool isValid(std::string_view enumName);

    static nlohmann::json toJson(RulesetErrorSeverity severity);
    static RulesetErrorSeverity fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset::validation` for ergonomic ADL access.
const RulesetErrorSeverityMetadata& rulesetErrorSeverityMetadata(RulesetErrorSeverity severity);
const std::string& rulesetErrorSeverityName(RulesetErrorSeverity severity);
const gdx::Color& rulesetErrorSeverityColor(RulesetErrorSeverity severity);
const std::string& rulesetErrorSeverityIconName(RulesetErrorSeverity severity);
RulesetErrorSeverity rulesetErrorSeverityValueOf(std::string_view enumName);
std::optional<RulesetErrorSeverity> rulesetErrorSeveritySafeValueOf(std::string_view enumName);
const std::string& toString(RulesetErrorSeverity severity);

std::ostream& operator<<(std::ostream& os, RulesetErrorSeverity severity);

void to_json(nlohmann::json& j, RulesetErrorSeverity severity);
void from_json(const nlohmann::json& j, RulesetErrorSeverity& severity);

/**
 * Single ruleset validation diagnostic pairing message text with severity.
 *
 * Mirrors `com.unciv.models.ruleset.validation.RulesetError` 1:1.
 */
class RulesetError {
public:
    std::string text;
    RulesetErrorSeverity errorSeverityToReport = RulesetErrorSeverity::Error;

    RulesetError() = default;
    RulesetError(std::string textValue, RulesetErrorSeverity severity);

    RulesetError(const RulesetError&) = default;
    RulesetError& operator=(const RulesetError&) = default;
    RulesetError(RulesetError&&) noexcept = default;
    RulesetError& operator=(RulesetError&&) noexcept = default;
    ~RulesetError() = default;

    bool operator==(const RulesetError& other) const = default;
    bool operator!=(const RulesetError& other) const = default;

    std::string toString() const;

    nlohmann::json toJson() const;
    static RulesetError fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, const RulesetError& error);

void to_json(nlohmann::json& j, const RulesetError& error);
void from_json(const nlohmann::json& j, RulesetError& error);

/**
 * A container collecting errors in a [Ruleset].
 *
 * Mod-controlled warning suppression is handled in `add` overloads that accept a source object,
 * which can host suppression uniques. Bypassing these add methods ignores suppression; thus
 * `addAll` is intended for elements that were already suppression-checked.
 *
 * Mirrors `com.unciv.models.ruleset.validation.RulesetErrorList` 1:1.
 */
class RulesetErrorList {
public:
    using value_type = RulesetError;
    using iterator = std::vector<RulesetError>::iterator;
    using const_iterator = std::vector<RulesetError>::const_iterator;
    using size_type = std::size_t;

    /**
     * Optional runtime callbacks decoupling `RulesetErrorList` from the complete
     * definition of `Ruleset`.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.modOptions`. */
        std::function<const ModOptions*(const Ruleset& ruleset)> getRulesetModOptions;
    };

    /**
     * Constructs an error list for [ruleset] (needed to inspect `modOptions` for
     * `UniqueType::SuppressWarnings` uniques). Leave `nullptr` only for validation results
     * that require no global suppression checks.
     */
    explicit RulesetErrorList(const Ruleset* ruleset = nullptr);

    /** Convenience reference constructor forwarding to `RulesetErrorList(&ruleset)`. */
    explicit RulesetErrorList(const Ruleset& ruleset);

    RulesetErrorList(const RulesetErrorList&) = default;
    RulesetErrorList& operator=(const RulesetErrorList&) = default;
    RulesetErrorList(RulesetErrorList&&) noexcept = default;
    RulesetErrorList& operator=(RulesetErrorList&&) noexcept = default;
    ~RulesetErrorList() = default;

    /** Standalone factory reading `UniqueType::SuppressWarnings` directly from [modOptions]. */
    static RulesetErrorList fromModOptions(const ModOptions& modOptions);

    /** Standalone factory initialized with explicit global suppression filters. */
    static RulesetErrorList withSuppressionFilters(
        std::unordered_set<std::string> suppressionFilters);

    /**
     * Add an [element], preventing duplicates (in which case the highest severity wins)
     * and honoring warning suppressions from global ModOptions, [sourceObject], and [sourceUnique].
     *
     * @param sourceObject the originating object, which can host suppressions (pass `nullptr` if unavailable).
     * @param sourceUnique the originating unique, to inspect for suppression modifiers (pass `nullptr` if unavailable).
     */
    bool add(const RulesetError& element,
             const unique::IHasUniques* sourceObject,
             const unique::Unique* sourceUnique = nullptr);

    /**
     * Shortcut: Add a new [RulesetError] built from [text] and [errorSeverityToReport].
     *
     * @param sourceObject the originating object, which can host suppressions (pass `nullptr` if unavailable).
     * @param sourceUnique the originating unique, to inspect for suppression modifiers (pass `nullptr` if unavailable).
     */
    bool add(std::string text,
             RulesetErrorSeverity errorSeverityToReport = RulesetErrorSeverity::Error,
             const unique::IHasUniques* sourceObject = nullptr,
             const unique::Unique* sourceUnique = nullptr);

    /**
     * Direct unchecked append mirroring Kotlin's deprecated `override fun add(element: RulesetError)`.
     */
    [[deprecated("No adding without explicit source object")]]
    bool add(const RulesetError& element);

    /** Add all [elements] with duplicate check, but without suppression check. */
    bool addAll(const std::vector<RulesetError>& elements);
    bool addAll(const RulesetErrorList& elements);

    /** Mirrors Kotlin `rulesetErrors += other` (delegates to `addAll`). */
    RulesetErrorList& operator+=(const RulesetErrorList& elements);
    RulesetErrorList& operator+=(const std::vector<RulesetError>& elements);

    /** Returns the highest severity among collected errors, or `RulesetErrorSeverity::OK` if empty. */
    RulesetErrorSeverity getFinalSeverity() const;

    /** @return `true` means severe errors make the mod unplayable. */
    bool isError() const;

    /** @return `true` means problems exist, Options screen mod checker or vanilla unit tests should complain. */
    bool isNotOK() const;

    /** @return `true` means at least errors impacting gameplay exist, new game screen should warn or block. */
    bool isWarnUser() const;

    /** Formats collected errors, excluding `OK` and `WarningOptionsOnly` unless [unfiltered] is true. */
    std::string getErrorText(bool unfiltered = false) const;

    /** Formats collected errors matching [filter], stably sorted from most to least severe. */
    std::string getErrorText(const std::function<bool(const RulesetError&)>& filter) const;

    // Collection accessors mirroring ArrayList<RulesetError>
    bool empty() const noexcept { return items_.empty(); }
    bool isEmpty() const noexcept { return items_.empty(); }
    bool isNotEmpty() const noexcept { return !items_.empty(); }
    size_type size() const noexcept { return items_.size(); }
    void clear() noexcept { items_.clear(); }
    void reserve(size_type capacity) { items_.reserve(capacity); }

    RulesetError& operator[](size_type index) { return items_[index]; }
    const RulesetError& operator[](size_type index) const { return items_[index]; }
    RulesetError& at(size_type index) { return items_.at(index); }
    const RulesetError& at(size_type index) const { return items_.at(index); }
    RulesetError& front() { return items_.front(); }
    const RulesetError& front() const { return items_.front(); }
    RulesetError& back() { return items_.back(); }
    const RulesetError& back() const { return items_.back(); }

    iterator begin() noexcept { return items_.begin(); }
    iterator end() noexcept { return items_.end(); }
    const_iterator begin() const noexcept { return items_.begin(); }
    const_iterator end() const noexcept { return items_.end(); }
    const_iterator cbegin() const noexcept { return items_.cbegin(); }
    const_iterator cend() const noexcept { return items_.cend(); }

    const std::vector<RulesetError>& items() const noexcept { return items_; }
    const std::unordered_set<std::string>& globalSuppressionFilters() const noexcept {
        return globalSuppressionFilters_;
    }

    bool operator==(const RulesetErrorList& other) const { return items_ == other.items_; }
    bool operator!=(const RulesetErrorList& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static RulesetErrorList fromJson(const nlohmann::json& j);

    /**
     * Helper factory for a single entry list (which can result in an empty list due to suppression).
     * Note: Valid source for `addAll` since suppression is already taken care of.
     */
    static RulesetErrorList of(
        std::string text,
        RulesetErrorSeverity severity = RulesetErrorSeverity::Error,
        const Ruleset* ruleset = nullptr,
        const unique::IHasUniques* sourceObject = nullptr,
        const unique::Unique* sourceUnique = nullptr);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool addWithDuplicateCheck(const RulesetError& element);

    /** @return `true` if the element is not present, or it was removed due to having a lower severity. */
    bool removeLowerSeverityDuplicate(const RulesetError& element);

    static std::unordered_set<std::string> extractSuppressionFilters(const ModOptions* modOptions);

    std::vector<RulesetError> items_;
    std::unordered_set<std::string> globalSuppressionFilters_;
};

void to_json(nlohmann::json& j, const RulesetErrorList& list);
void from_json(const nlohmann::json& j, RulesetErrorList& list);

} // namespace unciv::models::ruleset::validation
