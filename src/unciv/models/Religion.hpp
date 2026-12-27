#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models {

/**
 * Data object for Religions (Pantheons, Major Religions, and Enhanced Religions).
 *
 * Mirrors `com.unciv.models.Religion : INamed, IsPartOfGameInfoSerialization` 1:1.
 */
class Religion : public virtual stats::INamed {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `Religion` from complete higher-layer definitions
     * (`GameInfo`, `Civilization`) so header dependencies remain strictly acyclic.
     *
     * Callbacks overlapping with lower-layer registries (`Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `UnitActionRuntimeHooks`) automatically fall back to those registries when left unset here.
     */
    struct RuntimeHooks {
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const ruleset::Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.getCivilization(civName)`. */
        std::function<logic::civilization::Civilization*(logic::GameInfo&,
                                                         const std::string& civName)>
            getGameInfoCivilization;

        /** Mirrors `civ.civID`. */
        std::function<std::string(const logic::civilization::Civilization&)> getCivId;

        /** Mirrors `civ.knows(otherCiv)`. */
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::civilization::Civilization&)>
            civKnowsCiv;

        /** Mirrors `civ.isAtWarWith(otherCiv)`. */
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::civilization::Civilization&)>
            isCivAtWarWith;
    };

    // --- Serialized public fields (`name` inherited from `stats::INamed`) ---
    std::optional<std::string> displayName;
    int foundingTurn = 0;

    // --- Transient public fields ---
    ruleset::unique::UniqueMap founderBeliefUniqueMap;
    ruleset::unique::UniqueMap followerBeliefUniqueMap;
    logic::GameInfo* gameInfo = nullptr;

    // --- Lifecycle ---
    Religion() = default;

    Religion(std::string nameValue,
             logic::GameInfo& gameInfoRef,
             logic::civilization::Civilization& foundingCivRef,
             int foundingTurnValue);

    Religion(std::string nameValue,
             logic::GameInfo* gameInfoPtr,
             logic::civilization::Civilization* foundingCivPtr,
             int foundingTurnValue);

    Religion(std::string nameValue,
             logic::GameInfo& gameInfoRef,
             std::string foundingCivNameValue,
             int foundingTurnValue);

    Religion(std::string nameValue,
             logic::GameInfo* gameInfoPtr,
             std::string foundingCivNameValue,
             int foundingTurnValue);

    Religion(const Religion& other);
    Religion& operator=(const Religion& other);
    Religion(Religion&& other) noexcept;
    Religion& operator=(Religion&& other) noexcept;
    ~Religion() override = default;

    // --- Property accessors ---

    /** Mirrors `lateinit var foundingCivName: String private set`. */
    const std::string& foundingCivName() const noexcept { return foundingCivName_; }
    const std::string& getFoundingCivName() const noexcept { return foundingCivName_; }

    /**
     * Lazily resolves and caches `gameInfo.getCivilization(foundingCivName)`.
     * Throws `std::logic_error` if `gameInfo` is null or the civilization cannot be resolved.
     * Mirrors `@get:Readonly val foundingCiv: Civilization`.
     */
    logic::civilization::Civilization& foundingCiv() const;
    logic::civilization::Civilization& getFoundingCiv() const { return foundingCiv(); }

    /** Non-throwing pointer variant returning `nullptr` if unresolvable. */
    logic::civilization::Civilization* foundingCivPtr() const;

    /**
     * Lazily computed list of ruleset building names purchasable via this religion's beliefs.
     * Mirrors `@delegate:Transient val buildingsPurchasableByBeliefs by lazy`.
     */
    const std::vector<std::string>& buildingsPurchasableByBeliefs() const;
    const std::vector<std::string>& getBuildingsPurchasableByBeliefs() const {
        return buildingsPurchasableByBeliefs();
    }

    /** Read-only views of serialized belief name sets. */
    const gdx::OrderedSet<std::string>& getFounderBeliefNames() const noexcept {
        return founderBeliefs_;
    }
    const gdx::OrderedSet<std::string>& getFollowerBeliefNames() const noexcept {
        return followerBeliefs_;
    }

    /** Clears cached `buildingsPurchasableByBeliefs` and `_foundingCiv` lookup caches. */
    void invalidateCaches() const noexcept;

    // --- State-changing methods ---

    /** Clones all serialized fields and `gameInfo` pointer (without rebuilding transient maps). */
    Religion clone() const;

    /** Sets `gameInfo` pointer and rebuilds founder/follower `UniqueMap`s. */
    void setTransients(logic::GameInfo& gameInfoRef);
    void setTransients(logic::GameInfo* gameInfoPtr);

    /** Adds each valid belief (`Founder`/`Enhancer` -> founder set, `Pantheon`/`Follower` -> follower set) and updates unique maps. */
    void addBeliefs(const std::vector<const ruleset::Belief*>& beliefs);
    void addBeliefs(const std::vector<ruleset::Belief>& beliefs);
    void addBelief(const ruleset::Belief& belief);
    void addBelief(std::string_view beliefName);

    // --- Pure / readonly queries ---

    /** Returns `"Pantheon"` if [isPantheon], else [name]. */
    std::string getIconName() const;

    /** Returns [displayName] if set, else [name]. */
    std::string getReligionDisplayName() const;

    /**
     * Returns existing ruleset beliefs of [beliefType] (or union of all beliefs for `BeliefType::Any`).
     * Throws `std::invalid_argument` for `BeliefType::None`.
     */
    std::vector<const ruleset::Belief*> getBeliefs(ruleset::BeliefType beliefType) const;

    /** Returns all beliefs ordered: Pantheon, Founder, Follower, Enhancer. */
    std::vector<const ruleset::Belief*> getAllBeliefsOrdered() const;

    /** Returns `true` iff [belief] name is in either follower or founder belief sets. */
    bool hasBelief(std::string_view belief) const;

    bool isPantheon() const;
    bool isMajorReligion() const;
    bool isEnhancedReligion() const;

    /**
     * Evaluates a Religion filter expression with full `MultiFilter` (`{a} {b}`, `non-[a]`) support.
     * Mirrors `@Readonly fun matchesFilter(filter: String, state: GameContext = GameContext.IgnoreConditionals, civ: Civilization? = null)`.
     */
    bool matchesFilter(
        std::string_view filter,
        const ruleset::unique::GameContext& state =
            ruleset::unique::GameContext::ignoreConditionalsContext(),
        const logic::civilization::Civilization* civ = nullptr) const;

    // --- Equality & JSON serialization ---

    bool equals(const Religion& other) const;
    bool operator==(const Religion& other) const { return equals(other); }
    bool operator!=(const Religion& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Religion fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers `Religion`-backed callbacks into `Conditionals::RuntimeHooks` and
     * `UnitActionRuntimeHooks` while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void updateUniqueMaps();
    const ruleset::Ruleset* resolveRuleset() const;
    std::vector<const ruleset::Belief*> mapToExistingBeliefs(
        const gdx::OrderedSet<std::string>& beliefs) const;
    bool matchesSingleFilter(std::string_view filter,
                             const ruleset::unique::GameContext& state,
                             const logic::civilization::Civilization* civ) const;
    std::vector<std::string> unlockedBuildingsPurchasable() const;

    gdx::OrderedSet<std::string> founderBeliefs_;
    gdx::OrderedSet<std::string> followerBeliefs_;
    std::string foundingCivName_;

    mutable logic::civilization::Civilization* foundingCivCache_ = nullptr;
    mutable std::optional<std::vector<std::string>> buildingsPurchasableByBeliefsCache_;
};

// nlohmann::json ADL serialization hooks for Religion.
void to_json(nlohmann::json& j, const Religion& religion);
void from_json(const nlohmann::json& j, Religion& religion);

} // namespace unciv::models
