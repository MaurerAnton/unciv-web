#include "unciv/logic/civilization/NotificationActions.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"

#include <mutex>
#include <utility>

namespace unciv::logic::civilization {

namespace {

std::mutex& notificationActionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NotificationAction::RuntimeHooks& notificationActionHooksSlot() {
    static NotificationAction::RuntimeHooks hooks;
    return hooks;
}

NotificationAction::RuntimeHooks currentNotificationActionHooks() {
    std::lock_guard<std::mutex> lock(notificationActionHooksMutex());
    return notificationActionHooksSlot();
}

std::string readStringField(const nlohmann::json& obj,
                            const char* key,
                            const std::string& defaultValue = "") {
    if (!obj.is_object() || !obj.contains(key)) {
        return defaultValue;
    }
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(obj.at(key));
    if (unwrapped.is_null()) {
        return defaultValue;
    }
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    return defaultValue;
}

std::optional<std::string> readOptionalStringField(const nlohmann::json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key)) {
        return std::nullopt;
    }
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(obj.at(key));
    if (unwrapped.is_null()) {
        return std::nullopt;
    }
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    return std::nullopt;
}

bool readBoolField(const nlohmann::json& obj, const char* key, bool defaultValue = false) {
    if (!obj.is_object() || !obj.contains(key)) {
        return defaultValue;
    }
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(obj.at(key));
    if (unwrapped.is_boolean()) {
        return unwrapped.get<bool>();
    }
    if (unwrapped.is_string()) {
        const std::string trimmed = gdx::str::trim(unwrapped.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(trimmed, "true")) return true;
        if (gdx::str::equalsIgnoreCase(trimmed, "false")) return false;
    }
    if (unwrapped.is_number()) {
        return unwrapped.get<double>() != 0.0;
    }
    return defaultValue;
}

int readIntField(const nlohmann::json& obj, const char* key, int defaultValue = 0) {
    if (!obj.is_object() || !obj.contains(key)) {
        return defaultValue;
    }
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(obj.at(key));
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (auto parsed = gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return defaultValue;
}

map::HexCoord readHexCoordField(const nlohmann::json& obj,
                                const char* key,
                                map::HexCoord defaultValue = map::HexCoord::Zero) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
        return defaultValue;
    }
    return map::HexCoord::fromJson(obj.at(key));
}

template <typename ActionT>
void tryReadNotificationAction(const nlohmann::json& jsonData,
                               std::vector<std::shared_ptr<NotificationAction>>& result) {
    if (jsonData.contains(ActionT::TYPE_NAME) && !jsonData.at(ActionT::TYPE_NAME).is_null()) {
        auto action = std::make_shared<ActionT>();
        action->readFieldsFromJson(jsonData.at(ActionT::TYPE_NAME));
        result.push_back(std::move(action));
    }
}

} // namespace

// ============================================================================
// NotificationAction base
// ============================================================================

nlohmann::json NotificationAction::toJson() const {
    nlohmann::json wrapper = nlohmann::json::object();
    wrapper[actionTypeName()] = writeFieldsToJson();
    return wrapper;
}

void NotificationAction::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(notificationActionHooksMutex());
    notificationActionHooksSlot() = std::move(hooks);
}

NotificationAction::RuntimeHooks NotificationAction::getRuntimeHooks() {
    return currentNotificationActionHooks();
}

void NotificationAction::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(notificationActionHooksMutex());
    notificationActionHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// LocationAction
// ============================================================================

void LocationAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.setCenterPosition) {
        hooks.setCenterPosition(worldScreen, location_, /*selectUnit=*/false);
    }
}

std::shared_ptr<NotificationAction> LocationAction::clone() const {
    return std::make_shared<LocationAction>(location_);
}

nlohmann::json LocationAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (location_ != map::HexCoord::Zero) {
        obj["location"] = location_.toJson();
    }
    return obj;
}

void LocationAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    location_ = readHexCoordField(fieldsJson, "location", map::HexCoord::Zero);
}

bool LocationAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const LocationAction*>(&other);
    return rhs != nullptr && location_ == rhs->location_;
}

std::vector<std::shared_ptr<LocationAction>> LocationAction::of(
    const std::vector<map::HexCoord>& locations) {
    std::vector<std::shared_ptr<LocationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        result.push_back(std::make_shared<LocationAction>(loc));
    }
    return result;
}

std::vector<std::shared_ptr<LocationAction>> LocationAction::of(
    const std::vector<std::optional<map::HexCoord>>& locations) {
    std::vector<std::shared_ptr<LocationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        if (loc.has_value()) {
            result.push_back(std::make_shared<LocationAction>(*loc));
        }
    }
    return result;
}

std::vector<std::shared_ptr<LocationAction>> LocationAction::ofNullable(
    std::initializer_list<std::optional<map::HexCoord>> locations) {
    std::vector<std::shared_ptr<LocationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        if (loc.has_value()) {
            result.push_back(std::make_shared<LocationAction>(*loc));
        }
    }
    return result;
}

std::vector<std::shared_ptr<NotificationAction>> LocationAction::toActions(
    const std::vector<map::HexCoord>& locations) {
    std::vector<std::shared_ptr<NotificationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        result.push_back(std::make_shared<LocationAction>(loc));
    }
    return result;
}

std::vector<std::shared_ptr<NotificationAction>> LocationAction::toActions(
    const std::vector<std::optional<map::HexCoord>>& locations) {
    std::vector<std::shared_ptr<NotificationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        if (loc.has_value()) {
            result.push_back(std::make_shared<LocationAction>(*loc));
        }
    }
    return result;
}

std::vector<std::shared_ptr<NotificationAction>> LocationAction::toActionsNullable(
    std::initializer_list<std::optional<map::HexCoord>> locations) {
    std::vector<std::shared_ptr<NotificationAction>> result;
    result.reserve(locations.size());
    for (const auto& loc : locations) {
        if (loc.has_value()) {
            result.push_back(std::make_shared<LocationAction>(*loc));
        }
    }
    return result;
}

// ============================================================================
// TechAction
// ============================================================================

void TechAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openTechPicker) {
        hooks.openTechPicker(worldScreen, techName_);
    }
}

std::shared_ptr<NotificationAction> TechAction::clone() const {
    return std::make_shared<TechAction>(techName_);
}

nlohmann::json TechAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!techName_.empty()) {
        obj["techName"] = techName_;
    }
    return obj;
}

void TechAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    techName_ = readStringField(fieldsJson, "techName", "");
}

bool TechAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const TechAction*>(&other);
    return rhs != nullptr && techName_ == rhs->techName_;
}

// ============================================================================
// CityAction
// ============================================================================

void CityAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openCityScreen) {
        hooks.openCityScreen(worldScreen, city_);
    }
}

std::shared_ptr<NotificationAction> CityAction::clone() const {
    return std::make_shared<CityAction>(city_);
}

nlohmann::json CityAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (city_ != map::HexCoord::Zero) {
        obj["city"] = city_.toJson();
    }
    return obj;
}

void CityAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    city_ = readHexCoordField(fieldsJson, "city", map::HexCoord::Zero);
}

bool CityAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const CityAction*>(&other);
    return rhs != nullptr && city_ == rhs->city_;
}

std::vector<std::shared_ptr<NotificationAction>> CityAction::withLocation(
    const city::City& cityObj) {
    map::HexCoord loc = map::HexCoord::Zero;
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.getCityLocation) {
        loc = hooks.getCityLocation(cityObj);
    } else {
        const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        if (tileHooks.getCityLocation) {
            loc = tileHooks.getCityLocation(cityObj);
        }
    }
    return withLocation(loc);
}

std::vector<std::shared_ptr<NotificationAction>> CityAction::withLocation(
    map::HexCoord cityLocation) {
    return {
        std::make_shared<LocationAction>(cityLocation),
        std::make_shared<CityAction>(cityLocation)
    };
}

// ============================================================================
// DiplomacyAction
// ============================================================================

DiplomacyAction::DiplomacyAction(const Civilization& otherCiv, bool showTradeVal)
    : showTrade_(showTradeVal) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.getCivId) {
        otherCivName_ = hooks.getCivId(otherCiv);
    } else {
        const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        if (tileHooks.getCivId) {
            otherCivName_ = tileHooks.getCivId(otherCiv);
        }
    }
}

void DiplomacyAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    Civilization* currentCiv = hooks.getWorldScreenSelectedCiv
        ? hooks.getWorldScreenSelectedCiv(worldScreen)
        : nullptr;
    Civilization* otherCiv = hooks.getWorldScreenCivByName
        ? hooks.getWorldScreenCivByName(worldScreen, otherCivName_)
        : nullptr;

    if (currentCiv == nullptr || otherCiv == nullptr) {
        return;
    }

    if (showTrade_ && otherCiv == currentCiv) {
        // Because TradeTable will set up otherCiv against that one,
        // not the one we pass below, and two equal civs will crash - can't look up a DiplomacyManager.
        return;
    }

    // We should not be able to trade with city-states
    const bool otherIsCityState = hooks.isCivCityState && hooks.isCivCityState(*otherCiv);
    const bool currentIsCityState = hooks.isCivCityState && hooks.isCivCityState(*currentCiv);
    if (showTrade_ && (otherIsCityState || currentIsCityState)) {
        showTrade_ = false;
    }

    if (showTrade_ && hooks.isCivAtWarWith && hooks.isCivAtWarWith(*currentCiv, *otherCiv)) {
        showTrade_ = false; // Can't trade right now
    }

    if (hooks.openDiplomacyScreen) {
        hooks.openDiplomacyScreen(worldScreen, *otherCiv, showTrade_);
    }
}

std::shared_ptr<NotificationAction> DiplomacyAction::clone() const {
    return std::make_shared<DiplomacyAction>(otherCivName_, showTrade_);
}

nlohmann::json DiplomacyAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!otherCivName_.empty()) {
        obj["otherCivName"] = otherCivName_;
    }
    if (showTrade_) {
        obj["showTrade"] = showTrade_;
    }
    return obj;
}

void DiplomacyAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    otherCivName_ = readStringField(fieldsJson, "otherCivName", "");
    showTrade_ = readBoolField(fieldsJson, "showTrade", false);
}

bool DiplomacyAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const DiplomacyAction*>(&other);
    return rhs != nullptr &&
           otherCivName_ == rhs->otherCivName_ &&
           showTrade_ == rhs->showTrade_;
}

// ============================================================================
// MayaLongCountAction
// ============================================================================

void MayaLongCountAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openMayaLongCountPopup) {
        hooks.openMayaLongCountPopup(worldScreen);
    }
}

std::shared_ptr<NotificationAction> MayaLongCountAction::clone() const {
    return std::make_shared<MayaLongCountAction>();
}

nlohmann::json MayaLongCountAction::writeFieldsToJson() const {
    return nlohmann::json::object();
}

void MayaLongCountAction::readFieldsFromJson(const nlohmann::json&) {}

bool MayaLongCountAction::equals(const NotificationAction& other) const {
    return dynamic_cast<const MayaLongCountAction*>(&other) != nullptr;
}

// ============================================================================
// MapUnitAction
// ============================================================================

MapUnitAction::MapUnitAction(const map::mapunit::MapUnit& unit)
    : location_(unit.currentTile != nullptr ? unit.currentTile->position.toHexCoord()
                                            : map::HexCoord::Zero),
      id_(unit.id) {}

void MapUnitAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    map::mapunit::MapUnit* unit = nullptr;
    if (id_ != NO_ID && hooks.getWorldScreenSelectedCivUnitById) {
        unit = hooks.getWorldScreenSelectedCivUnitById(worldScreen, id_);
    }

    if (unit != nullptr && unit->currentTile != nullptr) {
        const map::HexCoord unitLocation = unit->currentTile->position.toHexCoord();
        if (hooks.setCenterPositionForceSelectUnit) {
            hooks.setCenterPositionForceSelectUnit(worldScreen, unitLocation, *unit);
        } else if (hooks.setCenterPosition) {
            hooks.setCenterPosition(worldScreen, unitLocation, /*selectUnit=*/true);
        }
    } else if (hooks.setCenterPosition) {
        hooks.setCenterPosition(worldScreen, location_.toHexCoord(), /*selectUnit=*/id_ == NO_ID);
    }
}

std::shared_ptr<NotificationAction> MapUnitAction::clone() const {
    return std::make_shared<MapUnitAction>(location_, id_);
}

nlohmann::json MapUnitAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (location_ != map::HexCoord::Zero) {
        obj["location"] = location_.toJson();
    }
    if (id_ != NO_ID) {
        obj["id"] = id_;
    }
    return obj;
}

void MapUnitAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    location_ = readHexCoordField(fieldsJson, "location", map::HexCoord::Zero);
    id_ = readIntField(fieldsJson, "id", NO_ID);
}

bool MapUnitAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const MapUnitAction*>(&other);
    return rhs != nullptr && location_ == rhs->location_ && id_ == rhs->id_;
}

std::vector<std::shared_ptr<MapUnitAction>> MapUnitAction::of(
    const std::vector<const map::mapunit::MapUnit*>& units) {
    std::vector<std::shared_ptr<MapUnitAction>> result;
    result.reserve(units.size());
    for (const auto* unit : units) {
        if (unit != nullptr) {
            result.push_back(std::make_shared<MapUnitAction>(*unit));
        }
    }
    return result;
}

std::vector<std::shared_ptr<MapUnitAction>> MapUnitAction::of(
    const std::vector<map::mapunit::MapUnit*>& units) {
    std::vector<std::shared_ptr<MapUnitAction>> result;
    result.reserve(units.size());
    for (const auto* unit : units) {
        if (unit != nullptr) {
            result.push_back(std::make_shared<MapUnitAction>(*unit));
        }
    }
    return result;
}

std::vector<std::shared_ptr<MapUnitAction>> MapUnitAction::of(
    const std::vector<std::shared_ptr<map::mapunit::MapUnit>>& units) {
    std::vector<std::shared_ptr<MapUnitAction>> result;
    result.reserve(units.size());
    for (const auto& unit : units) {
        if (unit != nullptr) {
            result.push_back(std::make_shared<MapUnitAction>(*unit));
        }
    }
    return result;
}

// ============================================================================
// CivilopediaAction
// ============================================================================

void CivilopediaAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openCivilopedia) {
        hooks.openCivilopedia(worldScreen, link_);
    }
}

std::shared_ptr<NotificationAction> CivilopediaAction::clone() const {
    return std::make_shared<CivilopediaAction>(link_);
}

nlohmann::json CivilopediaAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!link_.empty()) {
        obj["link"] = link_;
    }
    return obj;
}

void CivilopediaAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    link_ = readStringField(fieldsJson, "link", "");
}

bool CivilopediaAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const CivilopediaAction*>(&other);
    return rhs != nullptr && link_ == rhs->link_;
}

// ============================================================================
// PromoteUnitAction
// ============================================================================

PromoteUnitAction::PromoteUnitAction(const map::mapunit::MapUnit& unit)
    : id(unit.id),
      name_(unit.name),
      location_(unit.currentTile != nullptr ? unit.currentTile->position : map::HexCoord::Zero) {}

void PromoteUnitAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    map::mapunit::MapUnit* unit = nullptr;

    if (id != NO_ID) {
        if (hooks.getWorldScreenSelectedCivUnitById) {
            unit = hooks.getWorldScreenSelectedCivUnitById(worldScreen, id);
        }
    } else if (hooks.getWorldScreenTileMap) {
        map::TileMap* tileMap = hooks.getWorldScreenTileMap(worldScreen);
        Civilization* selectedCiv = hooks.getWorldScreenSelectedCiv
            ? hooks.getWorldScreenSelectedCiv(worldScreen)
            : nullptr;
        if (tileMap != nullptr) {
            map::tile::Tile* tile = tileMap->getOrNull(location_);
            if (tile != nullptr && tile->militaryUnit != nullptr) {
                map::mapunit::MapUnit* milUnit = tile->militaryUnit.get();
                if (milUnit->name == name_ && milUnit->civ == selectedCiv) {
                    unit = milUnit;
                }
            }
        }
    }

    if (unit == nullptr) {
        return;
    }

    if (hooks.openPromotionPicker) {
        hooks.openPromotionPicker(worldScreen, *unit);
    }
}

std::shared_ptr<NotificationAction> PromoteUnitAction::clone() const {
    return std::make_shared<PromoteUnitAction>(name_, location_, id);
}

nlohmann::json PromoteUnitAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!name_.empty()) {
        obj["name"] = name_;
    }
    if (location_ != map::HexCoord::Zero) {
        obj["location"] = location_.toJson();
    }
    if (id != NO_ID) {
        obj["id"] = id;
    }
    return obj;
}

void PromoteUnitAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    name_ = readStringField(fieldsJson, "name", "");
    location_ = readHexCoordField(fieldsJson, "location", map::HexCoord::Zero);
    id = readIntField(fieldsJson, "id", NO_ID);
}

bool PromoteUnitAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const PromoteUnitAction*>(&other);
    return rhs != nullptr &&
           name_ == rhs->name_ &&
           location_ == rhs->location_ &&
           id == rhs->id;
}

// ============================================================================
// OverviewAction
// ============================================================================

void OverviewAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openEmpireOverview) {
        hooks.openEmpireOverview(worldScreen, page_, select_);
    }
}

std::shared_ptr<NotificationAction> OverviewAction::clone() const {
    return std::make_shared<OverviewAction>(page_, select_);
}

nlohmann::json OverviewAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (page_ != EmpireOverviewCategories::Resources) {
        obj["page"] = models::metadata::overviewCategoryName(page_);
    }
    if (!select_.empty()) {
        obj["select"] = select_;
    }
    return obj;
}

void OverviewAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    page_ = EmpireOverviewCategories::Resources;
    if (fieldsJson.is_object() && fieldsJson.contains("page")) {
        const std::string pageName = readStringField(fieldsJson, "page", "");
        if (auto parsed = models::metadata::overviewCategoryFromName(pageName)) {
            page_ = *parsed;
        }
    }
    select_ = readStringField(fieldsJson, "select", "");
}

bool OverviewAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const OverviewAction*>(&other);
    return rhs != nullptr && page_ == rhs->page_ && select_ == rhs->select_;
}

// ============================================================================
// PolicyAction
// ============================================================================

void PolicyAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openPolicyPicker) {
        hooks.openPolicyPicker(worldScreen, select_);
    }
}

std::shared_ptr<NotificationAction> PolicyAction::clone() const {
    return std::make_shared<PolicyAction>(select_);
}

nlohmann::json PolicyAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (select_.has_value()) {
        obj["select"] = *select_;
    }
    return obj;
}

void PolicyAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    select_ = readOptionalStringField(fieldsJson, "select");
}

bool PolicyAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const PolicyAction*>(&other);
    return rhs != nullptr && select_ == rhs->select_;
}

// ============================================================================
// EspionageAction
// ============================================================================

void EspionageAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openEspionageScreen) {
        hooks.openEspionageScreen(worldScreen);
    }
}

std::shared_ptr<NotificationAction> EspionageAction::clone() const {
    return std::make_shared<EspionageAction>();
}

nlohmann::json EspionageAction::writeFieldsToJson() const {
    return nlohmann::json::object();
}

void EspionageAction::readFieldsFromJson(const nlohmann::json&) {}

bool EspionageAction::equals(const NotificationAction& other) const {
    return dynamic_cast<const EspionageAction*>(&other) != nullptr;
}

std::vector<std::shared_ptr<NotificationAction>> EspionageAction::withLocation(
    const std::optional<map::HexCoord>& location) {
    std::vector<std::shared_ptr<NotificationAction>> result;
    if (location.has_value()) {
        result.push_back(std::make_shared<LocationAction>(*location));
    }
    result.push_back(std::make_shared<EspionageAction>());
    return result;
}

// ============================================================================
// LinkAction
// ============================================================================

void LinkAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    (void)worldScreen;
    if (url_.empty()) {
        return;
    }
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openURI) {
        hooks.openURI(url_);
    } else {
        gdx::Gdx::net().openURI(url_);
    }
}

std::shared_ptr<NotificationAction> LinkAction::clone() const {
    return std::make_shared<LinkAction>(url_);
}

nlohmann::json LinkAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (!url_.empty()) {
        obj["url"] = url_;
    }
    return obj;
}

void LinkAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    url_ = readStringField(fieldsJson, "url", "");
}

bool LinkAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const LinkAction*>(&other);
    return rhs != nullptr && url_ == rhs->url_;
}

// ============================================================================
// ReligionAction
// ============================================================================

void ReligionAction::execute(ui::screens::worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentNotificationActionHooks();
    if (hooks.openEmpireOverview) {
        hooks.openEmpireOverview(
            worldScreen,
            EmpireOverviewCategories::Religion,
            religionName_.value_or(""));
    }
}

std::shared_ptr<NotificationAction> ReligionAction::clone() const {
    return std::make_shared<ReligionAction>(religionName_);
}

nlohmann::json ReligionAction::writeFieldsToJson() const {
    nlohmann::json obj = nlohmann::json::object();
    if (religionName_.has_value()) {
        obj["religionName"] = *religionName_;
    }
    return obj;
}

void ReligionAction::readFieldsFromJson(const nlohmann::json& fieldsJson) {
    religionName_ = readOptionalStringField(fieldsJson, "religionName");
}

bool ReligionAction::equals(const NotificationAction& other) const {
    const auto* rhs = dynamic_cast<const ReligionAction*>(&other);
    return rhs != nullptr && religionName_ == rhs->religionName_;
}

std::vector<std::shared_ptr<NotificationAction>> ReligionAction::withLocation(
    const std::optional<map::HexCoord>& location,
    const std::optional<std::string>& religionName) {
    std::vector<std::shared_ptr<NotificationAction>> result;
    if (location.has_value()) {
        result.push_back(std::make_shared<LocationAction>(*location));
    }
    result.push_back(std::make_shared<ReligionAction>(religionName));
    return result;
}

// ============================================================================
// NotificationActionsDeserializer
// ============================================================================

std::vector<std::shared_ptr<NotificationAction>> NotificationActionsDeserializer::read(
    const json::UncivJson&,
    const nlohmann::json& jsonData) const {
    return read(jsonData);
}

std::vector<std::shared_ptr<NotificationAction>> NotificationActionsDeserializer::read(
    const nlohmann::json& jsonData) const {
    std::vector<std::shared_ptr<NotificationAction>> result;
    if (!jsonData.is_object()) {
        return result;
    }

    tryReadNotificationAction<LocationAction>(jsonData, result);
    tryReadNotificationAction<TechAction>(jsonData, result);
    tryReadNotificationAction<CityAction>(jsonData, result);
    tryReadNotificationAction<DiplomacyAction>(jsonData, result);
    tryReadNotificationAction<MayaLongCountAction>(jsonData, result);
    tryReadNotificationAction<MapUnitAction>(jsonData, result);
    tryReadNotificationAction<CivilopediaAction>(jsonData, result);
    tryReadNotificationAction<PromoteUnitAction>(jsonData, result);
    tryReadNotificationAction<OverviewAction>(jsonData, result);
    tryReadNotificationAction<PolicyAction>(jsonData, result);
    tryReadNotificationAction<EspionageAction>(jsonData, result);
    tryReadNotificationAction<LinkAction>(jsonData, result);
    tryReadNotificationAction<ReligionAction>(jsonData, result);

    return result;
}

std::shared_ptr<NotificationAction> NotificationActionsDeserializer::fromJson(
    const nlohmann::json& jsonData) {
    NotificationActionsDeserializer deserializer;
    auto parsed = deserializer.read(jsonData);
    return parsed.empty() ? nullptr : std::move(parsed.front());
}

void to_json(nlohmann::json& j, const NotificationAction& action) {
    j = action.toJson();
}

void to_json(nlohmann::json& j, const std::shared_ptr<NotificationAction>& action) {
    if (action) {
        j = action->toJson();
    } else {
        j = nullptr;
    }
}

} // namespace unciv::logic::civilization
