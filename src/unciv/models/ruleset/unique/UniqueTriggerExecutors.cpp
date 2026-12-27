#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unique {

namespace {

std::mutex& executorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UniqueTriggerExecutors::RuntimeHooks& executorHooksSlot() {
    static UniqueTriggerExecutors::RuntimeHooks hooks;
    return hooks;
}

UniqueTriggerExecutors::RuntimeHooks currentExecutorHooks() {
    std::lock_guard<std::mutex> lock(executorHooksMutex());
    return executorHooksSlot();
}

std::string triggerNotificationActionKindName(TriggerNotificationAction::Kind kind) {
    switch (kind) {
        case TriggerNotificationAction::Kind::Location: return "LocationAction";
        case TriggerNotificationAction::Kind::MapUnit: return "MapUnitAction";
        case TriggerNotificationAction::Kind::Policy: return "PolicyAction";
        case TriggerNotificationAction::Kind::Tech: return "TechAction";
    }
    return "LocationAction";
}

} // namespace

// ============================================================================
// TriggerHexCoord
// ============================================================================

std::string TriggerHexCoord::toPrettyString() const {
    return "(" + std::to_string(x) + "," + std::to_string(y) + ")";
}

nlohmann::json TriggerHexCoord::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (x != 0) {
        j["x"] = x;
    }
    if (y != 0) {
        j["y"] = y;
    }
    return j;
}

TriggerHexCoord TriggerHexCoord::fromJson(const nlohmann::json& j) {
    TriggerHexCoord coord;
    if (!j.is_object()) {
        return coord;
    }
    if (j.contains("x") && j.at("x").is_number()) {
        coord.x = static_cast<int>(j.at("x").get<double>());
    }
    if (j.contains("y") && j.at("y").is_number()) {
        coord.y = static_cast<int>(j.at("y").get<double>());
    }
    return coord;
}

void to_json(nlohmann::json& j, const TriggerHexCoord& coord) {
    j = coord.toJson();
}

void from_json(const nlohmann::json& j, TriggerHexCoord& coord) {
    coord = TriggerHexCoord::fromJson(j);
}

std::ostream& operator<<(std::ostream& os, const TriggerHexCoord& coord) {
    return os << coord.toPrettyString();
}

// ============================================================================
// TriggerNotificationCategory
// ============================================================================

const std::string& triggerNotificationCategoryName(TriggerNotificationCategory category) {
    static const std::string kGeneral = "General";
    static const std::string kTrade = "Trade";
    static const std::string kDiplomacy = "Diplomacy";
    static const std::string kProduction = "Production";
    static const std::string kUnits = "Units";
    static const std::string kWar = "War";
    static const std::string kReligion = "Religion";
    static const std::string kEspionage = "Espionage";
    static const std::string kCities = "Cities";

    switch (category) {
        case TriggerNotificationCategory::General: return kGeneral;
        case TriggerNotificationCategory::Trade: return kTrade;
        case TriggerNotificationCategory::Diplomacy: return kDiplomacy;
        case TriggerNotificationCategory::Production: return kProduction;
        case TriggerNotificationCategory::Units: return kUnits;
        case TriggerNotificationCategory::War: return kWar;
        case TriggerNotificationCategory::Religion: return kReligion;
        case TriggerNotificationCategory::Espionage: return kEspionage;
        case TriggerNotificationCategory::Cities: return kCities;
    }
    return kGeneral;
}

std::optional<TriggerNotificationCategory> triggerNotificationCategorySafeValueOf(
    std::string_view name) {
    if (name == "General") return TriggerNotificationCategory::General;
    if (name == "Trade") return TriggerNotificationCategory::Trade;
    if (name == "Diplomacy") return TriggerNotificationCategory::Diplomacy;
    if (name == "Production") return TriggerNotificationCategory::Production;
    if (name == "Units") return TriggerNotificationCategory::Units;
    if (name == "War") return TriggerNotificationCategory::War;
    if (name == "Religion") return TriggerNotificationCategory::Religion;
    if (name == "Espionage") return TriggerNotificationCategory::Espionage;
    if (name == "Cities") return TriggerNotificationCategory::Cities;
    return std::nullopt;
}

void to_json(nlohmann::json& j, TriggerNotificationCategory category) {
    j = triggerNotificationCategoryName(category);
}

void from_json(const nlohmann::json& j, TriggerNotificationCategory& category) {
    if (j.is_string()) {
        if (auto parsed = triggerNotificationCategorySafeValueOf(j.get<std::string>())) {
            category = *parsed;
            return;
        }
    }
    throw std::invalid_argument("Invalid TriggerNotificationCategory JSON value");
}

std::ostream& operator<<(std::ostream& os, TriggerNotificationCategory category) {
    return os << triggerNotificationCategoryName(category);
}

// ============================================================================
// TriggerNotificationAction
// ============================================================================

TriggerNotificationAction TriggerNotificationAction::makeLocation(TriggerHexCoord coord) noexcept {
    TriggerNotificationAction action;
    action.kind = Kind::Location;
    action.location = coord;
    return action;
}

TriggerNotificationAction TriggerNotificationAction::makeMapUnit(
    TriggerHexCoord coord, int id) noexcept {
    TriggerNotificationAction action;
    action.kind = Kind::MapUnit;
    action.location = coord;
    action.unitId = id;
    return action;
}

TriggerNotificationAction TriggerNotificationAction::makePolicy(std::optional<std::string> select) {
    TriggerNotificationAction action;
    action.kind = Kind::Policy;
    action.name = std::move(select);
    return action;
}

TriggerNotificationAction TriggerNotificationAction::makeTech(std::string techName) {
    TriggerNotificationAction action;
    action.kind = Kind::Tech;
    action.name = std::move(techName);
    return action;
}

nlohmann::json TriggerNotificationAction::toJson() const {
    nlohmann::json body = nlohmann::json::object();
    switch (kind) {
        case Kind::Location:
            body["location"] = location.toJson();
            break;
        case Kind::MapUnit:
            body["location"] = location.toJson();
            if (unitId != NO_UNIT_ID) {
                body["id"] = unitId;
            }
            break;
        case Kind::Policy:
            if (name.has_value()) {
                body["select"] = *name;
            }
            break;
        case Kind::Tech:
            if (name.has_value() && !name->empty()) {
                body["techName"] = *name;
            }
            break;
    }
    return nlohmann::json{{triggerNotificationActionKindName(kind), std::move(body)}};
}

TriggerNotificationAction TriggerNotificationAction::fromJson(const nlohmann::json& j) {
    if (!j.is_object() || j.empty()) {
        return TriggerNotificationAction{};
    }
    const auto it = j.begin();
    const std::string& key = it.key();
    const nlohmann::json& body = it.value();

    if (key == "LocationAction") {
        TriggerHexCoord coord;
        if (body.is_object() && body.contains("location")) {
            coord = TriggerHexCoord::fromJson(body.at("location"));
        }
        return makeLocation(coord);
    }
    if (key == "MapUnitAction") {
        TriggerHexCoord coord;
        int id = NO_UNIT_ID;
        if (body.is_object()) {
            if (body.contains("location")) {
                coord = TriggerHexCoord::fromJson(body.at("location"));
            }
            if (body.contains("id") && body.at("id").is_number_integer()) {
                id = body.at("id").get<int>();
            }
        }
        return makeMapUnit(coord, id);
    }
    if (key == "PolicyAction") {
        std::optional<std::string> select;
        if (body.is_object() && body.contains("select") && body.at("select").is_string()) {
            select = body.at("select").get<std::string>();
        }
        return makePolicy(std::move(select));
    }
    if (key == "TechAction") {
        std::string techName;
        if (body.is_object() && body.contains("techName") && body.at("techName").is_string()) {
            techName = body.at("techName").get<std::string>();
        }
        return makeTech(std::move(techName));
    }
    return TriggerNotificationAction{};
}

void to_json(nlohmann::json& j, const TriggerNotificationAction& action) {
    j = action.toJson();
}

void from_json(const nlohmann::json& j, TriggerNotificationAction& action) {
    action = TriggerNotificationAction::fromJson(j);
}

// ============================================================================
// UniqueTriggerExecutors
// ============================================================================

void UniqueTriggerExecutors::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(executorHooksMutex());
    executorHooksSlot() = std::move(hooks);
}

UniqueTriggerExecutors::RuntimeHooks UniqueTriggerExecutors::getRuntimeHooks() {
    return currentExecutorHooks();
}

void UniqueTriggerExecutors::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(executorHooksMutex());
    executorHooksSlot() = RuntimeHooks{};
}

std::pair<std::string, std::string> UniqueTriggerExecutors::formatGlobalAlertSuffixAndIcon(
    std::string_view triggerNotificationText) {
    // Translate what the original triggerUnique got from the container into something aimed
    // at the other civilizations, and choose an icon:
    if (gdx::str::startsWith(triggerNotificationText, "due to adopting ")) {
        // templates:
        // [civName|An unknown civilization] has adopted the [policyName] policy
        return {
            "has adopted the " +
                gdx::str::removePrefix(triggerNotificationText, "due to adopting ") +
                " policy",
            std::string(TriggerNotificationIcon::Culture)
        };
    }
    if (gdx::str::startsWith(triggerNotificationText, "due to researching ")) {
        // templates:
        // [civName|An unknown civilization] has researched [techName]
        return {
            "has researched " +
                gdx::str::removePrefix(triggerNotificationText, "due to researching "),
            std::string(TriggerNotificationIcon::Science)
        };
    }
    // Fallback when triggerNotificationText starts with another "due to " prefix:
    if (gdx::str::startsWith(triggerNotificationText, "due to ")) {
        return {
            gdx::str::removePrefix(triggerNotificationText, "due to "),
            ""
        };
    }
    // Final fallback when triggerNotificationText does not match any known cause prefix:
    return {
        std::string(triggerNotificationText),
        ""
    };
}

bool UniqueTriggerExecutors::triggerGlobalAlerts(
    logic::civilization::Civilization& civInfo,
    const std::string& alertText,
    const std::string& triggerNotificationText) {
    return triggerGlobalAlerts(civInfo, alertText, triggerNotificationText, currentExecutorHooks());
}

bool UniqueTriggerExecutors::triggerGlobalAlerts(
    logic::civilization::Civilization* civInfo,
    const std::string& alertText,
    const std::string& triggerNotificationText) {
    if (civInfo == nullptr) {
        return false;
    }
    return triggerGlobalAlerts(*civInfo, alertText, triggerNotificationText, currentExecutorHooks());
}

bool UniqueTriggerExecutors::triggerGlobalAlerts(
    logic::civilization::Civilization& civInfo,
    const std::string& alertText,
    const std::string& triggerNotificationText,
    const RuntimeHooks& hooks) {
    // civInfo is the cause of the alert, the one not getting notified.
    // triggerNotificationText is e.g. "due to adopting [${policy.name}]" or "due to researching [$techName]"
    // alertText is the parameter of the unique.
    const auto [messageSuffix, iconName] = formatGlobalAlertSuffixAndIcon(triggerNotificationText);

    logic::GameInfo* gameInfo = nullptr;
    if (hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(&civInfo);
    } else {
        const auto gcHooks = GameContext::getRuntimeHooks();
        if (gcHooks.getCivGameInfo) {
            gameInfo = gcHooks.getCivGameInfo(&civInfo);
        }
    }

    if (gameInfo == nullptr || !hooks.getCivilizations || !hooks.addNotification) {
        return true;
    }

    const std::string sourceCivName = hooks.getCivName ? hooks.getCivName(&civInfo) : "";
    const auto civilizations = hooks.getCivilizations(gameInfo);

    for (logic::civilization::Civilization* civ : civilizations) {
        if (civ == nullptr || civ == &civInfo) {
            continue;
        }
        const bool major = hooks.isMajorCiv ? hooks.isMajorCiv(civ) : false;
        if (!major) {
            continue;
        }

        bool known = false;
        if (hooks.getKnownCivs) {
            const auto knownCivs = hooks.getKnownCivs(civ);
            known = gdx::contains(knownCivs, &civInfo);
        } else if (hooks.knowsCiv) {
            known = hooks.knowsCiv(civ, &civInfo);
        }

        const std::string defaultNotificationText = known
            ? ("[" + sourceCivName + "] " + messageSuffix)
            : ("[An unknown civilization] " + messageSuffix);

        hooks.addNotification(
            civ,
            "{" + defaultNotificationText + "}.\n{" + alertText + "}",
            {},
            TriggerNotificationCategory::General,
            {iconName}
        );
    }

    return true;
}

} // namespace unciv::models::ruleset::unique
