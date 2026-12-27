#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace unciv::logic::civilization::diplomacy {

namespace {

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

std::string resolveCivId(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivId) return hooks.getCivId(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    return {};
}

std::string resolveCivName(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivName) return hooks.getCivName(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivName) return h.getCivName(civ);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getCivName) return h.getCivName(civ);
    return resolveCivId(civ, hooks);
}

bool resolveIsMajor(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivMajor) return hooks.isCivMajor(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivMajor) return h.isCivMajor(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivMajor) return h.isCivMajor(civ);
    return false;
}

bool resolveIsCityState(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivCityState) return hooks.isCivCityState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivCityState) return h.isCivCityState(civ);
    return false;
}

bool resolveIsBarbarian(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivBarbarian) return hooks.isCivBarbarian(civ);
    if (const auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        h.isCivBarbarian) {
        return h.isCivBarbarian(&civ);
    }
    return false;
}

bool resolveIsSpectator(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivSpectator) return hooks.isCivSpectator(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivSpectator) return h.isCivSpectator(civ);
    return false;
}

bool resolveIsDefeated(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivDefeated) return hooks.isCivDefeated(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivDefeated) return h.isCivDefeated(civ);
    return false;
}

bool resolveIsCurrentPlayer(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivCurrentPlayer) return hooks.isCivCurrentPlayer(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivCurrentPlayer) {
        return h.isCivCurrentPlayer(civ);
    }
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivCurrentPlayer) {
        return h.isCivCurrentPlayer(civ);
    }
    return false;
}

bool resolveIsAIOrAutoPlaying(const Civilization& civ,
                              const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivAIOrAutoPlaying) return hooks.isCivAIOrAutoPlaying(civ);
    if (const auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        h.isCivAIOrAutoPlaying) {
        return h.isCivAIOrAutoPlaying(&civ);
    }
    if (hooks.isCivHuman) return !hooks.isCivHuman(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivHuman) return !h.isCivHuman(civ);
    return false;
}

bool resolveCivKnows(const Civilization& civ,
                     const Civilization& other,
                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.civKnowsCiv) return hooks.civKnowsCiv(civ, other);
    if (const auto h = city::City::getRuntimeHooks(); h.civKnowsCiv) return h.civKnowsCiv(civ, other);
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

bool resolveCivHasUnique(const Civilization& civ,
                         models::ruleset::unique::UniqueType uniqueType,
                         const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.civHasUnique) return hooks.civHasUnique(civ, uniqueType);
    if (const auto h = city::City::getRuntimeHooks(); h.civHasUnique) {
        return h.civHasUnique(civ, uniqueType);
    }
    return false;
}

int resolveCivGold(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivGold) return hooks.getCivGold(civ);
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivGold) return h.getCivGold(civ);
    return 0;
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

DiplomacyManager* resolveDiplomacyManager(const Civilization& civ,
                                          const Civilization& other,
                                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyManager) return hooks.getCivDiplomacyManager(civ, other);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getDiplomacyManager) {
        return h.getDiplomacyManager(const_cast<Civilization&>(civ),
                                     const_cast<Civilization&>(other));
    }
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

const models::ruleset::nation::Difficulty& resolveGameInfoDifficulty(
    const GameInfo& gi,
    const DiplomacyManager::RuntimeHooks& hooks) {
    static const models::ruleset::nation::Difficulty kDefaultDifficulty;
    if (hooks.getGameInfoDifficulty) {
        if (const auto* d = hooks.getGameInfoDifficulty(gi)) return *d;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoDifficulty) {
        if (const auto* d = h.getGameInfoDifficulty(gi)) return *d;
    }
    return kDefaultDifficulty;
}

int resolveGameInfoTurns(const GameInfo& gi, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getGameInfoTurns) return hooks.getGameInfoTurns(gi);
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoTurns) {
        return h.getGameInfoTurns(gi);
    }
    return 0;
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

void resolveAddPopupAlert(Civilization& civ,
                          const PopupAlert& popup,
                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, popup);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.addCivPopupAlert) {
        h.addCivPopupAlert(civ, popup);
    }
}

void resolveAddCivStat(Civilization& civ,
                       models::stats::Stat stat,
                       int amount,
                       const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, stat, amount);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.addCivStat) {
        h.addCivStat(civ, stat, amount);
    }
}

void resolveAddCompletedTutorialTask(const std::string& task,
                                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCompletedTutorialTask) {
        hooks.addCompletedTutorialTask(task);
        return;
    }
    if (const auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        h.addCompletedTutorialTask) {
        h.addCompletedTutorialTask(task);
    }
}

const managers::TechManager* resolveTechManagerConst(const Civilization& civ,
                                                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivTechManagerConst) return hooks.getCivTechManagerConst(civ);
    if (hooks.getCivTechManager) return hooks.getCivTechManager(const_cast<Civilization&>(civ));
    return nullptr;
}

DiplomacyFunctions resolveDiplomacyFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyFunctions) {
        if (auto* df = hooks.getCivDiplomacyFunctions(civ)) return *df;
    }
    return DiplomacyFunctions(civ);
}

DiplomacyFunctions resolveDiplomacyFunctionsConst(const Civilization& civ,
                                                  const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyFunctionsConst) {
        if (const auto* df = hooks.getCivDiplomacyFunctionsConst(civ)) return *df;
    }
    if (hooks.getCivDiplomacyFunctions) {
        if (const auto* df = hooks.getCivDiplomacyFunctions(const_cast<Civilization&>(civ))) {
            return *df;
        }
    }
    return DiplomacyFunctions(const_cast<Civilization*>(&civ));
}

CityStateFunctions resolveCityStateFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCityStateFunctions) {
        if (auto* csf = hooks.getCivCityStateFunctions(civ)) return *csf;
    }
    return CityStateFunctions(civ);
}

} // namespace

Civilization& DiplomacyFunctions::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("DiplomacyFunctions::civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& DiplomacyFunctions::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("DiplomacyFunctions::civInfo is not initialized");
    }
    return *civInfo;
}

std::vector<Civilization*> DiplomacyFunctions::getKnownCivsSorted(bool includeCityStates,
                                                                  bool includeDefeated) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    const GameInfo* gi = resolveCivGameInfo(civ, hooks);
    if (gi == nullptr) return {};

    auto predicate = [&civ, &hooks](const Civilization& other) {
        return &other != &civ && resolveCivKnows(civ, other, hooks);
    };

    if (hooks.getGameInfoCivsSorted) {
        return hooks.getGameInfoCivsSorted(*gi, includeCityStates, includeDefeated, predicate);
    }

    // Fallback when getGameInfoCivsSorted is not directly hooked.
    std::vector<Civilization*> result;
    const auto allCivs = hooks.getGameInfoCivilizations
                             ? hooks.getGameInfoCivilizations(*gi)
                             : (city::City::getRuntimeHooks().getGameInfoCivilizations
                                    ? city::City::getRuntimeHooks().getGameInfoCivilizations(*gi)
                                    : std::vector<Civilization*>{});
    for (Civilization* other : allCivs) {
        if (other == nullptr) continue;
        if (resolveIsBarbarian(*other, hooks) || resolveIsSpectator(*other, hooks)) continue;
        if (!includeCityStates && resolveIsCityState(*other, hooks)) continue;
        if (!includeDefeated && resolveIsDefeated(*other, hooks)) continue;
        if (!predicate(*other)) continue;
        result.push_back(other);
    }
    return result;
}

void DiplomacyFunctions::makeCivilizationsMeet(Civilization& otherCiv, bool warOnContact) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    meetCiv(otherCiv, warOnContact);
    resolveDiplomacyFunctions(otherCiv, hooks).meetCiv(getCivInfo(), warOnContact);
}

void DiplomacyFunctions::meetCiv(Civilization& otherCiv, bool warOnContact) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civ = getCivInfo();
    const std::string otherCivId = resolveCivId(otherCiv, hooks);

    DiplomacyManager newDiplo(civ, otherCiv);
    newDiplo.diplomaticStatus = DiplomaticStatus::Peace;

    DiplomacyManager* storedDiplo = nullptr;
    if (hooks.putCivDiplomacyManager) {
        storedDiplo = hooks.putCivDiplomacyManager(civ, otherCivId, std::move(newDiplo));
    }
    if (storedDiplo == nullptr) {
        storedDiplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    }

    // As in Civ V, city-state influence starts at its resting point (e.g. from policies or religion),
    // since Civ V already moves influence toward it before the two civs have met.
    // The ally is updated on the city-state's next turn: a new ally declares war on its enemies,
    // which needs both sides to have met already.
    if (resolveIsCityState(civ, hooks) && resolveIsMajor(otherCiv, hooks) && !warOnContact &&
        storedDiplo != nullptr) {
        storedDiplo->setInfluenceWithoutSideEffects(
            storedDiplo->getCityStateInfluenceRestingPoint());
    }

    const std::string civId = resolveCivId(civ, hooks);
    if (!resolveIsSpectator(otherCiv, hooks)) {
        resolveAddPopupAlert(otherCiv, PopupAlert(AlertType::FirstContact, civId), hooks);
    }

    if (resolveIsCurrentPlayer(civ, hooks)) {
        resolveAddCompletedTutorialTask("Meet another civilization", hooks);
    }

    if (resolveIsCityState(civ, hooks) && resolveIsMajor(otherCiv, hooks)) {
        const bool isAggressor =
            hooks.isCivMinorCivAggressor ? hooks.isCivMinorCivAggressor(otherCiv) : false;
        if (warOnContact || isAggressor) {
            return; // No gift if they are aggressors or we are just about to be at war.
        }

        const auto cities = resolveCivCities(civ, hooks);
        city::City* capital = resolveCivCapital(civ, hooks);
        const std::optional<map::HexCoord> cityStateLocation =
            (cities.empty() || capital == nullptr)
                ? std::nullopt
                : std::optional<map::HexCoord>(capital->location);

        models::stats::Stats giftAmount(models::stats::Stats::Values{.gold = 15.0f});
        models::stats::Stats faithAmount(models::stats::Stats::Values{.faith = 4.0f});

        const std::string civName = resolveCivName(civ, hooks);
        std::string meetString = "[" + civName + "] has given us [" +
                                 giftAmount.toStringForNotifications() +
                                 "] as a token of goodwill for meeting us";
        const std::string religionMeetString = "[" + civName + "] has also given us [" +
                                               faithAmount.toStringForNotifications() + "]";

        int metMajorCivCount = 0;
        if (hooks.getCivDiplomacyValues) {
            for (const DiplomacyManager* dm : hooks.getCivDiplomacyValues(civ)) {
                if (dm != nullptr && resolveIsMajor(dm->otherCiv(), hooks)) {
                    ++metMajorCivCount;
                }
            }
        }
        if (metMajorCivCount == 1) {
            giftAmount.timesInPlace(2.0f);
            meetString = "[" + civName + "] has given us [" +
                         giftAmount.toStringForNotifications() +
                         "] as we are the first major civ to meet them";
        }

        if (cityStateLocation.has_value()) {
            resolveAddNotification(
                otherCiv,
                meetString,
                {std::make_shared<LocationAction>(*cityStateLocation)},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Gold},
                hooks);
        } else {
            resolveAddNotification(
                otherCiv,
                meetString,
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Gold},
                hooks);
        }

        if (resolveCityStateFunctions(civ, hooks).canProvideStat(models::stats::Stat::Faith)) {
            resolveAddNotification(
                otherCiv,
                religionMeetString,
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Faith},
                hooks);
            for (const auto& [key, value] : faithAmount) {
                resolveAddCivStat(otherCiv, key, static_cast<int>(value), hooks);
            }
        }
        for (const auto& [key, value] : giftAmount) {
            resolveAddCivStat(otherCiv, key, static_cast<int>(value), hooks);
        }

        if (!cities.empty() && capital != nullptr) {
            capital->getCenterTile().setExplored(otherCiv, true);
        }

        if (hooks.questManagerJustMet) {
            hooks.questManagerJustMet(civ, otherCiv); // Include them in war with major pseudo-quest.
        }
    }
}

bool DiplomacyFunctions::isAtWarWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (&otherCiv == &civ) return false;
    if (resolveIsBarbarian(otherCiv, hooks) || resolveIsBarbarian(civ, hooks)) return true;
    const DiplomacyManager* diplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (diplo == nullptr) return false; // Not encountered yet.
    return diplo->diplomaticStatus == DiplomaticStatus::War;
}

bool DiplomacyFunctions::isDenouncedThisTurn(const DiplomacyManager& diploManager) const {
    return diploManager.getFlag(DiplomacyFlags::Denunciation) == 30 ||
           diploManager.otherCivDiplomacy().getFlag(DiplomacyFlags::Denunciation) == 30;
}

bool DiplomacyFunctions::canTradeEmbassies() const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    return resolveIsMajor(civ, hooks) &&
           resolveCivHasUnique(civ, models::ruleset::unique::UniqueType::EnablesEmbassies, hooks);
}

bool DiplomacyFunctions::canOfferEmbassyTo(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (!canTradeEmbassies() || !resolveIsMajor(otherCiv, hooks) ||
        resolveCivCapital(civ, hooks) == nullptr) {
        return false;
    }

    const DiplomacyManager* theirDiploManager = resolveDiplomacyManager(otherCiv, civ, hooks);
    if (theirDiploManager == nullptr) return false;
    return !resolveIsAtWarWith(civ, otherCiv, hooks) &&
           !isDenouncedThisTurn(*theirDiploManager) &&
           !theirDiploManager->hasModifier(DiplomaticModifiers::EstablishedEmbassy) &&
           !theirDiploManager->hasModifier(DiplomaticModifiers::SharedEmbassies);
}

bool DiplomacyFunctions::canEstablishEmbassyWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (!canTradeEmbassies() || !resolveIsMajor(otherCiv, hooks) ||
        resolveCivCapital(otherCiv, hooks) == nullptr) {
        return false;
    }

    const DiplomacyManager* ourDiploManager = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (ourDiploManager == nullptr) return false;
    return !resolveIsAtWarWith(civ, otherCiv, hooks) &&
           !isDenouncedThisTurn(*ourDiploManager) &&
           !ourDiploManager->hasModifier(DiplomaticModifiers::EstablishedEmbassy) &&
           !ourDiploManager->hasModifier(DiplomaticModifiers::SharedEmbassies);
}

bool DiplomacyFunctions::meetsEmbassyRequirementFor(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (!resolveCivHasUnique(
            civ, models::ruleset::unique::UniqueType::RequiresEmbassiesForDiplomacy, hooks)) {
        return true;
    }
    const DiplomacyManager* diplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    return diplo != nullptr && diplo->hasModifier(DiplomaticModifiers::SharedEmbassies);
}

void DiplomacyFunctions::removeEmbassies(Civilization& otherCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    DiplomacyManager* ourDiploManager = resolveDiplomacyManager(getCivInfo(), otherCiv, hooks);
    if (ourDiploManager == nullptr) return;

    ourDiploManager->removeModifier(DiplomaticModifiers::EstablishedEmbassy);
    ourDiploManager->removeModifier(DiplomaticModifiers::ReceivedEmbassy);
    ourDiploManager->removeModifier(DiplomaticModifiers::SharedEmbassies);

    DiplomacyManager& theirDiploManager = ourDiploManager->otherCivDiplomacy();
    theirDiploManager.removeModifier(DiplomaticModifiers::EstablishedEmbassy);
    theirDiploManager.removeModifier(DiplomaticModifiers::ReceivedEmbassy);
    theirDiploManager.removeModifier(DiplomaticModifiers::SharedEmbassies);
}

bool DiplomacyFunctions::canSignDeclarationOfFriendshipWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    const DiplomacyManager* diplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (diplo == nullptr) return false;
    return resolveIsMajor(otherCiv, hooks) &&
           !resolveIsAtWarWith(otherCiv, civ, hooks) &&
           !diplo->hasFlag(DiplomacyFlags::Denunciation) &&
           !diplo->hasFlag(DiplomacyFlags::DeclarationOfFriendship);
}

bool DiplomacyFunctions::canSignResearchAgreement() const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (!resolveIsMajor(civ, hooks)) return false;
    if (!resolveCivHasUnique(
            civ, models::ruleset::unique::UniqueType::EnablesResearchAgreements, hooks)) {
        return false;
    }
    const managers::TechManager* techMgr = resolveTechManagerConst(civ, hooks);
    if (techMgr != nullptr && techMgr->allTechsAreResearched()) return false;
    return true;
}

bool DiplomacyFunctions::canSignResearchAgreementNoCostWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    const DiplomacyManager* ourDiploManager = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (ourDiploManager == nullptr) return false;
    return canSignResearchAgreement() &&
           resolveDiplomacyFunctionsConst(otherCiv, hooks).canSignResearchAgreement() &&
           meetsEmbassyRequirementFor(otherCiv) &&
           ourDiploManager->hasFlag(DiplomacyFlags::DeclarationOfFriendship) &&
           !ourDiploManager->hasFlag(DiplomacyFlags::ResearchAgreement) &&
           !ourDiploManager->otherCivDiplomacy().hasFlag(DiplomacyFlags::ResearchAgreement);
}

bool DiplomacyFunctions::canSignResearchAgreementWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const int cost = getResearchAgreementCost(otherCiv);
    return canSignResearchAgreementNoCostWith(otherCiv) &&
           resolveCivGold(getCivInfo(), hooks) >= cost &&
           resolveCivGold(otherCiv, hooks) >= cost;
}

int DiplomacyFunctions::getResearchAgreementCost(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    static const models::ruleset::tech::Era kDefaultEra;
    const models::ruleset::tech::Era& ourEra =
        (hooks.getCivEra && hooks.getCivEra(civ) != nullptr) ? *hooks.getCivEra(civ) : kDefaultEra;
    const models::ruleset::tech::Era& theirEra =
        (hooks.getCivEra && hooks.getCivEra(otherCiv) != nullptr) ? *hooks.getCivEra(otherCiv)
                                                                  : kDefaultEra;
    const int baseCost = std::max(ourEra.researchAgreementCost, theirEra.researchAgreementCost);
    return static_cast<int>(
        static_cast<float>(baseCost) * resolveCivSpeed(civ, hooks).goldCostModifier);
}

bool DiplomacyFunctions::canSignDefensivePact() const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (!resolveIsMajor(civ, hooks)) return false;
    if (!resolveCivHasUnique(
            civ, models::ruleset::unique::UniqueType::EnablesDefensivePacts, hooks)) {
        return false;
    }
    return true;
}

bool DiplomacyFunctions::canSignDefensivePactWith(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    const DiplomacyManager* ourDiplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (ourDiplo == nullptr) return false;
    return canSignDefensivePact() &&
           resolveDiplomacyFunctionsConst(otherCiv, hooks).canSignDefensivePact() &&
           meetsEmbassyRequirementFor(otherCiv) &&
           ourDiplo->hasFlag(DiplomacyFlags::DeclarationOfFriendship) &&
           !ourDiplo->hasFlag(DiplomacyFlags::DefensivePact) &&
           !ourDiplo->otherCivDiplomacy().hasFlag(DiplomacyFlags::DefensivePact) &&
           ourDiplo->diplomaticStatus != DiplomaticStatus::DefensivePact;
}

bool DiplomacyFunctions::canPassThroughTiles(const Civilization& otherCiv) const {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const Civilization& civ = getCivInfo();
    if (&otherCiv == &civ) return true;
    if (resolveIsBarbarian(otherCiv, hooks)) return true;
    if (resolveIsBarbarian(civ, hooks)) {
        if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
            if (resolveGameInfoTurns(*gi, hooks) >=
                resolveGameInfoDifficulty(*gi, hooks).turnBarbariansCanEnterPlayerTiles) {
                return true;
            }
        }
    }
    const DiplomacyManager* diplo = resolveDiplomacyManager(civ, otherCiv, hooks);
    if (diplo != nullptr &&
        (diplo->hasOpenBorders || diplo->diplomaticStatus == DiplomaticStatus::War)) {
        return true;
    }
    // Players can always pass through city-state tiles.
    if (!resolveIsAIOrAutoPlaying(civ, hooks) && resolveIsCityState(otherCiv, hooks)) {
        return true;
    }
    // AI majors can pass through the tiles of city-states that consider them friends, as in Civ V.
    if (resolveIsCityState(otherCiv, hooks) && !resolveIsCityState(civ, hooks)) {
        const DiplomacyManager* otherDiplo = resolveDiplomacyManager(otherCiv, civ, hooks);
        if (otherDiplo != nullptr && otherDiplo->isConsideredFriendlyTerritory()) {
            return true;
        }
    }
    return false;
}

} // namespace unciv::logic::civilization::diplomacy
