#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::city {

/**
 * Manages calculating Great Person Points per City for nextTurn.
 * Keeps flat base points and percentage bonuses as separate items for UI breakdown
 * while providing `sum()` to compute the fixed-point aggregate.
 *
 * Mirrors `com.unciv.logic.city.GreatPersonPointsBreakdown` 1:1.
 */
class GreatPersonPointsBreakdown {
public:
    /** Using fixed-point (n.3) math in `sum()` to avoid rounding surprises while using `Counter`. */
    static constexpr int fixedPointFactor = 1000;

    /** Represents any source of Great Person Points or GPP percentage bonuses. */
    class Entry {
    public:
        /** Simple label for the source of these points. */
        std::string source;
        /** In case we want to show the breakdown with decorations and/or Civilopedia linking. */
        std::optional<std::string> pediaLink;
        /**
         * For display only - this entry affects all Great Persons and can be displayed as
         * simple percentage without listing all GP keys.
         */
        bool isAllGP = false;
        /** Reference/copy of the points (do not mutate externally). */
        models::Counter<std::string> counter;

        Entry() = default;
        explicit Entry(std::string sourceValue,
                       std::optional<std::string> pediaLinkValue = std::nullopt,
                       bool isAllGPValue = false,
                       models::Counter<std::string> counterValue = {});

        bool operator==(const Entry& other) const = default;
        bool operator!=(const Entry& other) const = default;
    };

    /**
     * Optional runtime callbacks decoupling `GreatPersonPointsBreakdown` from complete `City`,
     * `Civilization`, and `DiplomacyManager` definitions so header dependencies stay acyclic.
     *
     * Overlapping callbacks automatically fall back to `CityResources::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`,
     * `TileMap::RuntimeHooks`, `UniqueTriggerExecutors::RuntimeHooks`, and
     * `GameContext::RuntimeHooks` when left unset here.
     */
    struct RuntimeHooks {
        // --- City ---
        /** Mirrors `city.getRuleset()`. */
        std::function<const models::ruleset::Ruleset*(const City&)> getCityRuleset;

        /** Mirrors `city.state`. */
        std::function<models::ruleset::unique::GameContext(const City&)> getCityState;

        /** Mirrors `city.civ`. */
        std::function<civilization::Civilization*(const City&)> getCityCiv;

        /** Mirrors `&city.population`. */
        std::function<const managers::CityPopulationManager*(const City&)> getCityPopulationManager;

        /** Optional direct override mirroring `city.population.getNewSpecialists()`. */
        std::function<models::Counter<std::string>(const City&)> getCityNewSpecialists;

        /** Mirrors `city.cityConstructions.getBuiltBuildings()`. */
        std::function<std::vector<const models::ruleset::Building*>(const City&)>
            getCityBuiltBuildings;

        /** Mirrors `city.getMatchingUniques(uniqueType, city.state, true)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const City&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCityMatchingUniques;

        /** Mirrors `city.matchesInFilter(filter)`. */
        std::function<bool(const City&, std::string_view filter)> cityMatchesInFilter;

        // --- Civilization & Diplomacy ---
        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<const civilization::Civilization*>(
            const civilization::Civilization&)>
            getCivKnownCivs;

        /** Mirrors `civ.getDiplomacyManager(otherCiv)?.hasFlag(DiplomacyFlags.DeclarationOfFriendship) == true`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            civHasDeclarationOfFriendship;

        /** Mirrors `civ.getMatchingUniques(uniqueType)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType)>
            getCivMatchingUniques;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;
    };

    /** Collects all GPP names that have base points (insertion-ordered). */
    gdx::OrderedSet<std::string> allNames;

    std::vector<Entry> basePoints;
    std::vector<Entry> percentBonuses;

    /**
     * Manages calculating Great Person Points per City for nextTurn.
     * Keeps flat points and percentage bonuses as separate items.
     * See `sum()` to calculate the aggregate; use `basePoints` and `percentBonuses` for breakdown.
     */
    explicit GreatPersonPointsBreakdown(const City& city);

    GreatPersonPointsBreakdown(const GreatPersonPointsBreakdown&) = default;
    GreatPersonPointsBreakdown& operator=(const GreatPersonPointsBreakdown&) = default;
    GreatPersonPointsBreakdown(GreatPersonPointsBreakdown&&) noexcept = default;
    GreatPersonPointsBreakdown& operator=(GreatPersonPointsBreakdown&&) noexcept = default;
    ~GreatPersonPointsBreakdown() = default;

    /** Aggregate over sources, applying percentage bonuses using fixed-point math. */
    models::Counter<std::string> sum() const;

    /**
     * Aggregate all percentage bonuses that apply to all GPP.
     * For use by `City.getGreatPersonPercentageBonus` (used by `autoAssignPopulation`).
     */
    static int getGreatPersonPercentageBonus(const City& city);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Return type component of the `getPercentagesApplyingToAllGP` helper. */
    struct AllGPPercentageEntry {
        std::string source;
        std::optional<std::string> pediaLink;
        int bonus = 0;
    };

    explicit GreatPersonPointsBreakdown(const models::ruleset::Ruleset* ruleset) noexcept;

    static std::string getUniqueSourceName(const models::ruleset::unique::Unique& unique);
    static std::optional<std::string> guessPediaLink(
        const models::ruleset::unique::Unique& unique);
    static std::vector<AllGPPercentageEntry> getPercentagesApplyingToAllGP(const City& city);

    const models::ruleset::Ruleset* ruleset_ = nullptr;
};

} // namespace unciv::logic::city
