#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"

#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::trade {

/**
 * Represents a bidirectional diplomatic trade between two civilizations:
 * `theirOffers` (what the trade partner offers) and `ourOffers` (what we offer in return).
 *
 * Mirrors `com.unciv.logic.trade.Trade : IsPartOfGameInfoSerialization` 1:1.
 */
class Trade {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    TradeOffersList theirOffers;
    TradeOffersList ourOffers;

    Trade() = default;
    Trade(const Trade&) = default;
    Trade& operator=(const Trade&) = default;
    Trade(Trade&&) noexcept = default;
    Trade& operator=(Trade&&) noexcept = default;
    ~Trade() = default;

    /**
     * Returns a new [Trade] with copied `ourOffers` and `theirOffers` swapped.
     * Mirrors `fun reverse(): Trade`.
     */
    Trade reverse() const;

    /**
     * Compares offer sets order-insensitively using `TradeOffer::equals` (name, type, amount),
     * matching `fun equalTrade(trade: Trade): Boolean` 1:1.
     */
    bool equalTrade(const Trade& trade) const;

    /** Returns a deep copy of this trade. Mirrors `fun clone(): Trade`. */
    Trade clone() const;

    /**
     * Replaces `ourOffers` and `theirOffers` with the contents of [trade].
     * Mirrors `fun set(trade: Trade)`.
     */
    void set(const Trade& trade);

    /**
     * Returns `true` iff `ourOffers` contains a Peace Treaty offer.
     * Mirrors `@Readonly fun isPeaceTreaty()`.
     */
    bool isPeaceTreaty() const;

    bool operator==(const Trade& other) const noexcept {
        return theirOffers == other.theirOffers && ourOffers == other.ourOffers;
    }
    bool operator!=(const Trade& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Trade fromJson(const nlohmann::json& j);
};

/**
 * Pending diplomatic trade request sent by [requestingCiv] to another civilization.
 *
 * Mirrors `com.unciv.logic.trade.TradeRequest : IsPartOfGameInfoSerialization` 1:1.
 */
class TradeRequest {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling [TradeRequest::decline] from complete
     * higher-layer definitions (`GameInfo`, `Civilization`, `DiplomacyManager`, `DiplomacyFlags`).
     *
     * Callbacks overlapping with `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, or
     * `GameContext::RuntimeHooks` automatically fall back to those registries when unset here.
     */
    struct RuntimeHooks {
        /** Optional direct shortcut mirroring `decliningCiv.gameInfo.getCivilization(requestingCiv)`. */
        std::function<civilization::Civilization*(const civilization::Civilization& decliningCiv,
                                                  const std::string& requestingCivName)>
            getRequestingCiv;

        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const civilization::Civilization&)> getCivGameInfo;

        /** Mirrors `gameInfo.getCivilization(civName)`. */
        std::function<civilization::Civilization*(GameInfo&, const std::string& civName)>
            getGameInfoCivilization;

        /** Mirrors `civ.isAI()`. */
        std::function<bool(const civilization::Civilization&)> isCivAI;

        /** Mirrors `civ.getPersonality()`. Defaults to `Personality::neutralPersonality()` when unset. */
        std::function<const models::ruleset::nation::Personality*(
            const civilization::Civilization&)>
            getCivPersonality;

        /**
         * Mirrors `civ.getDiplomacyManager(otherCiv)!!.setFlag(flag, duration)`.
         * `flagName` is the canonical `DiplomacyFlags` enum name (e.g. `"DeclinedLuxExchange"`,
         * `"DeclinedResearchAgreement"`, `"DeclinedDefensivePact"`, `"DeclinedOpenBorders"`,
         * `"DeclinedEmbassy"`, `"DeclinedJoinWarOffer"`, `"DeclinedPeace"`).
         */
        std::function<void(civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv,
                           std::string_view flagName,
                           int duration)>
            setDiplomacyFlag;
    };

    std::string requestingCiv;

    /** Their offers are what they offer us, and our offers are what they want in return. */
    Trade trade;

    /** Default constructor for JSON serialization. */
    TradeRequest() = default;

    /** Mirrors `constructor(requestingCiv: String, trade: Trade)`. */
    TradeRequest(std::string requestingCivName, Trade tradeValue);

    TradeRequest(const TradeRequest&) = default;
    TradeRequest& operator=(const TradeRequest&) = default;
    TradeRequest(TradeRequest&&) noexcept = default;
    TradeRequest& operator=(TradeRequest&&) noexcept = default;
    ~TradeRequest() = default;

    /**
     * Records cooldown diplomacy flags on the requesting civilization (and, when declining
     * a requested war declaration, on `decliningCiv` as well) so AI civs wait before
     * re-proposing declined deals.
     *
     * Mirrors `fun decline(decliningCiv: Civilization)` 1:1.
     */
    void decline(civilization::Civilization& decliningCiv) const;

    bool operator==(const TradeRequest& other) const noexcept {
        return requestingCiv == other.requestingCiv && trade == other.trade;
    }
    bool operator!=(const TradeRequest& other) const noexcept { return !(*this == other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static TradeRequest fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const Trade& trade);
void from_json(const nlohmann::json& j, Trade& trade);
void to_json(nlohmann::json& j, const TradeRequest& request);
void from_json(const nlohmann::json& j, TradeRequest& request);

} // namespace unciv::logic::trade
