#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/stats/NamedStats.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Common interface for all ruleset objects combining `IHasUniques` and `ICivilopediaText`
 * metadata with an `originRuleset` marker.
 *
 * Mirrors `com.unciv.models.ruleset.IRulesetObject : IHasUniques, ICivilopediaText`.
 * `civilopediaText` stores raw `FormattedLine` JSON entries (matching `UnitType` and
 * `CityStateType`) until the UI `FormattedLine` type is linked.
 */
class IRulesetObject : public virtual unique::IHasUniques {
public:
    /** Optional runtime callbacks decoupling `IRulesetObject` from complete `Ruleset`. */
    struct RuntimeHooks {
        /** Mirrors `ruleset.mods.size`. */
        std::function<std::size_t(const Ruleset& ruleset)> getRulesetModsCount;
    };

    /** Originating ruleset or mod name (`var originRuleset: String`). */
    std::string originRuleset;

    /** Civilopedia `FormattedLine` entries loaded from `"civilopediaText"`. */
    std::vector<nlohmann::json> civilopediaText;

    IRulesetObject() = default;
    IRulesetObject(const IRulesetObject&) = default;
    IRulesetObject& operator=(const IRulesetObject&) = default;
    IRulesetObject(IRulesetObject&&) noexcept = default;
    IRulesetObject& operator=(IRulesetObject&&) noexcept = default;
    ~IRulesetObject() override = default;

    virtual const std::string& getOriginRuleset() const;
    virtual void setOriginRuleset(const std::string& rulesetName);

    /** Mirrors `override fun toString() = name`. */
    virtual std::string toString() const;

    // ICivilopediaText contract
    /** Creates the Civilopedia link string in `category/entryname` form (`ICivilopediaText.makeLink`). */
    virtual std::string makeLink() const = 0;

    /** Overrides icon name used in the Civilopedia entry list (`ICivilopediaText.getIconName`). */
    virtual std::string getIconName() const;

    /** Overrides alphabetical sorting in Civilopedia (`ICivilopediaText.getSortGroup`). */
    virtual int getSortGroup(const Ruleset& ruleset) const;

    /**
     * Generates default header line JSON (`FormattedLine(name, icon = makeLink(), header = 2)`).
     * Mirrors `ICivilopediaText.getCivilopediaTextHeader()`.
     */
    virtual std::optional<nlohmann::json> getCivilopediaTextHeader() const;

    /**
     * Generates automatic Civilopedia text lines for this object.
     * Mirrors `ICivilopediaText.getCivilopediaTextLines(ruleset)`.
     */
    virtual std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const;

    /**
     * Assembles JSON-supplied `civilopediaText` with `getCivilopediaTextHeader()`,
     * `getCivilopediaTextLines(ruleset)`, and origin mod attribution.
     * Mirrors `ICivilopediaText.assembleCivilopediaText(ruleset)`.
     */
    virtual std::vector<nlohmann::json> assembleCivilopediaTextLines(const Ruleset& ruleset) const;

    // JSON serialization hooks
    virtual nlohmann::json toJson() const;
    virtual void writeToJson(nlohmann::json& j) const;
    virtual void loadFromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    /** Writes `uniques`, `civilopediaText`, and `originRuleset` into [j] (omitting empties). */
    void writeRulesetObjectFieldsToJson(nlohmann::json& j) const;

    /** Loads `uniques`, `civilopediaText`, and `originRuleset` from [j] and invalidates caches. */
    void loadRulesetObjectFieldsFromJson(const nlohmann::json& j);
};

/**
 * Abstract base class for ruleset objects without direct `Stats` yields
 * (e.g. `Nation`, `Policy`, `Technology`, `Belief`, `Era`, `UnitType`, `Promotion`, `GlobalUniques`).
 *
 * Mirrors `com.unciv.models.ruleset.RulesetObject : IRulesetObject` 1:1.
 */
class RulesetObject : public virtual IRulesetObject {
public:
    RulesetObject() = default;
    explicit RulesetObject(std::string nameValue);

    RulesetObject(const RulesetObject&) = default;
    RulesetObject& operator=(const RulesetObject&) = default;
    RulesetObject(RulesetObject&&) noexcept = default;
    RulesetObject& operator=(RulesetObject&&) noexcept = default;
    ~RulesetObject() override = default;

    const std::vector<unique::Unique>& uniqueObjects() const override;
    const unique::UniqueMap& uniqueMap() const override;

    /** Mirrors `override fun toString() = name`. */
    std::string toString() const override;

    bool equalsRulesetObject(const RulesetObject& other) const;

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
};

/**
 * Abstract base class for ruleset objects that carry `NamedStats` yields
 * (e.g. `Building`, `Terrain`, `TileResource`, `TileImprovement`).
 *
 * Mirrors `com.unciv.models.ruleset.RulesetStatsObject : NamedStats(), IRulesetObject` 1:1.
 * Shares a single `stats::INamed::name` across `NamedStats` and `IRulesetObject` via virtual
 * inheritance and explicitly coordinates copy/move assignment to avoid duplicate base moves.
 */
class RulesetStatsObject : public stats::NamedStats, public virtual IRulesetObject {
public:
    RulesetStatsObject() = default;
    explicit RulesetStatsObject(std::string nameValue);
    RulesetStatsObject(std::string nameValue, const stats::Stats& stats);

    RulesetStatsObject(const RulesetStatsObject&) = default;
    RulesetStatsObject& operator=(const RulesetStatsObject& other);
    RulesetStatsObject(RulesetStatsObject&&) noexcept = default;
    RulesetStatsObject& operator=(RulesetStatsObject&& other) noexcept;
    ~RulesetStatsObject() override = default;

    const std::vector<unique::Unique>& uniqueObjects() const override;
    const unique::UniqueMap& uniqueMap() const override;

    /** Mirrors `NamedStats.toString() = name`. */
    std::string toString() const override;

    bool equalsRulesetStatsObject(const RulesetStatsObject& other) const;

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const IRulesetObject& obj);
void from_json(const nlohmann::json& j, IRulesetObject& obj);
void to_json(nlohmann::json& j, const RulesetObject& obj);
void from_json(const nlohmann::json& j, RulesetObject& obj);
void to_json(nlohmann::json& j, const RulesetStatsObject& obj);
void from_json(const nlohmann::json& j, RulesetStatsObject& obj);

} // namespace unciv::models::ruleset
