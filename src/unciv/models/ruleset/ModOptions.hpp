#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Mod configuration and metadata loaded from `ModOptions.json`.
 *
 * Mirrors `com.unciv.models.ruleset.ModOptions : IHasUniques` 1:1.
 * Includes all 24 ruleset element removal sets, `ModConstants`, unitset/tileset defaults,
 * automatic repository metadata, and mod-level uniques (`UniqueTarget::ModOptions`).
 */
class ModOptions : public virtual unique::IHasUniques {
public:
    // Modder choices
    bool isBaseRuleset = false;

    gdx::OrderedSet<std::string> beliefsToRemove;
    gdx::OrderedSet<std::string> buildingsToRemove;
    gdx::OrderedSet<std::string> cityStateTypesToRemove;
    gdx::OrderedSet<std::string> difficultiesToRemove;
    gdx::OrderedSet<std::string> eventsToRemove;
    gdx::OrderedSet<std::string> improvementsToRemove;
    gdx::OrderedSet<std::string> nationsToRemove;
    gdx::OrderedSet<std::string> personalitiesToRemove;
    gdx::OrderedSet<std::string> policyBranchesToRemove;
    gdx::OrderedSet<std::string> policiesToRemove;
    gdx::OrderedSet<std::string> questsToRemove;
    gdx::OrderedSet<std::string> religionsToRemove;
    gdx::OrderedSet<std::string> resourcesToRemove;
    gdx::OrderedSet<std::string> ruinRewardsToRemove;
    gdx::OrderedSet<std::string> specialistsToRemove;
    gdx::OrderedSet<std::string> speedsToRemove;
    gdx::OrderedSet<std::string> techsToRemove;
    gdx::OrderedSet<std::string> terrainsToRemove;
    gdx::OrderedSet<std::string> tutorialsToRemove;
    gdx::OrderedSet<std::string> unitsToRemove;
    gdx::OrderedSet<std::string> unitNameGroupsToRemove;
    gdx::OrderedSet<std::string> unitPromotionsToRemove;
    gdx::OrderedSet<std::string> unitTypesToRemove;
    gdx::OrderedSet<std::string> victoriesToRemove;

    ModConstants constants{};
    std::optional<std::string> unitset;
    std::optional<std::string> tileset;

    // Metadata, automatic
    std::string modUrl;
    std::string defaultBranch = "master";
    std::string author;
    std::string lastUpdated;
    int modSize = 0;
    std::vector<std::string> topics;

    ModOptions();
    ModOptions(const ModOptions&) = default;
    ModOptions& operator=(const ModOptions&) = default;
    ModOptions(ModOptions&&) noexcept = default;
    ModOptions& operator=(ModOptions&&) noexcept = default;
    ~ModOptions() override = default;

    // IHasUniques overrides
    const std::vector<unique::Unique>& uniqueObjects() const override;
    const unique::UniqueMap& uniqueMap() const override;
    unique::UniqueTarget getUniqueTarget() const override;

    ModOptions clone() const;

    bool equals(const ModOptions& other) const;
    bool operator==(const ModOptions& other) const { return equals(other); }
    bool operator!=(const ModOptions& other) const { return !equals(other); }

    nlohmann::json toJson(bool includeDefaults = false) const;
    void writeToJson(nlohmann::json& j, bool includeDefaults = false) const;
    void loadFromJson(const nlohmann::json& j);
    static ModOptions fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks for ModOptions.
void to_json(nlohmann::json& j, const ModOptions& options);
void from_json(const nlohmann::json& j, ModOptions& options);

} // namespace unciv::models::ruleset
