#include "unciv/logic/civilization/PopupAlert.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Speed.hpp"

#include <limits>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization {

namespace {

// Canonical string constants mirroring com.unciv.Constants
constexpr const char* kConstClose = "Close";
constexpr const char* kConstYes = "Yes";
constexpr const char* kConstNo = "No";

// Canonical diplomacy enum names mirroring DiplomacyFlags / DiplomaticModifiers / WarType
constexpr const char* kFlagDeclinedDeclarationOfFriendship = "DeclinedDeclarationOfFriendship";
constexpr const char* kModifierReturnedCapturedUnits = "ReturnedCapturedUnits";
constexpr const char* kWarTypeProtectedCityStateWar = "ProtectedCityStateWar";
constexpr const char* kWarTypeAlliedCityStateWar = "AlliedCityStateWar";

std::mutex& popupAlertHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

PopupAlert::RuntimeHooks& popupAlertHooksSlot() {
    static PopupAlert::RuntimeHooks hooks;
    return hooks;
}

PopupAlert::RuntimeHooks currentPopupAlertHooks() {
    std::lock_guard<std::mutex> lock(popupAlertHooksMutex());
    return popupAlertHooksSlot();
}

std::size_t alertTypeIndex(AlertType alertType) {
    const int raw = static_cast<int>(alertType);
    if (raw < 0 || raw >= static_cast<int>(ALERT_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid AlertType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, ALERT_TYPE_COUNT>& alertNameTable() {
    static const std::array<std::string, ALERT_TYPE_COUNT> kNames = {
        "Defeated",
        "WonderBuilt",
        "TechResearched",
        "WarDeclaration",
        "FirstContact",
        "CityConquered",
        "CityTraded",
        "BorderConflict",
        "TilesStolen",
        "DemandToStopSettlingCitiesNear",
        "CitySettledNearOtherCivDespiteOurPromise",
        "DemandToStopSpreadingReligion",
        "ReligionSpreadDespiteOurPromise",
        "DemandToStopSpyingOnUs",
        "SpyingOnUsDespiteOurPromise",
        "DemandToNotAttackUs",
        "AttackedUsDespitePromise",
        "AcceptingDemand",
        "RejectingDemand",
        "GoldenAge",
        "DeclarationOfFriendship",
        "StartIntro",
        "DiplomaticMarriage",
        "BulliedProtectedMinor",
        "AttackedProtectedMinor",
        "AttackedAllyMinor",
        "RecapturedCivilian",
        "GameHasBeenWon",
        "Event",
        "Denounced"
    };
    return kNames;
}

const std::unordered_map<std::string, AlertType>& alertValuesAsMap() {
    static const std::unordered_map<std::string, AlertType> kMap = [] {
        std::unordered_map<std::string, AlertType> map;
        map.reserve(ALERT_TYPE_COUNT);
        const auto& entries = AlertTypeUtil::entries();
        const auto& names = alertNameTable();
        for (std::size_t i = 0; i < ALERT_TYPE_COUNT; ++i) {
            map.emplace(names[i], entries[i]);
        }
        return map;
    }();
    return kMap;
}

std::string resolveCivName(const PopupAlert::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    return {};
}

std::string resolveCivId(const PopupAlert::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto actionHooks = NotificationAction::getRuntimeHooks();
    if (actionHooks.getCivId) {
        return actionHooks.getCivId(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    return {};
}

bool resolveIsCityState(const PopupAlert::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCityState) {
        return hooks.isCityState(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    return false;
}

bool resolveIsMajorCiv(const PopupAlert::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isMajorCiv) {
        return hooks.isMajorCiv(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    return false;
}

bool resolveIsAtWarWith(const PopupAlert::RuntimeHooks& hooks,
                        const Civilization& civ,
                        const Civilization& otherCiv) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, otherCiv);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, otherCiv);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const PopupAlert::RuntimeHooks& hooks,
                                          const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    return {};
}

const map::tile::Tile* resolveCityCenterTile(const PopupAlert::RuntimeHooks& hooks,
                                             const city::City& cityObj) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(cityObj);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(cityObj);
    }
    return nullptr;
}

map::HexCoord resolveCityLocation(const PopupAlert::RuntimeHooks& hooks,
                                  const city::City& cityObj) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(cityObj);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityLocation) {
        return tileHooks.getCityLocation(cityObj);
    }
    return map::HexCoord::Zero;
}

std::pair<std::string, std::string> defaultDemandTexts(AlertType alertType) {
    // Exact button strings mirroring com.unciv.logic.civilization.diplomacy.Demand
    switch (alertType) {
        case AlertType::DemandToStopSpyingOnUs:
            return {
                "We see our people are not welcome in your lands... we will take our attention elsewhere.",
                "I'll do what's necessary for my empire to survive."
            };
        case AlertType::DemandToStopSpreadingReligion:
            return {
                "Very well, we shall spread our faith elsewhere.",
                "We shall do as we please."
            };
        case AlertType::DemandToStopSettlingCitiesNear:
            return {
                "Very well, we shall look for new lands to settle.",
                "We shall do as we please."
            };
        case AlertType::DemandToNotAttackUs:
            return {
                "Do not worry. Our soldiers are merely passing by.",
                "Our military stands ready to finish what diplomacy could not! (DECLARE WAR)"
            };
        default:
            throw std::invalid_argument("AlertType is not a Demand alert: " +
                                        AlertTypeUtil::name(alertType));
    }
}

PopupAlert::ActionMap demandActions(AlertType alertType,
                                    const PopupAlert& popupAlert,
                                    Civilization& civ,
                                    const PopupAlert::RuntimeHooks& hooks) {
    Civilization* otherCiv = hooks.getCivilizationByName
        ? hooks.getCivilizationByName(civ, popupAlert.value)
        : nullptr;
    diplomacy::DiplomacyManager* diploManager = (otherCiv != nullptr && hooks.getDiplomacyManager)
        ? hooks.getDiplomacyManager(civ, *otherCiv)
        : nullptr;

    std::pair<std::string, std::string> texts = defaultDemandTexts(alertType);
    if (hooks.getDemandTexts) {
        if (auto overridden = hooks.getDemandTexts(alertType)) {
            texts = std::move(*overridden);
        }
    }

    PopupAlert::ActionMap actions;
    actions.insertOrAssign(texts.first, [diploManager, alertType, hooks]() {
        if (diploManager != nullptr && hooks.agreeToDemand) {
            hooks.agreeToDemand(*diploManager, alertType);
        }
    });
    actions.insertOrAssign(texts.second, [diploManager, alertType, hooks]() {
        if (diploManager != nullptr) {
            if (hooks.refuseDemand) {
                hooks.refuseDemand(*diploManager, alertType);
            }
            if (alertType == AlertType::DemandToNotAttackUs && hooks.declareWar) {
                hooks.declareWar(*diploManager);
            }
        }
    });
    return actions;
}

PopupAlert::ActionMap bulliedOrAttackedActions(const PopupAlert& popupAlert,
                                               Civilization& civ,
                                               const char* warTypeName,
                                               const PopupAlert::RuntimeHooks& hooks) {
    const std::vector<std::string> involvedCivs = gdx::str::split(popupAlert.value, '@');
    if (involvedCivs.size() < 2) {
        return {};
    }

    Civilization* bullyOrAttacker = hooks.getCivilizationByName
        ? hooks.getCivilizationByName(civ, involvedCivs[0])
        : nullptr;
    Civilization* cityState = hooks.getCivilizationByName
        ? hooks.getCivilizationByName(civ, involvedCivs[1])
        : nullptr;
    diplomacy::DiplomacyManager* diploManager =
        (bullyOrAttacker != nullptr && hooks.getDiplomacyManager)
            ? hooks.getDiplomacyManager(civ, *bullyOrAttacker)
            : nullptr;

    PopupAlert::ActionMap actions;
    const bool alreadyAtWar =
        bullyOrAttacker != nullptr && resolveIsAtWarWith(hooks, civ, *bullyOrAttacker);
    if (!alreadyAtWar) {
        const std::string warTypeStr(warTypeName);
        actions.insertOrAssign("THIS MEANS WAR!",
                               [diploManager, cityState, warTypeStr, hooks]() {
                                   if (diploManager != nullptr && cityState != nullptr &&
                                       hooks.declareWarForCityState) {
                                       hooks.declareWarForCityState(*diploManager, *cityState,
                                                                    warTypeStr);
                                   }
                               });
    }

    actions.insertOrAssign("You'll pay for this!", [diploManager, hooks]() {
        if (diploManager != nullptr && hooks.sideWithCityState) {
            hooks.sideWithCityState(*diploManager);
        }
    });

    actions.insertOrAssign("Very well.", [&civ, cityState, hooks]() {
        if (cityState == nullptr) {
            return;
        }
        const std::string cityStateName = resolveCivName(hooks, *cityState);
        std::vector<std::shared_ptr<NotificationAction>> notifActions;
        if (hooks.getCityStateNotificationActions) {
            notifActions = hooks.getCityStateNotificationActions(*cityState);
        }
        if (hooks.addCivNotification) {
            hooks.addCivNotification(
                civ,
                "You have broken your Pledge to Protect [" + cityStateName + "]!",
                notifActions,
                NotificationCategory::Diplomacy,
                {cityStateName});
        }
        if (hooks.removeCityStateProtector) {
            hooks.removeCityStateProtector(*cityState, civ, /*forced=*/true);
        }
    });

    return actions;
}

} // namespace

// ============================================================================
// PopupAlert
// ============================================================================

PopupAlert::ActionMap PopupAlert::getActions(Civilization& civ) const {
    return AlertTypeUtil::getActions(type, *this, civ);
}

bool PopupAlert::noActionRequired() const noexcept {
    return AlertTypeUtil::noActionRequired(type);
}

nlohmann::json PopupAlert::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    obj["type"] = AlertTypeUtil::name(type);
    obj["value"] = value;
    return obj;
}

PopupAlert PopupAlert::fromJson(const nlohmann::json& j) {
    PopupAlert alert;
    if (!j.is_object()) {
        return alert;
    }
    if (j.contains("type")) {
        alert.type = AlertTypeUtil::fromJson(j.at("type"));
    }
    if (j.contains("value")) {
        const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j.at("value"));
        if (unwrapped.is_string()) {
            alert.value = unwrapped.get<std::string>();
        }
    }
    return alert;
}

void PopupAlert::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(popupAlertHooksMutex());
    popupAlertHooksSlot() = std::move(hooks);
}

PopupAlert::RuntimeHooks PopupAlert::getRuntimeHooks() {
    return currentPopupAlertHooks();
}

void PopupAlert::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(popupAlertHooksMutex());
    popupAlertHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// AlertTypeUtil
// ============================================================================

const std::array<AlertType, ALERT_TYPE_COUNT>& AlertTypeUtil::entries() {
    static const std::array<AlertType, ALERT_TYPE_COUNT> kEntries = {
        AlertType::Defeated,
        AlertType::WonderBuilt,
        AlertType::TechResearched,
        AlertType::WarDeclaration,
        AlertType::FirstContact,
        AlertType::CityConquered,
        AlertType::CityTraded,
        AlertType::BorderConflict,
        AlertType::TilesStolen,
        AlertType::DemandToStopSettlingCitiesNear,
        AlertType::CitySettledNearOtherCivDespiteOurPromise,
        AlertType::DemandToStopSpreadingReligion,
        AlertType::ReligionSpreadDespiteOurPromise,
        AlertType::DemandToStopSpyingOnUs,
        AlertType::SpyingOnUsDespiteOurPromise,
        AlertType::DemandToNotAttackUs,
        AlertType::AttackedUsDespitePromise,
        AlertType::AcceptingDemand,
        AlertType::RejectingDemand,
        AlertType::GoldenAge,
        AlertType::DeclarationOfFriendship,
        AlertType::StartIntro,
        AlertType::DiplomaticMarriage,
        AlertType::BulliedProtectedMinor,
        AlertType::AttackedProtectedMinor,
        AlertType::AttackedAllyMinor,
        AlertType::RecapturedCivilian,
        AlertType::GameHasBeenWon,
        AlertType::Event,
        AlertType::Denounced
    };
    return kEntries;
}

const std::array<AlertType, ALERT_TYPE_COUNT>& AlertTypeUtil::values() {
    return entries();
}

const std::string& AlertTypeUtil::name(AlertType alertType) {
    return alertNameTable()[alertTypeIndex(alertType)];
}

int AlertTypeUtil::ordinal(AlertType alertType) {
    return static_cast<int>(alertTypeIndex(alertType));
}

bool AlertTypeUtil::noActionRequired(AlertType alertType) noexcept {
    switch (alertType) {
        case AlertType::Defeated:
        case AlertType::WonderBuilt:
        case AlertType::TechResearched:
        case AlertType::WarDeclaration:
        case AlertType::FirstContact:
        case AlertType::BorderConflict:
        case AlertType::TilesStolen:
        case AlertType::CitySettledNearOtherCivDespiteOurPromise:
        case AlertType::ReligionSpreadDespiteOurPromise:
        case AlertType::SpyingOnUsDespiteOurPromise:
        case AlertType::AttackedUsDespitePromise:
        case AlertType::AcceptingDemand:
        case AlertType::RejectingDemand:
        case AlertType::GoldenAge:
        case AlertType::StartIntro:
        case AlertType::Event:
            return true;

        case AlertType::CityConquered:
        case AlertType::CityTraded:
        case AlertType::DemandToStopSettlingCitiesNear:
        case AlertType::DemandToStopSpreadingReligion:
        case AlertType::DemandToStopSpyingOnUs:
        case AlertType::DemandToNotAttackUs:
        case AlertType::DeclarationOfFriendship:
        case AlertType::DiplomaticMarriage:
        case AlertType::BulliedProtectedMinor:
        case AlertType::AttackedProtectedMinor:
        case AlertType::AttackedAllyMinor:
        case AlertType::RecapturedCivilian:
        case AlertType::GameHasBeenWon:
        case AlertType::Denounced:
            return false;
    }
    return false;
}

PopupAlert::ActionMap AlertTypeUtil::getActions(AlertType alertType,
                                                const PopupAlert& popupAlert,
                                                Civilization& civ) {
    const PopupAlert::RuntimeHooks hooks = currentPopupAlertHooks();
    const auto noop = []() {};

    switch (alertType) {
        case AlertType::Defeated: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("Farewell.", noop);
            return actions;
        }
        case AlertType::WonderBuilt:
        case AlertType::TechResearched:
        case AlertType::TilesStolen:
        case AlertType::GoldenAge:
        case AlertType::Event: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign(kConstClose, noop);
            return actions;
        }
        case AlertType::WarDeclaration:
        case AlertType::RejectingDemand: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("You'll pay for this!", noop);
            actions.insertOrAssign("Very well.", noop);
            return actions;
        }
        case AlertType::FirstContact: {
            Civilization* otherCiv = hooks.getCivilizationByName
                ? hooks.getCivilizationByName(civ, popupAlert.value)
                : nullptr;
            PopupAlert::ActionMap actions;
            if (otherCiv != nullptr && resolveIsCityState(hooks, *otherCiv)) {
                actions.insertOrAssign("Excellent!", noop);
            } else {
                actions.insertOrAssign("A pleasure to meet you.", noop);
            }
            return actions;
        }
        case AlertType::CityConquered: {
            city::City* cityObj = hooks.getCityById
                ? hooks.getCityById(civ, popupAlert.value)
                : nullptr;
            if (cityObj == nullptr) {
                return {};
            }
            PopupAlert::ActionMap actions;
            const bool isOCC = hooks.isOneCityChallenger && hooks.isOneCityChallenger(civ);
            if (isOCC) {
                actions.insertOrAssign("Destroy", [cityObj, hooks]() {
                    if (hooks.destroyCity) {
                        hooks.destroyCity(*cityObj, /*overrideSafeties=*/true);
                    }
                });
            } else {
                const bool mayAnnex = !(hooks.civHasUnique &&
                                        hooks.civHasUnique(
                                            civ,
                                            models::ruleset::unique::UniqueType::MayNotAnnexCities));
                if (mayAnnex) {
                    actions.insertOrAssign("Annex", [cityObj, &civ, hooks]() {
                        if (hooks.puppetCity) {
                            hooks.puppetCity(*cityObj, civ);
                        }
                        if (hooks.annexCity) {
                            hooks.annexCity(*cityObj);
                        }
                    });
                }
                actions.insertOrAssign("Puppet", [cityObj, &civ, hooks]() {
                    if (hooks.puppetCity) {
                        hooks.puppetCity(*cityObj, civ);
                    }
                });
                if (hooks.canCityBeDestroyed && hooks.canCityBeDestroyed(*cityObj, /*justCaptured=*/true)) {
                    actions.insertOrAssign("Raze", [cityObj, &civ, mayAnnex, hooks]() {
                        if (hooks.puppetCity) {
                            hooks.puppetCity(*cityObj, civ);
                        }
                        if (mayAnnex && hooks.annexCity) {
                            hooks.annexCity(*cityObj);
                        }
                        if (hooks.setCityBeingRazed) {
                            hooks.setCityBeingRazed(*cityObj, true);
                        }
                    });
                }
            }
            Civilization* foundingCiv = hooks.getCityFoundingCiv
                ? hooks.getCityFoundingCiv(*cityObj)
                : nullptr;
            if (foundingCiv != nullptr && !resolveIsAtWarWith(hooks, civ, *foundingCiv)) {
                const std::string foundingName = resolveCivName(hooks, *foundingCiv);
                actions.insertOrAssign(
                    "Liberate (city returns to [" + foundingName + "])",
                    [cityObj, &civ, hooks]() {
                        if (hooks.liberateCity) {
                            hooks.liberateCity(*cityObj, civ);
                        }
                    });
            }
            return actions;
        }
        case AlertType::CityTraded: {
            city::City* cityObj = hooks.getCityById
                ? hooks.getCityById(civ, popupAlert.value)
                : nullptr;
            PopupAlert::ActionMap actions;
            if (cityObj != nullptr) {
                Civilization* foundingCiv = hooks.getCityFoundingCiv
                    ? hooks.getCityFoundingCiv(*cityObj)
                    : nullptr;
                if (foundingCiv != nullptr && !resolveIsAtWarWith(hooks, civ, *foundingCiv)) {
                    const std::string foundingName = resolveCivName(hooks, *foundingCiv);
                    actions.insertOrAssign(
                        "Liberate (city returns to [" + foundingName + "])",
                        [cityObj, &civ, hooks]() {
                            if (hooks.liberateCity) {
                                hooks.liberateCity(*cityObj, civ);
                            }
                        });
                }
            }
            actions.insertOrAssign("Keep it", noop);
            return actions;
        }
        case AlertType::BorderConflict: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("Sorry.", noop);
            actions.insertOrAssign("Never!", noop);
            return actions;
        }
        case AlertType::DemandToStopSettlingCitiesNear:
        case AlertType::DemandToStopSpreadingReligion:
        case AlertType::DemandToStopSpyingOnUs:
        case AlertType::DemandToNotAttackUs:
            return demandActions(alertType, popupAlert, civ, hooks);

        case AlertType::CitySettledNearOtherCivDespiteOurPromise:
        case AlertType::ReligionSpreadDespiteOurPromise:
        case AlertType::SpyingOnUsDespiteOurPromise:
        case AlertType::AttackedUsDespitePromise:
        case AlertType::AcceptingDemand: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("Very well.", noop);
            return actions;
        }
        case AlertType::DeclarationOfFriendship: {
            Civilization* otherCiv = hooks.getCivilizationByName
                ? hooks.getCivilizationByName(civ, popupAlert.value)
                : nullptr;
            diplomacy::DiplomacyManager* diploManager =
                (otherCiv != nullptr && hooks.getDiplomacyManager)
                    ? hooks.getDiplomacyManager(civ, *otherCiv)
                    : nullptr;
            const int dealDuration = hooks.getSpeedDealDuration
                ? hooks.getSpeedDealDuration(civ)
                : models::ruleset::Speed::DEFAULT_DEAL_DURATION;
            const std::string civName = resolveCivName(hooks, civ);

            PopupAlert::ActionMap actions;
            actions.insertOrAssign(
                "Declare Friendship ([" + std::to_string(dealDuration) + "] turns)",
                [diploManager, otherCiv, civName, hooks]() {
                    if (diploManager != nullptr && hooks.signDeclarationOfFriendship) {
                        hooks.signDeclarationOfFriendship(*diploManager);
                    }
                    if (otherCiv != nullptr && hooks.addCivNotification) {
                        hooks.addCivNotification(
                            *otherCiv,
                            "We have signed a Declaration of Friendship with [" + civName + "]!",
                            {},
                            NotificationCategory::Diplomacy,
                            {NotificationIcon::Diplomacy, civName});
                    }
                });
            actions.insertOrAssign(
                "We are not interested.",
                [diploManager, otherCiv, civName, hooks]() {
                    if (diploManager != nullptr && hooks.setOtherCivDiplomacyFlag) {
                        hooks.setOtherCivDiplomacyFlag(
                            *diploManager, kFlagDeclinedDeclarationOfFriendship, 20);
                    }
                    if (otherCiv != nullptr && hooks.addCivNotification) {
                        hooks.addCivNotification(
                            *otherCiv,
                            "[" + civName + "] has denied our Declaration of Friendship!",
                            {},
                            NotificationCategory::Diplomacy,
                            {NotificationIcon::Diplomacy, civName});
                    }
                });
            return actions;
        }
        case AlertType::StartIntro: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("Let's begin!", noop);
            return actions;
        }
        case AlertType::DiplomaticMarriage: {
            city::City* cityObj = hooks.getCityById
                ? hooks.getCityById(civ, popupAlert.value)
                : nullptr;
            if (cityObj == nullptr) {
                return {};
            }
            PopupAlert::ActionMap actions;
            const bool isOCC = hooks.isOneCityChallenger && hooks.isOneCityChallenger(civ);
            if (isOCC) {
                actions.insertOrAssign("Destroy", [cityObj, hooks]() {
                    if (hooks.destroyCity) {
                        hooks.destroyCity(*cityObj, /*overrideSafeties=*/true);
                    }
                });
            } else {
                const bool mayAnnex = !(hooks.civHasUnique &&
                                        hooks.civHasUnique(
                                            civ,
                                            models::ruleset::unique::UniqueType::MayNotAnnexCities));
                if (mayAnnex) {
                    actions.insertOrAssign("Annex", [cityObj, hooks]() {
                        if (hooks.annexCity) {
                            hooks.annexCity(*cityObj);
                        }
                    });
                }
                actions.insertOrAssign("Puppet", [cityObj, hooks]() {
                    if (hooks.setCityPuppetAndUpdateStats) {
                        hooks.setCityPuppetAndUpdateStats(*cityObj);
                    }
                });
            }
            return actions;
        }
        case AlertType::BulliedProtectedMinor:
        case AlertType::AttackedProtectedMinor:
            return bulliedOrAttackedActions(popupAlert, civ, kWarTypeProtectedCityStateWar, hooks);

        case AlertType::AttackedAllyMinor:
            return bulliedOrAttackedActions(popupAlert, civ, kWarTypeAlliedCityStateWar, hooks);

        case AlertType::RecapturedCivilian: {
            const map::HexCoord position = map::HexCoord::fromString(popupAlert.value);
            map::TileMap* tileMap = hooks.getCivTileMap ? hooks.getCivTileMap(civ) : nullptr;
            if (tileMap == nullptr) {
                return {};
            }
            map::tile::Tile* tile = tileMap->getOrNull(position);
            if (tile == nullptr || tile->civilianUnit == nullptr) {
                return {};
            }
            std::shared_ptr<map::mapunit::MapUnit> capturedUnit = tile->civilianUnit;
            Civilization* originalOwner = capturedUnit->originalOwningCiv();
            if (originalOwner == nullptr) {
                return {};
            }

            PopupAlert::ActionMap actions;
            actions.insertOrAssign(
                kConstYes,
                [capturedUnit, originalOwner, tile, &civ, hooks]() {
                    const std::string unitName = capturedUnit->hasBaseUnit()
                        ? capturedUnit->getBaseUnit().name
                        : capturedUnit->name;
                    capturedUnit->destroy();

                    city::City* closestCity = nullptr;
                    int minDist = std::numeric_limits<int>::max();
                    const std::vector<city::City*> ownerCities =
                        resolveCivCities(hooks, *originalOwner);
                    for (city::City* candidate : ownerCities) {
                        if (candidate == nullptr) {
                            continue;
                        }
                        const map::tile::Tile* centerTile = resolveCityCenterTile(hooks, *candidate);
                        if (centerTile == nullptr) {
                            continue;
                        }
                        const int dist = centerTile->aerialDistanceTo(*tile);
                        if (closestCity == nullptr || dist < minDist) {
                            minDist = dist;
                            closestCity = candidate;
                        }
                    }

                    if (closestCity != nullptr && hooks.placeUnitNearTile) {
                        hooks.placeUnitNearTile(
                            *originalOwner,
                            resolveCityLocation(hooks, *closestCity).toHexCoord(),
                            unitName);
                    }

                    if (resolveIsCityState(hooks, *originalOwner)) {
                        if (hooks.addInfluenceToDiplomacyOrMeet) {
                            hooks.addInfluenceToDiplomacyOrMeet(*originalOwner, civ, 45.0f);
                        }
                    } else if (resolveIsMajorCiv(hooks, *originalOwner)) {
                        if (hooks.setModifierOnDiplomacyOrMeet) {
                            hooks.setModifierOnDiplomacyOrMeet(
                                *originalOwner, civ, kModifierReturnedCapturedUnits, 20.0f);
                        }
                    }

                    std::vector<std::shared_ptr<NotificationAction>> notificationSequence;
                    notificationSequence.push_back(
                        std::make_shared<LocationAction>(tile->position));
                    if (closestCity != nullptr) {
                        notificationSequence.push_back(
                            std::make_shared<LocationAction>(
                                resolveCityLocation(hooks, *closestCity)));
                    }
                    notificationSequence.push_back(
                        std::make_shared<DiplomacyAction>(resolveCivId(hooks, civ)));
                    notificationSequence.push_back(
                        std::make_shared<CivilopediaAction>("Tutorial/Barbarians"));

                    const std::string civName = resolveCivName(hooks, civ);
                    if (hooks.addCivNotification) {
                        hooks.addCivNotification(
                            *originalOwner,
                            "Your captured [" + unitName + "] has been returned by [" + civName + "]",
                            notificationSequence,
                            NotificationCategory::Diplomacy,
                            {NotificationIcon::Trade, unitName, civName});
                    }
                });

            actions.insertOrAssign(
                kConstNo,
                [capturedUnit, &civ, hooks]() {
                    if (hooks.captureOrConvertToWorker) {
                        hooks.captureOrConvertToWorker(*capturedUnit, civ);
                    }
                });
            return actions;
        }
        case AlertType::GameHasBeenWon: {
            PopupAlert::ActionMap actions;
            actions.insertOrAssign("Victory status", noop);
            actions.insertOrAssign(kConstClose, noop);
            return actions;
        }
        case AlertType::Denounced: {
            Civilization* denouncer = hooks.getCivilizationByName
                ? hooks.getCivilizationByName(civ, popupAlert.value)
                : nullptr;
            diplomacy::DiplomacyManager* diploManager =
                (denouncer != nullptr && hooks.getDiplomacyManager)
                    ? hooks.getDiplomacyManager(civ, *denouncer)
                    : nullptr;
            PopupAlert::ActionMap actions;
            if (diploManager != nullptr && hooks.canDeclareWar && hooks.canDeclareWar(*diploManager)) {
                actions.insertOrAssign("THIS MEANS WAR! (Declare war)", [diploManager, hooks]() {
                    if (hooks.declareWar) {
                        hooks.declareWar(*diploManager);
                    }
                });
            }
            actions.insertOrAssign("Very well.", noop);
            return actions;
        }
    }

    return {};
}

AlertType AlertTypeUtil::valueOf(std::string_view alertName) {
    const auto parsed = safeValueOf(alertName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::AlertType." +
            std::string(alertName));
    }
    return *parsed;
}

std::optional<AlertType> AlertTypeUtil::safeValueOf(std::string_view alertName) {
    const auto& map = alertValuesAsMap();
    const auto it = map.find(std::string(alertName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool AlertTypeUtil::isValid(std::string_view alertName) {
    return safeValueOf(alertName).has_value();
}

const gdx::OrderedSet<std::string>& AlertTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : alertNameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json AlertTypeUtil::toJson(AlertType alertType) {
    return nlohmann::json(name(alertType));
}

AlertType AlertTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for AlertType");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& alertTypeName(AlertType alertType) {
    return AlertTypeUtil::name(alertType);
}

int alertTypeOrdinal(AlertType alertType) {
    return AlertTypeUtil::ordinal(alertType);
}

bool alertTypeNoActionRequired(AlertType alertType) noexcept {
    return AlertTypeUtil::noActionRequired(alertType);
}

AlertType alertTypeValueOf(std::string_view alertName) {
    return AlertTypeUtil::valueOf(alertName);
}

std::optional<AlertType> alertTypeSafeValueOf(std::string_view alertName) {
    return AlertTypeUtil::safeValueOf(alertName);
}

std::ostream& operator<<(std::ostream& os, AlertType alertType) {
    return os << AlertTypeUtil::name(alertType);
}

void to_json(nlohmann::json& j, AlertType alertType) {
    j = AlertTypeUtil::name(alertType);
}

void from_json(const nlohmann::json& j, AlertType& alertType) {
    alertType = AlertTypeUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const PopupAlert& alert) {
    j = alert.toJson();
}

void from_json(const nlohmann::json& j, PopupAlert& alert) {
    alert = PopupAlert::fromJson(j);
}

} // namespace unciv::logic::civilization
