#include "unciv/logic/civilization/diplomacy/DiplomacyTurnManager.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::logic::civilization::diplomacy {

namespace {

constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";

constexpr float toPercent(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

float parseFloatOrZero(std::string_view s) {
    return gdx::str::toFloatOrNull(s).value_or(0.0f);
}

int parseIntOrZero(std::string_view s) {
    return gdx::str::toIntOrNull(s).value_or(0);
}

void runTimed(std::string_view spanName,
              const DiplomacyManager::RuntimeHooks& hooks,
              const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.timeThis) {
        h.timeThis(spanName, body);
        return;
    }
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.timeThis) {
        h.timeThis(spanName, body);
        return;
    }
    if (const auto h = models::ruleset::unique::Unique::getRuntimeHooks(); h.timeThis) {
        h.timeThis(spanName, body);
        return;
    }
    body();
}

GameInfo* resolveCivGameInfo(const Civilization& civ,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = models::ruleset::unique::GameContext::getRuntimeHooks(); h.getCivGameInfo) {
        return h.getCivGameInfo(&civ);
    }
    return nullptr;
}

const models::ruleset::Ruleset* resolveCivRuleset(const Civilization& civ,
                                                  const DiplomacyManager::RuntimeHooks& hooks) {
    if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
        if (hooks.getGameInfoRuleset) return hooks.getGameInfoRuleset(*gi);
        if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoRuleset) {
            return h.getGameInfoRuleset(*gi);
        }
    }
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivRuleset) return h.getCivRuleset(civ);
    return nullptr;
}

const models::ruleset::Speed& resolveCivSpeed(const Civilization& civ,
                                              const DiplomacyManager::RuntimeHooks& hooks) {
    static const models::ruleset::Speed kDefaultSpeed;
    if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
        if (hooks.getGameInfoSpeed) {
            if (const auto* sp = hooks.getGameInfoSpeed(*gi)) return *sp;
        }
        if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoSpeed) {
            if (const auto* sp = h.getGameInfoSpeed(*gi)) return *sp;
        }
    }
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivSpeed) {
        if (const auto* sp = h.getCivSpeed(civ)) return *sp;
    }
    return kDefaultSpeed;
}

std::vector<Civilization*> resolveGameInfoCivs(const GameInfo& gi,
                                               const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getGameInfoCivilizations) return hooks.getGameInfoCivilizations(gi);
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoCivilizations) {
        return h.getGameInfoCivilizations(gi);
    }
    return {};
}

std::string resolveCivId(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivId) return hooks.getCivId(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    return {};
}

std::string resolveCivName(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivName) return hooks.getCivName(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivName) return h.getCivName(civ);
    return resolveCivId(civ, hooks);
}

models::ruleset::unique::GameContext resolveCivState(const Civilization& civ,
                                                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivState) return hooks.getCivState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivState) return h.getCivState(civ);
    return models::ruleset::unique::GameContext(const_cast<Civilization*>(&civ));
}

bool resolveIsMajor(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivMajor) return hooks.isCivMajor(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivMajor) return h.isCivMajor(civ);
    return false;
}

bool resolveIsCityState(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivCityState) return hooks.isCivCityState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivCityState) return h.isCivCityState(civ);
    return false;
}

bool resolveIsDefeated(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivDefeated) return hooks.isCivDefeated(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivDefeated) return h.isCivDefeated(civ);
    return false;
}

bool resolveIsAtWarWith(const Civilization& civ,
                        const Civilization& other,
                        const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivAtWarWith) return hooks.isCivAtWarWith(civ, other);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivAtWarWith) {
        return h.isCivAtWarWith(civ, other);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const Civilization& civ,
                                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCities) return hooks.getCivCities(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivCities) return h.getCivCities(civ);
    return {};
}

city::City* resolveCivCapital(const Civilization& civ,
                              const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCapital) return hooks.getCivCapital(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivCapital) return h.getCivCapital(civ);
    for (city::City* c : resolveCivCities(civ, hooks)) {
        if (c != nullptr && c->isCapital()) return c;
    }
    return nullptr;
}

bool resolveCivHasUnique(const Civilization& civ,
                         models::ruleset::unique::UniqueType uniqueType,
                         const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.civHasUnique) return hooks.civHasUnique(civ, uniqueType);
    if (const auto h = city::City::getRuntimeHooks(); h.civHasUnique) {
        return h.civHasUnique(civ, uniqueType);
    }
    return false;
}

std::vector<const models::ruleset::unique::Unique*> resolveMatchingUniques(
    const Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const DiplomacyManager::RuntimeHooks& hooks) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.getCivMatchingUniques) return hooks.getCivMatchingUniques(civ, uniqueType, state);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivMatchingUniques) {
        return h.getCivMatchingUniques(civ, uniqueType, state);
    }
    return {};
}

void resolveForEachMatchingUnique(
    const Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const DiplomacyManager::RuntimeHooks& hooks,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.forEachCivMatchingUnique) {
        h.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    for (const auto* u : resolveMatchingUniques(civ, uniqueType, hooks)) {
        if (u != nullptr) op(*u);
    }
}

void resolveAddNotification(Civilization& civ,
                            const std::string& text,
                            const std::vector<std::shared_ptr<NotificationAction>>& actions,
                            NotificationCategory category,
                            const std::vector<std::string>& icons,
                            const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.addCivNotification) {
        h.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto h = PopupAlert::getRuntimeHooks(); h.addCivNotification) {
        h.addCivNotification(civ, text, actions, category, icons);
    }
}

void resolveUpdateCivResources(Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.updateCivResources) {
        h.updateCivResources(civ);
    }
}

void resolveUpdateStatsForNextTurn(Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.updateCivStatsForNextTurn) {
        h.updateCivStatsForNextTurn(civ);
    }
}

float resolveCivScienceForNextTurn(const Civilization& civ,
                                   const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivScienceForNextTurn) return hooks.getCivScienceForNextTurn(civ);
    if (const auto h = managers::TechManager::getRuntimeHooks(); h.getCivScienceForNextTurn) {
        return h.getCivScienceForNextTurn(civ);
    }
    return 0.0f;
}

const managers::ReligionManager* resolveReligionManager(const Civilization& civ,
                                                        const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivReligionManager) return hooks.getCivReligionManager(civ);
    if (const auto h = managers::ReligionManager::getRuntimeHooks(); h.getCivReligionManager) {
        return h.getCivReligionManager(civ);
    }
    return nullptr;
}

CityStateFunctions resolveCityStateFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCityStateFunctions) {
        if (auto* csf = hooks.getCivCityStateFunctions(civ)) return *csf;
    }
    return CityStateFunctions(civ);
}

/**
 * Replicates Kotlin's `trade.ourOffers.union(trade.theirOffers)` preserving insertion order
 * and deduplicating by `TradeOffer::operator==` (name, type, amount, duration) while returning
 * mutable pointers to the surviving offer instances inside [tradeItem].
 */
std::vector<trade::TradeOffer*> unionOfferPointers(trade::Trade& tradeItem) {
    std::vector<trade::TradeOffer*> result;
    result.reserve(tradeItem.ourOffers.size() + tradeItem.theirOffers.size());

    auto appendUnique = [&result](trade::TradeOffer& offer) {
        for (const trade::TradeOffer* existing : result) {
            if (*existing == offer) return;
        }
        result.push_back(&offer);
    };

    for (auto& offer : tradeItem.ourOffers) {
        appendUnique(offer);
    }
    for (auto& offer : tradeItem.theirOffers) {
        appendUnique(offer);
    }
    return result;
}

} // namespace

void DiplomacyTurnManager::nextTurn(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    runTimed("DiplomacyManager.nextTurn", hooks, [&diplomacyManager, &hooks]() {
        nextTurnTrades(diplomacyManager);
        removeUntenableTrades(diplomacyManager);
        diplomacyManager.updateHasOpenBorders();
        nextTurnDiplomaticModifiers(diplomacyManager);
        nextTurnFlags(diplomacyManager);
        if (resolveIsCityState(diplomacyManager.getCivInfo(), hooks) &&
            resolveIsMajor(diplomacyManager.otherCiv(), hooks)) {
            nextTurnCityStateInfluence(diplomacyManager);
        }
        if (resolveIsMajor(diplomacyManager.getCivInfo(), hooks)) {
            diplomacyManager.saveSmoothedOpinionOfOtherCiv();
        }
    });
}

void DiplomacyTurnManager::removeUntenableTrades(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = dm.getCivInfo();
    Civilization& otherCiv = dm.otherCiv();
    const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
    const models::ruleset::Speed& speed = resolveCivSpeed(civInfo, hooks);
    const std::string civName = resolveCivName(civInfo, hooks);
    const std::string civId = resolveCivId(civInfo, hooks);
    const std::string otherName = resolveCivName(otherCiv, hooks);
    const std::string otherId = resolveCivId(otherCiv, hooks);

    const std::vector<trade::Trade> tradesSnapshot = dm.trades;
    for (const trade::Trade& tradeItem : tradesSnapshot) {
        // Every cancelled trade can change this - if 1 resource is missing, only cancel
        // the first chronological trade of that resource rather than all of them.
        std::unordered_set<std::string> negativeCivResources;
        if (hooks.getCivResourceSupply) {
            const auto supply = hooks.getCivResourceSupply(civInfo);
            for (const auto& entry : supply) {
                if (entry.amount < 0 && !entry.resource.isStockpiled()) {
                    negativeCivResources.insert(entry.resource.name);
                }
            }
        }

        for (const trade::TradeOffer& offer : tradeItem.ourOffers) {
            const bool isTradableResource =
                offer.type == trade::TradeOfferType::Luxury_Resource ||
                offer.type == trade::TradeOfferType::Strategic_Resource;
            if (!isTradableResource) continue;

            const bool missingFromRuleset =
                (ruleset == nullptr) || !ruleset->tileResources.contains(offer.name);
            if (!negativeCivResources.contains(offer.name) && !missingFromRuleset) {
                continue;
            }

            // Remove first equal trade from our trades.
            const auto ourIt = std::find(dm.trades.begin(), dm.trades.end(), tradeItem);
            if (ourIt != dm.trades.end()) {
                dm.trades.erase(ourIt);
            }

            // Remove matching reversed trades from otherCiv.
            DiplomacyManager& otherDiplo = dm.otherCivDiplomacy();
            const trade::Trade reversed = tradeItem.reverse();
            otherDiplo.trades.erase(
                std::remove_if(otherDiplo.trades.begin(),
                               otherDiplo.trades.end(),
                               [&reversed](const trade::Trade& candidate) {
                                   return candidate.equalTrade(reversed);
                               }),
                otherDiplo.trades.end());

            // Cannot cut short peace treaties!
            for (const trade::TradeOffer& theirOffer : tradeItem.theirOffers) {
                if (theirOffer.name == kConstPeaceTreaty) {
                    remakePeaceTreaty(dm, theirOffer.duration);
                    break;
                }
            }

            resolveAddNotification(
                civInfo,
                "One of our trades with [" + otherName + "] has been cut short",
                {std::make_shared<DiplomacyAction>(otherId, true)},
                NotificationCategory::Trade,
                {NotificationIcon::Trade, otherName},
                hooks);
            resolveAddNotification(
                otherCiv,
                "One of our trades with [" + civName + "] has been cut short",
                {std::make_shared<DiplomacyAction>(civId, true)},
                NotificationCategory::Trade,
                {NotificationIcon::Trade, civName},
                hooks);

            // Cutting a trade short reduces trust for per-turn trades for a while.
            otherDiplo.setFlag(DiplomacyFlags::ResourceTradesCutShort, speed.dealDuration * 2);
            resolveUpdateCivResources(civInfo, hooks);
        }
    }
}

void DiplomacyTurnManager::remakePeaceTreaty(DiplomacyManager& dm, int durationLeft) {
    trade::Trade treaty;
    treaty.ourOffers.add(trade::TradeOffer(
        std::string(kConstPeaceTreaty), trade::TradeOfferType::Treaty, 1, durationLeft));
    treaty.theirOffers.add(trade::TradeOffer(
        std::string(kConstPeaceTreaty), trade::TradeOfferType::Treaty, 1, durationLeft));
    dm.trades.push_back(treaty);
    dm.otherCivDiplomacy().trades.push_back(treaty.reverse());
}

void DiplomacyTurnManager::nextTurnCityStateInfluence(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = dm.getCivInfo();
    Civilization& otherCiv = dm.otherCiv();

    // Enough since only >= Friend is notified.
    const RelationshipLevel initialRelationshipLevel = dm.relationshipIgnoreAfraid();
    const float restingPoint = dm.getCityStateInfluenceRestingPoint();

    // Use raw influence rather than getInfluence(), so during war with this CS's ally
    // influence still degrades naturally without overwriting the underlying value with -59.
    if (dm.rawInfluence() > restingPoint) {
        const float decrement = dm.getCityStateInfluenceDegrade();
        dm.setInfluence(std::max(restingPoint, dm.rawInfluence() - decrement));
    } else if (dm.rawInfluence() < restingPoint) {
        const float increment = getCityStateInfluenceRecovery(dm);
        dm.setInfluence(std::min(restingPoint, dm.rawInfluence() + increment));
    }

    CityStateFunctions csf = resolveCityStateFunctions(civInfo, hooks);
    if (csf.getTributeWillingness(otherCiv) > 0 &&
        resolveCivHasUnique(
            otherCiv, models::ruleset::unique::UniqueType::CityStateInfluenceGainWhenAfraid, hooks)) {
        float scaredInfluenceGain = 0.0f;
        resolveForEachMatchingUnique(
            otherCiv,
            models::ruleset::unique::UniqueType::CityStateInfluenceGainWhenAfraid,
            hooks,
            [&scaredInfluenceGain](const models::ruleset::unique::Unique& unique) {
                scaredInfluenceGain += parseFloatOrZero(unique.params[0]);
            });
        dm.addInfluence(scaredInfluenceGain);
    }

    if (!resolveIsDefeated(civInfo, hooks)) {
        const std::string civName = resolveCivName(civInfo, hooks);
        const auto notificationActions = csf.getNotificationActions();

        if (dm.getTurnsToRelationshipChange() == 1) {
            const std::string text = "Your relationship with [" + civName + "] is about to degrade";
            resolveAddNotification(
                otherCiv,
                text,
                notificationActions,
                NotificationCategory::Diplomacy,
                {civName, NotificationIcon::Diplomacy},
                hooks);
        }

        if (initialRelationshipLevel >= RelationshipLevel::Friend &&
            initialRelationshipLevel != dm.relationshipIgnoreAfraid()) {
            const std::string text = "Your relationship with [" + civName + "] degraded";
            resolveAddNotification(
                otherCiv,
                text,
                notificationActions,
                NotificationCategory::Diplomacy,
                {civName, NotificationIcon::Diplomacy},
                hooks);
        }

        // Potentially notify about afraid status.
        if (dm.getInfluence() < 30.0f &&
            !dm.hasFlag(DiplomacyFlags::NotifiedAfraid) &&
            csf.getTributeWillingness(otherCiv) > 0 &&
            resolveIsMajor(otherCiv, hooks)) {
            dm.setFlag(DiplomacyFlags::NotifiedAfraid, 20); // Wait 20 turns until next reminder.
            const std::string text = "[" + civName + "] is afraid of your military power!";
            resolveAddNotification(
                otherCiv,
                text,
                notificationActions,
                NotificationCategory::Diplomacy,
                {civName, NotificationIcon::Diplomacy},
                hooks);
        }
    }
}

float DiplomacyTurnManager::getCityStateInfluenceRecovery(const DiplomacyManager& dm) {
    if (dm.getInfluence() >= dm.getCityStateInfluenceRestingPoint()) {
        return 0.0f;
    }

    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civInfo = dm.getCivInfo();
    const Civilization& otherCiv = dm.otherCiv();

    const float increment = 1.0f; // Personality does not matter here.
    float modifierPercent = 0.0f;

    if (resolveCivHasUnique(
            otherCiv,
            models::ruleset::unique::UniqueType::CityStateInfluenceRecoversTwiceNormalRate,
            hooks)) {
        modifierPercent += 100.0f;
    }

    const auto cities = resolveCivCities(civInfo, hooks);
    city::City* capital = resolveCivCapital(civInfo, hooks);
    const std::optional<std::string> religion =
        (cities.empty() || capital == nullptr) ? std::nullopt
                                               : capital->religion.getMajorityReligionName();
    const auto* otherReligionMgr = resolveReligionManager(otherCiv, hooks);
    if (religion.has_value() && otherReligionMgr != nullptr &&
        otherReligionMgr->religion != nullptr &&
        *religion == otherReligionMgr->religion->name) {
        modifierPercent += 50.0f; // 50% quicker recovery when sharing a religion.
    }

    return std::max(0.0f, increment) * toPercent(std::max(0.0f, modifierPercent));
}

void DiplomacyTurnManager::nextTurnFlags(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = dm.getCivInfo();
    Civilization& otherCiv = dm.otherCiv();

    const std::string& provideMilitaryUnitName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::ProvideMilitaryUnit);
    const std::string& researchAgreementName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::ResearchAgreement);
    const std::string& defensivePactName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::DefensivePact);
    const std::string& recentlyAttackedName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::RecentlyAttacked);
    const std::string& rememberDestroyedName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::RememberDestroyedProtectedMinor);
    const std::string& rememberAttackedName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::RememberAttackedProtectedMinor);
    const std::string& rememberBulliedName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::RememberBulliedProtectedMinor);
    const std::string& rememberSidedName =
        DiplomacyFlagsUtil::name(DiplomacyFlags::RememberSidedWithProtectedMinor);
    const std::string& waryOfName = DiplomacyFlagsUtil::name(DiplomacyFlags::WaryOf);

    const std::vector<std::string> flagKeys = dm.flagsCountdown.keys();
    for (const std::string& flag : flagKeys) {
        // Negative flags keep going negative to track elapsed time.
        int newCount = dm.flagsCountdown.at(flag) - 1;
        dm.flagsCountdown.insertOrAssign(flag, newCount);

        // If we have uniques making city-states grant military units faster when at war
        // with a common enemy, accelerate the countdown accordingly.
        if (flag == provideMilitaryUnitName && resolveIsMajor(civInfo, hooks) &&
            resolveIsCityState(otherCiv, hooks)) {
            bool hasCommonEnemy = false;
            if (const GameInfo* gi = resolveCivGameInfo(civInfo, hooks)) {
                for (const Civilization* c : resolveGameInfoCivs(*gi, hooks)) {
                    if (c != nullptr && resolveIsAtWarWith(civInfo, *c, hooks) &&
                        resolveIsAtWarWith(otherCiv, *c, hooks)) {
                        hasCommonEnemy = true;
                        break;
                    }
                }
            }
            if (hasCommonEnemy) {
                for (const auto* unique : resolveMatchingUniques(
                         civInfo,
                         models::ruleset::unique::UniqueType::CityStateMoreGiftedUnits,
                         hooks)) {
                    if (unique == nullptr) continue;
                    int updated =
                        dm.flagsCountdown.at(provideMilitaryUnitName) -
                        parseIntOrZero(unique->params[0]) + 1;
                    if (updated <= 0) {
                        dm.flagsCountdown.insertOrAssign(provideMilitaryUnitName, 0);
                        break;
                    }
                    dm.flagsCountdown.insertOrAssign(provideMilitaryUnitName, updated);
                }
            }
        }

        // At the end of every turn, accumulate science for active Research Agreements.
        if (flag == researchAgreementName) {
            dm.totalOfScienceDuringRA +=
                static_cast<int>(resolveCivScienceForNextTurn(civInfo, hooks));
        }

        const int currentVal = dm.flagsCountdown.at(flag);

        // These modifiers decrease slightly at 50 turns remaining.
        if (currentVal == 50) {
            if (flag == rememberAttackedName) {
                dm.addModifier(DiplomaticModifiers::AttackedProtectedMinor, 5.0f);
            } else if (flag == rememberBulliedName) {
                dm.addModifier(DiplomaticModifiers::BulliedProtectedMinor, 5.0f);
            }
        }

        // Only when flag has expired.
        if (currentVal == 0) {
            if (flag == researchAgreementName) {
                if (!dm.otherCivDiplomacy().hasFlag(DiplomacyFlags::ResearchAgreement)) {
                    scienceFromResearchAgreement(dm);
                }
            } else if (flag == defensivePactName) {
                dm.diplomaticStatus = DiplomaticStatus::Peace;
            } else if (flag == provideMilitaryUnitName) {
                // Do not unset the flag if either side has no cities - they may return soon.
                if (resolveCivCities(civInfo, hooks).empty() ||
                    resolveCivCities(otherCiv, hooks).empty()) {
                    continue;
                }
                resolveCityStateFunctions(otherCiv, hooks).giveMilitaryUnitToPatron(civInfo);
            } else if (flag == recentlyAttackedName) {
                resolveCityStateFunctions(civInfo, hooks).askForUnitGifts(otherCiv);
            } else if (flag == rememberDestroyedName) { // 125
                dm.removeModifier(DiplomaticModifiers::DestroyedProtectedMinor);
            } else if (flag == rememberAttackedName) { // 75
                dm.removeModifier(DiplomaticModifiers::AttackedProtectedMinor);
            } else if (flag == rememberBulliedName) { // 75
                dm.removeModifier(DiplomaticModifiers::BulliedProtectedMinor);
            } else if (flag == rememberSidedName) { // 25
                dm.removeModifier(DiplomaticModifiers::SidedWithProtectedMinor);
            } else {
                for (Demand demand : DemandUtil::entries()) {
                    const auto& meta = DemandUtil::metadata(demand);
                    if (DiplomacyFlagsUtil::name(meta.agreedToDemand) == flag) {
                        dm.addModifier(meta.fulfilledPromiseDiplomacyModifier, 10.0f);
                    }
                }
            }

            dm.flagsCountdown.erase(flag);
        } else if (flag == waryOfName && currentVal < -10) {
            // Used in DeclareWarTargetAutomation.declarePlannedWar to count turns preparing.
            // If we have been preparing for over 10 turns then cancel our attack plan.
            dm.flagsCountdown.erase(flag);
        }
    }
}

void DiplomacyTurnManager::scienceFromResearchAgreement(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    DiplomacyManager& otherDiplo = dm.otherCivDiplomacy();
    const int science = std::min(dm.totalOfScienceDuringRA, otherDiplo.totalOfScienceDuringRA);
    if (hooks.getCivTechManager) {
        if (auto* ourTech = hooks.getCivTechManager(dm.getCivInfo())) {
            ourTech->scienceFromResearchAgreements += science;
        }
        if (auto* theirTech = hooks.getCivTechManager(dm.otherCiv())) {
            theirTech->scienceFromResearchAgreements += science;
        }
    }
    dm.totalOfScienceDuringRA = 0;
    otherDiplo.totalOfScienceDuringRA = 0;
}

void DiplomacyTurnManager::nextTurnTrades(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = dm.getCivInfo();
    Civilization& otherCiv = dm.otherCiv();
    const std::string otherName = resolveCivName(otherCiv, hooks);
    const std::string otherId = resolveCivId(otherCiv, hooks);

    std::size_t idx = 0;
    while (idx < dm.trades.size()) {
        trade::Trade& tradeItem = dm.trades[idx];

        // Decrement duration on deduplicated union of ourOffers and theirOffers.
        for (trade::TradeOffer* offer : unionOfferPointers(tradeItem)) {
            if (offer->duration > 0) {
                --offer->duration;
            }
        }

        const bool allOurDone = std::all_of(
            tradeItem.ourOffers.begin(),
            tradeItem.ourOffers.end(),
            [](const trade::TradeOffer& o) { return o.duration <= 0; });
        const bool allTheirDone = std::all_of(
            tradeItem.theirOffers.begin(),
            tradeItem.theirOffers.end(),
            [](const trade::TradeOffer& o) { return o.duration <= 0; });

        if (allOurDone && allTheirDone) {
            // Copy before erasing so notifications observe the updated dm.trades list.
            trade::Trade finishedTrade = tradeItem;
            dm.trades.erase(dm.trades.begin() + static_cast<std::ptrdiff_t>(idx));

            const auto finishedOffers = unionOfferPointers(finishedTrade);
            const bool involvesResources =
                std::any_of(finishedOffers.begin(),
                            finishedOffers.end(),
                            [](const trade::TradeOffer* o) {
                                return o->type == trade::TradeOfferType::Luxury_Resource ||
                                       o->type == trade::TradeOfferType::Strategic_Resource;
                            });

            for (const trade::TradeOffer* offer : finishedOffers) {
                if (offer->duration != 0) continue; // Only timed trades trigger expiry notifications.
                const std::string direction =
                    finishedTrade.theirOffers.contains(*offer) ? "from" : "to";
                resolveAddNotification(
                    civInfo,
                    "[" + offer->name + "] " + direction + " [" + otherName + "] has ended",
                    {std::make_shared<DiplomacyAction>(otherId, true)},
                    NotificationCategory::Trade,
                    {otherName, NotificationIcon::Trade},
                    hooks);

                resolveUpdateStatsForNextTurn(civInfo, hooks);
                if (involvesResources) {
                    resolveUpdateCivResources(civInfo, hooks);
                }
            }

            // Still check expiring-soon reminders (all durations <= 0, so none match 3 or 1).
            for (const trade::TradeOffer& offer : finishedTrade.theirOffers) {
                if (offer.duration == 3) {
                    resolveAddNotification(
                        civInfo,
                        "[" + offer.name + "] from [" + otherName + "] will end in [3] turns",
                        {std::make_shared<DiplomacyAction>(otherId, true)},
                        NotificationCategory::Trade,
                        {otherName, NotificationIcon::Trade},
                        hooks);
                } else if (offer.duration == 1) {
                    resolveAddNotification(
                        civInfo,
                        "[" + offer.name + "] from [" + otherName + "] will end next turn",
                        {std::make_shared<DiplomacyAction>(otherId, true)},
                        NotificationCategory::Trade,
                        {otherName, NotificationIcon::Trade},
                        hooks);
                }
            }
            continue;
        }

        for (const trade::TradeOffer& offer : tradeItem.theirOffers) {
            if (offer.duration <= 3) {
                if (offer.duration == 3) {
                    resolveAddNotification(
                        civInfo,
                        "[" + offer.name + "] from [" + otherName + "] will end in [3] turns",
                        {std::make_shared<DiplomacyAction>(otherId, true)},
                        NotificationCategory::Trade,
                        {otherName, NotificationIcon::Trade},
                        hooks);
                } else if (offer.duration == 1) {
                    resolveAddNotification(
                        civInfo,
                        "[" + offer.name + "] from [" + otherName + "] will end next turn",
                        {std::make_shared<DiplomacyAction>(otherId, true)},
                        NotificationCategory::Trade,
                        {otherName, NotificationIcon::Trade},
                        hooks);
                }
            }
        }
        ++idx;
    }
}

void DiplomacyTurnManager::nextTurnDiplomaticModifiers(DiplomacyManager& dm) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = dm.getCivInfo();
    Civilization& otherCiv = dm.otherCiv();
    gdx::Random rng = dm.state().stateBasedRandom("DiplomacyManager.nextTurnDiplomaticModifiers");

    if (dm.diplomaticStatus == DiplomaticStatus::Peace) {
        accumulateToAtMost(dm, DiplomaticModifiers::YearsOfPeace, 0.5f, 30.0f);
    } else {
        revertToZero(dm, DiplomaticModifiers::YearsOfPeace, 0.5f);
    }

    int openBorders = 0;
    if (dm.hasOpenBorders) openBorders += 1;
    if (dm.otherCivDiplomacy().hasOpenBorders) openBorders += 1;
    if (openBorders > 0) {
        accumulateToAtMost(dm, DiplomaticModifiers::OpenBorders, static_cast<float>(openBorders) / 8.0f);
    } else {
        revertToZero(dm, DiplomaticModifiers::OpenBorders, 1.0f / 8.0f);
    }

    // Negatives
    revertToZero(dm, DiplomaticModifiers::DeclaredWarOnUs, 1.0f / 8.0f);
    revertToZero(dm, DiplomaticModifiers::WarMongerer, 1.0f / 2.0f);
    revertToZero(dm, DiplomaticModifiers::CapturedOurCities, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::BetrayedDeclarationOfFriendship, 1.0f / 8.0f);
    revertToZero(dm, DiplomaticModifiers::BetrayedDefensivePact, 1.0f / 16.0f);
    revertToZero(dm, DiplomaticModifiers::RefusedToNotSettleCitiesNearUs, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::RefusedToPromiseNotToAttackUs, 1.0f / 2.0f);
    revertToZero(dm, DiplomaticModifiers::BulliedProtectedMinor, 1.0f / 2.0f);
    revertToZero(dm, DiplomaticModifiers::AttackedProtectedMinor, 1.0f / 2.0f);
    revertToZero(dm, DiplomaticModifiers::DestroyedProtectedMinor, 1.0f / 4.0f);
    for (Demand demand : DemandUtil::entries()) {
        revertToZero(dm, DemandUtil::metadata(demand).betrayedPromiseDiplomacyModifier, 1.0f / 8.0f);
    }
    revertToZero(dm, DiplomaticModifiers::BetrayedPromiseToNotAttackOtherCiv, 1.0f / 8.0f);
    revertToZero(dm, DiplomaticModifiers::UnacceptableDemands, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::StealingTerritory, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::DenouncedOurAllies, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::DenouncedOurEnemies, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::Denunciation, 1.0f / 8.0f);
    revertToZero(dm, DiplomaticModifiers::SpiedOnUs, 1.0f / 4.0f);
    // Clamps StoleOurAlly in games saved before the -100f cap.
    if (dm.getModifier(DiplomaticModifiers::StoleOurAlly) < -100.0f) {
        dm.setModifier(DiplomaticModifiers::StoleOurAlly, -100.0f);
    }
    revertToZero(dm, DiplomaticModifiers::StoleOurAlly, 1.0f / 2.0f);

    // Positives
    revertToZero(dm, DiplomaticModifiers::GaveUsUnits, 1.0f / 4.0f);
    revertToZero(dm, DiplomaticModifiers::LiberatedCity, 1.0f / 8.0f);
    if (dm.hasModifier(DiplomaticModifiers::GaveUsGifts)) {
        float baseGiftLoss = 2.5f;
        switch (dm.relationshipLevel()) {
            case RelationshipLevel::Ally: baseGiftLoss = 1.0f; break;
            case RelationshipLevel::Friend: baseGiftLoss = 1.5f; break;
            case RelationshipLevel::Favorable: baseGiftLoss = 2.0f; break;
            case RelationshipLevel::Neutral: baseGiftLoss = 2.5f; break;
            case RelationshipLevel::Competitor: baseGiftLoss = 5.0f; break;
            case RelationshipLevel::Enemy: baseGiftLoss = 7.5f; break;
            case RelationshipLevel::Unforgivable: baseGiftLoss = 10.0f; break;
            default: baseGiftLoss = 2.5f; break;
        }
        const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
        const float degradationMultiplier =
            ruleset != nullptr ? ruleset->modOptions.constants.goldGiftDegradationMultiplier
                               : models::ModConstants::defaults.goldGiftDegradationMultiplier;
        const float giftLoss = baseGiftLoss * degradationMultiplier;
        const float amountLost = std::max(
            std::abs(dm.getModifier(DiplomaticModifiers::GaveUsGifts)) * giftLoss / 100.0f,
            giftLoss / 5.0f);
        revertToZero(dm, DiplomaticModifiers::GaveUsGifts, amountLost);
    }

    dm.setFriendshipBasedModifier();
    dm.setDefensivePactBasedModifier();
    dm.setReligionBasedModifier();

    if (!dm.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
        revertToZero(dm, DiplomaticModifiers::DeclarationOfFriendship, 1.0f / 2.0f);
    }

    if (!dm.hasFlag(DiplomacyFlags::DefensivePact)) {
        revertToZero(dm, DiplomaticModifiers::DefensivePact, 1.0f);
    }

    if (!resolveIsCityState(otherCiv, hooks)) return;

    // Only a major can be a city-state's patron: friendly city-states must not gift each other units.
    if (!resolveIsMajor(civInfo, hooks) || dm.isRelationshipLevelLT(RelationshipLevel::Friend)) {
        if (dm.hasFlag(DiplomacyFlags::ProvideMilitaryUnit)) {
            dm.removeFlag(DiplomacyFlags::ProvideMilitaryUnit);
        }
        return;
    }

    static constexpr std::array<int, 3> kVariances = {-1, 0, 1};
    const int variance = kVariances[static_cast<std::size_t>(rng.nextInt(3))];

    const models::ruleset::nation::CityStateType* csType =
        hooks.getCivCityStateType ? hooks.getCivCityStateType(otherCiv) : nullptr;
    if (csType == nullptr) {
        dm.removeFlag(DiplomacyFlags::ProvideMilitaryUnit);
        return;
    }

    const auto civState = resolveCivState(civInfo, hooks);
    std::vector<const models::ruleset::unique::Unique*> provideMilitaryUnitUniques;
    for (const auto* unique :
         CityStateFunctions::getMilitaryUnitBonuses(*csType, dm.relationshipIgnoreAfraid())) {
        if (unique != nullptr && unique->conditionalsApply(civState)) {
            provideMilitaryUnitUniques.push_back(unique);
        }
    }
    if (provideMilitaryUnitUniques.empty()) {
        dm.removeFlag(DiplomacyFlags::ProvideMilitaryUnit);
    }

    for (const auto* unique : provideMilitaryUnitUniques) {
        // Reset the countdown if it has ended, or if we have longer to go than the current
        // maximum (which can happen when transitioning from Friend to Ally).
        const int turns = CityStateFunctions::giftedUnitTurns(*unique);
        if (!dm.hasFlag(DiplomacyFlags::ProvideMilitaryUnit) ||
            dm.getFlag(DiplomacyFlags::ProvideMilitaryUnit) > turns) {
            dm.setFlag(DiplomacyFlags::ProvideMilitaryUnit, turns + variance);
        }
    }
}

void DiplomacyTurnManager::revertToZero(DiplomacyManager& dm,
                                        DiplomaticModifiers modifier,
                                        float amount) {
    if (!dm.hasModifier(modifier)) return;
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const float currentAmount = dm.getModifier(modifier);
    const float speedAdjustedAmount =
        SPEED_ADJUSTMENT_NORMALIZATION_FACTOR * amount /
        resolveCivSpeed(dm.getCivInfo(), hooks).modifier;
    if (speedAdjustedAmount >= std::abs(currentAmount)) {
        dm.diplomaticModifiers.erase(DiplomaticModifiersUtil::name(modifier));
    } else if (currentAmount > 0.0f) {
        dm.addModifier(modifier, -speedAdjustedAmount);
    } else {
        dm.addModifier(modifier, speedAdjustedAmount);
    }
}

void DiplomacyTurnManager::accumulateToAtMost(DiplomacyManager& dm,
                                              DiplomaticModifiers modifier,
                                              float amount,
                                              float maxAmount) {
    const float currentAmount = dm.getModifier(modifier);
    if (currentAmount >= maxAmount) return;
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const float speedAdjustedAmount =
        SPEED_ADJUSTMENT_NORMALIZATION_FACTOR * amount /
        resolveCivSpeed(dm.getCivInfo(), hooks).modifier;
    if (speedAdjustedAmount >= maxAmount - currentAmount) {
        dm.setModifier(modifier, maxAmount);
    } else {
        dm.addModifier(modifier, speedAdjustedAmount);
    }
}

} // namespace unciv::logic::civilization::diplomacy
