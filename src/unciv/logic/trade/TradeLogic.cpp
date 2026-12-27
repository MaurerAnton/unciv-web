#include "unciv/logic/trade/TradeLogic.hpp"

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::trade {

namespace {

// Canonical string constants mirroring com.unciv.Constants.
constexpr std::string_view kConstAcceptEmbassy = "Accept Embassy";
constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";
constexpr std::string_view kConstOpenBorders = "Open Borders";
constexpr std::string_view kConstResearchAgreement = "Research Agreement";
constexpr std::string_view kConstDefensivePact = "Defensive Pact";
constexpr std::string_view kConstTradable = "Tradable";
constexpr std::string_view kConstFlatGold = "Gold";
constexpr std::string_view kConstGoldPerTurn = "Gold per turn";

// Canonical enum names mirroring DiplomacyFlags, DiplomaticModifiers, SpyFleeReason, AlertType.
constexpr std::string_view kFlagResearchAgreement = "ResearchAgreement";
constexpr std::string_view kModEstablishedEmbassy = "EstablishedEmbassy";
constexpr std::string_view kModReceivedEmbassy = "ReceivedEmbassy";
constexpr std::string_view kModSharedEmbassies = "SharedEmbassies";
constexpr std::string_view kSpyFleeCityBought = "CityBought";
constexpr std::string_view kAlertCityTraded = "CityTraded";

std::mutex& tradeLogicHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TradeLogic::RuntimeHooks& tradeLogicHooksSlot() {
    static TradeLogic::RuntimeHooks hooks;
    return hooks;
}

TradeLogic::RuntimeHooks currentTradeLogicHooks() {
    std::lock_guard<std::mutex> lock(tradeLogicHooksMutex());
    return tradeLogicHooksSlot();
}

const models::ruleset::Speed& defaultSpeed() {
    static const models::ruleset::Speed kDefaultSpeed;
    return kDefaultSpeed;
}

GameInfo* resolveCivGameInfo(const civilization::Civilization& civ,
                             const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivGameInfo) {
        return evalHooks.getCivGameInfo(civ);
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
                                              const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivSpeed) {
        if (const auto* speed = hooks.getCivSpeed(civ)) {
            return *speed;
        }
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivSpeed) {
        if (const auto* speed = evalHooks.getCivSpeed(civ)) {
            return *speed;
        }
    }
    return defaultSpeed();
}

const models::ruleset::Ruleset* resolveCivRuleset(const civilization::Civilization& civ,
                                                  const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivRuleset) {
        return hooks.getCivRuleset(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivRuleset) {
        return evalHooks.getCivRuleset(civ);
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

civilization::Civilization* resolveCivByName(const civilization::Civilization& contextCiv,
                                             const std::string& civName,
                                             const TradeLogic::RuntimeHooks& hooks) {
    GameInfo* gameInfo = resolveCivGameInfo(contextCiv, hooks);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks();
        evalHooks.getGameInfoCivilization) {
        return evalHooks.getGameInfoCivilization(*gameInfo, civName);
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

std::string resolveCivId(const civilization::Civilization& civ,
                         const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCivId) {
        return ctxHooks.getCivId(&civ).value_or("");
    }
    return {};
}

bool resolveIsCivCityState(const civilization::Civilization& civ,
                           const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.isCivCityState) {
        return evalHooks.isCivCityState(civ);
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

bool resolveIsCivMajor(const civilization::Civilization& civ,
                       const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    return !resolveIsCivCityState(civ, hooks);
}

bool resolveIsCivDefeated(const civilization::Civilization& civ,
                          const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivHuman(const civilization::Civilization& civ,
                       const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.isCivHuman) {
        return evalHooks.isCivHuman(civ);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.isCivHuman) {
        return bldHooks.isCivHuman(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ) == models::metadata::PlayerType::Human;
    }
    return false;
}

bool resolveIsCivOneCityChallenger(const civilization::Civilization& civ,
                                   const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivOneCityChallenger) {
        return hooks.isCivOneCityChallenger(civ);
    }
    if (const auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        baseUnitHooks.isCivOneCityChallenger) {
        return baseUnitHooks.isCivOneCityChallenger(civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const civilization::Civilization& civ,
                           const civilization::Civilization& other,
                           const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.isCivAtWarWith) {
        return evalHooks.isCivAtWarWith(civ, other);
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

bool resolveCivHasUnique(const civilization::Civilization& civ,
                         models::ruleset::unique::UniqueType uniqueType,
                         const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.civHasUnique) {
        return evalHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto bldHooks = models::ruleset::Building::getRuntimeHooks(); bldHooks.civHasUnique) {
        return bldHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

int resolveCivGold(const civilization::Civilization& civ,
                   const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivGold) {
        return evalHooks.getCivGold(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivGold) {
        return unitHooks.getCivGold(civ);
    }
    return 0;
}

float resolveCivGoldPerTurn(const civilization::Civilization& civ,
                            const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivGoldPerTurn) {
        return hooks.getCivGoldPerTurn(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivGoldPerTurn) {
        return evalHooks.getCivGoldPerTurn(civ);
    }
    return 0.0f;
}

bool resolveCivKnowsCiv(const civilization::Civilization& civ,
                        const civilization::Civilization& other,
                        const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, other);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, other);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const civilization::Civilization& civ,
                                          const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivCities) {
        return evalHooks.getCivCities(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    return {};
}

city::City* resolveCivCapital(const civilization::Civilization& civ,
                              const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCivCapital) {
        return evalHooks.getCivCapital(civ);
    }
    return nullptr;
}

std::string resolveCityId(const city::City& city, const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.getCityId) {
        return hooks.getCityId(city);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.getCityId) {
        return evalHooks.getCityId(city);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCityId) {
        return ctxHooks.getCityId(&city).value_or("");
    }
    return {};
}

map::tile::Tile* resolveCityCenterTile(const city::City& city,
                                       const TradeLogic::RuntimeHooks& hooks) {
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
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

bool resolveCanCivPassThroughTiles(const civilization::Civilization& passingCiv,
                                   const civilization::Civilization& tileOwner,
                                   const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.canCivPassThroughTiles) {
        return hooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        tileHooks.canCivPassThroughTiles) {
        return tileHooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.canCivPassThroughTiles) {
        return unitHooks.canCivPassThroughTiles(passingCiv, tileOwner);
    }
    return false;
}

bool resolveDiploHasModifier(const civilization::Civilization& civ,
                             const civilization::Civilization& otherCiv,
                             std::string_view modifierName,
                             const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.diploHasModifier) {
        return hooks.diploHasModifier(civ, otherCiv, modifierName);
    }
    if (const auto evalHooks = TradeEvaluation::getRuntimeHooks(); evalHooks.diploHasModifier) {
        return evalHooks.diploHasModifier(civ, otherCiv, modifierName);
    }
    return false;
}

void addCivGold(civilization::Civilization& civ, int amount,
                const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.addCivGold) {
        unitHooks.addCivGold(civ, amount);
    }
}

void gainCivStockpiledResource(civilization::Civilization& civ,
                               const models::ruleset::tile::TileResource& resource,
                               int amount,
                               const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.civGainStockpiledResource) {
        hooks.civGainStockpiledResource(civ, resource, amount);
        return;
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        tileHooks.civGainStockpiledResource) {
        tileHooks.civGainStockpiledResource(civ, resource, amount);
    }
}

void refreshCivResources(civilization::Civilization& civ,
                         const TradeLogic::RuntimeHooks& hooks) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.updateCivResources) {
        tileHooks.updateCivResources(civ);
    }
}

} // namespace

const std::string& tradeWarTypeName(TradeWarType warType) {
    static const std::string kDirect = "DirectWar";
    static const std::string kJoin = "JoinWar";
    static const std::string kTeam = "TeamWar";
    switch (warType) {
        case TradeWarType::DirectWar:
            return kDirect;
        case TradeWarType::JoinWar:
            return kJoin;
        case TradeWarType::TeamWar:
            return kTeam;
    }
    throw std::invalid_argument("Invalid TradeWarType enum value");
}

TradeLogic::TradeLogic(civilization::Civilization& ourCiv, civilization::Civilization& otherCiv)
    : ourCivilization(ourCiv), otherCivilization(otherCiv) {
    const auto hooks = currentTradeLogicHooks();
    const models::ruleset::Speed& speed = resolveCivSpeed(ourCivilization, hooks);

    // Embassy trade availability depends solely on our ability to trade it
    const TradeOffer embassyOffer(std::string(kConstAcceptEmbassy), TradeOfferType::Embassy, speed);
    if (hooks.canEstablishEmbassyWith &&
        hooks.canEstablishEmbassyWith(ourCivilization, otherCivilization)) {
        theirAvailableOffers.add(embassyOffer);
    }

    if (hooks.canOfferEmbassyTo && hooks.canOfferEmbassyTo(ourCivilization, otherCivilization)) {
        ourAvailableOffers.add(embassyOffer);
    }

    // Other trade items are added as usual for both sides
    ourAvailableOffers += getAvailableOffers(ourCivilization, otherCivilization);
    theirAvailableOffers += getAvailableOffers(otherCivilization, ourCivilization);
}

TradeLogic::TradeLogic(const TradeLogic& other)
    : ourCivilization(other.ourCivilization),
      otherCivilization(other.otherCivilization),
      ourAvailableOffers(other.ourAvailableOffers),
      theirAvailableOffers(other.theirAvailableOffers),
      currentTrade(other.currentTrade) {}

TradeLogic::TradeLogic(TradeLogic&& other) noexcept
    : ourCivilization(other.ourCivilization),
      otherCivilization(other.otherCivilization),
      ourAvailableOffers(std::move(other.ourAvailableOffers)),
      theirAvailableOffers(std::move(other.theirAvailableOffers)),
      currentTrade(std::move(other.currentTrade)) {}

TradeOffersList TradeLogic::getAvailableOffers(const civilization::Civilization& civInfo,
                                               const civilization::Civilization& otherCiv) const {
    const auto hooks = currentTradeLogicHooks();
    TradeOffersList offers;
    if (resolveIsCivCityState(civInfo, hooks) || resolveIsCivCityState(otherCiv, hooks)) {
        return offers;
    }

    const models::ruleset::Speed& speed = resolveCivSpeed(civInfo, hooks);

    if (resolveIsCivAtWarWith(civInfo, otherCiv, hooks)) {
        offers.add(TradeOffer(std::string(kConstPeaceTreaty), TradeOfferType::Treaty, speed));
    }

    if (hooks.meetsEmbassyRequirementFor &&
        hooks.meetsEmbassyRequirementFor(civInfo, otherCiv) &&
        !(hooks.diploHasOpenBorders && hooks.diploHasOpenBorders(otherCiv, civInfo)) &&
        resolveCivHasUnique(civInfo, models::ruleset::unique::UniqueType::EnablesOpenBorders,
                            hooks) &&
        resolveCivHasUnique(otherCiv, models::ruleset::unique::UniqueType::EnablesOpenBorders,
                            hooks)) {
        offers.add(TradeOffer(std::string(kConstOpenBorders), TradeOfferType::Agreement, speed));
    }

    if (hooks.canSignResearchAgreementNoCostWith &&
        hooks.canSignResearchAgreementNoCostWith(civInfo, otherCiv)) {
        const int cost = hooks.getResearchAgreementCost
                             ? hooks.getResearchAgreementCost(civInfo, otherCiv)
                             : 0;
        offers.add(TradeOffer(std::string(kConstResearchAgreement), TradeOfferType::Treaty, cost,
                              speed));
    }

    if (hooks.canSignDefensivePactWith && hooks.canSignDefensivePactWith(civInfo, otherCiv)) {
        offers.add(TradeOffer(std::string(kConstDefensivePact), TradeOfferType::Treaty, speed));
    }

    if (hooks.getCivPerTurnResourcesWithOriginsForTrade) {
        const auto perTurnResources = hooks.getCivPerTurnResourcesWithOriginsForTrade(civInfo);
        for (const auto& entry : perTurnResources) {
            if (entry.resource.resourceType == models::ruleset::tile::ResourceType::Bonus) {
                continue;
            }
            if (entry.origin != kConstTradable) {
                continue;
            }
            const TradeOfferType resourceTradeOfferType =
                (entry.resource.resourceType == models::ruleset::tile::ResourceType::Luxury)
                    ? TradeOfferType::Luxury_Resource
                    : TradeOfferType::Strategic_Resource;
            offers.add(TradeOffer(entry.resource.name, resourceTradeOfferType, entry.amount,
                                  speed));
        }
    }

    if (hooks.getCivStockpiledResourcesForTrade) {
        const auto stockpiledResources = hooks.getCivStockpiledResourcesForTrade(civInfo);
        for (const auto& entry : stockpiledResources) {
            offers.add(TradeOffer(entry.resource.name, TradeOfferType::Stockpiled_Resource,
                                  entry.amount, speed));
        }
    }

    offers.add(TradeOffer(std::string(kConstFlatGold), TradeOfferType::Gold,
                          resolveCivGold(civInfo, hooks), speed));
    offers.add(TradeOffer(std::string(kConstGoldPerTurn), TradeOfferType::Gold_Per_Turn,
                          static_cast<int>(resolveCivGoldPerTurn(civInfo, hooks)), speed));

    if (!resolveIsCivOneCityChallenger(civInfo, hooks) &&
        !resolveIsCivOneCityChallenger(otherCiv, hooks)) {
        for (const city::City* city : resolveCivCities(civInfo, hooks)) {
            if (city == nullptr) {
                continue;
            }
            if (hooks.isCityCapital && hooks.isCityCapital(*city)) {
                continue;
            }
            offers.add(TradeOffer(resolveCityId(*city, hooks), TradeOfferType::City, speed));
        }
    }

    std::vector<civilization::Civilization*> otherCivsWeKnow;
    if (hooks.getCivKnownCivs) {
        for (civilization::Civilization* known : hooks.getCivKnownCivs(civInfo)) {
            if (known != nullptr && known != &otherCiv && resolveIsCivMajor(*known, hooks) &&
                !resolveIsCivDefeated(*known, hooks)) {
                otherCivsWeKnow.push_back(known);
            }
        }
    }

    const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
    if (ruleset != nullptr &&
        ruleset->modOptions.hasUnique(models::ruleset::unique::UniqueType::TradeCivIntroductions)) {
        for (const civilization::Civilization* thirdCiv : otherCivsWeKnow) {
            if (!resolveCivKnowsCiv(otherCiv, *thirdCiv, hooks) &&
                !resolveIsCivDefeated(*thirdCiv, hooks)) {
                offers.add(TradeOffer(resolveCivId(*thirdCiv, hooks), TradeOfferType::Introduction,
                                      speed));
            }
        }
    }

    if (ruleset == nullptr ||
        !ruleset->modOptions.hasUnique(
            models::ruleset::unique::UniqueType::DiplomaticRelationshipsCannotChange)) {
        for (const civilization::Civilization* thirdCiv : otherCivsWeKnow) {
            if (!resolveCivKnowsCiv(otherCiv, *thirdCiv, hooks)) {
                continue;
            }
            if (hooks.diploCanDeclareWar && hooks.diploCanDeclareWar(civInfo, *thirdCiv)) {
                offers.add(TradeOffer(resolveCivId(*thirdCiv, hooks),
                                      TradeOfferType::WarDeclaration, speed));
            }
        }
    }

    if (hooks.getCivKnownCivs) {
        const TradeEvaluation evaluator;
        for (const civilization::Civilization* thirdCiv : hooks.getCivKnownCivs(otherCiv)) {
            if (thirdCiv == nullptr) {
                continue;
            }
            if (!resolveIsCivAtWarWith(*thirdCiv, civInfo, hooks) ||
                resolveIsCivDefeated(*thirdCiv, hooks)) {
                continue;
            }
            const models::ruleset::Ruleset* thirdRuleset = resolveCivRuleset(*thirdCiv, hooks);
            if (thirdRuleset != nullptr &&
                thirdRuleset->modOptions.hasUnique(
                    models::ruleset::unique::UniqueType::DiplomaticRelationshipsCannotChange)) {
                continue;
            }

            // Setting amount to 0 makes TradeOffer.isTradable() return false and disables the button in trade window
            const int amount = evaluator.isPeaceProposalEnabled(*thirdCiv, civInfo) ? 1 : 0;
            offers.add(TradeOffer(resolveCivId(*thirdCiv, hooks), TradeOfferType::PeaceProposal,
                                  amount, speed));
        }
    }

    return offers;
}

void TradeLogic::acceptTrade(bool applyGifts) {
    const auto hooks = currentTradeLogicHooks();

    if (hooks.addDiplomacyTrade) {
        hooks.addDiplomacyTrade(ourCivilization, otherCivilization, currentTrade);
    }
    if (hooks.updateDiplomacyHasOpenBorders) {
        hooks.updateDiplomacyHasOpenBorders(ourCivilization, otherCivilization);
    }

    if (hooks.addDiplomacyTrade) {
        hooks.addDiplomacyTrade(otherCivilization, ourCivilization, currentTrade.reverse());
    }
    if (hooks.updateDiplomacyHasOpenBorders) {
        hooks.updateDiplomacyHasOpenBorders(otherCivilization, ourCivilization);
    }

    // Instant transfers
    auto transferTrade = [&](civilization::Civilization& from,
                             civilization::Civilization& to,
                             const TradeOffer& offer) {
        switch (offer.type) {
            case TradeOfferType::Embassy: {
                if (const city::City* capital = resolveCivCapital(from, hooks)) {
                    if (map::tile::Tile* centerTile = resolveCityCenterTile(*capital, hooks)) {
                        centerTile->forEachTileInDistance(2, [&](map::tile::Tile& tile) {
                            tile.setExplored(to, true);
                        });
                    }
                }
                break;
            }
            case TradeOfferType::Gold: {
                addCivGold(to, offer.amount, hooks);
                addCivGold(from, -offer.amount, hooks);
                break;
            }
            case TradeOfferType::Stockpiled_Resource: {
                const models::ruleset::Ruleset* fromRuleset = resolveCivRuleset(from, hooks);
                if (fromRuleset == nullptr) {
                    return;
                }
                const models::ruleset::tile::TileResource* resource =
                    fromRuleset->tileResources.getPtr(offer.name);
                if (resource == nullptr) {
                    return;
                }
                gainCivStockpiledResource(to, *resource, offer.amount, hooks);
                gainCivStockpiledResource(from, *resource, -offer.amount, hooks);
                break;
            }
            case TradeOfferType::Technology: {
                if (hooks.civAddTechnology) {
                    hooks.civAddTechnology(to, offer.name);
                }
                break;
            }
            case TradeOfferType::City: {
                city::City* city = nullptr;
                for (city::City* candidate : resolveCivCities(from, hooks)) {
                    if (candidate != nullptr && resolveCityId(*candidate, hooks) == offer.name) {
                        city = candidate;
                        break;
                    }
                }
                if (city == nullptr) {
                    throw std::runtime_error(
                        "No city matching id '" + offer.name + "' found during city trade transfer");
                }

                if (hooks.removeCityPresentSpies) {
                    hooks.removeCityPresentSpies(*city, kSpyFleeCityBought);
                }
                if (hooks.moveCityToCiv) {
                    hooks.moveCityToCiv(*city, to);
                }
                if (map::tile::Tile* centerTile = resolveCityCenterTile(*city, hooks)) {
                    const std::vector<map::mapunit::MapUnit*> centerUnits = centerTile->getUnits();
                    for (map::mapunit::MapUnit* unit : centerUnits) {
                        if (unit != nullptr) {
                            unit->movement.teleportToClosestMoveableTile();
                        }
                    }
                }
                if (hooks.getCityTiles) {
                    for (map::tile::Tile* tile : hooks.getCityTiles(*city)) {
                        if (tile == nullptr) {
                            continue;
                        }
                        const std::vector<map::mapunit::MapUnit*> tileUnits = tile->getUnits();
                        for (map::mapunit::MapUnit* unit : tileUnits) {
                            if (unit == nullptr || unit->civ == nullptr) {
                                continue;
                            }
                            if (!resolveCanCivPassThroughTiles(*unit->civ, to, hooks) &&
                                !unit->cache.canEnterForeignTerrain) {
                                unit->movement.teleportToClosestMoveableTile();
                            }
                        }
                    }
                }
                if (hooks.updateCivOurTiles) {
                    hooks.updateCivOurTiles(to);
                    hooks.updateCivOurTiles(from);
                }

                // Suggest an option to liberate the city
                if (resolveIsCivHuman(to, hooks)) {
                    const civilization::Civilization* foundingCiv =
                        hooks.getCityFoundingCiv ? hooks.getCityFoundingCiv(*city) : nullptr;
                    if (foundingCiv != nullptr &&
                        foundingCiv != &from && // Can't liberate if the city actually belongs to those guys
                        foundingCiv != &to) {   // Can't liberate if it's our city
                        if (hooks.addCivPopupAlert) {
                            hooks.addCivPopupAlert(to, kAlertCityTraded,
                                                   resolveCityId(*city, hooks));
                        }
                    }
                }
                break;
            }
            case TradeOfferType::Treaty: {
                // Note: Treaties are not transferred from both sides due to notifications and double signing
                if (offer.name == kConstPeaceTreaty) {
                    if (hooks.diploMakePeace) {
                        hooks.diploMakePeace(to, from);
                    }
                }
                if (offer.name == kConstResearchAgreement) {
                    addCivGold(to, -offer.amount, hooks);
                    addCivGold(from, -offer.amount, hooks);
                    if (hooks.diploSetFlag) {
                        hooks.diploSetFlag(to, from, kFlagResearchAgreement, offer.duration);
                        hooks.diploSetFlag(from, to, kFlagResearchAgreement, offer.duration);
                    }
                }
                if (offer.name == kConstDefensivePact) {
                    if (hooks.diploSignDefensivePact) {
                        hooks.diploSignDefensivePact(to, from, offer.duration);
                    }
                }
                break;
            }
            case TradeOfferType::Introduction: {
                if (civilization::Civilization* introducedCiv =
                        resolveCivByName(to, offer.name, hooks)) {
                    if (hooks.makeCivilizationsMeet) {
                        hooks.makeCivilizationsMeet(to, *introducedCiv);
                    }
                }
                break;
            }
            case TradeOfferType::WarDeclaration: {
                const std::string& nameOfCivToDeclareWarOn = offer.name;

                const bool theirHasWarDecl = std::any_of(
                    currentTrade.theirOffers.begin(), currentTrade.theirOffers.end(),
                    [&](const TradeOffer& it) {
                        return it.type == TradeOfferType::WarDeclaration &&
                               it.name == nameOfCivToDeclareWarOn;
                    });
                const bool ourHasWarDecl = std::any_of(
                    currentTrade.ourOffers.begin(), currentTrade.ourOffers.end(),
                    [&](const TradeOffer& it) {
                        return it.type == TradeOfferType::WarDeclaration &&
                               it.name == nameOfCivToDeclareWarOn;
                    });

                const bool theirJoinWar = std::any_of(
                    currentTrade.theirOffers.begin(), currentTrade.theirOffers.end(),
                    [&](const TradeOffer& it) {
                        if (it.type != TradeOfferType::WarDeclaration ||
                            it.name != nameOfCivToDeclareWarOn) {
                            return false;
                        }
                        const civilization::Civilization* target =
                            resolveCivByName(to, it.name, hooks);
                        return target != nullptr &&
                               resolveIsCivAtWarWith(ourCivilization, *target, hooks);
                    });
                const bool ourJoinWar = std::any_of(
                    currentTrade.ourOffers.begin(), currentTrade.ourOffers.end(),
                    [&](const TradeOffer& it) {
                        if (it.type != TradeOfferType::WarDeclaration ||
                            it.name != nameOfCivToDeclareWarOn) {
                            return false;
                        }
                        const civilization::Civilization* target =
                            resolveCivByName(to, it.name, hooks);
                        return target != nullptr &&
                               resolveIsCivAtWarWith(otherCivilization, *target, hooks);
                    });

                TradeWarType warType = TradeWarType::DirectWar;
                if (theirHasWarDecl && ourHasWarDecl) {
                    warType = TradeWarType::TeamWar;
                } else if (theirJoinWar || ourJoinWar) {
                    warType = TradeWarType::JoinWar;
                }

                switch (warType) {
                    case TradeWarType::TeamWar:
                    case TradeWarType::JoinWar: {
                        if (hooks.diploDeclareWar) {
                            hooks.diploDeclareWar(from, nameOfCivToDeclareWarOn, warType, &to);
                        }
                        break;
                    }
                    case TradeWarType::DirectWar: {
                        // from will always be the declaring Civ
                        if (hooks.diploDeclareWar) {
                            hooks.diploDeclareWar(from, nameOfCivToDeclareWarOn, warType, nullptr);
                        }
                        break;
                    }
                    default:
                        throw std::logic_error(
                            "Unhandled WarType found within TradeOfferType.WarDeclaration");
                }
                break;
            }
            case TradeOfferType::PeaceProposal: {
                // Convert PeaceProposal to peaceTreaty and apply to warring civs
                Trade peaceTrade;
                const models::ruleset::Speed& fromSpeed = resolveCivSpeed(from, hooks);
                const TradeOffer peaceOffer(std::string(kConstPeaceTreaty), TradeOfferType::Treaty,
                                            fromSpeed);
                peaceTrade.ourOffers.add(peaceOffer);
                peaceTrade.theirOffers.add(peaceOffer);

                civilization::Civilization* thirdCiv = resolveCivByName(from, offer.name, hooks);
                if (thirdCiv != nullptr) {
                    if (hooks.addDiplomacyTrade) {
                        hooks.addDiplomacyTrade(from, *thirdCiv, peaceTrade);
                    }
                    if (hooks.updateDiplomacyHasOpenBorders) {
                        hooks.updateDiplomacyHasOpenBorders(from, *thirdCiv);
                    }

                    if (hooks.addDiplomacyTrade) {
                        hooks.addDiplomacyTrade(*thirdCiv, from, peaceTrade.reverse());
                    }
                    if (hooks.updateDiplomacyHasOpenBorders) {
                        hooks.updateDiplomacyHasOpenBorders(*thirdCiv, from);
                    }

                    if (hooks.diploMakePeace) {
                        hooks.diploMakePeace(from, *thirdCiv);
                    }
                }
                break;
            }
            default:
                break;
        }
    };

    // We shouldn't evaluate trades if we are doing a peace treaty.
    // Their value can be so big it throws the gift system out of whack.
    // Also, offers for peace/war with a third nation are not a "gift".
    const bool hasNonGiftOffer = std::any_of(
        currentTrade.ourOffers.begin(), currentTrade.ourOffers.end(),
        [](const TradeOffer& offer) {
            return offer.name == kConstPeaceTreaty ||
                   offer.type == TradeOfferType::WarDeclaration ||
                   offer.type == TradeOfferType::PeaceProposal;
        });
    const bool shouldChangeRelationshipDueToGiftedValue = applyGifts && !hasNonGiftOffer;

    if (shouldChangeRelationshipDueToGiftedValue) {
        // Must evaluate before moving, or else cities have already moved and we get an exception
        const TradeEvaluation evaluator;
        const int ourGoldValueOfTrade = evaluator.getTradeAcceptability(
            currentTrade, ourCivilization, otherCivilization, /*includeDiplomaticGifts=*/false);
        const int theirGoldValueOfTrade = evaluator.getTradeAcceptability(
            currentTrade.reverse(), otherCivilization, ourCivilization,
            /*includeDiplomaticGifts=*/false);

        if (ourGoldValueOfTrade > theirGoldValueOfTrade) {
            const bool isPureGift = currentTrade.ourOffers.isEmpty();
            if (hooks.diploGiftGold) {
                hooks.diploGiftGold(ourCivilization, otherCivilization,
                                    ourGoldValueOfTrade - std::max(theirGoldValueOfTrade, 0),
                                    isPureGift);
            }
        } else if (theirGoldValueOfTrade > ourGoldValueOfTrade) {
            const bool isPureGift = currentTrade.theirOffers.isEmpty();
            if (hooks.diploGiftGold) {
                hooks.diploGiftGold(otherCivilization, ourCivilization,
                                    theirGoldValueOfTrade - std::max(ourGoldValueOfTrade, 0),
                                    isPureGift);
            }
        }
    }

    // Transfer of cities needs to happen before peace treaty, to avoid our units teleporting out of areas that soon will be ours
    for (const TradeOffer& offer : currentTrade.theirOffers) {
        if (offer.type != TradeOfferType::Treaty) {
            transferTrade(otherCivilization, ourCivilization, offer);
        }
    }
    for (const TradeOffer& offer : currentTrade.ourOffers) {
        if (offer.type != TradeOfferType::Treaty) {
            transferTrade(ourCivilization, otherCivilization, offer);
        }
    }

    // Transfer of treaties should only be done from one side to avoid double signing and notifying
    for (const TradeOffer& offer : currentTrade.theirOffers) {
        if (offer.type == TradeOfferType::Treaty) {
            transferTrade(otherCivilization, ourCivilization, offer);
        }
    }

    auto applyEmbassyOffer = [&](civilization::Civilization& civ,
                                 civilization::Civilization& otherCiv) {
        if (resolveDiploHasModifier(civ, otherCiv, kModEstablishedEmbassy, hooks)) {
            if (hooks.diploReplaceModifier) {
                hooks.diploReplaceModifier(civ, otherCiv, kModEstablishedEmbassy,
                                           kModSharedEmbassies, 3.0f);
                hooks.diploReplaceModifier(otherCiv, civ, kModReceivedEmbassy,
                                           kModSharedEmbassies, 3.0f);
            }
        } else {
            if (hooks.diploAddModifier) {
                hooks.diploAddModifier(civ, otherCiv, kModReceivedEmbassy, 1.0f);
                hooks.diploAddModifier(otherCiv, civ, kModEstablishedEmbassy, 2.0f);
            }
        }
    };

    // Diplomatic modifiers for embassy depend on whether a civ gives its embassy, accepts it, or both
    const bool ourHasEmbassy = std::any_of(
        currentTrade.ourOffers.begin(), currentTrade.ourOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::Embassy; });
    if (ourHasEmbassy) {
        applyEmbassyOffer(ourCivilization, otherCivilization);
    }

    const bool theirHasEmbassy = std::any_of(
        currentTrade.theirOffers.begin(), currentTrade.theirOffers.end(),
        [](const TradeOffer& offer) { return offer.type == TradeOfferType::Embassy; });
    if (theirHasEmbassy) {
        applyEmbassyOffer(otherCivilization, ourCivilization);
    }

    refreshCivResources(ourCivilization, hooks);
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(ourCivilization);
    }

    refreshCivResources(otherCivilization, hooks);
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(otherCivilization);
    }
}

void TradeLogic::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tradeLogicHooksMutex());
    tradeLogicHooksSlot() = std::move(hooks);
}

TradeLogic::RuntimeHooks TradeLogic::getRuntimeHooks() {
    return currentTradeLogicHooks();
}

void TradeLogic::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tradeLogicHooksMutex());
    tradeLogicHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::trade
