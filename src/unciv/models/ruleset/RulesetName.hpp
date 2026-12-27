#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * A ruleset name entry for checks that need to reason about translation keys across ruleset sources.
 *
 * The same raw `name` can be valid in more than one place, but still share a translation key.
 * `source` identifies the object type or field that contributed it, and `originRuleset` helps
 * validation distinguish built-in reuse from modded name collisions.
 *
 * Mirrors `com.unciv.models.ruleset.RulesetName`.
 */
struct RulesetName {
    std::string name;
    std::string source;
    std::string originRuleset;

    RulesetName() = default;
    RulesetName(std::string nameValue, std::string sourceValue, std::string originRulesetValue);

    RulesetName(const RulesetName&) = default;
    RulesetName& operator=(const RulesetName&) = default;
    RulesetName(RulesetName&&) noexcept = default;
    RulesetName& operator=(RulesetName&&) noexcept = default;
    ~RulesetName() = default;

    /** Mirrors Kotlin data class `copy(...)`. */
    RulesetName copy(std::optional<std::string> newName = std::nullopt,
                     std::optional<std::string> newSource = std::nullopt,
                     std::optional<std::string> newOriginRuleset = std::nullopt) const;

    bool equals(const RulesetName& other) const;
    bool operator==(const RulesetName& other) const { return equals(other); }
    bool operator!=(const RulesetName& other) const { return !equals(other); }
    bool operator<(const RulesetName& other) const;

    int hashCode() const;
    std::string toString() const;

    nlohmann::json toJson() const;
    static RulesetName fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, const RulesetName& entry);

void to_json(nlohmann::json& j, const RulesetName& entry);
void from_json(const nlohmann::json& j, RulesetName& entry);

/** Extractor mirroring Kotlin's `(Ruleset.() -> Sequence<INamed>)`. */
using NamedSequenceExtractor = std::function<std::vector<const stats::INamed*>(const Ruleset&)>;

/**
 * Optional runtime integration hooks decoupling `RulesetName` helpers from complete definitions
 * of `Ruleset`, `RulesetCache`, and `IRulesetObject`.
 */
struct RulesetNameHooks {
    /** Returns `ruleset.name`. */
    std::function<std::string(const Ruleset&)> getRulesetName;
    /** Returns `ruleset.mods` in insertion order. */
    std::function<std::vector<std::string>(const Ruleset&)> getRulesetMods;
    /** Mirrors `RulesetCache[modName]`, returning nullptr if absent. */
    std::function<const Ruleset*(const std::string&)> lookupCachedRuleset;
    /** Mirrors `(named as? IRulesetObject)?.originRuleset ?: ""`. */
    std::function<std::string(const stats::INamed&)> getObjectOriginRuleset;
    /** Optional override for `named::class.simpleName` (defaults to portable RTTI extraction). */
    std::function<std::string(const stats::INamed&)> getObjectSimpleName;
};

/** Registers runtime hooks used by `toRulesetName`, `rulesetName`, and `findOrigin`. */
void setRulesetNameHooks(RulesetNameHooks hooks);

/** Resets runtime hooks to their default unset state. */
void clearRulesetNameHooks();

/**
 * Extracts an unqualified C++ class name from `std::type_info` portably across
 * GCC, Clang, AppleClang, Emscripten (Itanium ABI), and MSVC, falling back to `"RulesetObject"`.
 */
std::string extractSimpleClassName(const std::type_info& typeInfo);

/** Mirrors Kotlin `this::class.simpleName ?: "RulesetObject"` on an `INamed` instance. */
std::string simpleTypeName(const stats::INamed& named);

/** Lightweight component ruleset view for standalone origin resolution without `RulesetCache`. */
struct RulesetOriginComponent {
    std::string name;
    std::vector<const stats::INamed*> namedObjects;
};

/**
 * Standalone equivalent of `INamed.findOrigin` operating directly on a ruleset name and
 * ordered list of component rulesets (searched in reverse order so the last overriding mod wins).
 */
std::string findOriginInComponents(const stats::INamed& named,
                                   const std::string& rulesetName,
                                   const std::vector<RulesetOriginComponent>& componentRulesets);

/**
 * Resolves the origin ruleset for `named` within `ruleset`, searching component rulesets in reverse
 * order via `RulesetCache` when `ruleset.name` is empty and `getINamed` is provided.
 *
 * Mirrors `private fun INamed.findOrigin(ruleset: Ruleset, getINamed: (Ruleset.() -> Sequence<INamed>)?)`.
 */
std::string findOrigin(const stats::INamed& named,
                       const Ruleset& ruleset,
                       const NamedSequenceExtractor& getINamed = nullptr);

/**
 * Constructs a `RulesetName` from an `INamed` object and its containing `Ruleset`.
 *
 * Mirrors `internal fun INamed.toRulesetName(ruleset: Ruleset, getINamed: (Ruleset.() -> Sequence<INamed>)? = null)`.
 */
RulesetName toRulesetName(const stats::INamed& named,
                          const Ruleset& ruleset,
                          const NamedSequenceExtractor& getINamed = nullptr);

/**
 * Standalone overload of `toRulesetName` operating on an explicit ruleset name, optional
 * object `originRuleset`, and ordered component rulesets.
 */
RulesetName toRulesetName(const stats::INamed& named,
                          const std::string& rulesetName,
                          const std::vector<RulesetOriginComponent>& componentRulesets,
                          const std::string& explicitOriginRuleset = "");

/**
 * Constructs a `RulesetName` whose default `originRuleset` is `ruleset.name`.
 *
 * Mirrors `internal fun Ruleset.rulesetName(name: String, source: String, originRuleset: String = this.name)`.
 */
RulesetName rulesetName(const Ruleset& ruleset,
                        const std::string& name,
                        const std::string& source);

RulesetName rulesetName(const Ruleset& ruleset,
                        const std::string& name,
                        const std::string& source,
                        const std::string& originRuleset);

/** Convenience factory when `originRuleset` is already resolved as a string. */
RulesetName rulesetName(const std::string& name,
                        const std::string& source,
                        const std::string& originRuleset);

} // namespace unciv::models::ruleset

namespace std {

template <>
struct hash<unciv::models::ruleset::RulesetName> {
    std::size_t operator()(const unciv::models::ruleset::RulesetName& entry) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(entry.hashCode()));
    }
};

} // namespace std
