#include "unciv/logic/trade/Trade.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::logic::trade {

namespace {

// Canonical string constants mirroring com.unciv.Constants.
constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";
constexpr std::string_view kConstResearchAgreement = "Research Agreement";
constexpr std::string_view kConstDefensivePact = "Defensive Pact";
constexpr std::string_view kConstOpenBorders = "Open Borders";
constexpr std::string_view kConstAcceptEmbassy = "Accept Embassy";

// Canonical enum names mirroring com.unciv.logic.civilization.diplomacy.DiplomacyFlags.
constexpr std::string_view kFlagDeclinedLuxExchange = "DeclinedLuxExchange";
constexpr std::string_view kFlagDeclinedResearchAgreement = "DeclinedResearchAgreement";
constexpr std::string_view kFlagDeclinedDefensivePact = "DeclinedDefensivePact";
constexpr std::string_view kFlagDeclinedOpenBorders = "DeclinedOpenBorders";
constexpr std::string_view kFlagDeclinedEmbassy = "DeclinedEmbassy";
constexpr std::string_view kFlagDeclinedJoinWarOffer = "DeclinedJoinWarOffer";
constexpr std::string_view kFlagDeclinedPeace = "DeclinedPeace";

std::mutex& tradeRequestHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradeRequest::RuntimeHooks& tradeRequestHooksSlot() {
    static TradeRequest::RuntimeHooks hooks;
    return hooks;
}

TradeRequest::RuntimeHooks currentTradeRequestHooks() {
    std::lock_guard<std::mutex> lock(tradeRequestHooksMutex());
    return tradeRequestHooksSlot();
}

GameInfo* resolveCivGameInfo(const civilization::Civilization& civ,
                             const TradeRequest::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

civilization::Civilization* resolveRequestingCiv(const civilization::Civilization& decliningCiv,
                                                 const std::string& requestingCivName,
                                                 const TradeRequest::RuntimeHooks& hooks) {
    if (hooks.getRequestingCiv) {
        return hooks.getRequestingCiv(decliningCiv, requestingCivName);
    }
    GameInfo* gameInfo = resolveCivGameInfo(decliningCiv, hooks);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(*gameInfo, requestingCivName);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(*gameInfo, requestingCivName);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(*gameInfo, requestingCivName);
    }
    return nullptr;
}

bool resolveIsCivAI(const civilization::Civilization& civ,
                    const TradeRequest::RuntimeHooks& hooks) {
    if (hooks.isCivAI) {
        return hooks.isCivAI(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ) == models::metadata::PlayerType::AI;
    }
    return false;
}

const models::ruleset::nation::Personality& resolveCivPersonality(
    const civilization::Civilization& civ,
    const TradeRequest::RuntimeHooks& hooks) {
    if (hooks.getCivPersonality) {
        if (const auto* personality = hooks.getCivPersonality(civ)) {
            return *personality;
        }
    }
    return models::ruleset::nation::Personality::neutralPersonality();
}

std::string parseJsonString(const nlohmann::json& elem) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(elem);
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    if (unwrapped.is_null()) {
        return {};
    }
    return unwrapped.dump();
}

} // namespace

// ============================================================================
// Trade
// ============================================================================

Trade Trade::reverse() const {
    Trade newTrade;
    newTrade.theirOffers.reserve(ourOffers.size());
    for (const TradeOffer& offer : ourOffers) {
        newTrade.theirOffers.add(offer.copy());
    }
    newTrade.ourOffers.reserve(theirOffers.size());
    for (const TradeOffer& offer : theirOffers) {
        newTrade.ourOffers.add(offer.copy());
    }
    return newTrade;
}

bool Trade::equalTrade(const Trade& trade) const {
    if (trade.ourOffers.size() != ourOffers.size() ||
        trade.theirOffers.size() != theirOffers.size()) {
        return false;
    }

    for (const TradeOffer& offer : trade.ourOffers) {
        const bool found = std::any_of(
            ourOffers.begin(), ourOffers.end(),
            [&](const TradeOffer& existing) { return existing.equals(offer); });
        if (!found) {
            return false;
        }
    }

    for (const TradeOffer& offer : trade.theirOffers) {
        const bool found = std::any_of(
            theirOffers.begin(), theirOffers.end(),
            [&](const TradeOffer& existing) { return existing.equals(offer); });
        if (!found) {
            return false;
        }
    }

    return true;
}

Trade Trade::clone() const {
    Trade toReturn;
    toReturn.theirOffers.reserve(theirOffers.size());
    for (const TradeOffer& offer : theirOffers) {
        toReturn.theirOffers.add(offer.copy());
    }
    toReturn.ourOffers.reserve(ourOffers.size());
    for (const TradeOffer& offer : ourOffers) {
        toReturn.ourOffers.add(offer.copy());
    }
    return toReturn;
}

void Trade::set(const Trade& trade) {
    if (this == &trade) {
        return;
    }
    ourOffers.clear();
    ourOffers.addAll(trade.ourOffers);
    theirOffers.clear();
    theirOffers.addAll(trade.theirOffers);
}

bool Trade::isPeaceTreaty() const {
    return std::any_of(ourOffers.begin(), ourOffers.end(), [](const TradeOffer& offer) {
        return offer.type == TradeOfferType::Treaty && offer.name == kConstPeaceTreaty;
    });
}

nlohmann::json Trade::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!theirOffers.isEmpty()) {
        j["theirOffers"] = theirOffers.toJson();
    }
    if (!ourOffers.isEmpty()) {
        j["ourOffers"] = ourOffers.toJson();
    }
    return j;
}

void Trade::loadFromJson(const nlohmann::json& j) {
    theirOffers.clear();
    ourOffers.clear();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }
    if (const auto it = obj.find("theirOffers"); it != obj.end() && !it->is_null()) {
        theirOffers.loadFromJson(*it);
    }
    if (const auto it = obj.find("ourOffers"); it != obj.end() && !it->is_null()) {
        ourOffers.loadFromJson(*it);
    }
}

Trade Trade::fromJson(const nlohmann::json& j) {
    Trade result;
    result.loadFromJson(j);
    return result;
}

// ============================================================================
// TradeRequest
// ============================================================================

TradeRequest::TradeRequest(std::string requestingCivName, Trade tradeValue)
    : requestingCiv(std::move(requestingCivName)), trade(std::move(tradeValue)) {}

void TradeRequest::decline(civilization::Civilization& decliningCiv) const {
    const auto hooks = currentTradeRequestHooks();
    civilization::Civilization* requestingCivInfo =
        resolveRequestingCiv(decliningCiv, requestingCiv, hooks);
    if (requestingCivInfo == nullptr || !hooks.setDiplomacyFlag) {
        return;
    }

    using models::ruleset::nation::PersonalityValue;
    const models::ruleset::nation::Personality& personality =
        resolveCivPersonality(*requestingCivInfo, hooks);
    const bool decliningIsAI = resolveIsCivAI(decliningCiv, hooks);
    const int aiOrHumanDelay = decliningIsAI ? 5 : 10;

    // The numbers of the flags are the amount of turns to wait until offering again
    const bool allOurLux = std::all_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::Luxury_Resource; });
    const bool allTheirLux = std::all_of(
        trade.theirOffers.begin(), trade.theirOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::Luxury_Resource; });
    if (allOurLux && allTheirLux) {
        const int luxDelay = 5 - static_cast<int>(personality[PersonalityValue::Commerce] / 2.0f);
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedLuxExchange,
                               luxDelay);
    }

    const bool hasResearchAgreement = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.name == kConstResearchAgreement; });
    if (hasResearchAgreement) {
        const int raDelay = 15 - static_cast<int>(personality[PersonalityValue::Science]);
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedResearchAgreement,
                               raDelay);
    }

    const bool hasDefensivePact = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.name == kConstDefensivePact; });
    if (hasDefensivePact) {
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedDefensivePact, 10);
    }

    const bool hasOpenBorders = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.name == kConstOpenBorders; });
    if (hasOpenBorders) {
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedOpenBorders,
                               aiOrHumanDelay);
    }

    const bool hasEmbassy =
        std::any_of(trade.ourOffers.begin(), trade.ourOffers.end(),
                    [](const TradeOffer& offer) { return offer.name == kConstAcceptEmbassy; }) ||
        std::any_of(trade.theirOffers.begin(), trade.theirOffers.end(),
                    [](const TradeOffer& offer) { return offer.name == kConstAcceptEmbassy; });
    if (hasEmbassy) {
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedEmbassy,
                               aiOrHumanDelay);
    }

    const bool theirHasWarDecl = std::any_of(
        trade.theirOffers.begin(), trade.theirOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::WarDeclaration; });
    if (theirHasWarDecl) {
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedJoinWarOffer,
                               aiOrHumanDelay);
    }

    const bool ourHasWarDecl = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::WarDeclaration; });
    if (ourHasWarDecl) {
        hooks.setDiplomacyFlag(decliningCiv, *requestingCivInfo, kFlagDeclinedJoinWarOffer,
                               aiOrHumanDelay);
    }

    if (trade.isPeaceTreaty()) {
        hooks.setDiplomacyFlag(*requestingCivInfo, decliningCiv, kFlagDeclinedPeace, 3);
    }
}

nlohmann::json TradeRequest::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!requestingCiv.empty()) {
        j["requestingCiv"] = requestingCiv;
    }
    j["trade"] = trade.toJson();
    return j;
}

void TradeRequest::loadFromJson(const nlohmann::json& j) {
    requestingCiv.clear();
    trade = Trade{};

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }
    if (const auto it = obj.find("requestingCiv"); it != obj.end() && !it->is_null()) {
        requestingCiv = parseJsonString(*it);
    }
    if (const auto it = obj.find("trade"); it != obj.end() && !it->is_null()) {
        trade.loadFromJson(*it);
    }
}

TradeRequest TradeRequest::fromJson(const nlohmann::json& j) {
    TradeRequest result;
    result.loadFromJson(j);
    return result;
}

void TradeRequest::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradeRequestHooksMutex());
    tradeRequestHooksSlot() = std::move(hooks);
}

TradeRequest::RuntimeHooks TradeRequest::getRuntimeHooks() {
    return currentTradeRequestHooks();
}

void TradeRequest::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradeRequestHooksMutex());
    tradeRequestHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Trade& trade) {
    j = trade.toJson();
}

void from_json(const nlohmann::json& j, Trade& trade) {
    trade.loadFromJson(j);
}

void to_json(nlohmann::json& j, const TradeRequest& request) {
    j = request.toJson();
}

void from_json(const nlohmann::json& j, TradeRequest& request) {
    request.loadFromJson(j);
}

} // namespace unciv::logic::trade
