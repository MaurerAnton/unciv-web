#include "unciv/logic/civilization/managers/VictoryManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Counter;
using models::metadata::GameParameters;
using models::ruleset::Building;
using models::ruleset::Milestone;
using models::ruleset::Ruleset;
using models::ruleset::Victory;
using models::ruleset::nation::Nation;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& victoryHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

VictoryManager::RuntimeHooks& victoryHooksSlot() {
    static VictoryManager::RuntimeHooks hooks;
    return hooks;
}

VictoryManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    return victoryHooksSlot();
}

bool parseJsonBool(const nlohmann::json& j, bool defaultValue) {
    const nlohmann::json& val = json::detail::unwrapGdxValue(j);
    if (val.is_boolean()) {
        return val.get<bool>();
    }
    if (val.is_string()) {
        const std::string trimmed = gdx::str::trim(val.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(trimmed, "true")) {
            return true;
        }
        if (gdx::str::equalsIgnoreCase(trimmed, "false")) {
            return false;
        }
    }
    if (val.is_number()) {
        return val.get<double>() != 0.0;
    }
    return defaultValue;
}

GameInfo* resolveCivGameInfo(const VictoryManager::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const VictoryManager::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo,
                                      const Civilization& civ) {
    if (gameInfo != nullptr) {
        if (hooks.getGameInfoRuleset) {
            return hooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
            return tileHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
            return unitHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto condHooks = Conditionals::getRuntimeHooks();
            condHooks.getGameInfoRuleset) {
            return condHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
            triggerHooks.getGameInfoRuleset) {
            return triggerHooks.getGameInfoRuleset(gameInfo);
        }
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    return nullptr;
}

const GameParameters* resolveGameInfoParameters(const VictoryManager::RuntimeHooks& hooks,
                                                const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoParameters) {
        return hooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getGameInfoParameters) {
        return bldHooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoParameters) {
        return condHooks.getGameInfoParameters(*gameInfo);
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const VictoryManager::RuntimeHooks& hooks,
                                                        const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return {};
    }
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(gameInfo);
    }
    return {};
}

Civilization* resolveGameInfoCivilization(const VictoryManager::RuntimeHooks& hooks,
                                          GameInfo* gameInfo,
                                          const std::string& civName) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizationOrNull) {
        return triggerHooks.getCivilizationOrNull(gameInfo, civName);
    }
    return nullptr;
}

std::string resolveCivId(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivId) {
        return popupHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        return ctxHooks.getCivId(&civ).value_or("");
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    return {};
}

GameContext resolveCivState(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.getCivState) {
        return bldHooks.getCivState(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

bool resolveIsCivBarbarian(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
        return unitHooks.isCivBarbarian(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCivBarbarian) {
        return baseUnitHooks.isCivBarbarian(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivBarbarian) {
        return triggerHooks.isCivBarbarian(&civ);
    }
    return false;
}

bool resolveIsCivSpectator(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivSpectator) {
        return unitHooks.isCivSpectator(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

bool resolveIsCivDefeated(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAlive) {
        return !tileHooks.isCivAlive(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivAlive) {
        return !condHooks.isCivAlive(civ);
    }
    return false;
}

bool resolveIsCivMajor(const VictoryManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isMajorCiv) {
        return popupHooks.isMajorCiv(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const VictoryManager::RuntimeHooks& hooks,
                                          const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

std::vector<const Building*> resolveCityBuiltBuildings(const VictoryManager::RuntimeHooks& hooks,
                                                       const city::City& cityObj) {
    if (hooks.getCityBuiltBuildings) {
        return hooks.getCityBuiltBuildings(cityObj);
    }
    if (const auto popHooks = city::managers::CityPopulationManager::getRuntimeHooks();
        popHooks.getCityBuiltBuildings) {
        return popHooks.getCityBuiltBuildings(cityObj);
    }
    if (const auto resHooks = city::CityResources::getRuntimeHooks();
        resHooks.getCityBuiltBuildings) {
        return resHooks.getCityBuiltBuildings(cityObj);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCityBuiltBuildings) {
        return triggerHooks.getCityBuiltBuildings(&cityObj);
    }
    return {};
}

std::string resolveCivLeaderDisplayName(const VictoryManager::RuntimeHooks& hooks,
                                        const Civilization& civ) {
    if (hooks.getCivLeaderDisplayName) {
        return hooks.getCivLeaderDisplayName(civ);
    }
    const Nation* nation = nullptr;
    if (hooks.getCivNation) {
        nation = hooks.getCivNation(civ);
    } else if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivNation) {
        nation = unitHooks.getCivNation(civ);
    }
    if (nation != nullptr) {
        return nation->getLeaderDisplayName();
    }
    return resolveCivId(hooks, civ);
}

bool resolveCivHasUnique(const VictoryManager::RuntimeHooks& hooks,
                         const Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.civHasUnique) {
        return popupHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto bldHooks = Building::getRuntimeHooks(); bldHooks.civHasUnique) {
        return bldHooks.civHasUnique(civ, uniqueType);
    }
    bool found = false;
    const GameContext state = resolveCivState(hooks, civ);
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&](const Unique&) { found = true; });
        return found;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&](const Unique&) { found = true; });
        return found;
    }
    return false;
}

} // namespace

Civilization& VictoryManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("VictoryManager.civInfo has not been initialized");
    }
    return *civInfo;
}

const Civilization& VictoryManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("VictoryManager.civInfo has not been initialized");
    }
    return *civInfo;
}

VictoryManager VictoryManager::clone() const {
    VictoryManager toReturn;
    toReturn.currentsSpaceshipParts.putAll(currentsSpaceshipParts);
    toReturn.hasEverWonDiplomaticVote = hasEverWonDiplomaticVote;
    return toReturn;
}

Counter<std::string> VictoryManager::calculateDiplomaticVotingResults(
    const gdx::OrderedMap<std::string, std::optional<std::string>>& votesCast) const {
    Counter<std::string> results;
    // UN Owner gets 2 votes in G&K
    const auto [unBuilding, civOwningUN] = getUNBuildingAndOwnerNames();
    (void)unBuilding;
    for (const auto& [voter, votedFor] : votesCast) {
        if (!votedFor.has_value()) {
            continue; // null means Abstained
        }
        const int weight = (civOwningUN.has_value() && voter == *civOwningUN) ? 2 : 1;
        results.add(*votedFor, weight);
    }
    return results;
}

std::vector<Civilization*> VictoryManager::getVotingCivs() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    std::vector<Civilization*> votingCivs;
    for (Civilization* candidate : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (candidate == nullptr) {
            continue;
        }
        if (resolveIsCivBarbarian(hooks, *candidate) ||
            resolveIsCivSpectator(hooks, *candidate) ||
            resolveIsCivDefeated(hooks, *candidate)) {
            continue;
        }
        votingCivs.push_back(candidate);
    }
    return votingCivs;
}

std::pair<std::optional<std::string>, std::optional<std::string>>
VictoryManager::getUNBuildingAndOwnerNames() const {
    const RuntimeHooks hooks = currentHooks();
    const GameContext& ignoreConds = GameContext::ignoreConditionalsContext();

    for (const Civilization* civ : getVotingCivs()) {
        if (civ == nullptr) {
            continue;
        }
        for (const city::City* cityObj : resolveCivCities(hooks, *civ)) {
            if (cityObj == nullptr) {
                continue;
            }
            for (const Building* building : resolveCityBuiltBuildings(hooks, *cityObj)) {
                if (building != nullptr &&
                    building->hasUnique(UniqueType::OneTimeTriggerVoting, ignoreConds)) {
                    return {building->name, resolveCivId(hooks, *civ)};
                }
            }
        }
    }
    return {std::nullopt, std::nullopt};
}

int VictoryManager::votesNeededForDiplomaticVictory() const {
    // Apply original formula to count of available votes
    // - including catering for the possibility we're voting without a UN thanks to razing.
    const auto [unBuilding, civOwningUN] = getUNBuildingAndOwnerNames();
    (void)unBuilding;
    const int voteCount =
        static_cast<int>(getVotingCivs().size()) + (civOwningUN.has_value() ? 1 : 0);

    // CvGame.cpp::DoUpdateDiploVictory() in the source code of the original - same integer math and rounding!
    // "4 votes needed to win in a game with 5 players, 7 with 13 and 11 with 28"
    if (voteCount > 28) {
        return voteCount * 35 / 100;
    }
    return voteCount * (67 - static_cast<int>(1.1 * static_cast<double>(voteCount))) / 100 + 1;
}

bool VictoryManager::hasEnoughVotesForDiplomaticVictory() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    const gdx::OrderedMap<std::string, std::optional<std::string>> votesCast =
        (gameInfo != nullptr && hooks.getDiplomaticVictoryVotesCast)
            ? hooks.getDiplomaticVictoryVotesCast(*gameInfo)
            : gdx::OrderedMap<std::string, std::optional<std::string>>{};

    const Counter<std::string> results = calculateDiplomaticVotingResults(votesCast);
    if (results.isEmpty()) {
        return false;
    }

    std::string bestKey;
    int bestValue = 0;
    bool hasBest = false;
    for (const auto& [civId, votes] : results) {
        if (!hasBest || votes > bestValue) {
            bestKey = civId;
            bestValue = votes;
            hasBest = true;
        }
    }
    if (!hasBest) {
        return false;
    }

    // If we don't have the highest score, we have not won anyway.
    if (bestKey != resolveCivId(hooks, civ)) {
        return false;
    }

    // If we don't have enough votes, we haven't won.
    if (bestValue < votesNeededForDiplomaticVictory()) {
        return false;
    }

    // If there's a tie, we haven't won either.
    for (const auto& [civId, votes] : results) {
        if (civId != bestKey && votes == bestValue) {
            return false;
        }
    }
    return true;
}

VictoryManager::DiplomaticVictoryVoteBreakdown
VictoryManager::getDiplomaticVictoryVoteBreakdown() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    const gdx::OrderedMap<std::string, std::optional<std::string>> votesCast =
        (gameInfo != nullptr && hooks.getDiplomaticVictoryVotesCast)
            ? hooks.getDiplomaticVictoryVotesCast(*gameInfo)
            : gdx::OrderedMap<std::string, std::optional<std::string>>{};

    const Counter<std::string> results = calculateDiplomaticVotingResults(votesCast);
    if (results.isEmpty()) {
        return DiplomaticVictoryVoteBreakdown(results, "No valid votes were cast.");
    }

    int voteCount = 0;
    bool hasMax = false;
    for (const auto& [civId, votes] : results) {
        (void)civId;
        if (!hasMax || votes > voteCount) {
            voteCount = votes;
            hasMax = true;
        }
    }

    std::vector<std::string> winnerList;
    for (const auto& [civId, votes] : results) {
        if (votes == voteCount) {
            winnerList.push_back(civId);
        }
    }

    std::vector<std::string> lines;
    const int minVotes = votesNeededForDiplomaticVictory();
    if (voteCount < minVotes) {
        lines.push_back("Minimum votes for electing a world leader: [" + std::to_string(minVotes) +
                        "]");
    }
    if (winnerList.size() > 1) {
        std::vector<std::string> translatedWinners;
        translatedWinners.reserve(winnerList.size());
        for (const std::string& winnerId : winnerList) {
            translatedWinners.push_back(models::translations::tr(winnerId)); // Yes with icons
        }
        lines.push_back("Tied in first position: [" + gdx::str::join(translatedWinners, ", ") +
                        "]");
    }

    const Civilization* winnerCiv =
        resolveGameInfoCivilization(hooks, gameInfo, winnerList.front());
    if (!lines.empty()) {
        lines.push_back("No world leader was elected.");
    } else if (winnerCiv != nullptr ? (winnerCiv == &civ)
                                    : (winnerList.front() == resolveCivId(hooks, civ))) {
        lines.push_back("You have been elected world leader!");
    } else {
        const std::string leaderDisplayName =
            winnerCiv != nullptr ? resolveCivLeaderDisplayName(hooks, *winnerCiv)
                                 : winnerList.front();
        lines.push_back(leaderDisplayName + " has been elected world leader!");
    }

    std::string winnerText;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            winnerText += '\n';
        }
        winnerText += '{';
        winnerText += lines[i];
        winnerText += '}';
    }

    return DiplomaticVictoryVoteBreakdown(results, std::move(winnerText));
}

std::vector<const Victory*> VictoryManager::getAvailableVictories() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo, civ);
    const GameParameters* gameParameters = resolveGameInfoParameters(hooks, gameInfo);

    std::vector<const Victory*> result;
    if (ruleset == nullptr || gameParameters == nullptr) {
        return result;
    }

    const GameContext civState = resolveCivState(hooks, civ);
    const std::vector<std::string>& enabledTypes = gameParameters->victoryTypes;

    for (const auto& [name, victory] : ruleset->victories) {
        (void)name;
        if (victory.name == NEUTRAL_VICTORY_TYPE) {
            continue;
        }
        if (std::find(enabledTypes.begin(), enabledTypes.end(), victory.name) ==
            enabledTypes.end()) {
            continue;
        }
        if (!victory.isAvailable(civState)) {
            continue;
        }
        result.push_back(&victory);
    }
    return result;
}

std::vector<const Victory*> VictoryManager::getVictoriesShownInVictoryScreen() const {
    std::vector<const Victory*> result;
    for (const Victory* victory : getAvailableVictories()) {
        if (victory != nullptr && !victory->hiddenInVictoryScreen) {
            result.push_back(victory);
        }
    }
    return result;
}

std::optional<std::string> VictoryManager::getVictoryTypeAchieved() const {
    const Civilization& civ = getCivInfo();
    const RuntimeHooks hooks = currentHooks();
    if (!resolveIsCivMajor(hooks, civ)) {
        return std::nullopt;
    }

    for (const Victory* victory : getAvailableVictories()) {
        if (victory != nullptr && getNextMilestone(*victory) == nullptr) {
            return victory->name;
        }
    }

    if (resolveCivHasUnique(hooks, civ, UniqueType::TriggersVictory)) {
        return std::string(NEUTRAL_VICTORY_TYPE);
    }

    return std::nullopt;
}

const Milestone* VictoryManager::getNextMilestone(const Victory& victory) const {
    const Civilization& civ = getCivInfo();
    for (const Milestone& milestone : victory.milestoneObjects()) {
        if (!milestone.hasBeenCompletedBy(civ)) {
            return &milestone;
        }
    }
    return nullptr;
}

int VictoryManager::amountMilestonesCompleted(const Victory& victory) const {
    const Civilization& civ = getCivInfo();
    int completed = 0;
    for (const Milestone& milestone : victory.milestoneObjects()) {
        if (milestone.hasBeenCompletedBy(civ)) {
            ++completed;
        } else {
            break;
        }
    }
    return completed;
}

nlohmann::json VictoryManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!currentsSpaceshipParts.isEmpty()) {
        j["currentsSpaceshipParts"] = currentsSpaceshipParts.toJson();
    }
    if (hasEverWonDiplomaticVote) {
        j["hasEverWonDiplomaticVote"] = hasEverWonDiplomaticVote;
    }
    return j;
}

void VictoryManager::loadFromJson(const nlohmann::json& j) {
    currentsSpaceshipParts.clear();
    hasEverWonDiplomaticVote = false;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("currentsSpaceshipParts"); it != j.end() && !it->is_null()) {
        currentsSpaceshipParts.readFromJson(json::detail::unwrapGdxValue(*it));
    }
    if (const auto it = j.find("hasEverWonDiplomaticVote"); it != j.end() && !it->is_null()) {
        hasEverWonDiplomaticVote = parseJsonBool(*it, false);
    }
}

VictoryManager VictoryManager::fromJson(const nlohmann::json& j) {
    VictoryManager result;
    result.loadFromJson(j);
    return result;
}

void VictoryManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    victoryHooksSlot() = std::move(hooks);
}

VictoryManager::RuntimeHooks VictoryManager::getRuntimeHooks() {
    return currentHooks();
}

void VictoryManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    victoryHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const VictoryManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, VictoryManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::civilization::managers
