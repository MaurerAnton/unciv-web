#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tech {

/**
 * Era definition loaded from `Eras.json` (e.g. Ancient era, Classical era, Information era).
 *
 * Mirrors `com.unciv.models.ruleset.tech.Era : RulesetObject()` 1:1.
 */
class Era : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `Era` from complete higher-layer definitions
     * (`Ruleset`, `PolicyBranch`, `BaseUnit`, `GameInfo`, `UncivGame`, `FormattedLine`).
     *
     * Callbacks overlapping with `IHasUniques::RuntimeHooks` or `Conditionals::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Returns all technologies in `ruleset.technologies.values` in insertion order. */
        std::function<std::vector<const Technology*>(const Ruleset&)> getRulesetTechnologies;

        /** Returns policy branches in `ruleset.policyBranches.values` whose `era == eraName`. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset&, std::string_view eraName)>
            getRulesetPolicyBranchesInEra;

        /** Mirrors `ruleset.allRulesetObjects()`. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset&)> getAllRulesetObjects;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;

        /** Mirrors `unitName in ruleset.units`. */
        std::function<bool(const Ruleset&, std::string_view unitName)> hasRulesetUnit;

        /** Mirrors `ruleset.units.values.firstOrNull { it.isCityFounder() }?.name`. */
        std::function<std::optional<std::string>(const Ruleset&)> findFirstCityFounderUnitName;

        /** Mirrors `ruleset.units.values.firstOrNull { it.hasUnique(UniqueType.BuildImprovements) }?.name`. */
        std::function<std::optional<std::string>(const Ruleset&)> findFirstImprovementBuilderUnitName;

        /** Mirrors `UncivGame.Current.gameInfo`. */
        std::function<const logic::GameInfo*()> getCurrentGameInfo;

        /** Mirrors `gameInfo.gameParameters.startingEra`. */
        std::function<std::string(const logic::GameInfo&)> getGameInfoStartingEra;

        /** Mirrors `gameInfo.ruleset`. */
        std::function<const Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;

        /** Mirrors `ruleset.eras[eraName]`. */
        std::function<const Era*(const Ruleset&, std::string_view eraName)> getRulesetEra;
    };

    int eraNumber = -1;
    int researchAgreementCost = 300;
    int startingSettlerCount = 1;
    std::string startingSettlerUnit = "Settler"; // For mods which have differently named settlers
    int startingWorkerCount = 0;
    std::string startingWorkerUnit = "Worker";
    int startingMilitaryUnitCount = 1;
    std::string startingMilitaryUnit = "Warrior";
    int startingGold = 0;
    int startingCulture = 0;
    int settlerPopulation = 1;
    std::vector<std::string> settlerBuildings;
    std::vector<std::string> startingObsoleteWonders;
    int baseUnitBuyCost = 200;
    int embarkDefense = 3;
    int startPercent = 0;
    std::string citySound = "cityClassical";

    gdx::OrderedMap<std::string, std::vector<std::string>> friendBonus;
    gdx::OrderedMap<std::string, std::vector<std::string>> allyBonus;

    /** Optional RGB triplet `[r, g, b]` in 0..255 loaded from `"iconRGB"`. */
    std::optional<std::vector<int>> iconRGB;

    Era() = default;
    explicit Era(std::string nameValue);
    Era(const Era&) = default;
    Era& operator=(const Era&) = default;
    Era(Era&&) noexcept = default;
    Era& operator=(Era&&) noexcept = default;
    ~Era() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Era`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Era/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextHeader() = FormattedLine(name, header = 2, color = getHexColor())`. */
    std::optional<nlohmann::json> getCivilopediaTextHeader() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSortGroup(ruleset: Ruleset): Int = eraNumber`. */
    int getSortGroup(const Ruleset& ruleset) const override;

    /**
     * Resolves starting Settler, Worker, and Military unit names for a civilization starting in this era.
     * Throws `std::runtime_error` (mirroring `UncivShowableException`) if required fallback units cannot be found.
     * Mirrors `fun getStartingUnits(ruleset: Ruleset): MutableList<String>`.
     */
    std::vector<std::string> getStartingUnits(const Ruleset& ruleset) const;

    /** Returns a fresh `gdx::Color` from `iconRGB`, or `gdx::Color::WHITE` when unset. */
    gdx::Color getColor() const;

    /** Mirrors `fun getHexColor() = "#" + getColor().toString().substring(0, 6)`. */
    std::string getHexColor() const;

    const std::optional<std::vector<int>>& getIconRGB() const { return iconRGB; }
    void setIconRGB(std::optional<std::vector<int>> rgbValue) { iconRGB = std::move(rgbValue); }

    /**
     * Implements `UniqueParameterType.EraFilter`.
     * Mirrors `fun matchesFilter(filter: String, state: GameContext? = null, multiFilter: Boolean = true): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr,
                       bool multiFilter = true) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state,
                       bool multiFilter = true) const;

    /** Mirrors `fun matchesSingleFilter(filter: String, state: GameContext? = null): Boolean`. */
    bool matchesSingleFilter(std::string_view filter,
                             const unique::GameContext* state = nullptr) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesSingleFilter(std::string_view filter,
                             const unique::GameContext& state) const;

    /** Mirrors `Era.Companion.eraConditionals`. */
    static const gdx::OrderedSet<unique::UniqueType>& eraConditionals();

    Era clone() const;

    bool equals(const Era& other) const;
    bool operator==(const Era& other) const { return equals(other); }
    bool operator!=(const Era& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Era fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::vector<const IRulesetObject*> getEraGatedObjects(const Ruleset& ruleset) const;
};

// nlohmann::json ADL serialization hooks for Era.
void to_json(nlohmann::json& j, const Era& era);
void from_json(const nlohmann::json& j, Era& era);

} // namespace unciv::models::ruleset::tech
