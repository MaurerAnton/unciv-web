#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * Discriminates modal popup alerts queued on a [Civilization].
 *
 * Mirrors `com.unciv.logic.civilization.AlertType : IsPartOfGameInfoSerialization` 1:1
 * with all 30 upstream enumerators in exact declaration order.
 */
enum class AlertType {
    Defeated,
    WonderBuilt,
    TechResearched,
    WarDeclaration,
    FirstContact,
    CityConquered,
    CityTraded,
    BorderConflict,
    TilesStolen,
    DemandToStopSettlingCitiesNear,
    CitySettledNearOtherCivDespiteOurPromise,
    DemandToStopSpreadingReligion,
    ReligionSpreadDespiteOurPromise,
    DemandToStopSpyingOnUs,
    SpyingOnUsDespiteOurPromise,
    DemandToNotAttackUs,
    AttackedUsDespitePromise,
    AcceptingDemand,
    RejectingDemand,
    GoldenAge,
    DeclarationOfFriendship,
    StartIntro,
    DiplomaticMarriage,
    BulliedProtectedMinor,
    AttackedProtectedMinor,
    AttackedAllyMinor,
    RecapturedCivilian,
    GameHasBeenWon,
    Event,
    Denounced
};

inline constexpr std::size_t ALERT_TYPE_COUNT = 30;

/**
 * Queued popup alert specifying an [AlertType] and serialized payload [value].
 *
 * Mirrors `com.unciv.logic.civilization.PopupAlert : IsPartOfGameInfoSerialization` 1:1.
 */
class PopupAlert {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** Ordered map of button label to action callback mirroring Kotlin `Map<String, () -> Unit>`. */
    using ActionMap = gdx::OrderedMap<std::string, std::function<void()>>;

    /**
     * Optional runtime callbacks decoupling `AlertType::getActions` from incomplete
     * higher-layer types (`Civilization`, `GameInfo`, `City`, `DiplomacyManager`,
     * `Demand`, `CityStateFunctions`, `BattleUnitCapture`).
     */
    struct RuntimeHooks {
        // --- Civilization / GameInfo ---
        /** Mirrors `civ.gameInfo.getCivilization(civName)`. */
        std::function<Civilization*(Civilization& civ, const std::string& civName)>
            getCivilizationByName;

        /** Mirrors `civ.civID`. Falls back to `NotificationAction` / `Tile` hooks. */
        std::function<std::string(const Civilization& civ)> getCivId;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization& civ)> getCivName;

        /** Mirrors `civ.isCityState`. */
        std::function<bool(const Civilization& civ)> isCityState;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization& civ)> isMajorCiv;

        /** Mirrors `civ.isOneCityChallenger()`. */
        std::function<bool(const Civilization& civ)> isOneCityChallenger;

        /** Mirrors `civ.isAtWarWith(otherCiv)`. */
        std::function<bool(const Civilization& civ, const Civilization& otherCiv)> isCivAtWarWith;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization& civ, models::ruleset::unique::UniqueType uniqueType)>
            civHasUnique;

        /** Mirrors `civ.gameInfo.speed.dealDuration`. Defaults to `Speed::DEFAULT_DEAL_DURATION` (30). */
        std::function<int(const Civilization& civ)> getSpeedDealDuration;

        /** Mirrors `&civ.gameInfo.tileMap`. */
        std::function<map::TileMap*(Civilization& civ)> getCivTileMap;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization& civ,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        /** Mirrors `civ.gameInfo.getCities().firstOrNull { it.id == cityId }`. */
        std::function<city::City*(Civilization& civ, const std::string& cityId)> getCityById;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization& civ)> getCivCities;

        /** Mirrors `&city.getCenterTile()`. */
        std::function<const map::tile::Tile*(const city::City& city)> getCityCenterTile;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const city::City& city)> getCityLocation;

        /** Mirrors `city.foundingCivObject`. */
        std::function<Civilization*(const city::City& city)> getCityFoundingCiv;

        /** Mirrors `city.destroyCity(overrideSafeties)`. */
        std::function<void(city::City& city, bool overrideSafeties)> destroyCity;

        /** Mirrors `city.puppetCity(newCiv)`. */
        std::function<void(city::City& city, Civilization& newCiv)> puppetCity;

        /** Mirrors `city.annexCity()`. */
        std::function<void(city::City& city)> annexCity;

        /** Mirrors `city.canBeDestroyed(justCaptured)`. */
        std::function<bool(const city::City& city, bool justCaptured)> canCityBeDestroyed;

        /** Mirrors `city.isBeingRazed = isBeingRazed`. */
        std::function<void(city::City& city, bool isBeingRazed)> setCityBeingRazed;

        /** Mirrors `city.isPuppet = true; city.cityStats.update()`. */
        std::function<void(city::City& city)> setCityPuppetAndUpdateStats;

        /** Mirrors `city.liberateCity(conqueringCiv)`. */
        std::function<void(city::City& city, Civilization& conqueringCiv)> liberateCity;

        // --- Diplomacy ---
        /** Mirrors `civ.getDiplomacyManager(otherCiv)`. */
        std::function<diplomacy::DiplomacyManager*(Civilization& civ, Civilization& otherCiv)>
            getDiplomacyManager;

        /** Mirrors `diploManager.signDeclarationOfFriendship()`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager)> signDeclarationOfFriendship;

        /** Mirrors `diploManager.otherCivDiplomacy().setFlag(DiplomacyFlags.<flagName>, duration)`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager,
                           const std::string& flagName,
                           int duration)>
            setOtherCivDiplomacyFlag;

        /** Mirrors `diploManager.canDeclareWar()`. */
        std::function<bool(const diplomacy::DiplomacyManager& diploManager)> canDeclareWar;

        /** Mirrors `diploManager.declareWar()`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager)> declareWar;

        /** Mirrors `diploManager.declareWarForCityState(cityState, WarType.<warTypeName>)`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager,
                           Civilization& cityState,
                           const std::string& warTypeName)>
            declareWarForCityState;

        /** Mirrors `diploManager.sideWithCityState()`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager)> sideWithCityState;

        /** Mirrors `diploManager.agreeToDemand(Demand.entries.first { it.demandAlert == demandAlert })`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager, AlertType demandAlert)>
            agreeToDemand;

        /** Mirrors `diploManager.refuseDemand(Demand.entries.first { it.demandAlert == demandAlert })`. */
        std::function<void(diplomacy::DiplomacyManager& diploManager, AlertType demandAlert)>
            refuseDemand;

        /** Optional override supplying `(acceptDemandText, refuseDemandText)` for a demand alert. */
        std::function<std::optional<std::pair<std::string, std::string>>(AlertType demandAlert)>
            getDemandTexts;

        // --- City-State functions ---
        /** Mirrors `cityState.cityStateFunctions.getNotificationActions()`. */
        std::function<std::vector<std::shared_ptr<NotificationAction>>(
            const Civilization& cityState)>
            getCityStateNotificationActions;

        /** Mirrors `cityState.cityStateFunctions.removeProtectorCiv(civ, forced)`. */
        std::function<void(Civilization& cityState, Civilization& protectorCiv, bool forced)>
            removeCityStateProtector;

        // --- RecapturedCivilian ---
        /** Mirrors `originalOwner.units.placeUnitNearTile(location, unitName)`. */
        std::function<void(Civilization& owner,
                           const map::HexCoord& location,
                           const std::string& unitName)>
            placeUnitNearTile;

        /** Mirrors `originalOwner.getDiplomacyManagerOrMeet(civ).addInfluence(amount)`. */
        std::function<void(Civilization& cityState, Civilization& otherCiv, float amount)>
            addInfluenceToDiplomacyOrMeet;

        /** Mirrors `originalOwner.getDiplomacyManagerOrMeet(civ).setModifier(DiplomaticModifiers.<modifierName>, value)`. */
        std::function<void(Civilization& owner,
                           Civilization& otherCiv,
                           const std::string& modifierName,
                           float value)>
            setModifierOnDiplomacyOrMeet;

        /** Mirrors `BattleUnitCapture.captureOrConvertToWorker(capturedUnit, civ)`. */
        std::function<void(map::mapunit::MapUnit& capturedUnit, Civilization& civ)>
            captureOrConvertToWorker;
    };

    AlertType type = AlertType::Defeated;
    std::string value;

    PopupAlert() = default;
    PopupAlert(AlertType alertType, std::string alertValue)
        : type(alertType), value(std::move(alertValue)) {}

    /** Returns the available button responses for this alert. */
    ActionMap getActions(Civilization& civ) const;

    /** `true` when all actions are pure dismissals so clicking outside the popup can close it. */
    bool noActionRequired() const noexcept;

    PopupAlert clone() const { return PopupAlert(type, value); }

    bool operator==(const PopupAlert& other) const = default;
    bool operator!=(const PopupAlert& other) const = default;

    nlohmann::json toJson() const;
    static PopupAlert fromJson(const nlohmann::json& j);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/**
 * Companion utilities, alert action dispatch, and JSON serialization for [AlertType].
 *
 * Mirrors `AlertType.getActions`, `AlertType.noActionRequired`, and its companion helpers 1:1.
 */
class AlertTypeUtil {
public:
    static constexpr bool isPartOfGameInfoSerialization = true;

    static const std::array<AlertType, ALERT_TYPE_COUNT>& entries();
    static const std::array<AlertType, ALERT_TYPE_COUNT>& values();

    static const std::string& name(AlertType alertType);
    static int ordinal(AlertType alertType);

    /** Returns `true` when all actions are pure dismissals (no state change). */
    static bool noActionRequired(AlertType alertType) noexcept;

    /** Returns the available responses to [popupAlert] for [civ] as an ordered map of button text to callback. */
    static PopupAlert::ActionMap getActions(AlertType alertType,
                                            const PopupAlert& popupAlert,
                                            Civilization& civ);

    static AlertType valueOf(std::string_view alertName);
    static std::optional<AlertType> safeValueOf(std::string_view alertName);
    static bool isValid(std::string_view alertName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(AlertType alertType);
    static AlertType fromJson(const nlohmann::json& j);

    static void setRuntimeHooks(PopupAlert::RuntimeHooks hooks) {
        PopupAlert::setRuntimeHooks(std::move(hooks));
    }
    static PopupAlert::RuntimeHooks getRuntimeHooks() { return PopupAlert::getRuntimeHooks(); }
    static void resetRuntimeHooks() { PopupAlert::resetRuntimeHooks(); }
};

// Free helper functions in `unciv::logic::civilization` for ergonomic ADL access.
const std::string& alertTypeName(AlertType alertType);
int alertTypeOrdinal(AlertType alertType);
bool alertTypeNoActionRequired(AlertType alertType) noexcept;
AlertType alertTypeValueOf(std::string_view alertName);
std::optional<AlertType> alertTypeSafeValueOf(std::string_view alertName);

std::ostream& operator<<(std::ostream& os, AlertType alertType);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, AlertType alertType);
void from_json(const nlohmann::json& j, AlertType& alertType);
void to_json(nlohmann::json& j, const PopupAlert& alert);
void from_json(const nlohmann::json& j, PopupAlert& alert);

} // namespace unciv::logic::civilization
