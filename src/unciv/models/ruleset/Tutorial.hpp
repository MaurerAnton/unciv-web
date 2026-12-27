#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byTutorialCategory`.
 * Defaults to `(-1, "Tutorials")` when a tutorial has no explicit category.
 */
struct TutorialSubCategory {
    int sortGroup = -1;
    std::string label = "Tutorials";

    bool operator==(const TutorialSubCategory& other) const = default;
    bool operator!=(const TutorialSubCategory& other) const { return !(*this == other); }
};

/**
 * Container for JSON-read "Tutorial" text loaded from `Tutorials.json`, potentially decorated
 * with `civilopediaText` lines and `uniques`.
 *
 * Two kinds exist: triggered tutorials (displayed in a popup, linked to `TutorialTrigger` via
 * `name` where the trigger value drops any leading `'_'` and replaces remaining `'_'` with `' '`)
 * and Civilopedia-only entries.
 *
 * Mirrors `com.unciv.models.ruleset.Tutorial : RulesetObject()` 1:1.
 */
class Tutorial : public RulesetObject {
public:
    /** Optional Civilopedia subcategory (`var category: String? = null`). */
    std::optional<std::string> category;

    /**
     * Sequential popup lines displayed one after another when this tutorial is triggered
     * (`val steps: ArrayList<String>? = null`).
     */
    std::optional<std::vector<std::string>> steps;

    Tutorial() = default;
    explicit Tutorial(std::string nameValue);
    Tutorial(const Tutorial&) = default;
    Tutorial& operator=(const Tutorial&) = default;
    Tutorial(Tutorial&&) noexcept = default;
    Tutorial& operator=(Tutorial&&) noexcept = default;
    ~Tutorial() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Tutorial`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Tutorial/$name"`. */
    std::string makeLink() const override;

    /**
     * Converts `steps` (if present) into `FormattedLine` JSON entries (`{"text": step}`).
     * Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`.
     */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /**
     * Gets the Civilopedia subcategory of this Tutorial, defaulting to `"Tutorials"` (`sortGroup = -1`).
     * Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byTutorialCategory(category)`.
     */
    TutorialSubCategory getSubCategory() const;
    TutorialSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byTutorialCategory(category)`. */
    static TutorialSubCategory byTutorialCategory(const std::optional<std::string>& categoryValue);

    /**
     * Resolves the expected `Tutorial::name` corresponding to [trigger] by dropping any leading
     * `'_'` from `tutorialTriggerValue(trigger)` and replacing remaining `'_'` with `' '`.
     */
    static std::string tutorialNameForTrigger(TutorialTrigger trigger);

    /** Returns true iff `name` matches `tutorialNameForTrigger(trigger)`. */
    bool matchesTrigger(TutorialTrigger trigger) const;

    Tutorial clone() const;

    bool equals(const Tutorial& other) const;
    bool operator==(const Tutorial& other) const { return equals(other); }
    bool operator!=(const Tutorial& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Tutorial fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks for Tutorial.
void to_json(nlohmann::json& j, const Tutorial& tutorial);
void from_json(const nlohmann::json& j, Tutorial& tutorial);

} // namespace unciv::models::ruleset
