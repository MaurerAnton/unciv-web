#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::trade {

/**
 * Subset of `com.unciv.logic.civilization.diplomacy.WarType` triggered by
 * `TradeOfferType::WarDeclaration` offers inside [TradeLogic::acceptTrade].
 */
enum class TradeWarType {
    DirectWar,
    JoinWar,
    TeamWar
};

const std::string& tradeWarTypeName(TradeWarType warType);

/**
 * Builds the available offers for both participants in a bilateral trade and
 * applies all immediate and ongoing effects when the trade is accepted.
 *
 * Mirrors `com.unciv.logic.trade.TradeLogic` 1:1.
 */
class TradeLogic {
public:
    /**
     * Optional runtime callbacks decoupling [TradeLogic] from complete higher-layer
     * definitions (`GameInfo`, `Civilization`, `DiplomacyManager`, `DiplomacyFunctions`,
     * `City`, `CityEspionageManager`, `TechManager`, `PopupAlert`).
     *
     * Callbacks overlapping with `TradeEvaluation::RuntimeHooks`, `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `Building::RuntimeHooks`, `BaseUnit::RuntimeHooks`, or
     * `GameContext::RuntimeHooks` automatically fall back to those registries when unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo / Speed / Ruleset ---
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;
        std::function<const models::ruleset::Speed*(const civilization::Civilization&)> getCivSpeed;
        std::function<const models::ruleset::Ruleset*(const civilization::Civilization&)>
            getCivRuleset;
        std::function<civilization::Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;

        // --- Civilization read queries ---
        std::function<std::string(const civilization::Civilization&)> getCivId;
        std::function<bool(const civilization::Civilization&)> isCivCityState;
        std::function<bool(const civilization::Civilization&)> isCivMajor;
        std::function<bool(const civilization::Civilization&)> isCivDefeated;
        std::function<bool(const civilization::Civilization&)> isCivHuman;
        std::function<bool(const civilization::Civilization&)> isCivOneCityChallenger;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            isCivAtWarWith;
        std::function<bool(const civilization::Civilization&,
                           models::ruleset::unique::UniqueType)>
            civHasUnique;
        std::function<int(const civilization::Civilization&)> getCivGold;
        std::function<float(const civilization::Civilization&)> getCivGoldPerTurn;
        std::function<std::vector<civilization::Civilization*>(const civilization::Civilization&)>
            getCivKnownCivs;
        std::function<bool(const civilization::Civilization&, const civilization::Civilization&)>
            civKnowsCiv;
        std::function<models::ruleset::tile::ResourceSupplyList(
            const civilization::Civilization&)>
            getCivPerTurnResourcesWithOriginsForTrade;
        std::function<models::ruleset::tile::ResourceSupplyList(
            const civilization::Civilization&)>
            getCivStockpiledResourcesForTrade;
        std::function<std::vector<city::City*>(const civilization::Civilization&)> getCivCities;
        std::function<city::City*(const civilization::Civilization&)> getCivCapital;

        // --- DiplomacyFunctions & DiplomacyManager queries ---
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            canEstablishEmbassyWith;
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            canOfferEmbassyTo;
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            meetsEmbassyRequirementFor;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.hasOpenBorders`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            diploHasOpenBorders;
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            canSignResearchAgreementNoCostWith;
        std::function<int(const civilization::Civilization& civ,
                          const civilization::Civilization& otherCiv)>
            getResearchAgreementCost;
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            canSignDefensivePactWith;
        /** Mirrors `civ.getDiplomacyManager(targetCiv)!!.canDeclareWar()`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& targetCiv)>
            diploCanDeclareWar;
        /** Mirrors `passingCiv.diplomacyFunctions.canPassThroughTiles(tileOwner)`. */
        std::function<bool(const civilization::Civilization& passingCiv,
                           const civilization::Civilization& tileOwner)>
            canCivPassThroughTiles;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.hasModifier(modifier)`. */
        std::function<bool(const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view modifierName)>
            diploHasModifier;

        // --- City queries & mutations ---
        std::function<std::string(const city::City&)> getCityId;
        std::function<bool(const city::City&)> isCityCapital;
        std::function<map::tile::Tile*(const city::City&)> getCityCenterTile;
        std::function<std::vector<map::tile::Tile*>(const city::City&)> getCityTiles;
        std::function<const civilization::Civilization*(const city::City&)> getCityFoundingCiv;
        /**
         * Mirrors `city.espionage.removeAllPresentSpies(reason)`.
         * `spyFleeReasonName` is `"CityBought"` when invoked by [TradeLogic::acceptTrade].
         */
        std::function<void(city::City&, std::string_view spyFleeReasonName)>
            removeCityPresentSpies;
        /** Mirrors `city.moveToCiv(to)`. */
        std::function<void(city::City&, civilization::Civilization& newOwner)> moveCityToCiv;

        // --- Trade acceptance mutations ---
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.trades.add(trade)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           const Trade& trade)>
            addDiplomacyTrade;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.updateHasOpenBorders()`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            updateDiplomacyHasOpenBorders;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.giftGold(goldValue, isPureGift)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           int goldValue,
                           bool isPureGift)>
            diploGiftGold;
        std::function<void(civilization::Civilization&, int amount)> addCivGold;
        std::function<void(civilization::Civilization&,
                           const models::ruleset::tile::TileResource&,
                           int amount)>
            civGainStockpiledResource;
        /** Mirrors `civ.tech.addTechnology(techName)`. */
        std::function<void(civilization::Civilization&, const std::string& techName)>
            civAddTechnology;
        /** Mirrors `civ.cache.updateOurTiles()`. */
        std::function<void(civilization::Civilization&)> updateCivOurTiles;
        /**
         * Mirrors `civ.popupAlerts.add(PopupAlert(alertType, value))`.
         * `alertTypeName` is `"CityTraded"` when invoked by [TradeLogic::acceptTrade].
         */
        std::function<void(civilization::Civilization&,
                           std::string_view alertTypeName,
                           const std::string& value)>
            addCivPopupAlert;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.makePeace()`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv)>
            diploMakePeace;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.setFlag(flag, duration)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view flagName,
                           int duration)>
            diploSetFlag;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.signDefensivePact(duration)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           int duration)>
            diploSignDefensivePact;
        /** Mirrors `civ.diplomacyFunctions.makeCivilizationsMeet(otherCiv)`. */
        std::function<void(civilization::Civilization& civ,
                           civilization::Civilization& otherCiv)>
            makeCivilizationsMeet;
        /**
         * Mirrors `declaringCiv.getDiplomacyManager(targetCivName)!!.declareWar(DeclareWarReason(warType, allyCiv))`.
         * `allyCiv` is non-null for `TeamWar` and `JoinWar`, and `nullptr` for `DirectWar`.
         */
        std::function<void(civilization::Civilization& declaringCiv,
                           const std::string& targetCivName,
                           TradeWarType warType,
                           civilization::Civilization* allyCiv)>
            diploDeclareWar;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.replaceModifier(oldMod, newMod, value)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view oldModifierName,
                           std::string_view newModifierName,
                           float value)>
            diploReplaceModifier;
        /** Mirrors `civ.getDiplomacyManager(otherCiv)!!.addModifier(mod, value)`. */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view modifierName,
                           float value)>
            diploAddModifier;
        /** Mirrors `civ.cache.updateCivResources()`. */
        std::function<void(civilization::Civilization&)> updateCivResources;
        /** Mirrors `civ.updateStatsForNextTurn()`. */
        std::function<void(civilization::Civilization&)> updateCivStatsForNextTurn;
    };

    civilization::Civilization& ourCivilization;
    civilization::Civilization& otherCivilization;

    /** Contains everything we could offer the other player, whether we've actually offered it or not. */
    TradeOffersList ourAvailableOffers;
    TradeOffersList theirAvailableOffers;
    Trade currentTrade;

    TradeLogic(civilization::Civilization& ourCiv, civilization::Civilization& otherCiv);
    TradeLogic(const TradeLogic& other);
    TradeLogic& operator=(const TradeLogic&) = delete;
    TradeLogic(TradeLogic&& other) noexcept;
    TradeLogic& operator=(TradeLogic&&) = delete;
    ~TradeLogic() = default;

    /**
     * Records [currentTrade] on both civilizations' diplomacy managers, evaluates and applies
     * any diplomatic gift modifiers (when [applyGifts] is true), transfers all immediate
     * offers and treaties in canonical order, applies embassy modifiers, and refreshes
     * resource caches and next-turn stats.
     *
     * Mirrors `fun acceptTrade(applyGifts: Boolean = true)` 1:1.
     */
    void acceptTrade(bool applyGifts = true);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    TradeOffersList getAvailableOffers(const civilization::Civilization& civInfo,
                                       const civilization::Civilization& otherCiv) const;
};

} // namespace unciv::logic::trade
