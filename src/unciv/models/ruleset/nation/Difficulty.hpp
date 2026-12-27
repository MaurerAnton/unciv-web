#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::nation {

/**
 * Difficulty level definition loaded from `Difficulties.json`
 * (e.g. Settler, Chieftain, Warlord, Prince, King, Emperor, Immortal, Deity).
 *
 * Note: Difficulty uniques are treated as part of `GlobalUniques`.
 *
 * Mirrors `com.unciv.models.ruleset.nation.Difficulty : RulesetObject()` 1:1.
 */
class Difficulty : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `Difficulty` from the complete `Ruleset`
     * and UI `FormattedLine` automatic link resolution.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.difficulties.keys` in insertion order. */
        std::function<gdx::OrderedSet<std::string>(const Ruleset& ruleset)> getRulesetDifficultyKeys;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;
    };

    // Player settings
    int baseHappiness = 0;
    float extraHappinessPerLuxury = 0.0f;
    float researchCostModifier = 1.0f;
    float unitCostModifier = 1.0f;
    int unitSupplyBase = 5;
    int unitSupplyPerCity = 2;
    float buildingCostModifier = 1.0f;
    float policyCostModifier = 1.0f;
    float unhappinessModifier = 1.0f;
    float barbarianBonus = 0.0f;
    int barbarianSpawnDelay = 0;
    std::vector<std::string> playerBonusStartingUnits;

    // AI & Barbarian settings
    std::optional<std::string> aiDifficultyLevel;
    float aiCityGrowthModifier = 1.0f;
    float aiUnitCostModifier = 1.0f;
    float aiBuildingCostModifier = 1.0f;
    float aiWonderCostModifier = 1.0f;
    float aiBuildingMaintenanceModifier = 1.0f;
    float aiUnitMaintenanceModifier = 1.0f;
    float aiUnitSupplyModifier = 0.0f;
    std::vector<std::string> aiFreeTechs;
    std::vector<std::string> aiMajorCivBonusStartingUnits;
    std::vector<std::string> aiCityStateBonusStartingUnits;
    float aiUnhappinessModifier = 1.0f;
    int turnBarbariansCanEnterPlayerTiles = 0;
    int clearBarbarianCampReward = 25;

    // Note: `aisExchangeTechs` is present in Difficulties.json but unused in upstream Unciv.

    Difficulty() = default;
    explicit Difficulty(std::string nameValue);
    Difficulty(const Difficulty&) = default;
    Difficulty& operator=(const Difficulty&) = default;
    Difficulty(Difficulty&&) noexcept = default;
    Difficulty& operator=(Difficulty&&) noexcept = default;
    ~Difficulty() override = default;

    /** Mirrors `override fun getUniqueTarget(): UniqueTarget = UniqueTarget.Difficulty`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Difficulty/$name"`. */
    std::string makeLink() const override;

    /**
     * Mirrors `override fun getSortGroup(ruleset: Ruleset) = ruleset.difficulties.keys.indexOf(name)`.
     * Returns `-1` if not found or if no difficulty-keys lookup hook is registered.
     */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Complete-type template equivalent of `getSortGroup(ruleset)` directly inspecting `ruleset.difficulties`. */
    template <typename RulesetT>
    int getSortGroupIn(const RulesetT& ruleset) const {
        int index = 0;
        for (const auto& entry : ruleset.difficulties) {
            if (entry.first == name) {
                return index;
            }
            ++index;
        }
        return -1;
    }

    /**
     * Generates Civilopedia `FormattedLine` JSON entries for Player settings, AI settings,
     * barbarian rules, and displayable uniques.
     * Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`.
     */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    Difficulty clone() const;

    bool equals(const Difficulty& other) const;
    bool operator==(const Difficulty& other) const { return equals(other); }
    bool operator!=(const Difficulty& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Difficulty fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for Difficulty.
void to_json(nlohmann::json& j, const Difficulty& difficulty);
void from_json(const nlohmann::json& j, Difficulty& difficulty);

} // namespace unciv::models::ruleset::nation
