#include "unciv/logic/trade/TradeEvaluation.hpp"

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::trade {

namespace {

// Canonical string constants mirroring com.unciv.Constants.
constexpr std::string_view kConstAcceptEmbassy = "Accept Embassy";
constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";
constexpr std::string_view kConstResearchAgreement = "Research Agreement";
constexpr std::string_view kConstDefensivePact = "Defensive Pact";
constexpr std::string_view kConstOpenBorders = "Open Borders";

// Canonical enum names mirroring DiplomacyFlags, DiplomaticModifiers, and RankingType.
constexpr std::string_view kFlagResearchAgreement = "ResearchAgreement";
constexpr std::string_view kFlagDefensivePact = "DefensivePact";
constexpr std::string_view kFlagResourceTradesCutShort = "ResourceTradesCutShort";
constexpr std::string_view kFlagDeclaredWar = "DeclaredWar";
constexpr std::string_view kModEstablishedEmbassy = "EstablishedEmbassy";
constexpr std::string_view kModSharedEmbassies = "SharedEmbassies";
constexpr std::string_view kRankingForce = "Force";

// Canonical ordinals mirroring com.unciv.logic.civilization.diplomacy.RelationshipLevel.
constexpr int kRelUnforgivable = 0;
constexpr int kRelEnemy = 1;
constexpr int kRelAfraid = 2;
constexpr int kRelCompetitor = 3;
constexpr int kRelNeutral = 4;
constexpr int kRelFavorable = 5;
constexpr int kRelFriend = 6;
constexpr int kRelAlly = 7;

constexpr civilization::diplomacy::RelationshipLevel relationshipFromOrdinal(int ordinal) noexcept {
    return static_cast<civilization::diplomacy::RelationshipLevel>(ordinal);
}

std::mutex& tradeEvalHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradeEvaluation::RuntimeHooks& tradeEvalHooksSlot() {
    static TradeEvaluation::RuntimeHooks hooks;
    return hooks;
}

TradeEvaluation::RuntimeHooks currentTradeEvalHooks() {
    std::lock_guard<std::mutex> lock(tradeEvalHooksMutex());
    return tradeEvalHooksSlot();
}

const models::ruleset::Speed& defaultSpeed() {
    static const models::ruleset::Speed kDefaultSpeed;
    return kDefaultSpeed;
}

/**
 * JVM/Kotlin-faithful saturating Double.toInt() conversion (NaN -> 0, overflow clamped to
 * [INT_MIN, INT_MAX]) avoiding C++ undefined behavior on out-of-range or non-finite values.
 */
int kotlinDoubleToInt(double value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

/** JVM/Kotlin-faithful saturating Float.toInt() conversion. */
int kotlinFloatToInt(float value) noexcept {
    return kotlinDoubleToInt(static_cast<double>(value));
}

int parseIntParam(const std::string& param) {
    if (const auto parsed = gdx::str::toIntOrNull(param)) {
        return *parsed;
    }
    return std::stoi(param);
}

float parseFloatParam(const std::string& param) {
    if (const auto parsed = gdx::str::toFloatOrNull(param)) {
        return *parsed;
    }
    return std::stof(param);
}

std::optional<int> lowestExplicitUniqueIntCost(
    const models::ruleset::tile::TileResource& resource,
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& ctx) {
    std::optional<int> lowest;
    for (const models::ruleset::unique::Unique* unique :
         resource.getMatchingUniques(uniqueType, ctx)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const int cost = parseIntParam(unique->params[0]);
        if (!lowest.has_value() || cost < *lowest) {
            lowest = cost;
        }
    }
    return lowest;
}

GameInfo* resolveCivGameInfo(const civilization::Civilization& civ,
                             const TradeEvaluation::RuntimeHooks& hooks) {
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

const models::ruleset::Speed& resolveCivSpeed(const civilization::Civilization& civ,
                                              const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivSpeed) {
        if (const auto* speed = hooks.getCivSpeed(civ)) {
            return *speed;
        }
    }
    return defaultSpeed();
}

const models::ruleset::Ruleset* resolveCivRuleset(const civilization::Civilization& civ,
                                                  const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivRuleset) {
        return hooks.getCivRuleset(civ);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivRuleset) {
        return baseUnitHooks.getCivRuleset(civ);
    }
    if (GameInfo* gameInfo = resolveCivGameInfo(civ, hooks)) {
        if (const auto tileHooks = map::tile::Tile::getRuntimeHooks();
            tileHooks.getGameInfoRuleset) {
            return tileHooks.getGameInfoRuleset(*gameInfo);
        }
        if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
            unitHooks.getGameInfoRuleset) {
            return unitHooks.getGameInfoRuleset(*gameInfo);
        }
    }
    return nullptr;
}

const models::ruleset::Ruleset& requireCivRuleset(const civilization::Civilization& civ,
                                                  const TradeEvaluation::RuntimeHooks& hooks) {
    if (const auto* ruleset = resolveCivRuleset(civ, hooks)) {
        return *ruleset;
    }
    throw std::runtime_error("TradeEvaluation: unable to resolve Ruleset for Civilization");
}

civilization::Civilization* resolveCivByName(const civilization::Civilization& contextCiv,
                                             const std::string& civName,
                                             const TradeEvaluation::RuntimeHooks& hooks) {
    GameInfo* gameInfo = resolveCivGameInfo(contextCiv, hooks);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    return nullptr;
}

bool resolveSpaceResourcesContains(const civilization::Civilization& civ,
                                   const std::string& resourceName,
                                   const TradeEvaluation::RuntimeHooks& hooks) {
    GameInfo* gameInfo = resolveCivGameInfo(civ, hooks);
    if (gameInfo == nullptr) {
        return false;
    }
    if (hooks.gameInfoSpaceResourcesContains) {
        return hooks.gameInfoSpaceResourcesContains(*gameInfo, resourceName);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks();
        bldHooks.gameInfoSpaceResourcesContains) {
        return bldHooks.gameInfoSpaceResourcesContains(*gameInfo, resourceName);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const civilization::Civilization& civ,
                                          const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.getCivCities) {
        return bldHooks.getCivCities(civ);
    }
    return {};
}

gdx::OrderedMap<std::string, int> resolveCivResourcesByName(
    const civilization::Civilization& civ,
    const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivResourcesByName) {
        return hooks.getCivResourcesByName(civ);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivResourcesByName) {
        return baseUnitHooks.getCivResourcesByName(civ);
    }
    return {};
}

int resolveCivResourceAmount(const civilization::Civilization& civ,
                             const std::string& resourceName,
                             const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resourceName);
    }
    if (hooks.getCivResourcesByName) {
        const auto byName = hooks.getCivResourcesByName(civ);
        return byName.getOrDefault(resourceName, 0);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivResourceAmount) {
        return tileHooks.getCivResourceAmount(civ, resourceName);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivResourceAmount) {
        return baseUnitHooks.getCivResourceAmount(civ, resourceName);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resourceName);
    }
    return 0;
}

bool resolveCivHasResource(const civilization::Civilization& civ,
                           const std::string& resourceName,
                           const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.civHasResource) {
        return hooks.civHasResource(civ, resourceName);
    }
    return resolveCivResourceAmount(civ, resourceName, hooks) > 0;
}

int resolveCivGold(const civilization::Civilization& civ,
                   const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivGold) {
        return unitHooks.getCivGold(civ);
    }
    return 0;
}

float resolveCivGoldPerTurn(const civilization::Civilization& civ,
                            const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivGoldPerTurn) {
        return hooks.getCivGoldPerTurn(civ);
    }
    return 0.0f;
}

bool resolveIsCivAtWarWith(const civilization::Civilization& civ,
                           const civilization::Civilization& other,
                           const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, other);
    }
    return false;
}

bool resolveIsCivHuman(const civilization::Civilization& civ,
                       const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.isCivHuman) {
        return bldHooks.isCivHuman(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ) == models::metadata::PlayerType::Human;
    }
    return false;
}

bool resolveIsCivCityState(const civilization::Civilization& civ,
                           const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks();
        bldHooks.isCivCityState) {
        return bldHooks.isCivCityState(civ);
    }
    return false;
}

const civilization::Civilization* resolveCivAllyCiv(const civilization::Civilization& civ,
                                                    const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivAllyCiv) {
        return hooks.getCivAllyCiv(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivAllyCiv) {
        return unitHooks.getCivAllyCiv(civ);
    }
    return nullptr;
}

models::ruleset::unique::GameContext resolveCivState(const civilization::Civilization& civ,
                                                     const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.getCivState) {
        return bldHooks.getCivState(civ);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivState) {
        return baseUnitHooks.getCivState(civ);
    }
    return models::ruleset::unique::GameContext(const_cast<civilization::Civilization*>(&civ));
}

models::ruleset::unique::GameContext resolveCityState(const city::City& city,
                                                      const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCityState) {
        return unitHooks.getCityState(city);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.getCityState) {
        return bldHooks.getCityState(city);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCityState) {
        return baseUnitHooks.getCityState(city);
    }
    return models::ruleset::unique::GameContext(const_cast<city::City*>(&city));
}

std::vector<const models::ruleset::unique::Unique*> resolveCivMatchingUniques(
    const civilization::Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType);
    }
    const auto state = resolveCivState(civ, hooks);
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks();
        bldHooks.getCivMatchingUniques) {
        return bldHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivMatchingUniques) {
        return baseUnitHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    return {};
}

bool resolveCivHasUnique(const civilization::Civilization& civ,
                         models::ruleset::unique::UniqueType uniqueType,
                         const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.civHasUnique) {
        return bldHooks.civHasUnique(civ, uniqueType);
    }
    return !resolveCivMatchingUniques(civ, uniqueType, hooks).empty();
}

bool resolveDiploHasFlag(const civilization::Civilization& civ,
                         const civilization::Civilization& otherCiv,
                         std::string_view flagName,
                         const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.diploHasFlag) {
        return hooks.diploHasFlag(civ, otherCiv, flagName);
    }
    if (hooks.diploGetFlag) {
        return hooks.diploGetFlag(civ, otherCiv, flagName) > 0;
    }
    return false;
}

int resolveDiploGetFlag(const civilization::Civilization& civ,
                        const civilization::Civilization& otherCiv,
                        std::string_view flagName,
                        const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.diploGetFlag) {
        return hooks.diploGetFlag(civ, otherCiv, flagName);
    }
    if (hooks.diploHasFlag) {
        return hooks.diploHasFlag(civ, otherCiv, flagName) ? 1 : 0;
    }
    return 0;
}

civilization::diplomacy::RelationshipLevel resolveDiploRelationshipIgnoreAfraid(
    const civilization::Civilization& civ,
    const civilization::Civilization& otherCiv,
    const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.diploRelationshipIgnoreAfraid) {
        return hooks.diploRelationshipIgnoreAfraid(civ, otherCiv);
    }
    return relationshipFromOrdinal(kRelNeutral);
}

bool resolveDiploIsRelationshipLevelLT(const civilization::Civilization& civ,
                                       const civilization::Civilization& otherCiv,
                                       civilization::diplomacy::RelationshipLevel level,
                                       const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.diploIsRelationshipLevelLT) {
        return hooks.diploIsRelationshipLevelLT(civ, otherCiv, level);
    }
    const auto rel = resolveDiploRelationshipIgnoreAfraid(civ, otherCiv, hooks);
    return static_cast<int>(rel) < static_cast<int>(level);
}

bool resolveDiploIsRelationshipLevelLE(const civilization::Civilization& civ,
                                       const civilization::Civilization& otherCiv,
                                       civilization::diplomacy::RelationshipLevel level,
                                       const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.diploIsRelationshipLevelLE) {
        return hooks.diploIsRelationshipLevelLE(civ, otherCiv, level);
    }
    const auto rel = resolveDiploRelationshipIgnoreAfraid(civ, otherCiv, hooks);
    return static_cast<int>(rel) <= static_cast<int>(level);
}

std::string resolveCityId(const city::City& city, const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCityId) {
        return hooks.getCityId(city);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCityId) {
        return ctxHooks.getCityId(&city).value_or("");
    }
    return {};
}

int resolveCityPopulation(const city::City& city, const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCityPopulation) {
        return hooks.getCityPopulation(city);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks();
        bldHooks.getCityPopulation) {
        return bldHooks.getCityPopulation(city);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCityPopulation) {
        return baseUnitHooks.getCityPopulation(city);
    }
    return 0;
}

const map::tile::Tile* resolveCityCenterTile(const city::City& city,
                                             const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCityCenterTile) {
        return unitHooks.getCityCenterTile(city);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks();
        bldHooks.getCityCenterTile) {
        return bldHooks.getCityCenterTile(city);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

std::vector<const map::tile::Tile*> resolveCityTiles(const city::City& city,
                                                     const TradeEvaluation::RuntimeHooks& hooks) {
    if (hooks.getCityTiles) {
        return hooks.getCityTiles(city);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.getCityTiles) {
        return bldHooks.getCityTiles(city);
    }
    return {};
}

} // namespace

// ============================================================================
// TradeEvaluation
// ============================================================================

bool TradeEvaluation::isTradeValid(const Trade& trade,
                                   const civilization::Civilization& offerer,
                                   const civilization::Civilization& tradePartner) const {
    const auto hooks = currentTradeEvalHooks();

    // Edge case: if a peace agreement is offered to the AI for all their cities except the capital,
    // and their capital is captured that same turn, agreeing would instantly destroy the civilization.
    // If a civ has never owned an original capital (has not settled its first city yet),
    // it shouldn't be forbidden to trade owing to cities.size == 0.
    const bool offererEverHadCapital =
        hooks.hasCivEverOwnedOriginalCapital && hooks.hasCivEverOwnedOriginalCapital(offerer);
    const bool partnerEverHadCapital =
        hooks.hasCivEverOwnedOriginalCapital && hooks.hasCivEverOwnedOriginalCapital(tradePartner);

    const std::size_t ourCityOffers = static_cast<std::size_t>(std::count_if(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::City; }));
    const std::size_t theirCityOffers = static_cast<std::size_t>(std::count_if(
        trade.theirOffers.begin(), trade.theirOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::City; }));

    if ((offererEverHadCapital && ourCityOffers == resolveCivCities(offerer, hooks).size()) ||
        (partnerEverHadCapital &&
         theirCityOffers == resolveCivCities(tradePartner, hooks).size())) {
        return false;
    }

    // No way to tell who offers what inside isOfferValid()
    const TradeOffer embassyOffer(std::string(kConstAcceptEmbassy), TradeOfferType::Embassy,
                                  resolveCivSpeed(offerer, hooks));

    const auto hasModifier = [&](const civilization::Civilization& civ,
                                 const civilization::Civilization& other,
                                 std::string_view modifierName) {
        return hooks.diploHasModifier && hooks.diploHasModifier(civ, other, modifierName);
    };

    const city::City* offererCapital = hooks.getCivCapital ? hooks.getCivCapital(offerer) : nullptr;
    const city::City* partnerCapital =
        hooks.getCivCapital ? hooks.getCivCapital(tradePartner) : nullptr;

    if (trade.ourOffers.contains(embassyOffer) &&
        (offererCapital == nullptr ||
         hasModifier(tradePartner, offerer, kModEstablishedEmbassy) ||
         hasModifier(tradePartner, offerer, kModSharedEmbassies))) {
        return false;
    }

    if (trade.theirOffers.contains(embassyOffer) &&
        (partnerCapital == nullptr ||
         hasModifier(offerer, tradePartner, kModEstablishedEmbassy) ||
         hasModifier(offerer, tradePartner, kModSharedEmbassies))) {
        return false;
    }

    // One side can hand the other the gold for a research agreement in the same trade
    int goldFromThem = 0;
    for (const TradeOffer& offer : trade.theirOffers) {
        if (offer.type == TradeOfferType::Gold) {
            goldFromThem += offer.amount;
        }
    }
    int goldFromUs = 0;
    for (const TradeOffer& offer : trade.ourOffers) {
        if (offer.type == TradeOfferType::Gold) {
            goldFromUs += offer.amount;
        }
    }

    for (const TradeOffer& offer : trade.ourOffers) {
        if (!isOfferValid(offer, offerer, tradePartner, goldFromThem - goldFromUs)) {
            return false;
        }
    }

    for (const TradeOffer& offer : trade.theirOffers) {
        if (!isOfferValid(offer, tradePartner, offerer, goldFromUs - goldFromThem)) {
            return false;
        }
    }

    return true;
}

bool TradeEvaluation::isOfferValid(const TradeOffer& tradeOffer,
                                   const civilization::Civilization& offerer,
                                   const civilization::Civilization& tradePartner,
                                   int netGoldReceived) const {
    const auto hooks = currentTradeEvalHooks();

    auto hasResource = [&](const TradeOffer& offer) -> bool {
        const auto resourcesByName = resolveCivResourcesByName(offerer, hooks);
        const int* available = resourcesByName.getPtr(offer.name);
        return available != nullptr && *available >= offer.amount;
    };

    switch (tradeOffer.type) {
        case TradeOfferType::Embassy:
            return true; // Already checked in isTradeValid
        // If they go a little negative it's okay, but don't allow going overboard (promising same gold to many)
        case TradeOfferType::Gold:
            return static_cast<float>(tradeOffer.amount) * 0.9f <
                   static_cast<float>(resolveCivGold(offerer, hooks));
        case TradeOfferType::Gold_Per_Turn:
            return static_cast<float>(tradeOffer.amount) * 0.9f <
                   resolveCivGoldPerTurn(offerer, hooks);
        case TradeOfferType::Treaty: {
            // Current automation should prevent these from being offered anyway;
            // these checks are a safeguard against future automation changes.
            if (tradeOffer.name == kConstPeaceTreaty) {
                return resolveIsCivAtWarWith(offerer, tradePartner, hooks);
            }
            if (tradeOffer.name == kConstResearchAgreement) {
                return !resolveDiploHasFlag(offerer, tradePartner, kFlagResearchAgreement, hooks) &&
                       resolveCivGold(offerer, hooks) + netGoldReceived >= tradeOffer.amount;
            }
            if (tradeOffer.name == kConstDefensivePact) {
                return !resolveDiploHasFlag(offerer, tradePartner, kFlagDefensivePact, hooks);
            }
            return true; // Potential future treaties
        }
        case TradeOfferType::Agreement:
            return true;
        case TradeOfferType::Luxury_Resource:
        case TradeOfferType::Strategic_Resource:
        case TradeOfferType::Stockpiled_Resource:
            return hasResource(tradeOffer);
        case TradeOfferType::Technology:
            return true;
        case TradeOfferType::Introduction:
            // You can't introduce them to someone they already know!
            return !(hooks.civKnowsCivName && hooks.civKnowsCivName(tradePartner, tradeOffer.name));
        case TradeOfferType::WarDeclaration:
            return hooks.diploCanDeclareWarByName &&
                   hooks.diploCanDeclareWarByName(offerer, tradeOffer.name);
        case TradeOfferType::PeaceProposal: {
            const civilization::Civilization* thirdCiv =
                resolveCivByName(offerer, tradeOffer.name, hooks);
            return thirdCiv != nullptr && resolveIsCivAtWarWith(offerer, *thirdCiv, hooks);
        }
        case TradeOfferType::City: {
            const auto cities = resolveCivCities(offerer, hooks);
            return std::any_of(cities.begin(), cities.end(), [&](const city::City* city) {
                return city != nullptr && resolveCityId(*city, hooks) == tradeOffer.name;
            });
        }
    }
    return false;
}

bool TradeEvaluation::isTradeAcceptable(const Trade& trade,
                                        const civilization::Civilization& evaluator,
                                        const civilization::Civilization& tradePartner) const {
    return getTradeAcceptability(trade, evaluator, tradePartner, true) >= 0;
}

int TradeEvaluation::getTradeAcceptability(const Trade& trade,
                                           const civilization::Civilization& evaluator,
                                           const civilization::Civilization& tradePartner,
                                           bool includeDiplomaticGifts) const {
    const auto hooks = currentTradeEvalHooks();

    const int citiesAskedToSurrender = static_cast<int>(std::count_if(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::City; }));
    const int maxCitiesToSurrender = kotlinFloatToInt(
        std::ceil(static_cast<float>(resolveCivCities(evaluator, hooks).size()) / 5.0f));
    if (citiesAskedToSurrender > maxCitiesToSurrender) {
        return std::numeric_limits<int>::min();
    }

    // Never agree to declare war on more than one enemy at a time.
    // Not handled correctly by summing evaluation of individual war declarations,
    // since the AI will evaluate each war declaration as if it were the only one.
    const int warDeclCount = static_cast<int>(std::count_if(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::WarDeclaration; }));
    if (warDeclCount > 1) {
        return std::numeric_limits<int>::min();
    }

    // Some offers use INT_MAX to prevent acceptance. Summing or multiplying
    // these costs can overflow and make a rejected trade look favorable.
    // Use 64-bit integers for the calculation and clamp the final result to the 32-bit int range.
    std::int64_t sumOfTheirOffers = 0;
    for (const TradeOffer& offer : trade.theirOffers) {
        if (offer.type != TradeOfferType::Treaty) {
            sumOfTheirOffers += static_cast<std::int64_t>(
                evaluateBuyCostWithInflation(offer, evaluator, tradePartner, trade));
        }
    }

    std::int64_t sumOfOurOffers = 0;
    for (const TradeOffer& offer : trade.ourOffers) {
        sumOfOurOffers += static_cast<std::int64_t>(
            evaluateSellCostWithInflation(offer, evaluator, tradePartner, trade));
    }

    const int relationshipOrdinal =
        static_cast<int>(resolveDiploRelationshipIgnoreAfraid(evaluator, tradePartner, hooks));

    // If we're making a peace treaty or research agreement, don't up the bargain for disliked civs.
    const bool hasPeaceOrRA = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(), [](const TradeOffer& offer) {
            return offer.name == kConstPeaceTreaty || offer.name == kConstResearchAgreement;
        });
    if (!hasPeaceOrRA) {
        if (relationshipOrdinal == kRelEnemy) {
            sumOfOurOffers = static_cast<std::int64_t>(static_cast<double>(sumOfOurOffers) * 1.5);
        } else if (relationshipOrdinal == kRelUnforgivable) {
            sumOfOurOffers *= 2;
        }
    }

    const bool hasDefensivePact = std::any_of(
        trade.ourOffers.begin(), trade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.name == kConstDefensivePact; });
    if (hasDefensivePact) {
        if (relationshipOrdinal == kRelAlly) {
            // Accepted for allies subject to DiplomacyAutomation.wantsToSignDefensivePact in evaluateSellCost
        } else {
            return std::numeric_limits<int>::min();
        }
    }

    const int diplomaticGifts =
        (includeDiplomaticGifts && hooks.diploGetGoldGifts)
            ? hooks.diploGetGoldGifts(evaluator, tradePartner)
            : 0;

    const std::int64_t total =
        sumOfTheirOffers - sumOfOurOffers + static_cast<std::int64_t>(diplomaticGifts);
    return static_cast<int>(std::clamp(total,
                                       static_cast<std::int64_t>(std::numeric_limits<int>::min()),
                                       static_cast<std::int64_t>(std::numeric_limits<int>::max())));
}

int TradeEvaluation::evaluateBuyCostWithInflation(
    const TradeOffer& offer,
    const civilization::Civilization& civInfo,
    const civilization::Civilization& tradePartner,
    const Trade& trade) const {
    if (offer.type != TradeOfferType::Gold && offer.type != TradeOfferType::Gold_Per_Turn) {
        return kotlinDoubleToInt(
            static_cast<double>(evaluateBuyCost(offer, civInfo, tradePartner, trade)) /
            getGoldInflation(civInfo));
    }
    return evaluateBuyCost(offer, civInfo, tradePartner, trade);
}

int TradeEvaluation::evaluateBuyCost(const TradeOffer& offer,
                                     const civilization::Civilization& civInfo,
                                     const civilization::Civilization& tradePartner,
                                     const Trade& trade) const {
    const auto hooks = currentTradeEvalHooks();

    switch (offer.type) {
        case TradeOfferType::Embassy:
            return kotlinFloatToInt(30.0f * resolveCivSpeed(civInfo, hooks).goldCostModifier);

        case TradeOfferType::Gold:
            return offer.amount;

        // GPT loses value for each future turn: gold now is more valuable than gold in the future.
        // Empire-wide production grows at roughly 2% per turn (quick speed), giving an efficiency
        // of (0.98 + 0.98^2 + ... + 0.98^25) / 25 = 0.7772 (~4/5) compared to instant gold.
        case TradeOfferType::Gold_Per_Turn:
            return offer.amount * offer.duration * 4 / 5;

        case TradeOfferType::Treaty: {
            if (offer.name == kConstPeaceTreaty) {
                // Evaluated twice: once when evaluating our offer and once when evaluating theirs
                return evaluatePeaceCostForThem(civInfo, tradePartner);
            }
            if (offer.name == kConstDefensivePact) {
                return 0;
            }
            if (offer.name == kConstResearchAgreement) {
                return -offer.amount;
            }
            return 1000;
        }

        case TradeOfferType::Luxury_Resource: {
            if (resolveDiploHasFlag(civInfo, tradePartner, kFlagResourceTradesCutShort, hooks)) {
                return 0; // We don't trust you for resources
            }

            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const models::ruleset::tile::TileResource* resource =
                ruleset.tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                throw std::runtime_error("Unknown tile resource in Luxury_Resource offer: " +
                                         offer.name);
            }

            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            if (const auto lowestExplicitBuyCost = lowestExplicitUniqueIntCost(
                    *resource, models::ruleset::unique::UniqueType::AiWillBuyAt, civCtx)) {
                return *lowestExplicitBuyCost;
            }

            int weLoveTheKingCount = 0;
            if (hooks.getCityDemandedResource) {
                for (const city::City* city : resolveCivCities(civInfo, hooks)) {
                    if (city != nullptr && hooks.getCityDemandedResource(*city) == offer.name) {
                        ++weLoveTheKingCount;
                    }
                }
            }
            const int weLoveTheKingPotential = weLoveTheKingCount * 50;

            if (!resolveCivHasResource(civInfo, offer.name, hooks)) {
                // We can't trade on resources, so we are only interested in 1 copy for ourselves
                const int happiness = hooks.getCivHappiness ? hooks.getCivHappiness(civInfo) : 0;
                int happinessValue = 300; // Higher than sell cost since a trade is mutually beneficial
                if (happiness < 0) {
                    happinessValue = 450;
                } else if (happiness < 10) {
                    happinessValue = 350;
                }
                return weLoveTheKingPotential + happinessValue;
            }
            return 0;
        }

        case TradeOfferType::Strategic_Resource: {
            if (resolveDiploHasFlag(civInfo, tradePartner, kFlagResourceTradesCutShort, hooks)) {
                return 0; // We don't trust you for resources
            }

            const int amountWillingToBuy = 2 - resolveCivResourceAmount(civInfo, offer.name, hooks);
            if (amountWillingToBuy <= 0) {
                return 0; // We already have enough
            }
            const int amountToBuyInOffer = std::min(amountWillingToBuy, offer.amount);

            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const models::ruleset::tile::TileResource* resource =
                ruleset.tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                throw std::runtime_error("Unknown tile resource in Strategic_Resource offer: " +
                                         offer.name);
            }

            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            if (const auto lowestExplicitBuyCost = lowestExplicitUniqueIntCost(
                    *resource, models::ruleset::unique::UniqueType::AiWillBuyAt, civCtx)) {
                return *lowestExplicitBuyCost;
            }

            const auto cities = resolveCivCities(civInfo, hooks);
            bool canUseForBuildings = false;
            if (hooks.getCityBuildableBuildings) {
                for (const city::City* city : cities) {
                    if (city == nullptr) {
                        continue;
                    }
                    const auto cityState = resolveCityState(*city, hooks);
                    for (const models::ruleset::Building* building :
                         hooks.getCityBuildableBuildings(*city)) {
                        if (building != nullptr &&
                            building->getResourceRequirementsPerTurn(&cityState)
                                .containsKey(offer.name)) {
                            canUseForBuildings = true;
                            break;
                        }
                    }
                    if (canUseForBuildings) {
                        break;
                    }
                }
            }

            bool canUseForUnits = false;
            if (!canUseForBuildings && hooks.getCityConstructableUnits) {
                const auto civState = resolveCivState(civInfo, hooks);
                for (const city::City* city : cities) {
                    if (city == nullptr) {
                        continue;
                    }
                    for (const models::ruleset::unit::BaseUnit* unit :
                         hooks.getCityConstructableUnits(*city)) {
                        if (unit != nullptr &&
                            unit->getResourceRequirementsPerTurn(&civState)
                                .containsKey(offer.name)) {
                            canUseForUnits = true;
                            break;
                        }
                    }
                    if (canUseForUnits) {
                        break;
                    }
                }
            }

            if (!canUseForBuildings && !canUseForUnits) {
                return 0;
            }

            return 50 * amountToBuyInOffer;
        }

        case TradeOfferType::Stockpiled_Resource: {
            const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
            if (ruleset == nullptr) {
                return 0;
            }
            const models::ruleset::tile::TileResource* resource =
                ruleset->tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                return 0;
            }
            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            return lowestExplicitUniqueIntCost(
                       *resource, models::ruleset::unique::UniqueType::AiWillBuyAt, civCtx)
                .value_or(0);
        }

        case TradeOfferType::Technology: {
            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const auto* techPtr = ruleset.technologies.getPtr(offer.name);
            if (techPtr == nullptr || *techPtr == nullptr) {
                throw std::runtime_error("Unknown technology in Technology trade offer: " +
                                         offer.name);
            }
            return kotlinDoubleToInt(
                       std::sqrt(static_cast<double>((*techPtr)->cost)) *
                       static_cast<double>(resolveCivSpeed(civInfo, hooks).scienceCostModifier)) *
                   20;
        }

        case TradeOfferType::Introduction:
            return introductionValue(requireCivRuleset(civInfo, hooks));

        case TradeOfferType::WarDeclaration: {
            const civilization::Civilization* civToDeclareWarOn =
                resolveCivByName(civInfo, offer.name, hooks);
            if (civToDeclareWarOn == nullptr) {
                return 0;
            }

            const bool theirHasWarDecl = std::any_of(
                trade.theirOffers.begin(), trade.theirOffers.end(), [&](const TradeOffer& it) {
                    return it.type == TradeOfferType::WarDeclaration && it.name == offer.name;
                });
            const bool ourHasWarDecl = std::any_of(
                trade.ourOffers.begin(), trade.ourOffers.end(), [&](const TradeOffer& it) {
                    return it.type == TradeOfferType::WarDeclaration && it.name == offer.name;
                });

            if (theirHasWarDecl && ourHasWarDecl) {
                // Team war is handled in the selling method
                return 0;
            }
            if (resolveIsCivAtWarWith(civInfo, *civToDeclareWarOn, hooks)) {
                // We shouldn't require them to pay us to join our war (no negative values)
                const float planValue =
                    hooks.evaluateJoinOurWarPlan
                        ? hooks.evaluateJoinOurWarPlan(civInfo, *civToDeclareWarOn, tradePartner,
                                                       std::nullopt)
                        : 0.0f;
                return std::max(kotlinFloatToInt(20.0f * planValue), 0);
            }
            // Why should we pay you to go fight someone else?
            return 0;
        }

        case TradeOfferType::PeaceProposal: {
            const civilization::Civilization* thirdCiv =
                resolveCivByName(civInfo, offer.name, hooks);
            if (thirdCiv == nullptr) {
                return 0;
            }

            // We're buying peace if it's a city state that is our ally
            if (resolveIsCivCityState(*thirdCiv, hooks)) {
                const civilization::Civilization* allyCiv = resolveCivAllyCiv(*thirdCiv, hooks);
                if (allyCiv != nullptr && allyCiv == &civInfo) {
                    const float influence =
                        hooks.diploGetInfluence ? hooks.diploGetInfluence(*thirdCiv, civInfo)
                                                : 0.0f;
                    const float surplusInfluence = std::max(influence - 60.0f, 0.0f);
                    return kotlinFloatToInt(surplusInfluence * 15.0f);
                }
            }

            // If we don't like third civ why should we pay
            if (resolveDiploIsRelationshipLevelLT(
                    civInfo, *thirdCiv, relationshipFromOrdinal(kRelNeutral), hooks)) {
                return std::numeric_limits<int>::min(); // Maximum negative for deal to be rejected
            }
            return 0; // Accepts peace proposal with no value
        }

        case TradeOfferType::City: {
            const city::City* city = nullptr;
            for (const city::City* candidate : resolveCivCities(tradePartner, hooks)) {
                if (candidate != nullptr && resolveCityId(*candidate, hooks) == offer.name) {
                    city = candidate;
                    break;
                }
            }
            if (city == nullptr) {
                throw std::runtime_error("Got an offer for city id " + offer.name +
                                         " which does't seem to exist for this civ!");
            }

            const int surrounded = surroundedByOurCities(*city, civInfo);
            const int civHappiness = hooks.getCivHappiness ? hooks.getCivHappiness(civInfo) : 0;
            const float cityHappiness =
                hooks.getCityHappinessSum ? hooks.getCityHappinessSum(*city) : 0.0f;
            if (static_cast<float>(civHappiness) + cityHappiness < 0.0f) {
                return 0; // We can't really afford to go into negative happiness because of buying a city
            }

            const int sumOfPop = resolveCityPopulation(*city, hooks);
            const int sumOfBuildings =
                hooks.getCityBuiltBuildingsCount ? hooks.getCityBuiltBuildingsCount(*city) : 0;
            return (sumOfPop * 4 + sumOfBuildings + 4 + surrounded) * 100;
        }

        case TradeOfferType::Agreement: {
            if (offer.name == kConstOpenBorders) {
                return 100;
            }
            throw std::runtime_error("Invalid agreement type!");
        }
    }

    throw std::runtime_error("Unhandled TradeOfferType in evaluateBuyCost");
}

bool TradeEvaluation::isPeaceProposalEnabled(const civilization::Civilization& thirdCiv,
                                             const civilization::Civilization& civInfo) const {
    const auto hooks = currentTradeEvalHooks();

    // On standard speed 10 turns must pass before peace can be proposed
    if (resolveDiploGetFlag(civInfo, thirdCiv, kFlagDeclaredWar, hooks) > 0) {
        return false;
    }

    // Cannot predict whether another human player would agree to peace
    if (resolveIsCivHuman(thirdCiv, hooks)) {
        return false;
    }

    if (resolveIsCivCityState(thirdCiv, hooks)) {
        const civilization::Civilization* allyCiv = resolveCivAllyCiv(thirdCiv, hooks);
        if (allyCiv != nullptr && resolveIsCivAtWarWith(civInfo, *allyCiv, hooks)) {
            // City state is allied to civ with whom trade partner is at war with;
            // need to trade peace with that civ instead
            return false;
        }
    }

    Trade trade;
    const TradeOffer peaceOffer(std::string(kConstPeaceTreaty), TradeOfferType::Treaty, 1,
                                resolveCivSpeed(civInfo, hooks).peaceDealDuration);
    trade.ourOffers.add(peaceOffer);
    trade.theirOffers.add(peaceOffer);

    // If trade is acceptable to thirdCiv it's either losing the war (result > 0) or equal to
    // trade partner (result == 0), so opinion of thirdCiv doesn't matter because it would agree
    // to peace due to logic in evaluatePeaceCostForThem().
    // Otherwise we need to trade peace with thirdCiv instead of trade partner who is losing.
    return isTradeAcceptable(trade, thirdCiv, civInfo);
}

int TradeEvaluation::surroundedByOurCities(const city::City& city,
                                           const civilization::Civilization& civInfo) const {
    const auto borderingCivs = getNeighbouringCivs(city);
    if (borderingCivs.find(&civInfo) != borderingCivs.end()) {
        return 3; // If the city has a border with trading civ
    }
    return 0;
}

std::unordered_set<const civilization::Civilization*> TradeEvaluation::getNeighbouringCivs(
    const city::City& city) const {
    const auto hooks = currentTradeEvalHooks();
    const auto cityTiles = resolveCityTiles(city, hooks);

    std::unordered_set<const map::tile::Tile*> tilesList;
    tilesList.reserve(cityTiles.size());
    for (const map::tile::Tile* tile : cityTiles) {
        if (tile != nullptr) {
            tilesList.insert(tile);
        }
    }

    std::vector<const map::tile::Tile*> cityPositionList;
    for (const map::tile::Tile* tile : tilesList) {
        for (const map::tile::Tile* neighbor : tile->neighbors()) {
            if (neighbor != nullptr && tilesList.find(neighbor) == tilesList.end()) {
                cityPositionList.push_back(neighbor);
            }
        }
    }

    std::unordered_set<const civilization::Civilization*> borderingCivs;
    for (const map::tile::Tile* tile : cityPositionList) {
        if (const civilization::Civilization* owner = tile->getOwner()) {
            borderingCivs.insert(owner);
        }
    }
    return borderingCivs;
}

int TradeEvaluation::evaluateSellCostWithInflation(
    const TradeOffer& offer,
    const civilization::Civilization& civInfo,
    const civilization::Civilization& tradePartner,
    const Trade& trade) const {
    if (offer.type != TradeOfferType::Gold && offer.type != TradeOfferType::Gold_Per_Turn) {
        return kotlinDoubleToInt(
            static_cast<double>(evaluateSellCost(offer, civInfo, tradePartner, trade)) /
            getGoldInflation(civInfo));
    }
    return evaluateSellCost(offer, civInfo, tradePartner, trade);
}

int TradeEvaluation::evaluateSellCost(const TradeOffer& offer,
                                      const civilization::Civilization& civInfo,
                                      const civilization::Civilization& tradePartner,
                                      const Trade& trade) const {
    const auto hooks = currentTradeEvalHooks();

    switch (offer.type) {
        case TradeOfferType::Embassy: {
            int baseSellCost = 30; // 30 is Civ V default (on standard speed)
            if (resolveDiploIsRelationshipLevelLE(
                    civInfo, tradePartner, relationshipFromOrdinal(kRelEnemy), hooks)) {
                baseSellCost = 300; // Arbitrarily chosen
            } else if (resolveDiploIsRelationshipLevelLE(
                           civInfo, tradePartner, relationshipFromOrdinal(kRelCompetitor), hooks)) {
                baseSellCost = 60;
            }
            return kotlinFloatToInt(static_cast<float>(baseSellCost) *
                                    resolveCivSpeed(civInfo, hooks).goldCostModifier);
        }

        case TradeOfferType::Gold:
            return offer.amount;

        case TradeOfferType::Gold_Per_Turn:
            return offer.amount * offer.duration * 4 / 5;

        case TradeOfferType::Treaty: {
            if (offer.name == kConstPeaceTreaty) {
                // Evaluated twice: once when evaluating our offer and once when evaluating theirs
                return evaluatePeaceCostForThem(civInfo, tradePartner);
            }
            if (offer.name == kConstDefensivePact) {
                const bool wantsPact =
                    hooks.wantsToSignDefensivePact &&
                    hooks.wantsToSignDefensivePact(civInfo, tradePartner);
                return wantsPact ? 0 : 100000;
            }
            if (offer.name == kConstResearchAgreement) {
                return -offer.amount;
            }
            return 1000;
        }

        case TradeOfferType::Luxury_Resource: {
            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const models::ruleset::tile::TileResource* resource =
                ruleset.tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                throw std::runtime_error("Unknown tile resource in Luxury_Resource sell offer: " +
                                         offer.name);
            }

            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            if (const auto lowestExplicitSellCost = lowestExplicitUniqueIntCost(
                    *resource, models::ruleset::unique::UniqueType::AiWillSellAt, civCtx)) {
                return *lowestExplicitSellCost;
            }

            if (resolveCivResourceAmount(civInfo, offer.name, hooks) > 1) {
                return 250; // Fair price
            }
            if (resolveCivHasUnique(civInfo,
                                    models::ruleset::unique::UniqueType::RetainHappinessFromLuxury,
                                    hooks)) {
                // If we retain 100% happiness, value it as a duplicate luxury
                const auto retainUniques = resolveCivMatchingUniques(
                    civInfo, models::ruleset::unique::UniqueType::RetainHappinessFromLuxury, hooks);
                if (!retainUniques.empty() && retainUniques.front() != nullptr &&
                    !retainUniques.front()->params.empty()) {
                    const float retainedPercent = parseFloatParam(retainUniques.front()->params[0]);
                    return 600 - kotlinFloatToInt(retainedPercent * 3.5f);
                }
            }
            return 600; // Last luxury of this type
        }

        case TradeOfferType::Strategic_Resource: {
            if (resolveSpaceResourcesContains(civInfo, offer.name, hooks) &&
                (resolveCivHasUnique(
                     civInfo,
                     models::ruleset::unique::UniqueType::EnablesConstructionOfSpaceshipParts,
                     hooks) ||
                 resolveCivHasUnique(
                     tradePartner,
                     models::ruleset::unique::UniqueType::EnablesConstructionOfSpaceshipParts,
                     hooks))) {
                return std::numeric_limits<int>::max(); // We'd rather win the game, thanks
            }

            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const models::ruleset::tile::TileResource* resource =
                ruleset.tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                throw std::runtime_error(
                    "Unknown tile resource in Strategic_Resource sell offer: " + offer.name);
            }

            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            if (const auto lowestExplicitSellCost = lowestExplicitUniqueIntCost(
                    *resource, models::ruleset::unique::UniqueType::AiWillSellAt, civCtx)) {
                return *lowestExplicitSellCost;
            }

            const bool atWar = hooks.isCivAtWar && hooks.isCivAtWar(civInfo);
            if (!atWar) {
                return 50 * offer.amount;
            }

            const auto civState = resolveCivState(civInfo, hooks);
            bool canUseForUnits = false;
            for (const auto& [unitName, baseUnit] : ruleset.units) {
                (void)unitName;
                if (baseUnit.getResourceRequirementsPerTurn(&civState).containsKey(offer.name) &&
                    baseUnit.isBuildable(civInfo)) {
                    canUseForUnits = true;
                    break;
                }
            }
            if (!canUseForUnits) {
                return 50 * offer.amount;
            }

            const int amountLeft = resolveCivResourceAmount(civInfo, offer.name, hooks);

            // Each strategic resource starts costing 100 more once below the 5-resource baseline:
            // 5th -> 100, 4th -> 200, 3rd -> 300, 2nd -> 400, 1st -> 500.
            int totalCost = 0;
            for (int numberOfResource = amountLeft - offer.amount + 1;
                 numberOfResource <= amountLeft;
                 ++numberOfResource) {
                totalCost += (numberOfResource > 5) ? 100 : (6 - numberOfResource) * 100;
            }
            return totalCost;
        }

        case TradeOfferType::Stockpiled_Resource: {
            const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
            if (ruleset == nullptr) {
                return 0;
            }
            const models::ruleset::tile::TileResource* resource =
                ruleset->tileResources.getPtr(offer.name);
            if (resource == nullptr) {
                return 0;
            }
            const models::ruleset::unique::GameContext civCtx(
                const_cast<civilization::Civilization*>(&civInfo));
            return lowestExplicitUniqueIntCost(
                       *resource, models::ruleset::unique::UniqueType::AiWillSellAt, civCtx)
                .value_or(std::numeric_limits<int>::max());
        }

        case TradeOfferType::Technology: {
            const models::ruleset::Ruleset& ruleset = requireCivRuleset(civInfo, hooks);
            const auto* techPtr = ruleset.technologies.getPtr(offer.name);
            if (techPtr == nullptr || *techPtr == nullptr) {
                throw std::runtime_error("Unknown technology in Technology sell offer: " +
                                         offer.name);
            }
            return kotlinDoubleToInt(std::sqrt(static_cast<double>((*techPtr)->cost))) * 20;
        }

        case TradeOfferType::Introduction:
            return introductionValue(requireCivRuleset(civInfo, hooks));

        case TradeOfferType::WarDeclaration: {
            const civilization::Civilization* civToDeclareWarOn =
                resolveCivByName(civInfo, offer.name, hooks);
            if (civToDeclareWarOn == nullptr) {
                return std::numeric_limits<int>::max();
            }

            const bool theirHasWarDecl = std::any_of(
                trade.theirOffers.begin(), trade.theirOffers.end(), [&](const TradeOffer& it) {
                    return it.type == TradeOfferType::WarDeclaration && it.name == offer.name;
                });
            const bool ourHasWarDecl = std::any_of(
                trade.ourOffers.begin(), trade.ourOffers.end(), [&](const TradeOffer& it) {
                    return it.type == TradeOfferType::WarDeclaration && it.name == offer.name;
                });

            float motivation = 0.0f;
            if (theirHasWarDecl && ourHasWarDecl) {
                // Joint war
                motivation = hooks.evaluateTeamWarPlan
                                 ? hooks.evaluateTeamWarPlan(civInfo, *civToDeclareWarOn,
                                                             tradePartner, std::nullopt)
                                 : 0.0f;
            } else if (resolveIsCivAtWarWith(tradePartner, *civToDeclareWarOn, hooks)) {
                motivation = hooks.evaluateJoinWarPlan
                                 ? hooks.evaluateJoinWarPlan(civInfo, *civToDeclareWarOn,
                                                             tradePartner, std::nullopt)
                                 : 0.0f;
            } else {
                motivation = hooks.evaluateDeclareWarPlan
                                 ? hooks.evaluateDeclareWarPlan(civInfo, *civToDeclareWarOn,
                                                                std::nullopt)
                                 : 0.0f;
            }

            // No amount of gold will make us declare a war we're this against - never accept
            if (motivation < -10.0f) {
                return std::numeric_limits<int>::max();
            }

            // Missing motivation costs 1000 gold per point, so 1000 min (-1) to 10000 max (-10)
            if (motivation < 0.0f) {
                return std::min(kotlinFloatToInt(-motivation * 1000.0f), 10000);
            }

            // If we already want to declare this war then accept the extra gold
            return 1000;
        }

        case TradeOfferType::PeaceProposal: {
            // Evaluating peace cost for third civ to be paid by requesting civ (tradePartner) to us (civInfo)
            const civilization::Civilization* thirdCiv =
                resolveCivByName(civInfo, offer.name, hooks);
            if (thirdCiv == nullptr) {
                return 0;
            }
            return evaluatePeaceCostForThem(civInfo, *thirdCiv);
        }

        case TradeOfferType::City: {
            const city::City* city = nullptr;
            for (const city::City* candidate : resolveCivCities(civInfo, hooks)) {
                if (candidate != nullptr && resolveCityId(*candidate, hooks) == offer.name) {
                    city = candidate;
                    break;
                }
            }
            if (city == nullptr) {
                throw std::runtime_error("Got an offer to sell city id " + offer.name +
                                         " which does't seem to exist for this civ!");
            }

            const int distanceBonus = distanceCityTradeModifier(civInfo, *city);
            const int sumOfPop = resolveCityPopulation(*city, hooks);
            const int sumOfBuildings =
                hooks.getCityBuiltBuildingsCount ? hooks.getCityBuiltBuildingsCount(*city) : 0;
            return std::max((sumOfPop * 4 + sumOfBuildings * 1 + 4 + distanceBonus) * 100, 1000);
        }

        case TradeOfferType::Agreement: {
            if (offer.name == kConstOpenBorders) {
                const int rel = static_cast<int>(
                    resolveDiploRelationshipIgnoreAfraid(civInfo, tradePartner, hooks));
                switch (rel) {
                    case kRelUnforgivable:
                        return 10000;
                    case kRelEnemy:
                        return 2000;
                    case kRelCompetitor:
                        return 500;
                    case kRelNeutral:
                    case kRelAfraid:
                        return 200;
                    case kRelFavorable:
                    case kRelFriend:
                    case kRelAlly:
                        return 100;
                    default:
                        return 200;
                }
            }
            throw std::runtime_error("Invalid agreement type!");
        }
    }

    throw std::runtime_error("Unhandled TradeOfferType in evaluateSellCost");
}

double TradeEvaluation::getGoldInflation(const civilization::Civilization& civInfo) const {
    const auto hooks = currentTradeEvalHooks();
    constexpr double modifier = 1000.0;
    const double goldPerTurn = static_cast<double>(resolveCivGoldPerTurn(civInfo, hooks));
    // Function: 1000 / (max(GPT, 1)^1.2 + 1.66 * 1000) + 0.4
    // Goes from ~1 at GPT = 0 to .923 at GPT = 100, .577 at GPT = 1000, and .415 at GPT = 10000.
    // Never goes below 0.4 (roughly the efficiency ratio between purchasing and upgrading units).
    return modifier / (std::pow(std::max(goldPerTurn, 1.0), 1.2) + (1.66 * modifier)) + 0.4;
}

int TradeEvaluation::distanceCityTradeModifier(const civilization::Civilization& civInfo,
                                               const city::City& city) const {
    const auto hooks = currentTradeEvalHooks();
    const city::City* capital = hooks.getCivCapital ? hooks.getCivCapital(civInfo) : nullptr;
    if (capital == nullptr) {
        return 0;
    }
    const map::tile::Tile* capitalCenter = resolveCityCenterTile(*capital, hooks);
    const map::tile::Tile* cityCenter = resolveCityCenterTile(city, hooks);
    if (capitalCenter == nullptr || cityCenter == nullptr) {
        return 0;
    }

    const int distanceToCapital = capitalCenter->aerialDistanceTo(*cityCenter);
    if (distanceToCapital < 500) {
        return 0;
    }
    const int eraNumber = hooks.getCivEraNumber ? hooks.getCivEraNumber(civInfo) : 0;
    return (distanceToCapital - 500) * eraNumber;
}

int TradeEvaluation::evaluatePeaceCostForThem(const civilization::Civilization& ourCiv,
                                              const civilization::Civilization& otherCiv) const {
    const auto hooks = currentTradeEvalHooks();
    const int ourCombatStrength =
        hooks.getCivStatForRanking ? hooks.getCivStatForRanking(ourCiv, kRankingForce) : 0;
    const int theirCombatStrength =
        hooks.getCivStatForRanking ? hooks.getCivStatForRanking(otherCiv, kRankingForce) : 0;

    if (static_cast<float>(ourCombatStrength) * 1.5f >= static_cast<float>(theirCombatStrength) &&
        static_cast<float>(theirCombatStrength) * 1.5f >= static_cast<float>(ourCombatStrength)) {
        return 0; // We're roughly equal; there's no huge power imbalance
    }

    if (ourCombatStrength > theirCombatStrength) {
        const float attackMotivation =
            hooks.hasAtLeastMotivationToAttack
                ? hooks.hasAtLeastMotivationToAttack(ourCiv, otherCiv, 0.0f)
                : 0.0f;
        if (attackMotivation <= 0.0f) {
            return 0;
        }

        const int absoluteAdvantage = ourCombatStrength - theirCombatStrength;
        const float percentageAdvantage =
            (theirCombatStrength == 0)
                ? std::numeric_limits<float>::infinity()
                : static_cast<float>(absoluteAdvantage) / static_cast<float>(theirCombatStrength);
        // Do not cap here: we should not make peace easily if we are heavily advantaged.
        const int totalAdvantage =
            kotlinFloatToInt(static_cast<float>(absoluteAdvantage) * percentageAdvantage);
        if (totalAdvantage < 0) {
            // Safety guard if strength disparity produces a negative integer
            return 10000;
        }
        return kotlinDoubleToInt(static_cast<double>(totalAdvantage) /
                                 (getGoldInflation(otherCiv) * 2.0));
    } else {
        // Cap the maximum peace concession so a large power imbalance doesn't give away everything.
        const int absoluteAdvantage = theirCombatStrength - ourCombatStrength;
        const float percentageAdvantage =
            (ourCombatStrength == 0)
                ? std::numeric_limits<float>::infinity()
                : static_cast<float>(absoluteAdvantage) / static_cast<float>(ourCombatStrength);
        const double peaceCost =
            (static_cast<double>(absoluteAdvantage) * static_cast<double>(percentageAdvantage)) /
            (getGoldInflation(ourCiv) * 2.0);
        const int maxGoldTradeOffer = [&]() {
            if (const models::ruleset::Ruleset* ruleset = resolveCivRuleset(ourCiv, hooks)) {
                return ruleset->modOptions.constants.maxGoldTradeOffer;
            }
            return models::ModConstants::defaults.maxGoldTradeOffer;
        }();
        return -std::min(kotlinDoubleToInt(peaceCost), maxGoldTradeOffer);
    }
}

int TradeEvaluation::introductionValue(const models::ruleset::Ruleset& ruleSet) const {
    const auto uniques = ruleSet.modOptions.getMatchingUniques(
        models::ruleset::unique::UniqueType::TradeCivIntroductions);
    if (uniques.empty() || uniques.front() == nullptr || uniques.front()->params.empty()) {
        return 0;
    }
    return parseIntParam(uniques.front()->params[0]);
}

void TradeEvaluation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradeEvalHooksMutex());
    tradeEvalHooksSlot() = std::move(hooks);
}

TradeEvaluation::RuntimeHooks TradeEvaluation::getRuntimeHooks() {
    return currentTradeEvalHooks();
}

void TradeEvaluation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradeEvalHooksMutex());
    tradeEvalHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::trade
