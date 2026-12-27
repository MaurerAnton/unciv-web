#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Evaluates victory conditions, spaceship part progress, milestone completion,
 * and United Nations diplomatic voting results for a civilization.
 *
 * Mirrors `com.unciv.logic.civilization.managers.VictoryManager : IsPartOfGameInfoSerialization` 1:1.
 */
class VictoryManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Canonical neutral victory type string mirroring `Constants.neutralVictoryType`. */
    static constexpr const char* NEUTRAL_VICTORY_TYPE = "Neutral";

    /**
     * Tally and formatted summary text produced by `getDiplomaticVictoryVoteBreakdown()`.
     *
     * Mirrors `VictoryManager.DiplomaticVictoryVoteBreakdown(val results: Counter<String>, val winnerText: String)` 1:1.
     */
    struct DiplomaticVictoryVoteBreakdown {
        models::Counter<std::string> results;
        std::string winnerText;

        DiplomaticVictoryVoteBreakdown() = default;
        DiplomaticVictoryVoteBreakdown(models::Counter<std::string> resultsVal,
                                       std::string winnerTextVal)
            : results(std::move(resultsVal)), winnerText(std::move(winnerTextVal)) {}

        bool operator==(const DiplomaticVictoryVoteBreakdown& other) const = default;
        bool operator!=(const DiplomaticVictoryVoteBreakdown& other) const = default;
    };

    /**
     * Optional runtime callbacks decoupling `VictoryManager` from complete `Civilization`,
     * `GameInfo`, `City`, and `CityConstructions` definitions so header dependencies stay acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`, `PopupAlert::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `CityResources::RuntimeHooks`,
     * `CityPopulationManager::RuntimeHooks`, and `Milestone::RuntimeHooks` when unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo ---
        /** Mirrors `civInfo.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `&gameInfo.gameParameters`. */
        std::function<const models::metadata::GameParameters*(const GameInfo&)>
            getGameInfoParameters;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.getCivilization(civName)`. */
        std::function<Civilization*(const GameInfo&, const std::string& civName)>
            getGameInfoCivilization;

        /** Mirrors `gameInfo.diplomaticVictoryVotesCast`. */
        std::function<gdx::OrderedMap<std::string, std::optional<std::string>>(const GameInfo&)>
            getDiplomaticVictoryVotesCast;

        // --- Civilization ---
        /** Mirrors `civ.civID`. */
        std::function<std::string(const Civilization&)> getCivId;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.isBarbarian`. */
        std::function<bool(const Civilization&)> isCivBarbarian;

        /** Mirrors `civ.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civ.isDefeated()`. */
        std::function<bool(const Civilization&)> isCivDefeated;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `&civ.nation`. */
        std::function<const models::ruleset::nation::Nation*(const Civilization&)> getCivNation;

        /** Optional direct override mirroring `civ.nation.getLeaderDisplayName()`. */
        std::function<std::string(const Civilization&)> getCivLeaderDisplayName;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

        // --- City ---
        /** Mirrors `city.cityConstructions.getBuiltBuildings()`. */
        std::function<std::vector<const models::ruleset::Building*>(const city::City&)>
            getCityBuiltBuildings;
    };

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /**
     * Spaceship parts already added to the capital's spaceship.
     * Note: Preserves exact upstream field name (`currentsSpaceshipParts`) for save-file compatibility.
     */
    models::Counter<std::string> currentsSpaceshipParts;

    bool hasEverWonDiplomaticVote = false;

    VictoryManager() = default;
    VictoryManager(const VictoryManager&) = default;
    VictoryManager& operator=(const VictoryManager&) = default;
    VictoryManager(VictoryManager&&) noexcept = default;
    VictoryManager& operator=(VictoryManager&&) noexcept = default;
    ~VictoryManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `fun clone(): VictoryManager`. */
    VictoryManager clone() const;

    /**
     * Finds the Building and Owner of the United Nations (or whatever the Mod called it)
     * - if it is built at all and only if the owner is alive.
     * @return `first`: Building name, `second`: Owner civ ID; both `std::nullopt` if not found.
     */
    std::pair<std::optional<std::string>, std::optional<std::string>>
    getUNBuildingAndOwnerNames() const;

    /** Returns `true` iff this civilization strictly won the diplomatic vote with enough votes and no tie. */
    bool hasEnoughVotesForDiplomaticVictory() const;

    /** Computes vote tallies and formatted untranslated summary text for diplomatic voting results. */
    DiplomaticVictoryVoteBreakdown getDiplomaticVictoryVoteBreakdown() const;

    /**
     * The victories [civInfo] can achieve in this game: enabled in the game parameters, and open to
     * this civilization according to the victory's own uniques - see `Victory::isAvailable`.
     *
     * This is the single source that filters the game's victories for a civilization.
     */
    std::vector<const models::ruleset::Victory*> getAvailableVictories() const;

    /**
     * `getAvailableVictories()` without the ones the ruleset keeps out of the victory screen.
     * A `Victory::hiddenInVictoryScreen` victory can still be achieved - it is only not displayed.
     */
    std::vector<const models::ruleset::Victory*> getVictoriesShownInVictoryScreen() const;

    /** Returns the name of the victory achieved by [civInfo], `"Neutral"`, or `std::nullopt`. */
    std::optional<std::string> getVictoryTypeAchieved() const;

    /** Returns the first incomplete [Milestone] of [victory], or `nullptr` if all are completed. */
    const models::ruleset::Milestone* getNextMilestone(
        const models::ruleset::Victory& victory) const;

    /** Counts how many leading milestones of [victory] have been completed in order. */
    int amountMilestonesCompleted(const models::ruleset::Victory& victory) const;

    /** Mirrors `@Readonly fun hasWon() = getVictoryTypeAchieved() != null`. */
    bool hasWon() const { return getVictoryTypeAchieved().has_value(); }

    bool operator==(const VictoryManager& other) const {
        return currentsSpaceshipParts == other.currentsSpaceshipParts &&
               hasEverWonDiplomaticVote == other.hasEverWonDiplomaticVote;
    }
    bool operator!=(const VictoryManager& other) const { return !(*this == other); }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static VictoryManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    models::Counter<std::string> calculateDiplomaticVotingResults(
        const gdx::OrderedMap<std::string, std::optional<std::string>>& votesCast) const;

    std::vector<Civilization*> getVotingCivs() const;

    int votesNeededForDiplomaticVictory() const;
};

void to_json(nlohmann::json& j, const VictoryManager& manager);
void from_json(const nlohmann::json& j, VictoryManager& manager);

} // namespace unciv::logic::civilization::managers
