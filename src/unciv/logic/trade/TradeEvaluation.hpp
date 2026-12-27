#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

// Additional forward declaration mirroring com.unciv.logic.civilization.diplomacy.RelationshipLevel
// (default underlying type `int`: 0=Unforgivable, 1=Enemy, 2=Afraid, 3=Competitor, 4=Neutral,
//  5=Favorable, 6=Friend, 7=Ally), matching RouteNode.hpp and PathingMap.hpp.
namespace unciv::logic::civilization::diplomacy {
enum class RelationshipLevel;
} // namespace unciv::logic::civilization::diplomacy

namespace unciv::logic::trade {

/**
 * AI trade validation and gold-equivalent valuation engine:
 * - Validates bilateral trade legality (`isTradeValid`)
 * - Computes trade acceptability and net gold value (`isTradeAcceptable`, `getTradeAcceptability`)
 * - Evaluates buy/sell costs with gold inflation adjustment (`evaluateBuyCostWithInflation`,
 *   `evaluateSellCostWithInflation`, `getGoldInflation`)
 * - Evaluates mediated peace proposal eligibility (`isPeaceProposalEnabled`) and military
 *   imbalance peace costs (`evaluatePeaceCostForThem`).
 *
 * Mirrors `com.unciv.logic.trade.TradeEvaluation` 1:1.
 */
class TradeEvaluation {
public:
    /**
     * Optional runtime callbacks decoupling [TradeEvaluation] from complete higher-layer
     * definitions (`GameInfo`, `Civilization`, `DiplomacyManager`, `City`, `CityConstructions`,
     * `CityStats`, `DiplomacyAutomation`, `DeclareWarPlanEvaluator`, `MotivationToAttackAutomation`).
     *
     * Callbacks overlapping with `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `Building::RuntimeHooks`, `BaseUnit::RuntimeHooks`, or `GameContext::RuntimeHooks`
     * automatically fall back to those registries when unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo / Speed / Ruleset ---
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<const models::ruleset::Speed*(const civilization::Civilization&)> getCivSpeed;
        std::function<const models::ruleset::Ruleset*(const civilization::Civilization&)>
            getCivRuleset;
        std::function<civilization::Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;
        std::function<bool(const GameInfo&, const std::string& resourceName)>
            gameInfoSpaceResourcesContains;

        // --- Civilization queries ---
        std::function<bool(const civilization::Civilization&)> hasCivEverOwnedOriginalCapital;
        std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
        std::function<city::City*(const civilization::Civilization&)> getCivCapital;
        std::function<gdx::OrderedMap<std::string, int>(const civilization::Civilization&)>
            getCivResourcesByName;
        std::function<bool(const civilization::Civilization&, const std::string& resourceName)>
            civHasResource;
        std::function<int(const civilization::Civilization&, const std::string& resourceName)>
            getCivResourceAmount;
        std::function<int(const civilization::Civilization&)> getCivGold;
        std::function<float(const civilization::Civilization&)> getCivGoldPerTurn;
        std::function<int(const civilization::Civilization&)> getCivHappiness;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<bool(const civilization::Civilization&)> isCivAtWar;
        std::function<bool(const civilization::Civilization&, const std::string& civName)>
            civKnowsCivName;
        std::function<bool(const civilization::Civilization&)> isCivHuman;
        std::function<bool(const civilization::Civilization&)> isCivCityState;
        std::function<const civilization::Civilization*(const civilization::Civilization&)>
            getCivAllyCiv;
        std::function<int(const civilization::Civilization&)> getCivEraNumber;
        /**
         * Mirrors `civ.getStatForRanking(category)`.
         * `rankingTypeName` is `"Force"` when invoked by [evaluatePeaceCostForThem].
         */
        std::function<int(const civilization::Civilization&, std::string_view rankingTypeName)>
            getCivStatForRanking;
        std::function<models::ruleset::unique::GameContext(const civilization::Civilization&)>
            getCivState;
        std::function<bool(const civilization::Civilization&,
                           models::ruleset::unique::UniqueType)>
            civHasUnique;
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const civilization::Civilization&,
            models::ruleset::unique::UniqueType)>
            getCivMatchingUniques;

        // --- Diplomacy queries ---
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.hasModifier(modifier)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view modifierName)>
            diploHasModifier;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.hasFlag(flag)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view flagName)>
            diploHasFlag;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.getFlag(flag)`. */
        std::function<int(const civilization::Civilization& civ,
                          const civilization::Civilization& otherCiv,
                          std::string_view flagName)>
            diploGetFlag;
        /** Mirrors `civ.getDiplomacyManager(targetCivName)!!.canDeclareWar()`. */
        std::function<bool(const civilization::Civilization& civ,
                           const std::string& targetCivName)>
            diploCanDeclareWarByName;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.relationshipIgnoreAfraid()`. */
        std::function<civilization::diplomacy::RelationshipLevel(
            const civilization::Civilization& civ,
            const civilization::Civilization& otherCiv)>
            diploRelationshipIgnoreAfraid;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.isRelationshipLevelLT(level)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           civilization::diplomacy::RelationshipLevel level)>
            diploIsRelationshipLevelLT;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.isRelationshipLevelLE(level)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           civilization::diplomacy::RelationshipLevel level)>
            diploIsRelationshipLevelLE;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.getGoldGifts()`. */
        std::function<int(const civilization::Civilization& civ,
                          const civilization::Civilization& otherCiv)>
            diploGetGoldGifts;
        /** Mirrors `cityState.getDiplomacyManager(majorCiv)!!.getInfluence()`. */
        std::function<float(const civilization::Civilization& cityState,
                            const civilization::Civilization& majorCiv)>
            diploGetInfluence;

        // --- City queries ---
        std::function<std::string(const city::City&)> getCityId;
        std::function<std::string(const city::City&)> getCityDemandedResource;
        std::function<int(const city::City&)> getCityPopulation;
        /** Mirrors `city.cityStats.happinessList.values.sum()`. */
        std::function<float(const city::City&)> getCityHappinessSum;
        /** Mirrors `city.cityConstructions.getBuiltBuildings().count()`. */
        std::function<int(const city::City&)> getCityBuiltBuildingsCount;
        /** Mirrors `city.cityConstructions.getBuildableBuildings()`. */
        std::function<std::vector<const models::ruleset::Building*>(const city::City&)>
            getCityBuildableBuildings;
        /** Mirrors `city.cityConstructions.getConstructableUnits()`. */
        std::function<std::vector<const models::ruleset::unit::BaseUnit*>(const city::City&)>
            getCityConstructableUnits;
        std::function<models::ruleset::unique::GameContext(const city::City&)> getCityState;
        std::function<const map::tile::Tile*(const city::City&)> getCityCenterTile;
        std::function<std::vector<const map::tile::Tile*>(const city::City&)> getCityTiles;

        // --- AI / Automation evaluators ---
        /** Mirrors `DeclareWarPlanEvaluator.evaluateJoinOurWarPlan(civInfo, target, potentialAlly, givenMotivation)`. */
        std::function<float(const civilization::Civilization& civInfo,
                            const civilization::Civilization& target,
                            const civilization::Civilization& potentialAlly,
                            std::optional<float> givenMotivation)>
            evaluateJoinOurWarPlan;
        /** Mirrors `DeclareWarPlanEvaluator.evaluateTeamWarPlan(civInfo, target, teamCiv, givenMotivation)`. */
        std::function<float(const civilization::Civilization& civInfo,
                            const civilization::Civilization& target,
                            const civilization::Civilization& teamCiv,
                            std::optional<float> givenMotivation)>
            evaluateTeamWarPlan;
        /** Mirrors `DeclareWarPlanEvaluator.evaluateJoinWarPlan(civInfo, target, civToJoin, givenMotivation)`. */
        std::function<float(const civilization::Civilization& civInfo,
                            const civilization::Civilization& target,
                            const civilization::Civilization& civToJoin,
                            std::optional<float> givenMotivation)>
            evaluateJoinWarPlan;
        /** Mirrors `DeclareWarPlanEvaluator.evaluateDeclareWarPlan(civInfo, target, givenMotivation)`. */
        std::function<float(const civilization::Civilization& civInfo,
                            const civilization::Civilization& target,
                            std::optional<float> givenMotivation)>
            evaluateDeclareWarPlan;
        /** Mirrors `DiplomacyAutomation.wantsToSignDefensivePact(GameView(civInfo.gameInfo, civInfo).civView, tradePartner)`. */
        std::function<bool(const civilization::Civilization& civInfo,
                           const civilization::Civilization& tradePartner)>
            wantsToSignDefensivePact;
        /** Mirrors `MotivationToAttackAutomation.hasAtLeastMotivationToAttack(ourCiv, foreignCivView(otherCiv), atLeast)`. */
        std::function<float(const civilization::Civilization& ourCiv,
                            const civilization::Civilization& otherCiv,
                            float atLeast)>
            hasAtLeastMotivationToAttack;
    };

    TradeEvaluation() = default;
    TradeEvaluation(const TradeEvaluation&) = default;
    TradeEvaluation& operator=(const TradeEvaluation&) = default;
    TradeEvaluation(TradeEvaluation&&) noexcept = default;
    TradeEvaluation& operator=(TradeEvaluation&&) noexcept = default;
    ~TradeEvaluation() = default;

    /** Mirrors `@Readonly fun isTradeValid(trade, offerer, tradePartner): Boolean`. */
    bool isTradeValid(const Trade& trade,
                      const civilization::Civilization& offerer,
                      const civilization::Civilization& tradePartner) const;

    /** Mirrors `@Readonly fun isTradeAcceptable(trade, evaluator, tradePartner): Boolean`. */
    bool isTradeAcceptable(const Trade& trade,
                           const civilization::Civilization& evaluator,
                           const civilization::Civilization& tradePartner) const;

    /** Mirrors `@Readonly fun getTradeAcceptability(trade, evaluator, tradePartner, includeDiplomaticGifts = false): Int`. */
    int getTradeAcceptability(const Trade& trade,
                              const civilization::Civilization& evaluator,
                              const civilization::Civilization& tradePartner,
                              bool includeDiplomaticGifts = false) const;

    /** Mirrors `@Readonly fun evaluateBuyCostWithInflation(offer, civInfo, tradePartner, trade): Int`. */
    int evaluateBuyCostWithInflation(const TradeOffer& offer,
                                     const civilization::Civilization& civInfo,
                                     const civilization::Civilization& tradePartner,
                                     const Trade& trade) const;

    /**
     * Determines if the peace proposal button in the trade window should be enabled or disabled.
     * Note that an enabled peace proposal can still result in a denied trade (e.g. if no
     * worthwhile counter-offer can be made).
     *
     * Peace proposal buttons are disabled when:
     * 1. Third civ is stronger (need to trade with them instead)
     * 2. Third civ is a city-state allied to a civ we or the trade partner is at war with
     * 3. Third civ is a human player (unknown whether they would agree to peace)
     * 4. War countdown hasn't expired yet (countdown depends on game speed)
     *
     * Mirrors `@Readonly fun isPeaceProposalEnabled(thirdCiv, civInfo): Boolean`.
     */
    bool isPeaceProposalEnabled(const civilization::Civilization& thirdCiv,
                                const civilization::Civilization& civInfo) const;

    /** Mirrors `@Readonly fun evaluateSellCostWithInflation(offer, civInfo, tradePartner, trade): Int`. */
    int evaluateSellCostWithInflation(const TradeOffer& offer,
                                      const civilization::Civilization& civInfo,
                                      const civilization::Civilization& tradePartner,
                                      const Trade& trade) const;

    /**
     * Returns how much one gold is worth now in comparison to starting out the game.
     * Gold is worth less as the civilization has a higher income.
     * Mirrors `@Readonly fun getGoldInflation(civInfo: Civilization): Double`.
     */
    double getGoldInflation(const civilization::Civilization& civInfo) const;

    /** Mirrors `@Readonly fun evaluatePeaceCostForThem(ourCiv, otherCiv): Int`. */
    int evaluatePeaceCostForThem(const civilization::Civilization& ourCiv,
                                 const civilization::Civilization& otherCiv) const;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool isOfferValid(const TradeOffer& tradeOffer,
                      const civilization::Civilization& offerer,
                      const civilization::Civilization& tradePartner,
                      int netGoldReceived) const;

    /** How much their offer is worth to us in gold. */
    int evaluateBuyCost(const TradeOffer& offer,
                        const civilization::Civilization& civInfo,
                        const civilization::Civilization& tradePartner,
                        const Trade& trade) const;

    int surroundedByOurCities(const city::City& city,
                              const civilization::Civilization& civInfo) const;

    std::unordered_set<const civilization::Civilization*> getNeighbouringCivs(
        const city::City& city) const;

    /** How much our offer is worth to us in gold. */
    int evaluateSellCost(const TradeOffer& offer,
                         const civilization::Civilization& civInfo,
                         const civilization::Civilization& tradePartner,
                         const Trade& trade) const;

    /**
     * Returns a positive value when the city is significantly far away from the capital,
     * making distant cities more expensive in trades.
     */
    int distanceCityTradeModifier(const civilization::Civilization& civInfo,
                                  const city::City& city) const;

    int introductionValue(const models::ruleset::Ruleset& ruleSet) const;
};

} // namespace unciv::logic::trade
