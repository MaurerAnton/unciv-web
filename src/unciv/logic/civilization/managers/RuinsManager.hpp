#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Selects and triggers Ancient Ruins rewards for a civilization while tracking the two
 * most recently chosen rewards so consecutive ruins do not repeat the same reward.
 *
 * Mirrors `com.unciv.logic.civilization.managers.RuinsManager : IsPartOfGameInfoSerialization` 1:1.
 */
class RuinsManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `RuinsManager` from complete `Civilization`
     * and `GameInfo` definitions so header dependencies remain acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `BaseUnit::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * and `UniqueTriggerActivation::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `civInfo.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&civInfo.gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const Civilization&)> getCivRuleset;
    };

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /** Transient view of ruleset ruin rewards (`@Transient lateinit var validRewards: Collection<RuinReward>`). */
    std::vector<const models::ruleset::RuinReward*> validRewards;

    /** Mirrors default `RuinsManager(private val lastChosenRewards: ArrayList<String> = arrayListOf("", ""))`. */
    RuinsManager();
    explicit RuinsManager(std::vector<std::string> lastChosenRewards);
    RuinsManager(const RuinsManager&) = default;
    RuinsManager& operator=(const RuinsManager&) = default;
    RuinsManager(RuinsManager&&) noexcept = default;
    RuinsManager& operator=(RuinsManager&&) noexcept = default;
    ~RuinsManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Read-only access to the two-slot history of recently granted ruin reward names. */
    const std::vector<std::string>& getLastChosenRewards() const noexcept {
        return lastChosenRewards_;
    }

    /** Deep-clones [lastChosenRewards_] so undo checkpoints stay isolated. */
    RuinsManager clone() const;

    /** Binds [civ] and populates [validRewards] from `civ.gameInfo.ruleset.ruinRewards.values`. */
    void setTransients(Civilization& civ);
    void setTransients(Civilization* civ);

    /** Standalone overload binding [civ] and [ruleset] directly without needing lookup hooks. */
    void setTransients(Civilization& civ, const models::ruleset::Ruleset& ruleset);

    /** Selects the first effective weighted/shuffled ruin reward for [triggeringUnit] and triggers it. */
    void selectNextRuinsReward(map::mapunit::MapUnit& triggeringUnit);

    bool operator==(const RuinsManager& other) const {
        return lastChosenRewards_ == other.lastChosenRewards_;
    }
    bool operator!=(const RuinsManager& other) const { return !(*this == other); }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static RuinsManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void rememberReward(const std::string& reward);

    std::vector<const models::ruleset::RuinReward*> getShuffledPossibleRewards(
        const map::mapunit::MapUnit& triggeringUnit) const;

    bool isPossibleReward(const models::ruleset::RuinReward& ruinReward,
                          const map::mapunit::MapUnit& unit) const;

    std::vector<std::string> lastChosenRewards_;
};

void to_json(nlohmann::json& j, const RuinsManager& manager);
void from_json(const nlohmann::json& j, RuinsManager& manager);

} // namespace unciv::logic::civilization::managers
