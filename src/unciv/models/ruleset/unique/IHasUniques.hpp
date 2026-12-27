#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Additional forward declaration for Era in its exact upstream package namespace
// (`com.unciv.models.ruleset.tech.Era`).
namespace unciv::models::ruleset::tech {
class Era;
} // namespace unciv::models::ruleset::tech

namespace unciv::models::ruleset::unique {

/**
 * Common interface for all ruleset objects that carry Uniques, such as `BaseUnit`,
 * `Building`, `Nation`, `Policy`, `Technology`, `Terrain`, `TileResource`, etc.
 *
 * Mirrors `com.unciv.models.ruleset.unique.IHasUniques : INamed` 1:1.
 * Inherits virtually from `stats::INamed` so diamond hierarchies (`RulesetStatsObject`)
 * share a single `name` field.
 */
class IHasUniques : public virtual stats::INamed {
public:
    /**
     * Optional runtime callbacks decoupling `IHasUniques` from higher-layer types
     * (`Ruleset`, `Technology`, `Era`, `Personality`, `GameInfo`, `UncivGame`, `Conditionals`)
     * to avoid circular header dependencies.
     */
    struct RuntimeHooks {
        // Ruleset / Technology / Era / TechColumn lookups
        std::function<const tech::Technology*(const Ruleset& ruleset, const std::string& techName)>
            getRulesetTechnology;
        std::function<std::optional<std::string>(const tech::Technology& tech)>
            getTechnologyEraName;
        std::function<const tech::TechColumn*(const tech::Technology& tech)>
            getTechnologyColumn;
        std::function<const tech::Era*(const Ruleset& ruleset, const std::string& eraName)>
            getRulesetEra;
        std::function<int(const tech::Era& era)> getEraNumber;

        // AI decision weight / Personality lookups
        std::function<const nation::Personality*(const logic::civilization::Civilization& civ)>
            getCivPersonality;
        std::function<std::vector<const Unique*>(
            const nation::Personality& personality,
            UniqueType uniqueType,
            const GameContext& gameContext)>
            getPersonalityMatchingUniques;
        std::function<bool(const IHasUniques& obj)> isBaseUnitOrBuilding;
        std::function<bool(const IHasUniques& obj,
                           const std::string& filter,
                           const GameContext& gameContext)>
            matchesBaseUnitOrBuildingFilter;

        // Conditional evaluation override (falls back to Unique::evaluateConditional)
        std::function<bool(const Unique* unique,
                           const Unique& conditional,
                           const GameContext& gameContext)>
            conditionalApplies;

        // Civilopedia / UncivGame / Ruleset feature lookups
        std::function<logic::GameInfo*()> getCurrentGameInfoOrNull;
        std::function<bool(const Ruleset& ruleset)> rulesetHasBeliefs;
        std::function<bool(const Ruleset& ruleset)> rulesetHasEspionageSpyNames;
    };

    /** Raw unique strings (cannot be a set because duplicates are meaningful). */
    std::vector<std::string> uniques;

    IHasUniques() = default;
    IHasUniques(const IHasUniques& other);
    IHasUniques& operator=(const IHasUniques& other);
    IHasUniques(IHasUniques&& other) noexcept;
    IHasUniques& operator=(IHasUniques&& other) noexcept;
    ~IHasUniques() override = default;

    /**
     * Lazily parsed list of [Unique] instances (`@delegate:Transient val uniqueObjects`).
     * Rebuilt on first access via `uniqueObjectsProvider()`.
     */
    virtual const std::vector<Unique>& uniqueObjects() const;
    const std::vector<Unique>& getUniqueObjects() const { return uniqueObjects(); }

    /**
     * Lazily constructed [UniqueMap] (`@delegate:Transient val uniqueMap`).
     * Rebuilt on first access via `uniqueMapProvider()`.
     */
    virtual const UniqueMap& uniqueMap() const;
    const UniqueMap& getUniqueMap() const { return uniqueMap(); }

    /** Clears transient lazy caches (`uniqueObjects` and `uniqueMap`) so they rebuild on next access. */
    virtual void invalidateUniqueCaches() const noexcept;

    /** Mirrors `fun uniqueObjectsProvider(): List<Unique>`. */
    std::vector<Unique> uniqueObjectsProvider() const;

    /** Mirrors `fun uniqueMapProvider(): UniqueMap`. */
    UniqueMap uniqueMapProvider() const;

    /** Mirrors `fun uniqueObjectsProvider(uniques: List<String>): List<Unique>`. */
    std::vector<Unique> uniqueObjectsProvider(const std::vector<std::string>& rawUniques) const;

    /** Mirrors `fun uniqueMapProvider(uniqueObjects: List<Unique>): UniqueMap`. */
    static UniqueMap uniqueMapProvider(const std::vector<Unique>& objects);

    /** Mirrors `@Readonly fun getUniqueTarget(): UniqueTarget`. */
    virtual UniqueTarget getUniqueTarget() const = 0;

    /** Mirrors `getMatchingUniques(uniqueType: UniqueType, state: GameContext = GameContext.EmptyState)`. */
    std::vector<const Unique*> getMatchingUniques(
        UniqueType uniqueType,
        const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, filter, op)`. */
    template <typename Filter, typename Op>
    void forEachMatchingUnique(UniqueType uniqueType,
                               const GameContext& gameContext,
                               Filter&& filter,
                               Op&& op) const {
        uniqueMap().forEachMatchingUnique(uniqueType, gameContext, std::forward<Filter>(filter),
                                          std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, op)`. */
    template <typename Op>
    void forEachMatchingUnique(UniqueType uniqueType,
                               const GameContext& gameContext,
                               Op&& op) const {
        uniqueMap().forEachMatchingUnique(uniqueType, gameContext, std::forward<Op>(op));
    }

    /** Mirrors `getMatchingTagUniques(uniqueTag: String, state: GameContext = GameContext.EmptyState)`. */
    std::vector<const Unique*> getMatchingTagUniques(
        std::string_view uniqueTag,
        const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `hasUnique(uniqueType: UniqueType, state: GameContext? = null)`. */
    bool hasUnique(UniqueType uniqueType) const;
    bool hasUnique(UniqueType uniqueType, const GameContext& state) const;
    bool hasUnique(UniqueType uniqueType, const GameContext* state) const;

    /**
     * Mirrors `hasTagUnique(uniqueTag: String) = uniqueMap.hasTagUnique(uniqueTag)`
     * (tag presence check ignoring conditionals).
     */
    bool hasTagUnique(std::string_view uniqueTag) const;

    /**
     * Mirrors `hasTagUnique(uniqueTag: String, state: GameContext? = null)`
     * (evaluates conditionals and excludes timed triggerables).
     */
    bool hasTagUnique(std::string_view uniqueTag, const GameContext& state) const;
    bool hasTagUnique(std::string_view uniqueTag, const GameContext* state) const;

    /**
     * Helper used for Civilopedia when finding cross-references, e.g. for see-also lists.
     * @return `true` if any unique parameter is equal to [targetName].
     */
    bool hasUniquesMentioning(std::string_view targetName) const;

    /** Mirrors `fun techsRequiredByUniques(): Sequence<String>`. */
    std::vector<std::string> techsRequiredByUniques() const;

    /** Mirrors `fun legacyRequiredTechs(): Sequence<String> = emptySequence()`. */
    virtual std::vector<std::string> legacyRequiredTechs() const;

    /** Mirrors `fun requiredTechs(): Sequence<String> = legacyRequiredTechs() + techsRequiredByUniques()`. */
    virtual std::vector<std::string> requiredTechs() const;

    /** Mirrors `fun requiredTechnologies(ruleset: Ruleset): Sequence<Technology?>`. */
    std::vector<const tech::Technology*> requiredTechnologies(const Ruleset& ruleset) const;

    /**
     * Returns the highest [tech::Era] among `requiredTechnologies(ruleset)`, or `nullptr`
     * if no technologies are required or none map to an era.
     * Mirrors `fun era(ruleset: Ruleset): Era?`.
     */
    virtual const tech::Era* era(const Ruleset& ruleset) const;

    /**
     * Returns the highest [tech::TechColumn] among `requiredTechnologies(ruleset)`, or `nullptr`
     * if all required techs have null `TechColumn`.
     * Mirrors `fun techColumn(ruleset: Ruleset): TechColumn?`.
     */
    virtual const tech::TechColumn* techColumn(const Ruleset& ruleset) const;

    /** Mirrors `fun availableInEra(ruleset: Ruleset, requestedEra: String): Boolean`. */
    virtual bool availableInEra(const Ruleset& ruleset, const std::string& requestedEra) const;

    /**
     * Virtual hook allowing `BaseUnit` and `Building` subclasses to participate directly in
     * `PersonalityAiWeight` filtering inside `getWeightForAiDecision`.
     */
    virtual bool isPersonalityFilterable() const;
    virtual bool matchesPersonalityFilter(const std::string& filter,
                                          const GameContext& gameContext) const;

    /** Mirrors `fun getWeightForAiDecision(gameContext: GameContext): Float`. */
    virtual float getWeightForAiDecision(const GameContext& gameContext) const;

    /**
     * Do this object's `UniqueType::OnlyAvailable` and `UniqueType::Unavailable` uniques
     * all pass for [gameContext]?
     * Mirrors `fun isAvailable(gameContext: GameContext)`.
     */
    virtual bool isAvailable(const GameContext& gameContext) const;

    /**
     * Is this ruleset object unavailable as determined by settings chosen at game start?
     * Mirrors `fun isUnavailableBySettings(gameInfo: GameInfo): Boolean`.
     */
    virtual bool isUnavailableBySettings(const logic::GameInfo& gameInfo) const;

    /**
     * Is this ruleset object hidden from Civilopedia?
     * Mirrors `fun isHiddenFromCivilopedia(gameInfo: GameInfo?, ruleset: Ruleset? = null): Boolean`.
     */
    virtual bool isHiddenFromCivilopedia(const logic::GameInfo* gameInfo,
                                         const Ruleset* ruleset = nullptr) const;

    /**
     * Overload of `isHiddenFromCivilopedia` for game-agnostic parts of Civilopedia.
     * Mirrors `fun isHiddenFromCivilopedia(ruleset: Ruleset)`.
     */
    bool isHiddenFromCivilopedia(const Ruleset& ruleset) const;

    /** Mirrors `IHasUniques.Companion.gameBasedConditionals`. */
    static const gdx::OrderedSet<UniqueType>& gameBasedConditionals();

    /** Fast lookup checking membership in `gameBasedConditionals()`. */
    static bool isGameBasedConditional(UniqueType type) noexcept;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    mutable std::optional<std::vector<Unique>> uniqueObjectsCache_;
    mutable std::optional<UniqueMap> uniqueMapCache_;

private:
    /** Common for Religion/Espionage: Hidden check when no game is loaded. */
    bool shouldBeHiddenIfNoGameLoaded(bool hasFeature,
                                      UniqueType enabler,
                                      UniqueType disabler) const;
};

} // namespace unciv::models::ruleset::unique
