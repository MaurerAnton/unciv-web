#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Ancient Ruin reward entry loaded from `Ruins.json`.
 *
 * Mirrors `com.unciv.models.ruleset.RuinReward : RulesetObject()` 1:1.
 */
class RuinReward : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `RuinReward::isUnavailableBySettings`
     * from the complete `logic::GameInfo` definition.
     */
    struct RuntimeHooks {
        /** Mirrors `gameInfo.difficulty`. */
        std::function<std::string(const logic::GameInfo& gameInfo)> getGameInfoDifficulty;
    };

    /** Notification message displayed when this reward triggers (`val notification: String = ""`). */
    std::string notification;

    /** Difficulty names on which this ruin reward cannot be selected (`val excludedDifficulties: List<String>`). */
    std::vector<std::string> excludedDifficulties;

    /** Relative selection weight when randomly choosing a ruin reward (`val weight: Int = 1`). */
    int weight = 1;

    /** Accent color string used in Civilopedia display (`val color: String = ""`). */
    std::string color;

    RuinReward() = default;
    explicit RuinReward(std::string nameValue);
    RuinReward(const RuinReward&) = default;
    RuinReward& operator=(const RuinReward&) = default;
    RuinReward(RuinReward&&) noexcept = default;
    RuinReward& operator=(RuinReward&&) noexcept = default;
    ~RuinReward() override = default;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Ruins`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** No dedicated Civilopedia category (`override fun makeLink() = ""`). */
    std::string makeLink() const override;

    /**
     * Returns true if `gameInfo.difficulty` is listed in `excludedDifficulties` or if
     * `RulesetObject::isUnavailableBySettings(gameInfo)` returns true.
     * Mirrors `override fun isUnavailableBySettings(gameInfo: GameInfo)`.
     */
    bool isUnavailableBySettings(const logic::GameInfo& gameInfo) const override;

    /** Standalone helper checking whether [difficulty] is in `excludedDifficulties`. */
    bool isExcludedForDifficulty(std::string_view difficulty) const;

    RuinReward clone() const;

    bool equals(const RuinReward& other) const;
    bool operator==(const RuinReward& other) const { return equals(other); }
    bool operator!=(const RuinReward& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static RuinReward fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for RuinReward.
void to_json(nlohmann::json& j, const RuinReward& reward);
void from_json(const nlohmann::json& j, RuinReward& reward);

} // namespace unciv::models::ruleset
