#include "unciv/models/UnitAction.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/utils/Randomness.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models {

namespace {

// UTF-8 encoding of Fonts.death (U+2620 skull and crossbones) and Constants.repair.
constexpr const char* kFontsDeathGlyph = "\xE2\x98\xA0";
constexpr const char* kConstantsRepair = "Repair";

std::size_t unitActionTypeIndex(UnitActionType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(UNIT_ACTION_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid UnitActionType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<UnitActionTypeMetadata, UNIT_ACTION_TYPE_COUNT>& unitActionTypeTable() {
    static const std::array<UnitActionTypeMetadata, UNIT_ACTION_TYPE_COUNT> kTable = {{
        {UnitActionType::StopEscortFormation, "StopEscortFormation", "Stop Escort formation"},
        {UnitActionType::EscortFormation, "EscortFormation", "Escort formation"},
        {UnitActionType::Automate, "Automate", "Automate"},
        {UnitActionType::StopAutomation, "StopAutomation", "Stop automation"},
        {UnitActionType::StopMovement, "StopMovement", "Stop movement"},
        {UnitActionType::Sleep, "Sleep", "Sleep"},
        {UnitActionType::SleepUntilHealed, "SleepUntilHealed", "Sleep until healed"},
        {UnitActionType::Fortify, "Fortify", "Fortify"},
        {UnitActionType::FortifyUntilHealed, "FortifyUntilHealed", "Fortify until healed"},
        {UnitActionType::Guard, "Guard", "Guard"},
        {UnitActionType::Explore, "Explore", "Explore"},
        {UnitActionType::StopExploration, "StopExploration", "Stop exploration"},
        {UnitActionType::Upgrade, "Upgrade", "Upgrade to [unitType] ([goldCost] gold)"},
        {UnitActionType::Transform, "Transform", "Transform"},
        {UnitActionType::Pillage, "Pillage", "Pillage"},
        {UnitActionType::Paradrop, "Paradrop", "Paradrop"},
        {UnitActionType::AirSweep, "AirSweep", "Air Sweep"},
        {UnitActionType::SetUp, "SetUp", "Set up"},
        {UnitActionType::FoundCity, "FoundCity", "Found city"},
        {UnitActionType::Repair, "Repair", kConstantsRepair},
        {UnitActionType::CreateImprovement, "CreateImprovement", "Create"},
        {UnitActionType::HurryResearch,
         "HurryResearch",
         std::string("{Hurry Research} (") + kFontsDeathGlyph + ")"},
        {UnitActionType::HurryPolicy,
         "HurryPolicy",
         std::string("{Hurry Policy} (") + kFontsDeathGlyph + ")"},
        {UnitActionType::HurryWonder,
         "HurryWonder",
         std::string("{Hurry Wonder} (") + kFontsDeathGlyph + ")"},
        {UnitActionType::HurryBuilding,
         "HurryBuilding",
         std::string("{Hurry Construction} (") + kFontsDeathGlyph + ")"},
        {UnitActionType::ConductTradeMission,
         "ConductTradeMission",
         std::string("{Conduct Trade Mission} (") + kFontsDeathGlyph + ")"},
        {UnitActionType::FoundReligion, "FoundReligion", "Found a Religion"},
        {UnitActionType::TriggerUnique, "TriggerUnique", "Trigger unique"},
        {UnitActionType::SpreadReligion, "SpreadReligion", "Spread [religionName]"},
        {UnitActionType::RemoveHeresy, "RemoveHeresy", "Remove Heresy"},
        {UnitActionType::EnhanceReligion, "EnhanceReligion", "Enhance a Religion"},
        {UnitActionType::GiftUnit, "GiftUnit", "Gift unit"},
        {UnitActionType::Skip, "Skip", "Skip turn"},
        {UnitActionType::AddInCapital, "AddInCapital", "Add in capital"}
    }};
    return kTable;
}

} // namespace

// ============================================================================
// UnitActionType utilities
// ============================================================================

const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& UnitActionTypeUtil::entries() {
    static const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT> kEntries = {
        UnitActionType::StopEscortFormation,
        UnitActionType::EscortFormation,
        UnitActionType::Automate,
        UnitActionType::StopAutomation,
        UnitActionType::StopMovement,
        UnitActionType::Sleep,
        UnitActionType::SleepUntilHealed,
        UnitActionType::Fortify,
        UnitActionType::FortifyUntilHealed,
        UnitActionType::Guard,
        UnitActionType::Explore,
        UnitActionType::StopExploration,
        UnitActionType::Upgrade,
        UnitActionType::Transform,
        UnitActionType::Pillage,
        UnitActionType::Paradrop,
        UnitActionType::AirSweep,
        UnitActionType::SetUp,
        UnitActionType::FoundCity,
        UnitActionType::Repair,
        UnitActionType::CreateImprovement,
        UnitActionType::HurryResearch,
        UnitActionType::HurryPolicy,
        UnitActionType::HurryWonder,
        UnitActionType::HurryBuilding,
        UnitActionType::ConductTradeMission,
        UnitActionType::FoundReligion,
        UnitActionType::TriggerUnique,
        UnitActionType::SpreadReligion,
        UnitActionType::RemoveHeresy,
        UnitActionType::EnhanceReligion,
        UnitActionType::GiftUnit,
        UnitActionType::Skip,
        UnitActionType::AddInCapital
    };
    return kEntries;
}

const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& UnitActionTypeUtil::values() {
    return entries();
}

const UnitActionTypeMetadata& UnitActionTypeUtil::metadata(UnitActionType type) {
    return unitActionTypeTable()[unitActionTypeIndex(type)];
}

const std::string& UnitActionTypeUtil::name(UnitActionType type) {
    return metadata(type).name;
}

const std::string& UnitActionTypeUtil::value(UnitActionType type) {
    return metadata(type).value;
}

int UnitActionTypeUtil::ordinal(UnitActionType type) {
    return static_cast<int>(unitActionTypeIndex(type));
}

UnitActionType UnitActionTypeUtil::valueOf(std::string_view enumName) {
    if (const auto parsed = safeValueOf(enumName)) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown UnitActionType: " + std::string(enumName));
}

std::optional<UnitActionType> UnitActionTypeUtil::safeValueOf(std::string_view enumName) {
    static const std::unordered_map<std::string, UnitActionType> kByName = []() {
        std::unordered_map<std::string, UnitActionType> map;
        map.reserve(UNIT_ACTION_TYPE_COUNT);
        for (const auto& meta : unitActionTypeTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    const auto it = kByName.find(std::string(enumName));
    if (it == kByName.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<UnitActionType> UnitActionTypeUtil::fromValue(std::string_view valueStr) {
    for (const auto& meta : unitActionTypeTable()) {
        if (meta.value == valueStr) {
            return meta.type;
        }
    }
    return std::nullopt;
}

bool UnitActionTypeUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& UnitActionTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& meta : unitActionTypeTable()) {
            set.insert(meta.name);
        }
        return set;
    }();
    return kNames;
}

nlohmann::json UnitActionTypeUtil::toJson(UnitActionType type) {
    return name(type);
}

UnitActionType UnitActionTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (unwrapped.is_string()) {
        return valueOf(unwrapped.get_ref<const std::string&>());
    }
    throw std::invalid_argument("Invalid UnitActionType JSON value");
}

const UnitActionTypeMetadata& unitActionTypeMetadata(UnitActionType type) {
    return UnitActionTypeUtil::metadata(type);
}

const std::string& unitActionTypeName(UnitActionType type) {
    return UnitActionTypeUtil::name(type);
}

const std::string& unitActionTypeValue(UnitActionType type) {
    return UnitActionTypeUtil::value(type);
}

UnitActionType unitActionTypeValueOf(std::string_view enumName) {
    return UnitActionTypeUtil::valueOf(enumName);
}

std::optional<UnitActionType> unitActionTypeSafeValueOf(std::string_view enumName) {
    return UnitActionTypeUtil::safeValueOf(enumName);
}

std::optional<UnitActionType> unitActionTypeFromValue(std::string_view valueStr) {
    return UnitActionTypeUtil::fromValue(valueStr);
}

std::ostream& operator<<(std::ostream& os, UnitActionType type) {
    return os << unitActionTypeName(type);
}

void to_json(nlohmann::json& j, UnitActionType type) {
    j = UnitActionTypeUtil::toJson(type);
}

void from_json(const nlohmann::json& j, UnitActionType& type) {
    type = UnitActionTypeUtil::fromJson(j);
}

// ============================================================================
// UnitActionConfirmation
// ============================================================================

nlohmann::json UnitActionConfirmation::toJson() const {
    return nlohmann::json{{"question", question}, {"confirmText", confirmText}};
}

UnitActionConfirmation UnitActionConfirmation::fromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    UnitActionConfirmation result;
    if (!obj.is_object()) {
        return result;
    }
    if (const auto it = obj.find("question"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            result.question = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("confirmText"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            result.confirmText = v.get<std::string>();
        }
    }
    return result;
}

void to_json(nlohmann::json& j, const UnitActionConfirmation& confirmation) {
    j = confirmation.toJson();
}

void from_json(const nlohmann::json& j, UnitActionConfirmation& confirmation) {
    confirmation = UnitActionConfirmation::fromJson(j);
}

// ============================================================================
// UnitAction
// ============================================================================

UnitAction::UnitAction()
    : type(UnitActionType::Skip), title(unitActionTypeValue(UnitActionType::Skip)) {}

UnitAction::UnitAction(UnitActionType actionType)
    : type(actionType), title(unitActionTypeValue(actionType)) {}

UnitAction::UnitAction(Params params)
    : type(params.type),
      title(params.title.has_value() ? std::move(*params.title) : unitActionTypeValue(params.type)),
      isCurrentAction(params.isCurrentAction),
      associatedUnique(std::move(params.associatedUnique)),
      confirmation(std::move(params.confirmation)),
      id(std::move(params.id)),
      action(std::move(params.action)) {}

UnitAction::UnitAction(UnitActionType actionType,
                       std::string titleVal,
                       bool currentAction,
                       std::optional<ruleset::unique::Unique> unique,
                       std::optional<UnitActionConfirmation> confirm,
                       std::optional<std::string> actionId,
                       ActionCallback callback)
    : type(actionType),
      title(std::move(titleVal)),
      isCurrentAction(currentAction),
      associatedUnique(std::move(unique)),
      confirmation(std::move(confirm)),
      id(std::move(actionId)),
      action(std::move(callback)) {}

UnitAction UnitAction::withAction(UnitActionType actionType,
                                  ActionCallback callback,
                                  bool currentAction) {
    return UnitAction(actionType,
                      unitActionTypeValue(actionType),
                      currentAction,
                      std::nullopt,
                      std::nullopt,
                      std::nullopt,
                      std::move(callback));
}

bool UnitAction::equals(const UnitAction& other) const noexcept {
    if (this == &other) {
        return true;
    }
    if (type != other.type) {
        return false;
    }
    if (isCurrentAction != other.isCurrentAction) {
        return false;
    }
    if (static_cast<bool>(action) != static_cast<bool>(other.action)) {
        return false;
    }
    return true;
}

std::int32_t UnitAction::hashCode() const noexcept {
    const std::int32_t typeHash = static_cast<std::int32_t>(static_cast<int>(type));
    const std::int32_t currentHash = isCurrentAction ? 1231 : 1237;
    const std::int32_t actionHash = static_cast<bool>(action) ? 1 : 0;
    return utils::hashOf(typeHash, currentHash, actionHash);
}

std::string UnitAction::toString() const {
    return "UnitAction(type=" + unitActionTypeName(type) +
           ", title='" + title +
           "', isCurrentAction=" + (isCurrentAction ? "true" : "false") + ")";
}

nlohmann::json UnitAction::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["type"] = unitActionTypeName(type);
    if (title != unitActionTypeValue(type)) {
        j["title"] = title;
    }
    if (isCurrentAction) {
        j["isCurrentAction"] = isCurrentAction;
    }
    if (associatedUnique.has_value()) {
        j["associatedUnique"] = associatedUnique->toJson();
    }
    if (confirmation.has_value()) {
        j["confirmation"] = confirmation->toJson();
    }
    if (id.has_value()) {
        j["id"] = *id;
    }
    return j;
}

UnitAction UnitAction::fromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return UnitAction{};
    }

    UnitActionType parsedType = UnitActionType::Skip;
    if (const auto it = obj.find("type"); it != obj.end() && !it->is_null()) {
        parsedType = UnitActionTypeUtil::fromJson(*it);
    }

    UnitAction result(parsedType);
    if (const auto it = obj.find("title"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            result.title = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("isCurrentAction"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_boolean()) {
            result.isCurrentAction = v.get<bool>();
        }
    }
    if (const auto it = obj.find("associatedUnique"); it != obj.end() && !it->is_null()) {
        result.associatedUnique = ruleset::unique::Unique::fromJson(*it);
    }
    if (const auto it = obj.find("confirmation"); it != obj.end() && !it->is_null()) {
        result.confirmation = UnitActionConfirmation::fromJson(*it);
    }
    if (const auto it = obj.find("id"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            result.id = v.get<std::string>();
        }
    }
    return result;
}

std::ostream& operator<<(std::ostream& os, const UnitAction& action) {
    return os << action.toString();
}

void to_json(nlohmann::json& j, const UnitAction& action) {
    j = action.toJson();
}

void from_json(const nlohmann::json& j, UnitAction& action) {
    action = UnitAction::fromJson(j);
}

// ============================================================================
// UpgradeUnitAction
// ============================================================================

UpgradeUnitAction::UpgradeUnitAction(std::string titleVal,
                                     logic::map::mapunit::PossibleUpgrade upgradeVal,
                                     ActionCallback callback)
    : UnitAction(UnitActionType::Upgrade,
                 std::move(titleVal),
                 false,
                 upgradeVal.unique,
                 std::nullopt,
                 upgradeVal.upgradedUnit != nullptr
                     ? std::optional<std::string>(upgradeVal.upgradedUnit->name)
                     : std::nullopt,
                 std::move(callback)),
      upgrade(std::move(upgradeVal)) {}

const ruleset::unit::BaseUnit& UpgradeUnitAction::unitToUpgradeTo() const {
    return upgrade.getUpgradedUnit();
}

nlohmann::json UpgradeUnitAction::toJson() const {
    nlohmann::json j = UnitAction::toJson();
    if (upgrade.upgradedUnit != nullptr) {
        j["unitToUpgradeTo"] = upgrade.upgradedUnit->name;
    }
    if (upgrade.isSpecial) {
        j["isSpecial"] = upgrade.isSpecial;
    }
    j["availability"] = logic::map::mapunit::upgradeAvailabilityName(upgrade.availability);
    if (upgrade.goldCostOfUpgrade != 0) {
        j["goldCostOfUpgrade"] = upgrade.goldCostOfUpgrade;
    }
    if (!upgrade.newResourceRequirements.empty()) {
        j["newResourceRequirements"] = upgrade.newResourceRequirements.toJson();
    }
    return j;
}

} // namespace unciv::models
