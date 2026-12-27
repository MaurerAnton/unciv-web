#pragma once

#include "unciv/ForwardDecls.hpp"

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unique {

/**
 * Lightweight axial hex coordinate value used by trigger notifications and runtime hooks
 * before `com.unciv.logic.map.HexCoord` is linked directly.
 *
 * Matches `HexCoord(val x: Int = 0, val y: Int = 0)` semantics and hash code (`31 * x + y`).
 */
struct TriggerHexCoord {
    int x = 0;
    int y = 0;

    constexpr TriggerHexCoord() noexcept = default;
    constexpr TriggerHexCoord(int xVal, int yVal) noexcept : x(xVal), y(yVal) {}

    /** Exact Kotlin data class `HexCoord.hashCode()` (`31 * x + y` with 32-bit wraparound). */
    constexpr std::int32_t hashCode() const noexcept {
        return static_cast<std::int32_t>(
            static_cast<std::uint32_t>(x) * 31U + static_cast<std::uint32_t>(y));
    }

    std::string toPrettyString() const;

    constexpr bool operator==(const TriggerHexCoord& other) const noexcept = default;
    constexpr bool operator!=(const TriggerHexCoord& other) const noexcept = default;
    constexpr bool operator<(const TriggerHexCoord& other) const noexcept {
        return x != other.x ? x < other.x : y < other.y;
    }

    nlohmann::json toJson() const;
    static TriggerHexCoord fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const TriggerHexCoord& coord);
void from_json(const nlohmann::json& j, TriggerHexCoord& coord);
std::ostream& operator<<(std::ostream& os, const TriggerHexCoord& coord);

/**
 * Notification category mirror of `com.unciv.logic.civilization.NotificationCategory`.
 */
enum class TriggerNotificationCategory {
    General,
    Trade,
    Diplomacy,
    Production,
    Units,
    War,
    Religion,
    Espionage,
    Cities
};

const std::string& triggerNotificationCategoryName(TriggerNotificationCategory category);
std::optional<TriggerNotificationCategory> triggerNotificationCategorySafeValueOf(
    std::string_view name);
void to_json(nlohmann::json& j, TriggerNotificationCategory category);
void from_json(const nlohmann::json& j, TriggerNotificationCategory& category);
std::ostream& operator<<(std::ostream& os, TriggerNotificationCategory category);

/**
 * Canonical texture paths mirroring `com.unciv.logic.civilization.NotificationIcon`.
 */
struct TriggerNotificationIcon {
    static constexpr std::string_view Barbarians = "ImprovementIcons/Barbarian encampment";
    static constexpr std::string_view City = "ImprovementIcons/City center";
    static constexpr std::string_view CityState = "OtherIcons/CityState";
    static constexpr std::string_view Crosshair = "OtherIcons/CrosshairB";
    static constexpr std::string_view Culture = "StatIcons/Culture";
    static constexpr std::string_view Construction = "StatIcons/Production";
    static constexpr std::string_view Death = "OtherIcons/DisbandUnit";
    static constexpr std::string_view Diplomacy = "OtherIcons/Diplomacy";
    static constexpr std::string_view Faith = "StatIcons/Faith";
    static constexpr std::string_view Food = "StatIcons/Food";
    static constexpr std::string_view Gold = "StatIcons/Gold";
    static constexpr std::string_view Growth = "StatIcons/Population";
    static constexpr std::string_view Happiness = "StatIcons/Happiness";
    static constexpr std::string_view Population = "StatIcons/Population";
    static constexpr std::string_view Production = "StatIcons/Production";
    static constexpr std::string_view Question = "OtherIcons/Question";
    static constexpr std::string_view Ruins = "ImprovementIcons/Ancient ruins";
    static constexpr std::string_view Science = "StatIcons/Science";
    static constexpr std::string_view Scout = "UnitIcons/Scout";
    static constexpr std::string_view Spy = "OtherIcons/Spy";
    static constexpr std::string_view Trade = "StatIcons/Acquire";
    static constexpr std::string_view War = "OtherIcons/Pillage";
    static constexpr std::string_view Quest = "OtherIcons/Quest";
};

/**
 * Discriminated payload representing clickable `NotificationAction` instances produced
 * during unique trigger execution (`LocationAction`, `MapUnitAction`, `PolicyAction`,
 * `TechAction`).
 */
struct TriggerNotificationAction {
    enum class Kind {
        Location,
        MapUnit,
        Policy,
        Tech
    };

    static constexpr int NO_UNIT_ID = -1;

    Kind kind = Kind::Location;
    TriggerHexCoord location{};
    int unitId = NO_UNIT_ID;
    std::optional<std::string> name = std::nullopt;

    static TriggerNotificationAction makeLocation(TriggerHexCoord coord) noexcept;
    static TriggerNotificationAction makeMapUnit(TriggerHexCoord coord, int id = NO_UNIT_ID) noexcept;
    static TriggerNotificationAction makePolicy(std::optional<std::string> select = std::nullopt);
    static TriggerNotificationAction makeTech(std::string techName);

    bool operator==(const TriggerNotificationAction& other) const = default;
    bool operator!=(const TriggerNotificationAction& other) const = default;

    nlohmann::json toJson() const;
    static TriggerNotificationAction fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const TriggerNotificationAction& action);
void from_json(const nlohmann::json& j, TriggerNotificationAction& action);

/**
 * Container for the innermost "executors" for triggers - the code actually affecting game state.
 *
 * `UniqueTriggerActivation::getTriggerFunction` wraps them in lambdas, so the function
 * parameter lists document the exact closure inputs required. Each executor returns a
 * `bool` indicating whether the trigger action succeeded.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueTriggerExecutors` 1:1.
 */
class UniqueTriggerExecutors {
public:
    /**
     * Runtime callbacks bridging forward-declared `Civilization` and `GameInfo`
     * so `UniqueTriggerExecutors` stays header-acyclic and compiles standalone.
     */
    struct RuntimeHooks {
        /** Mirrors `civInfo.gameInfo`. Falls back to `GameContext::RuntimeHooks::getCivGameInfo`. */
        std::function<logic::GameInfo*(const logic::civilization::Civilization*)> getCivGameInfo;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<logic::civilization::Civilization*>(const logic::GameInfo*)>
            getCivilizations;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const logic::civilization::Civilization*)> isMajorCiv;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<logic::civilization::Civilization*>(
            const logic::civilization::Civilization*)>
            getKnownCivs;

        /** Optional fast predicate mirroring `civ.getKnownCivs().contains(otherCiv)`. */
        std::function<bool(const logic::civilization::Civilization* civ,
                           const logic::civilization::Civilization* otherCiv)>
            knowsCiv;

        /** Mirrors `civInfo.civName`. */
        std::function<std::string(const logic::civilization::Civilization*)> getCivName;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(logic::civilization::Civilization* civ,
                           const std::string& text,
                           const std::vector<TriggerNotificationAction>& actions,
                           TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addNotification;
    };

    /**
     * Translates a trigger cause phrase (e.g. `"due to adopting [Tradition]"` or
     * `"due to researching [Writing]"`) into `(messageSuffix, iconName)` aimed at other
     * civilizations.
     */
    static std::pair<std::string, std::string> formatGlobalAlertSuffixAndIcon(
        std::string_view triggerNotificationText);

    /**
     * Notifies every other major civilization in `civInfo.gameInfo.civilizations` about
     * `alertText` combined with the formatted cause derived from `triggerNotificationText`.
     *
     * Mirrors `UniqueTriggerExecutors.triggerGlobalAlerts(civInfo, alertText, triggerNotificationText)`.
     */
    static bool triggerGlobalAlerts(
        logic::civilization::Civilization& civInfo,
        const std::string& alertText,
        const std::string& triggerNotificationText);

    /** Pointer convenience overload; returns `false` when `civInfo` is null. */
    static bool triggerGlobalAlerts(
        logic::civilization::Civilization* civInfo,
        const std::string& alertText,
        const std::string& triggerNotificationText);

    /** Explicit-hooks overload used by `UniqueTriggerActivation` and isolated tests. */
    static bool triggerGlobalAlerts(
        logic::civilization::Civilization& civInfo,
        const std::string& alertText,
        const std::string& triggerNotificationText,
        const RuntimeHooks& hooks);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::models::ruleset::unique
