#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tech {

class Era;

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byEra`.
 * Uses `(era.eraNumber, era.name)` when an era is resolved, or `(2000, "Other")` when unset.
 */
struct TechnologySubCategory {
    int sortGroup = 2000;
    std::string label = "Other";

    bool operator==(const TechnologySubCategory& other) const = default;
    bool operator!=(const TechnologySubCategory& other) const { return !(*this == other); }
};

/**
 * Technology definition loaded from `Techs.json` inside a [TechColumn].
 *
 * Mirrors `com.unciv.models.ruleset.tech.Technology : RulesetObject()` 1:1.
 */
class Technology : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `Technology` from complete higher-layer
     * definitions (`Ruleset`, `GameInfo`, `Civilization`, `TechnologyDescriptions`).
     *
     * Callbacks overlapping with `IHasUniques::RuntimeHooks` or `Conditionals::RuntimeHooks`
     * automatically fall back to those hooks when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.eras[eraName]`. */
        std::function<const Era*(const Ruleset&, std::string_view eraName)> getRulesetEra;

        /** Mirrors `gameInfo.ruleset`. */
        std::function<const Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;

        /** Mirrors `TechnologyDescriptions.getDescription(this, viewingCiv)`. */
        std::function<std::string(const Technology&, const logic::civilization::Civilization&)>
            getDescription;

        /** Mirrors `TechnologyDescriptions.getTechnologyCivilopediaTextLines(ruleset)`. */
        std::function<std::vector<nlohmann::json>(const Technology&, const Ruleset&)>
            getCivilopediaTextLines;
    };

    int cost = 0;
    gdx::OrderedSet<std::string> prerequisites;
    /** The column that this tech is in the tech tree (mirrors `var column: TechColumn? = null`). */
    TechColumn* column = nullptr;
    int row = 0;
    std::string quote;

    Technology() = default;
    explicit Technology(std::string nameValue);
    Technology(const Technology&) = default;
    Technology& operator=(const Technology&) = default;
    Technology(Technology&&) noexcept = default;
    Technology& operator=(Technology&&) noexcept = default;
    ~Technology() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Tech`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byEra(era(ruleset))`. */
    TechnologySubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byEra(era)`. */
    static TechnologySubCategory byEra(const Era* eraObj);

    /**
     * Returns the era name from the owning [column] (`fun era(): String = column!!.era`).
     * Throws `std::logic_error` if `column` is null.
     */
    std::string era() const;

    /** Mirrors `fun isContinuallyResearchable() = hasUnique(UniqueType.ResearchableMultipleTimes)`. */
    bool isContinuallyResearchable() const;

    /**
     * Get Civilization-specific description for TechPicker or AlertType.TechResearched.
     * Mirrors `fun getDescription(viewingCiv: Civilization)`.
     */
    std::string getDescription(const logic::civilization::Civilization& viewingCiv) const;

    /** Mirrors `override fun makeLink() = "Technology/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun era(ruleset: Ruleset) = ruleset.eras[era()]`. */
    const Era* era(const Ruleset& ruleset) const override;

    /**
     * Implements `UniqueParameterType.TechFilter`.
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

    /**
     * Wrapper so that if the way to require a tech with a Unique ever changes, this only needs
     * to change in one place.
     * Mirrors `fun uniqueIsRequirementForThisTech(unique: Unique): Boolean`.
     */
    bool uniqueIsRequirementForThisTech(const unique::Unique& unique) const;

    /** Mirrors `fun uniqueIsNotRequirementForThisTech(unique: Unique): Boolean`. */
    bool uniqueIsNotRequirementForThisTech(const unique::Unique& unique) const;

    /** Registers `Technology::toJson` and `Technology::fromJson` into `TechColumn::setTechnologyJsonHooks`. */
    static void registerTechColumnJsonHooks();

    Technology clone() const;

    bool equals(const Technology& other) const;
    bool operator==(const Technology& other) const { return equals(other); }
    bool operator!=(const Technology& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Technology fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for Technology.
void to_json(nlohmann::json& j, const Technology& tech);
void from_json(const nlohmann::json& j, Technology& tech);

} // namespace unciv::models::ruleset::tech
