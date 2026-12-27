#include "unciv/logic/civilization/diplomacy/DeclareWar.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace unciv::logic::civilization::diplomacy {

namespace {

constexpr std::string_view kConstDefensivePact = "Defensive Pact";

std::size_t warTypeIndex(WarType warType) {
    const int raw = static_cast<int>(warType);
    if (raw < 0 || raw >= static_cast<int>(WAR_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid WarType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, WAR_TYPE_COUNT>& warTypeNamesTable() {
    static const std::array<std::string, WAR_TYPE_COUNT> kNames = {
        "DirectWar",
        "CityStateAllianceWar",
        "DefensivePactWar",
        "JoinWar",
        "TeamWar",
        "ProtectedCityStateWar",
        "AlliedCityStateWar"
    };
    return kNames;
}

const std::unordered_map<std::string, WarType>& warTypeMap() {
    static const std::unordered_map<std::string, WarType> kMap = [] {
        std::unordered_map<std::string, WarType> map;
        map.reserve(WAR_TYPE_COUNT);
        const auto& entries = WarTypeUtil::entries();
        const auto& names = warTypeNamesTable();
        for (std::size_t i = 0; i < WAR_TYPE_COUNT; ++i) {
            map.emplace(names[i], entries[i]);
        }
        return map;
    }();
    return kMap;
}

GameInfo* resolveCivGameInfo(const Civilization& civ,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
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

models::ruleset::unique::GameContext resolveCivState(const Civilization& civ,
                                                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivState) return hooks.getCivState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivState) return h.getCivState(civ);
    return models::ruleset::unique::GameContext(const_cast<Civilization*>(&civ));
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
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.isCivCityState) {
        return h.isCivCityState(civ);
    }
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

bool resolveCivKnows(const Civilization& civ,
                     const Civilization& other,
                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.civKnowsCiv) return hooks.civKnowsCiv(civ, other);
    if (const auto h = city::City::getRuntimeHooks(); h.civKnowsCiv) return h.civKnowsCiv(civ, other);
    return false;
}

std::vector<Civilization*> resolveKnownCivs(const Civilization& civ,
                                            const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivKnownCivs) return hooks.getCivKnownCivs(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivKnownCivs) return h.getCivKnownCivs(civ);
    return {};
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

const models::ruleset::nation::Personality& resolvePersonality(
    const Civilization& civ,
    const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivPersonality) {
        if (const auto* p = hooks.getCivPersonality(civ)) return *p;
    }
    if (const auto h = trade::TradeRequest::getRuntimeHooks(); h.getCivPersonality) {
        if (const auto* p = h.getCivPersonality(civ)) return *p;
    }
    return models::ruleset::nation::Personality::neutralPersonality();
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

bool resolveCivMatchesFilter(const Civilization& civ,
                             std::string_view filter,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.civMatchesFilter) return hooks.civMatchesFilter(civ, filter, state, true);
    if (const auto h = city::City::getRuntimeHooks(); h.civMatchesFilter) {
        return h.civMatchesFilter(civ, filter, state, true);
    }
    return false;
}

std::vector<const models::ruleset::unique::Unique*> resolveTriggeredUniques(
    const Civilization& civ,
    models::ruleset::unique::UniqueType trigger,
    const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
    const DiplomacyManager::RuntimeHooks& hooks) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.getCivTriggeredUniques) {
        return hooks.getCivTriggeredUniques(civ, trigger, state, triggerFilter);
    }
    if (const auto h = city::City::getRuntimeHooks(); h.getCivTriggeredUniques) {
        return h.getCivTriggeredUniques(civ, trigger, state, triggerFilter);
    }
    return {};
}

CityStateFunctions resolveCityStateFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCityStateFunctions) {
        if (auto* csf = hooks.getCivCityStateFunctions(civ)) return *csf;
    }
    return CityStateFunctions(civ);
}

DiplomacyFunctions resolveDiplomacyFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyFunctions) {
        if (auto* df = hooks.getCivDiplomacyFunctions(civ)) return *df;
    }
    return DiplomacyFunctions(civ);
}

void removeFirstDefensivePactTrade(std::vector<trade::Trade>& tradesList) {
    const auto it = std::find_if(tradesList.begin(), tradesList.end(), [](const trade::Trade& t) {
        return std::any_of(t.ourOffers.begin(), t.ourOffers.end(), [](const trade::TradeOffer& o) {
            return o.name == kConstDefensivePact;
        });
    });
    if (it != tradesList.end()) {
        tradesList.erase(it);
    }
}

} // namespace

// ============================================================================
// WarTypeUtil
// ============================================================================

const std::array<WarType, WAR_TYPE_COUNT>& WarTypeUtil::entries() {
    static const std::array<WarType, WAR_TYPE_COUNT> kEntries = {
        WarType::DirectWar,
        WarType::CityStateAllianceWar,
        WarType::DefensivePactWar,
        WarType::JoinWar,
        WarType::TeamWar,
        WarType::ProtectedCityStateWar,
        WarType::AlliedCityStateWar
    };
    return kEntries;
}

const std::array<WarType, WAR_TYPE_COUNT>& WarTypeUtil::values() {
    return entries();
}

const std::string& WarTypeUtil::name(WarType warType) {
    return warTypeNamesTable()[warTypeIndex(warType)];
}

int WarTypeUtil::ordinal(WarType warType) {
    return static_cast<int>(warTypeIndex(warType));
}

WarType WarTypeUtil::valueOf(std::string_view warTypeName) {
    const auto parsed = safeValueOf(warTypeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::WarType." +
            std::string(warTypeName));
    }
    return *parsed;
}

std::optional<WarType> WarTypeUtil::safeValueOf(std::string_view warTypeName) {
    const auto& map = warTypeMap();
    const auto it = map.find(std::string(warTypeName));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

bool WarTypeUtil::isValid(std::string_view warTypeName) {
    return safeValueOf(warTypeName).has_value();
}

const gdx::OrderedSet<std::string>& WarTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : warTypeNamesTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json WarTypeUtil::toJson(WarType warType) {
    return nlohmann::json(name(warType));
}

WarType WarTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for WarType");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& warTypeName(WarType warType) {
    return WarTypeUtil::name(warType);
}

int warTypeOrdinal(WarType warType) {
    return WarTypeUtil::ordinal(warType);
}

WarType warTypeValueOf(std::string_view warTypeName) {
    return WarTypeUtil::valueOf(warTypeName);
}

std::optional<WarType> warTypeSafeValueOf(std::string_view warTypeName) {
    return WarTypeUtil::safeValueOf(warTypeName);
}

std::ostream& operator<<(std::ostream& os, WarType warType) {
    return os << WarTypeUtil::name(warType);
}

void to_json(nlohmann::json& j, WarType warType) {
    j = WarTypeUtil::toJson(warType);
}

void from_json(const nlohmann::json& j, WarType& warType) {
    warType = WarTypeUtil::fromJson(j);
}

// ============================================================================
// DeclareWar
// ============================================================================

void DeclareWar::declareWar(DiplomacyManager& diplomacyManager,
                            const DeclareWarReason& declareWarReason) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& otherCiv = diplomacyManager.otherCiv();
    DiplomacyManager& otherCivDiplomacy = diplomacyManager.otherCivDiplomacy();

    if (resolveIsCityState(otherCiv, hooks) && declareWarReason.warType == WarType::DirectWar) {
        handleCityStateDirectAttack(diplomacyManager);
    }

    notifyOfWar(diplomacyManager, declareWarReason);

    onWarDeclared(diplomacyManager, true, declareWarReason.warType);
    onWarDeclared(otherCivDiplomacy, false, declareWarReason.warType);

    changeOpinions(diplomacyManager, declareWarReason);

    breakTreaties(diplomacyManager);

    triggerUniques(otherCiv, civInfo);
}

void DeclareWar::triggerUniques(Civilization& otherCiv, Civilization& warDeclarerCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();

    for (const auto* unique : resolveTriggeredUniques(
             warDeclarerCiv,
             models::ruleset::unique::UniqueType::TriggerUponDeclaringWarFiltered,
             [&otherCiv, &hooks](const models::ruleset::unique::Unique& u) {
                 return !u.params.empty() && resolveCivMatchesFilter(otherCiv, u.params[0], hooks);
             },
             hooks)) {
        if (unique != nullptr) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(*unique, warDeclarerCiv);
        }
    }

    for (const auto* unique : resolveTriggeredUniques(
             otherCiv,
             models::ruleset::unique::UniqueType::TriggerUponBeingDeclaredWarUpon,
             [&warDeclarerCiv, &hooks](const models::ruleset::unique::Unique& u) {
                 return !u.params.empty() &&
                        resolveCivMatchesFilter(warDeclarerCiv, u.params[0], hooks);
             },
             hooks)) {
        if (unique != nullptr) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(*unique, otherCiv);
        }
    }

    for (const auto* unique : resolveTriggeredUniques(
             warDeclarerCiv,
             models::ruleset::unique::UniqueType::TriggerUponEnteringWar,
             [&otherCiv, &hooks](const models::ruleset::unique::Unique& u) {
                 return !u.params.empty() && resolveCivMatchesFilter(otherCiv, u.params[0], hooks);
             },
             hooks)) {
        if (unique != nullptr) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(*unique, warDeclarerCiv);
        }
    }

    for (const auto* unique : resolveTriggeredUniques(
             otherCiv,
             models::ruleset::unique::UniqueType::TriggerUponEnteringWar,
             [&warDeclarerCiv, &hooks](const models::ruleset::unique::Unique& u) {
                 return !u.params.empty() &&
                        resolveCivMatchesFilter(warDeclarerCiv, u.params[0], hooks);
             },
             hooks)) {
        if (unique != nullptr) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(*unique, otherCiv);
        }
    }
}

void DeclareWar::handleCityStateDirectAttack(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& otherCiv = diplomacyManager.otherCiv();
    DiplomacyManager& otherCivDiplomacy = diplomacyManager.otherCivDiplomacy();

    otherCivDiplomacy.setInfluence(-60.0f);
    if (hooks.incrementCivNumMinorCivsAttacked) {
        hooks.incrementCivNumMinorCivsAttacked(civInfo, 1);
    }
    resolveCityStateFunctions(otherCiv, hooks).cityStateAttacked(civInfo);

    // Attacking your own ally inflicts extra influence and diplomatic penalties.
    if (hooks.getCivAllyCiv && hooks.getCivAllyCiv(otherCiv) == &civInfo) {
        resolveCityStateFunctions(otherCiv, hooks).updateAllyCivForCityState();
        otherCivDiplomacy.setInfluence(-120.0f);
        for (Civilization* knownCiv : resolveKnownCivs(civInfo, hooks)) {
            if (knownCiv == nullptr) continue;
            if (DiplomacyManager* dm = resolveDiplomacyManager(*knownCiv, civInfo, hooks)) {
                dm->addModifier(DiplomaticModifiers::BetrayedDeclarationOfFriendship, -10.0f);
            }
        }
    }
}

void DeclareWar::notifyOfWar(DiplomacyManager& diplomacyManager,
                             const DeclareWarReason& declareWarReason) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& otherCiv = diplomacyManager.otherCiv();
    const std::string civName = resolveCivName(civInfo, hooks);
    const std::string otherName = resolveCivName(otherCiv, hooks);

    switch (declareWarReason.warType) {
        case WarType::DirectWar: {
            resolveAddPopupAlert(otherCiv, PopupAlert(AlertType::WarDeclaration, civName), hooks);

            resolveAddNotification(
                otherCiv,
                "[" + civName + "] has declared war on us!",
                {},
                NotificationCategory::Diplomacy,
                {otherName, NotificationIcon::War, civName},
                hooks);

            for (Civilization* thirdCiv : diplomacyManager.getCommonKnownCivsWithSpectators()) {
                if (thirdCiv == nullptr) continue;
                resolveAddNotification(
                    *thirdCiv,
                    "[" + civName + "] has declared war on [" + otherName + "]!",
                    {},
                    NotificationCategory::Diplomacy,
                    {otherName, NotificationIcon::War, civName},
                    hooks);
            }
            break;
        }
        case WarType::DefensivePactWar:
        case WarType::CityStateAllianceWar:
        case WarType::JoinWar:
        case WarType::ProtectedCityStateWar:
        case WarType::AlliedCityStateWar: {
            if (declareWarReason.allyCiv == nullptr) {
                throw std::invalid_argument("DeclareWarReason::allyCiv must not be null");
            }
            Civilization& allyCiv = *declareWarReason.allyCiv;
            const std::string allyName = resolveCivName(allyCiv, hooks);

            resolveAddPopupAlert(otherCiv, PopupAlert(AlertType::WarDeclaration, civName), hooks);
            Civilization& aggressor =
                (declareWarReason.warType == WarType::DefensivePactWar) ? otherCiv : civInfo;
            Civilization& defender =
                (declareWarReason.warType == WarType::DefensivePactWar) ? civInfo : otherCiv;
            const std::string aggressorName = resolveCivName(aggressor, hooks);
            const std::string defenderName = resolveCivName(defender, hooks);

            resolveAddNotification(
                defender,
                "[" + aggressorName + "] has joined [" + allyName + "] in the war against us!",
                {},
                NotificationCategory::Diplomacy,
                {defenderName, NotificationIcon::War, allyName, aggressorName},
                hooks);

            resolveAddNotification(
                aggressor,
                "We have joined [" + allyName + "] in the war against [" + defenderName + "]!",
                {},
                NotificationCategory::Diplomacy,
                {defenderName, NotificationIcon::War, allyName, aggressorName},
                hooks);

            for (Civilization* thirdCiv : diplomacyManager.getCommonKnownCivsWithSpectators()) {
                if (thirdCiv == nullptr || thirdCiv == &allyCiv) continue;
                resolveAddNotification(
                    *thirdCiv,
                    "[" + aggressorName + "] has joined [" + allyName + "] in the war against [" +
                        defenderName + "]!",
                    {},
                    NotificationCategory::Diplomacy,
                    {defenderName, NotificationIcon::War, allyName, aggressorName},
                    hooks);
            }

            resolveAddNotification(
                allyCiv,
                "[" + aggressorName + "] has joined us in the war against [" + defenderName + "]!",
                {},
                NotificationCategory::Diplomacy,
                {defenderName, NotificationIcon::War, allyName, aggressorName},
                hooks);
            break;
        }
        case WarType::TeamWar: {
            if (declareWarReason.allyCiv == nullptr) {
                throw std::invalid_argument("DeclareWarReason::allyCiv must not be null for TeamWar");
            }
            Civilization& allyCiv = *declareWarReason.allyCiv;

            // Send team war notifications only once regardless of which partner triggers first.
            if (const GameInfo* gi = resolveCivGameInfo(civInfo, hooks)) {
                const auto civs = resolveGameInfoCivs(*gi, hooks);
                const auto civIt = std::find(civs.begin(), civs.end(), &civInfo);
                const auto allyIt = std::find(civs.begin(), civs.end(), &allyCiv);
                const auto civIdx = (civIt == civs.end()) ? -1 : std::distance(civs.begin(), civIt);
                const auto allyIdx = (allyIt == civs.end()) ? -1 : std::distance(civs.begin(), allyIt);
                if (civIdx > allyIdx) return;
            }

            const std::string civId = resolveCivId(civInfo, hooks);
            const std::string allyId = resolveCivId(allyCiv, hooks);
            const std::string allyName = resolveCivName(allyCiv, hooks);

            resolveAddPopupAlert(otherCiv, PopupAlert(AlertType::WarDeclaration, civId), hooks);
            resolveAddPopupAlert(otherCiv, PopupAlert(AlertType::WarDeclaration, allyId), hooks);

            resolveAddNotification(
                civInfo,
                "You and [" + allyName + "] have declared war against [" + otherName + "]!",
                {},
                NotificationCategory::Diplomacy,
                {otherName, NotificationIcon::War, allyName, civName},
                hooks);

            resolveAddNotification(
                allyCiv,
                "You and [" + civName + "] have declared war against [" + otherName + "]!",
                {},
                NotificationCategory::Diplomacy,
                {otherName, NotificationIcon::War, civName, allyName},
                hooks);

            resolveAddNotification(
                otherCiv,
                "[" + civName + "] and [" + allyName + "] have declared war against us!",
                {},
                NotificationCategory::Diplomacy,
                {otherName, NotificationIcon::War, allyName, civName},
                hooks);

            for (Civilization* thirdCiv : diplomacyManager.getCommonKnownCivsWithSpectators()) {
                if (thirdCiv == nullptr || thirdCiv == &allyCiv) continue;
                resolveAddNotification(
                    *thirdCiv,
                    "[" + civName + "] and [" + allyName + "] have declared war against [" +
                        otherName + "]!",
                    {},
                    NotificationCategory::Diplomacy,
                    {otherName, NotificationIcon::War, allyName, civName},
                    hooks);
            }
            break;
        }
    }
}

void DeclareWar::onWarDeclared(DiplomacyManager& diplomacyManager,
                               bool isOffensiveWar,
                               WarType warType) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& civAtWarWith = diplomacyManager.otherCiv();
    const std::string otherName = resolveCivName(civAtWarWith, hooks);
    const std::string otherId = resolveCivId(civAtWarWith, hooks);

    // Cancel all trades.
    for (const auto& tradeItem : diplomacyManager.trades) {
        for (const auto& offer : tradeItem.theirOffers) {
            if (offer.duration > 0 && offer.name != kConstDefensivePact) {
                resolveAddNotification(
                    civInfo,
                    "[" + offer.name + "] from [" + otherName + "] has ended",
                    {std::make_shared<DiplomacyAction>(otherId, true)},
                    NotificationCategory::Trade,
                    {otherName, NotificationIcon::Trade},
                    hooks);
            }
        }
    }
    diplomacyManager.trades.clear();
    if (hooks.removeCivTradeRequestsFrom) {
        hooks.removeCivTradeRequestsFrom(civInfo, otherId);
    }

    // Must come *before* state is "at war" so units know they're not allowed in tiles without open borders anymore.
    diplomacyManager.updateHasOpenBorders();

    // If we attacked, then we need to end all of our defensive pacts according to Civ 5.
    if (isOffensiveWar) {
        removeDefensivePacts(diplomacyManager);
    }
    diplomacyManager.withCityStateBonusCacheUpdate([](DiplomacyManager& dm) {
        dm.diplomaticStatus = DiplomaticStatus::War;
    });

    if (DiplomacyManager* theirDiplomacy = resolveDiplomacyManager(civAtWarWith, civInfo, hooks)) {
        // If we broke our promise to not attack them.
        if (isOffensiveWar &&
            theirDiplomacy->hasFlag(DiplomacyFlags::AgreedToNotAttackUs) &&
            (warType == WarType::DirectWar || warType == WarType::JoinWar)) {
            theirDiplomacy->setFlag(
                DiplomacyFlags::MilitaryPresenceNearBorderOrAttackedUsDespitePromise,
                30,
                true);
        }
    }

    // Defensive pact chains are not allowed.
    if (resolveIsMajor(civInfo, hooks)) {
        if (!isOffensiveWar && warType != WarType::DefensivePactWar &&
            !resolveIsCityState(civAtWarWith, hooks)) {
            callInDefensivePactAllies(diplomacyManager);
        }
        callInCityStateAllies(diplomacyManager);
    }

    if (resolveIsCityState(civInfo, hooks)) {
        CityStateFunctions csf = resolveCityStateFunctions(civInfo, hooks);
        const auto protectors = csf.getProtectorCivs();
        if (std::find(protectors.begin(), protectors.end(), &civAtWarWith) != protectors.end()) {
            csf.removeProtectorCiv(civAtWarWith, true);
        }
    }

    const models::ruleset::Ruleset* ruleset = resolveCivRuleset(civInfo, hooks);
    const int minWarDuration = ruleset != nullptr
                                   ? ruleset->modOptions.constants.minimumWarDuration
                                   : models::ModConstants::defaults.minimumWarDuration;

    diplomacyManager.removeModifier(DiplomaticModifiers::YearsOfPeace);
    // AI won't propose peace for minimumWarDuration turns.
    diplomacyManager.setFlag(DiplomacyFlags::DeclinedPeace, minWarDuration);
    // A city-state joining its ally's war chose nothing, so neither side is held to the minimum war duration.
    // While the ally still fights, peace with the city-state stays blocked by the ally check.
    if (warType != WarType::CityStateAllianceWar) {
        // AI won't agree to trade for minimumWarDuration turns.
        diplomacyManager.setFlag(DiplomacyFlags::DeclaredWar, minWarDuration);
    }
    diplomacyManager.removeFlag(DiplomacyFlags::BorderConflict);

    // War results in removal of embassies for both sides.
    resolveDiplomacyFunctions(civInfo, hooks).removeEmbassies(civAtWarWith);
}

void DeclareWar::changeOpinions(DiplomacyManager& diplomacyManager,
                                const DeclareWarReason& declareWarReason) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& otherCiv = diplomacyManager.otherCiv();
    DiplomacyManager& otherCivDiplomacy = diplomacyManager.otherCivDiplomacy();
    const WarType warType = declareWarReason.warType;

    otherCivDiplomacy.addDiminishingModifier(DiplomaticModifiers::DeclaredWarOnUs, -20.0f);
    otherCivDiplomacy.removeModifier(DiplomaticModifiers::ReturnedCapturedUnits);

    // Apply warmongering.
    if (warType == WarType::DirectWar || warType == WarType::JoinWar || warType == WarType::TeamWar) {
        for (Civilization* thirdCiv : resolveKnownCivs(civInfo, hooks)) {
            if (thirdCiv == nullptr) continue;
            if (resolveIsAtWarWith(*thirdCiv, otherCiv, hooks)) continue;
            const DiplomacyManager* thirdWithOther =
                resolveDiplomacyManager(*thirdCiv, otherCiv, hooks);
            if (thirdWithOther != nullptr &&
                !thirdWithOther->isRelationshipLevelGT(RelationshipLevel::Competitor)) {
                continue;
            }
            if (thirdCiv == declareWarReason.allyCiv) continue;

            // Avoid stacking warmonger penalties when a defensive pact draws civs in.
            if (DiplomacyManager* thirdWithCiv = resolveDiplomacyManager(*thirdCiv, civInfo, hooks)) {
                thirdWithCiv->addModifier(DiplomaticModifiers::WarMongerer, -5.0f);
            }
        }
    }

    // Apply shared enemy modifiers.
    const float loyalFocus = resolvePersonality(civInfo, hooks)
                                 .modifierFocus(models::ruleset::nation::PersonalityValue::Loyal, 0.3f);
    for (Civilization* thirdCiv : diplomacyManager.getCommonKnownCivs()) {
        if (thirdCiv == nullptr) continue;
        if ((resolveIsAtWarWith(*thirdCiv, otherCiv, hooks) ||
             thirdCiv == declareWarReason.allyCiv) &&
            !resolveIsAtWarWith(*thirdCiv, civInfo, hooks)) {
            // Improve our relations.
            if (DiplomacyManager* thirdWithCiv = resolveDiplomacyManager(*thirdCiv, civInfo, hooks)) {
                if (resolveIsCityState(*thirdCiv, hooks)) {
                    addSharedEnemyInfluence(*thirdWithCiv);
                } else {
                    thirdWithCiv->addModifier(DiplomaticModifiers::SharedEnemy, 5.0f * loyalFocus);
                }
            }
        } else if (resolveIsAtWarWith(*thirdCiv, civInfo, hooks)) {
            // Improve their relations.
            if (DiplomacyManager* thirdWithOther =
                    resolveDiplomacyManager(*thirdCiv, otherCiv, hooks)) {
                if (resolveIsCityState(*thirdCiv, hooks)) {
                    addSharedEnemyInfluence(*thirdWithOther);
                } else {
                    thirdWithOther->addModifier(DiplomaticModifiers::SharedEnemy, 5.0f * loyalFocus);
                }
            }
        }
    }
}

void DeclareWar::addSharedEnemyInfluence(DiplomacyManager& cityStateDiplomacy) {
    const float roomBelowFriend = 30.0f - cityStateDiplomacy.rawInfluence();
    if (roomBelowFriend <= 0.0f) return;
    cityStateDiplomacy.addInfluence(std::min(10.0f, roomBelowFriend));
}

void DeclareWar::breakTreaties(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& otherCiv = diplomacyManager.otherCiv();
    DiplomacyManager& otherCivDiplomacy = diplomacyManager.otherCivDiplomacy();

    bool betrayedFriendship = false;
    bool betrayedDefensivePact = false;
    if (diplomacyManager.hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
        betrayedFriendship = true;
        diplomacyManager.removeFlag(DiplomacyFlags::DeclarationOfFriendship);
        otherCivDiplomacy.removeModifier(DiplomaticModifiers::DeclarationOfFriendship);
    }
    otherCivDiplomacy.removeFlag(DiplomacyFlags::DeclarationOfFriendship);

    if (diplomacyManager.hasFlag(DiplomacyFlags::DefensivePact)) {
        betrayedDefensivePact = true;
        diplomacyManager.removeFlag(DiplomacyFlags::DefensivePact);
        otherCivDiplomacy.removeModifier(DiplomaticModifiers::DefensivePact);
    }
    otherCivDiplomacy.removeFlag(DiplomacyFlags::DefensivePact);

    if (betrayedFriendship || betrayedDefensivePact) {
        for (Civilization* knownCiv : resolveKnownCivs(civInfo, hooks)) {
            if (knownCiv == nullptr) continue;
            DiplomacyManager* diploManager = resolveDiplomacyManager(*knownCiv, civInfo, hooks);
            if (diploManager == nullptr) continue;

            const float loyalFocus =
                resolvePersonality(*knownCiv, hooks)
                    .modifierFocus(models::ruleset::nation::PersonalityValue::Loyal, 0.3f);
            if (betrayedFriendship) {
                const float amount = (knownCiv == &otherCiv) ? -40.0f : -20.0f;
                diploManager->addModifier(
                    DiplomaticModifiers::BetrayedDeclarationOfFriendship, amount * loyalFocus);
            }
            if (betrayedDefensivePact) {
                // Note: this stacks with Declaration of Friendship.
                const float amount = (knownCiv == &otherCiv) ? -20.0f : -10.0f;
                diploManager->addModifier(
                    DiplomaticModifiers::BetrayedDefensivePact, amount * loyalFocus);
            }
            diploManager->removeModifier(DiplomaticModifiers::DeclaredFriendshipWithOurAllies);
            diploManager->removeModifier(DiplomaticModifiers::SignedDefensivePactWithOurAllies);
        }
    }

    if (diplomacyManager.hasFlag(DiplomacyFlags::ResearchAgreement)) {
        diplomacyManager.removeFlag(DiplomacyFlags::ResearchAgreement);
        diplomacyManager.totalOfScienceDuringRA = 0;
        otherCivDiplomacy.totalOfScienceDuringRA = 0;
    }
    otherCivDiplomacy.removeFlag(DiplomacyFlags::ResearchAgreement);

    // The other civ keeps any gifts we gave them, but we do not necessarily take away their gifts.
    otherCivDiplomacy.removeModifier(DiplomaticModifiers::GaveUsGifts);
}

void DeclareWar::removeDefensivePacts(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& civAtWarWith = diplomacyManager.otherCiv();
    const std::string civName = resolveCivName(civInfo, hooks);

    if (!hooks.getCivDiplomacyValues) return;
    const auto allDiplomacies = hooks.getCivDiplomacyValues(civInfo);

    for (DiplomacyManager* thirdPartyDiploManager : allDiplomacies) {
        if (thirdPartyDiploManager == nullptr) continue;
        if (thirdPartyDiploManager->diplomaticStatus != DiplomaticStatus::DefensivePact) continue;

        // Cancel the defensive pact functionality.
        thirdPartyDiploManager->diplomaticStatus = DiplomaticStatus::Peace;
        thirdPartyDiploManager->otherCivDiplomacy().diplomaticStatus = DiplomaticStatus::Peace;

        Civilization& thirdPartyOther = thirdPartyDiploManager->otherCiv();
        const std::string thirdPartyName = resolveCivName(thirdPartyOther, hooks);

        // Keep flags for civAtWarWith until breakTreaties processes BetrayedDefensivePact.
        if (&thirdPartyOther != &civAtWarWith) {
            removeFirstDefensivePactTrade(thirdPartyDiploManager->trades);
            removeFirstDefensivePactTrade(thirdPartyDiploManager->otherCivDiplomacy().trades);

            thirdPartyDiploManager->removeFlag(DiplomacyFlags::DefensivePact);
            thirdPartyDiploManager->otherCivDiplomacy().removeFlag(DiplomacyFlags::DefensivePact);
        }

        for (Civilization* civ : thirdPartyDiploManager->getCommonKnownCivsWithSpectators()) {
            if (civ == nullptr) continue;
            resolveAddNotification(
                *civ,
                "[" + civName + "] cancelled their Defensive Pact with [" + thirdPartyName + "]!",
                {},
                NotificationCategory::Diplomacy,
                {civName, NotificationIcon::Diplomacy, thirdPartyName},
                hooks);
        }

        resolveAddNotification(
            thirdPartyOther,
            "[" + civName + "] cancelled their Defensive Pact with us!",
            {},
            NotificationCategory::Diplomacy,
            {civName, NotificationIcon::Diplomacy, thirdPartyName},
            hooks);

        resolveAddNotification(
            thirdPartyDiploManager->getCivInfo(),
            "We have cancelled our Defensive Pact with [" + thirdPartyName + "]!",
            {},
            NotificationCategory::Diplomacy,
            {NotificationIcon::Diplomacy, thirdPartyName},
            hooks);
    }
}

void DeclareWar::callInDefensivePactAllies(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& civAtWarWith = diplomacyManager.otherCiv();

    if (!hooks.getCivDiplomacyValues) return;
    std::vector<DiplomacyManager*> matchingPacts;
    for (DiplomacyManager* ourDipManager : hooks.getCivDiplomacyValues(civInfo)) {
        if (ourDipManager == nullptr) continue;
        if (ourDipManager->diplomaticStatus == DiplomaticStatus::DefensivePact &&
            !resolveIsDefeated(ourDipManager->otherCiv(), hooks) &&
            !resolveIsAtWarWith(ourDipManager->otherCiv(), civAtWarWith, hooks)) {
            matchingPacts.push_back(ourDipManager);
        }
    }

    for (DiplomacyManager* ourDefensivePact : matchingPacts) {
        Civilization& ally = ourDefensivePact->otherCiv();
        if (!resolveCivKnows(civAtWarWith, ally, hooks)) {
            resolveDiplomacyFunctions(civAtWarWith, hooks).makeCivilizationsMeet(ally, true);
        }
        // Have the aggressor declare war on the ally.
        if (DiplomacyManager* dm = resolveDiplomacyManager(civAtWarWith, ally, hooks)) {
            dm->declareWar(DeclareWarReason(WarType::DefensivePactWar, &civInfo));
        }
    }
}

void DeclareWar::callInCityStateAllies(DiplomacyManager& diplomacyManager) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    Civilization& civInfo = diplomacyManager.getCivInfo();
    Civilization& civAtWarWith = diplomacyManager.otherCiv();

    std::vector<Civilization*> alliedCityStates;
    for (Civilization* candidate : resolveKnownCivs(civInfo, hooks)) {
        if (candidate != nullptr && resolveIsCityState(*candidate, hooks) &&
            hooks.getCivAllyCiv && hooks.getCivAllyCiv(*candidate) == &civInfo) {
            alliedCityStates.push_back(candidate);
        }
    }

    for (Civilization* thirdCiv : alliedCityStates) {
        if (resolveIsAtWarWith(*thirdCiv, civAtWarWith, hooks)) continue;
        if (!resolveCivKnows(*thirdCiv, civAtWarWith, hooks)) {
            // Our city-state ally has not met them yet, so they have to meet first.
            resolveDiplomacyFunctions(*thirdCiv, hooks).makeCivilizationsMeet(civAtWarWith, true);
        }
        if (DiplomacyManager* dm = resolveDiplomacyManager(*thirdCiv, civAtWarWith, hooks)) {
            dm->declareWar(DeclareWarReason(WarType::CityStateAllianceWar, &civInfo));
        }
    }
}

} // namespace unciv::logic::civilization::diplomacy
