#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Manages a [Civilization]'s social policies, accumulated culture, free policies,
 * policy adoption/removal, culture cost & refund formulas, Great Writer culture yield,
 * and AI branch priority evaluation.
 *
 * Mirrors `com.unciv.logic.civilization.managers.PolicyManager : IsPartOfGameInfoSerialization` 1:1.
 */
class PolicyManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Used in [getCultureRefundMap] when refunding more policies than were bought with culture
     * to indicate the "surplus" policies - those must have been adopted as free policies.
     */
    static constexpr int FREE_POLICY_MARKER = -1;

    /**
     * Optional runtime callbacks decoupling `PolicyManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `City`, `CityStats`) so header dependencies
     * remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`IHasUniques::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `BaseUnit::RuntimeHooks`, `Building::RuntimeHooks`, `Spy::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `CityReligionManager::RuntimeHooks`,
     * `CityExpansionManager::RuntimeHooks`, `CityPopulationManager::RuntimeHooks`,
     * `PopupAlert::RuntimeHooks`, `GameContext::RuntimeHooks`) when left unset here.
     */
    struct RuntimeHooks {
        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const Civilization&)> isCivHuman;

        /** Mirrors `civ.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civ.getEraNumber()`. */
        std::function<int(const Civilization&)> getCivEraNumber;

        /** Mirrors `civ.getPreferredVictoryTypes()`. */
        std::function<std::vector<std::string>(const Civilization&)> getCivPreferredVictoryTypes;

        /** Mirrors `&civ.getPersonality()`. */
        std::function<const models::ruleset::nation::Personality*(const Civilization&)>
            getCivPersonality;

        /** Mirrors `&civ.getDifficulty()`. */
        std::function<const models::ruleset::nation::Difficulty*(const Civilization&)>
            getCivDifficulty;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.forEachTriggeredUnique(trigger, state, triggerFilter, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;

        /** Mirrors `civ.cache.updateCivResources()`. */
        std::function<void(Civilization&)> updateCivResources;

        // --- GameInfo ---
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `gameInfo.gameParameters.godMode`. */
        std::function<bool(const GameInfo&)> isGameInfoGodMode;

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Optional direct fallback mirroring `gameInfo.speed.cultureCostModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedCultureCostModifier;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<const map::TileMap*(const GameInfo&)> getGameInfoTileMap;

        // --- City ---
        /** Mirrors `city.isPuppet`. */
        std::function<bool(const city::City&)> isCityPuppet;

        /** Mirrors `city.cityStats.update()`. */
        std::function<void(city::City&)> updateCityStats;

        /** Mirrors `city.reassignPopulationDeferred()`. */
        std::function<void(city::City&)> cityReassignPopulationDeferred;
    };

    // --- Transient fields ---

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Kept separate from [adoptedPolicies] so in different game versions policies can have
     * different effects (`@Transient internal val policyUniques = UniqueMap()`).
     */
    models::ruleset::unique::UniqueMap policyUniques;

    // --- Serialized public fields ---

    int freePolicies = 0;
    int storedCulture = 0;
    gdx::OrderedSet<std::string> adoptedPolicies;

    /** Indicates whether we should *check* if a policy is adoptable, and if so open the picker. */
    bool shouldOpenPolicyPicker = false;

    // --- Lifecycle ---

    PolicyManager() = default;
    PolicyManager(const PolicyManager&) = default;
    PolicyManager& operator=(const PolicyManager&) = default;
    PolicyManager(PolicyManager&&) noexcept = default;
    PolicyManager& operator=(PolicyManager&&) noexcept = default;
    ~PolicyManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `private var numberOfAdoptedPolicies` read access. */
    int getNumberOfAdoptedPolicies() const noexcept { return numberOfAdoptedPolicies_; }

    /** Mirrors `private var cultureOfLast8Turns` read access. */
    const std::array<int, 8>& getCultureOfLast8Turns() const noexcept {
        return cultureOfLast8Turns_;
    }

    /** Used by NextTurnAction.PickPolicy.isChoice. */
    bool shouldShowPolicyPicker() const;

    /** A map pairing each [PolicyBranch] to its AI priority (`Int`). */
    gdx::OrderedMap<const models::ruleset::PolicyBranch*, int> priorityMap() const;
    gdx::OrderedMap<const models::ruleset::PolicyBranch*, int> getPriorityMap() const {
        return priorityMap();
    }

    /** A set of newly adoptable [PolicyBranch]es. */
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> adoptableBranches() const;
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> getAdoptableBranches() const {
        return adoptableBranches();
    }

    /** A set of incomplete [PolicyBranch]es including newly adoptable ones. */
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> incompleteBranches() const;
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> getIncompleteBranches() const {
        return incompleteBranches();
    }

    /** A set of completed [PolicyBranch]es. */
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> completedBranches() const;
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> getCompletedBranches() const {
        return completedBranches();
    }

    /** A map pairing each [PolicyBranch] to how many of its child policies are adopted (`Int`). */
    gdx::OrderedMap<const models::ruleset::PolicyBranch*, int> branchCompletionMap() const;
    gdx::OrderedMap<const models::ruleset::PolicyBranch*, int> getBranchCompletionMap() const {
        return branchCompletionMap();
    }

    /** A set of all [PolicyBranch]es in the active ruleset. */
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> branches() const;
    gdx::OrderedSet<const models::ruleset::PolicyBranch*> getBranches() const { return branches(); }

    /** Mirrors `fun clone(): PolicyManager`. Copies serialized fields without transients. */
    PolicyManager clone() const;

    /** Mirrors `@Readonly fun getPolicyByName(name: String): Policy`. Throws if absent. */
    const models::ruleset::Policy& getPolicyByName(const std::string& name) const;

    /** Binds owning [civInfo] and rebuilds [policyUniques] from [adoptedPolicies]. */
    void setTransients(Civilization& civInfoRef);
    void setTransients(Civilization* civInfoPtr);

    void addCulture(int culture);

    void endTurn(int culture);

    /**
     * Culture cost for the next policy, rounded down to the nearest multiple of 5.
     * Mirrors `@Readonly fun getCultureNeededForNextPolicy(): Int`.
     */
    int getCultureNeededForNextPolicy() const;

    /**
     * Maps [policiesToRemove] to a culture amount to refund.
     * If more policies are removed than were bought with culture, the "extras" are returned
     * with value [FREE_POLICY_MARKER]: do not refund in that case, grant the free policy back - or not.
     */
    gdx::OrderedMap<const models::ruleset::Policy*, int> getCultureRefundMap(
        const std::vector<const models::ruleset::Policy*>& policiesToRemove,
        int refundPercentage) const;

    /** Mirrors `@Readonly fun getPolicyCultureCost(numberOfAdoptedPolicies: Int): Int`. */
    int getPolicyCultureCost(int numberOfAdoptedPoliciesArg) const;

    /** Mirrors `@Readonly fun getAdoptedPolicies(): HashSet<String>`. */
    const gdx::OrderedSet<std::string>& getAdoptedPolicies() const noexcept {
        return adoptedPolicies;
    }
    gdx::OrderedSet<std::string>& getAdoptedPolicies() noexcept { return adoptedPolicies; }

    /**
     * Gets adopted policies as [Policy] pointers matching [policyFilter].
     *
     * Uncached, use carefully.
     *
     * @param policyFilter Policy filter passed to `Policy::matchesFilter`
     * @param gameContext  Passed to `Policy::matchesFilter`
     * @param forRemoval   When `true`, sorts the result by ruleset JSON position descending so
     *                     a removal in order will not remove a branch start before its members,
     *                     and skips `BranchComplete` policies.
     */
    std::vector<const models::ruleset::Policy*> getAdoptedPoliciesMatching(
        std::string_view policyFilter,
        const models::ruleset::unique::GameContext& gameContext,
        bool forRemoval = false) const;

    /** Convenience overload defaulting `gameContext` to `civInfo.state`. */
    std::vector<const models::ruleset::Policy*> getAdoptedPoliciesMatching(
        std::string_view policyFilter,
        bool forRemoval = false) const;

    bool isAdopted(const std::string& policyName) const;

    /**
     * Tests whether a policy is adoptable according to the Ruleset (ignoring cost).
     * Note: branch completion policies are automatic and therefore not adoptable in this test.
     * @param policy   The Policy to check
     * @param checkEra Include era test (`false` checks whether adoptable now or in the future)
     * @return `true` if the policy can be adopted, `false` otherwise (including if already adopted)
     */
    bool isAdoptable(const models::ruleset::Policy& policy, bool checkEra = true) const;

    bool canAdoptPolicy() const;

    /**
     * Adopts [policy], paying culture or consuming a free policy unless [branchCompletion] is true,
     * auto-adopting branch completion when all branch members are adopted, firing triggerable
     * uniques, and refreshing civ resources and city stats.
     */
    void adopt(const models::ruleset::Policy& policy, bool branchCompletion = false);

    /**
     * Removes an adopted [policy].
     * @param branchCompletion Internal! Used to recursively remove the branch finisher too.
     * @param assumeWasFree    If set, removal does not decrement `numberOfAdoptedPolicies`.
     * @throws std::logic_error when [policy] is not currently adopted.
     */
    void removePolicy(const models::ruleset::Policy& policy,
                      bool branchCompletion = false,
                      bool assumeWasFree = false);

    /**
     * Returns the highest priority among [branchesToCompare], or `std::nullopt` if empty/none match.
     */
    std::optional<int> getMaxPriority(
        const gdx::OrderedSet<const models::ruleset::PolicyBranch*>& branchesToCompare) const;

    /** Mirrors `@Readonly fun getCultureFromGreatWriter(): Int`. */
    int getCultureFromGreatWriter() const;

    /** Mirrors `@Readonly fun allPoliciesAdopted(checkEra: Boolean): Boolean`. */
    bool allPoliciesAdopted(bool checkEra) const;

    // --- Equality & JSON serialization ---

    bool equals(const PolicyManager& other) const;
    bool operator==(const PolicyManager& other) const { return equals(other); }
    bool operator!=(const PolicyManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static PolicyManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const models::ruleset::Ruleset& requireRuleset() const;
    const gdx::OrderedMap<std::string, std::shared_ptr<models::ruleset::Policy>>&
    getRulesetPolicies() const;

    void addPolicyToTransients(const models::ruleset::Policy& policy);
    void removePolicyFromTransients(const models::ruleset::Policy& policy);
    void addCurrentCultureToCultureOfLast8Turns(int culture);

    int numberOfAdoptedPolicies_ = 0;
    std::array<int, 8> cultureOfLast8Turns_{};
};

// nlohmann::json ADL serialization hooks for PolicyManager.
void to_json(nlohmann::json& j, const PolicyManager& manager);
void from_json(const nlohmann::json& j, PolicyManager& manager);

} // namespace unciv::logic::civilization::managers
