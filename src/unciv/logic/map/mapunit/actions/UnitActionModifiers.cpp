#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

namespace {

using models::ruleset::Ruleset;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::Stats;
using models::stats::StatUtil;
using models::translations::removeConditionals;
using models::translations::tr;

// UTF-8 font icon encodings mirroring com.unciv.ui.components.fonts.Fonts:
//   death    = U+2620 (skull and crossbones)
//   movement = U+27A1 (black rightwards arrow)
constexpr const char* kFontsDeathGlyph = "\xE2\x98\xA0";
constexpr const char* kFontsMovementGlyph = "\xE2\x9E\xA1";

std::mutex& actionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitActionRuntimeHooks& actionHooksSlot() {
    static UnitActionRuntimeHooks hooks;
    return hooks;
}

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
        {UnitActionType::Repair, "Repair", "Repair"},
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

int parseIntParam(std::string_view s) {
    if (const auto parsed = gdx::str::toIntOrNull(s)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid integer parameter in unit action unique: " +
                                std::string(s));
}

bool resolveIsCivGodMode(const UnitActionRuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivGodMode) {
        return baseUnitHooks.isCivGodMode(civ);
    }
    const GameInfo* gameInfo = nullptr;
    if (hooks.getCivGameInfo) {
        gameInfo = hooks.getCivGameInfo(civ);
    } else if (const auto mapUnitHooks = MapUnit::getRuntimeHooks(); mapUnitHooks.getCivGameInfo) {
        gameInfo = mapUnitHooks.getCivGameInfo(civ);
    } else if (const auto tileHooks = tile::Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        gameInfo = tileHooks.getCivGameInfo(civ);
    } else if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        gameInfo = ctxHooks.getCivGameInfo(&civ);
    }
    if (gameInfo != nullptr) {
        const auto tileHooks = tile::Tile::getRuntimeHooks();
        if (tileHooks.isGameInfoGodMode) {
            return tileHooks.isGameInfoGodMode(*gameInfo);
        }
    }
    return false;
}

bool resolveHasCityStatToBuy(const UnitActionRuntimeHooks& hooks,
                             const city::City& city,
                             const civilization::Civilization* civ,
                             Stat stat,
                             int price) {
    if (hooks.hasCityStatToBuy) {
        return hooks.hasCityStatToBuy(city, stat, price);
    }
    if (civ != nullptr && resolveIsCivGodMode(hooks, *civ)) {
        return true;
    }
    if (price == 0) {
        return true;
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityStatReserve) {
        return ctxHooks.getCityStatReserve(&city, stat) >= price;
    }
    if (civ != nullptr && StatUtil::hasCivWideField(stat) && ctxHooks.getCivStatReserve) {
        return ctxHooks.getCivStatReserve(civ, stat) >= price;
    }
    return false;
}

bool resolveHasCivStatToBuy(const UnitActionRuntimeHooks& hooks,
                            const civilization::Civilization& civ,
                            Stat stat,
                            int price) {
    if (hooks.hasCivStatToBuy) {
        return hooks.hasCivStatToBuy(civ, stat, price);
    }
    if (resolveIsCivGodMode(hooks, civ)) {
        return true;
    }
    if (price == 0) {
        return true;
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivStatReserve) {
        return ctxHooks.getCivStatReserve(&civ, stat) >= price;
    }
    return false;
}

int resolveCivResourceAmount(const UnitActionRuntimeHooks& hooks,
                             const civilization::Civilization& civ,
                             const std::string& resourceName) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resourceName);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivResourceAmount) {
        return tileHooks.getCivResourceAmount(civ, resourceName);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivResourceAmount) {
        return baseUnitHooks.getCivResourceAmount(civ, resourceName);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resourceName);
    }
    return 0;
}

void resolveAddCivStat(const UnitActionRuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       Stat stat,
                       int amount) {
    if (hooks.addCivStat) {
        hooks.addCivStat(civ, stat, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, stat, amount);
        return;
    }
    if (stat == Stat::Gold) {
        if (hooks.addCivGold) {
            hooks.addCivGold(civ, amount);
            return;
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.addCivGold) {
            mapUnitHooks.addCivGold(civ, amount);
            return;
        }
    }
}

void resolveAddCityStat(const UnitActionRuntimeHooks& hooks,
                        city::City& city,
                        Stat stat,
                        int amount) {
    if (hooks.addCityStat) {
        hooks.addCityStat(city, stat, amount);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCityStat) {
        tileHooks.addCityStat(city, stat, amount);
    }
}

void resolveGainStockpiledResource(const UnitActionRuntimeHooks& hooks,
                                   civilization::Civilization& civ,
                                   const TileResource& resource,
                                   int amount) {
    if (hooks.civGainStockpiledResource) {
        hooks.civGainStockpiledResource(civ, resource, amount);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.civGainStockpiledResource) {
        tileHooks.civGainStockpiledResource(civ, resource, amount);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.civGainStockpiledResource) {
        triggerHooks.civGainStockpiledResource(&civ, &resource, amount);
    }
}

const Ruleset* resolveUnitRuleset(const UnitActionRuntimeHooks& hooks, const MapUnit& unit) {
    if (unit.civ != nullptr && hooks.getCivGameInfo && hooks.getGameInfoRuleset) {
        if (const GameInfo* gi = hooks.getCivGameInfo(*unit.civ)) {
            if (const Ruleset* rs = hooks.getGameInfoRuleset(*gi)) {
                return rs;
            }
        }
    }
    return unit.getRulesetOrNull();
}

} // namespace

// ============================================================================
// UnitActionRuntimeHooks management
// ============================================================================

void setUnitActionRuntimeHooks(UnitActionRuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(actionHooksMutex());
    actionHooksSlot() = std::move(hooks);
}

UnitActionRuntimeHooks getUnitActionRuntimeHooks() {
    std::lock_guard<std::mutex> lock(actionHooksMutex());
    return actionHooksSlot();
}

void resetUnitActionRuntimeHooks() {
    std::lock_guard<std::mutex> lock(actionHooksMutex());
    actionHooksSlot() = UnitActionRuntimeHooks{};
}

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
    if (j.is_string()) {
        return valueOf(j.get_ref<const std::string&>());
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
    UnitActionConfirmation result;
    if (j.is_object()) {
        if (j.contains("question") && j["question"].is_string()) {
            result.question = j["question"].get<std::string>();
        }
        if (j.contains("confirmText") && j["confirmText"].is_string()) {
            result.confirmText = j["confirmText"].get<std::string>();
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
// UnitActionData & UpgradeUnitActionData
// ============================================================================

UnitActionData::UnitActionData()
    : type(UnitActionType::Skip), title(unitActionTypeValue(UnitActionType::Skip)) {}

UnitActionData::UnitActionData(UnitActionType actionType)
    : type(actionType), title(unitActionTypeValue(actionType)) {}

UnitActionData::UnitActionData(UnitActionType actionType,
                               std::string titleVal,
                               bool currentAction,
                               std::optional<Unique> unique,
                               std::optional<UnitActionConfirmation> confirm,
                               std::optional<std::string> actionId,
                               ActionCallback callback,
                               std::optional<PossibleUpgrade> possibleUpgrade)
    : type(actionType),
      title(std::move(titleVal)),
      isCurrentAction(currentAction),
      associatedUnique(std::move(unique)),
      confirmation(std::move(confirm)),
      id(std::move(actionId)),
      action(std::move(callback)),
      upgrade(std::move(possibleUpgrade)) {}

UnitActionData UnitActionData::withAction(UnitActionType actionType,
                                          ActionCallback callback,
                                          bool currentAction) {
    return UnitActionData(
        actionType,
        unitActionTypeValue(actionType),
        currentAction,
        std::nullopt,
        std::nullopt,
        std::nullopt,
        std::move(callback));
}

std::string UnitActionData::toString() const {
    return "UnitAction(type=" + unitActionTypeName(type) +
           ", title='" + title +
           "', isCurrentAction=" + (isCurrentAction ? "true" : "false") + ")";
}

bool UnitActionData::equals(const UnitActionData& other) const noexcept {
    if (this == &other) {
        return true;
    }
    return type == other.type &&
           isCurrentAction == other.isCurrentAction &&
           static_cast<bool>(action) == static_cast<bool>(other.action);
}

std::int32_t UnitActionData::hashCode() const noexcept {
    std::uint32_t h = static_cast<std::uint32_t>(static_cast<int>(type));
    h = h * 31u + (isCurrentAction ? 1231u : 1237u);
    h = h * 31u + (static_cast<bool>(action) ? 1u : 0u);
    return static_cast<std::int32_t>(h);
}

std::ostream& operator<<(std::ostream& os, const UnitActionData& actionData) {
    return os << actionData.toString();
}

UpgradeUnitActionData::UpgradeUnitActionData(std::string titleVal,
                                             PossibleUpgrade upgradeVal,
                                             ActionCallback callback)
    : UnitActionData(UnitActionType::Upgrade,
                     std::move(titleVal),
                     false,
                     upgradeVal.unique,
                     std::nullopt,
                     upgradeVal.getUpgradedUnit().name,
                     std::move(callback),
                     std::move(upgradeVal)) {}

const PossibleUpgrade& UpgradeUnitActionData::getUpgrade() const {
    if (!upgrade.has_value()) {
        throw std::logic_error("UpgradeUnitActionData::getUpgrade: upgrade is unset");
    }
    return *upgrade;
}

const BaseUnit& UpgradeUnitActionData::unitToUpgradeToRef() const {
    return getUpgrade().getUpgradedUnit();
}

// ============================================================================
// UnitActionModifiers
// ============================================================================

bool UnitActionModifiers::canUse(const MapUnit& unit, const Unique& actionUnique) {
    const std::optional<int> left = usagesLeft(unit, actionUnique);
    return !left.has_value() || *left > 0;
}

std::vector<const Unique*> UnitActionModifiers::getUsableUnitActionUniques(
    const MapUnit& unit, UniqueType actionUniqueType) {
    const auto matching = unit.getMatchingUniques(actionUniqueType);
    std::vector<const Unique*> result;
    result.reserve(matching.size());
    for (const Unique* unique : matching) {
        if (unique == nullptr) {
            continue;
        }
        if (unique->hasModifier(UniqueType::UnitActionExtraLimitedTimes)) {
            continue;
        }
        if (canUse(unit, *unique)) {
            result.push_back(unique);
        }
    }
    return result;
}

int UnitActionModifiers::getMovementPointsToUse(const MapUnit& unit,
                                                const Unique& actionUnique,
                                                bool defaultAllMovement) {
    if (actionUnique.hasModifier(UniqueType::UnitActionMovementCostAll)) {
        return unit.getMaxMovement();
    }

    std::optional<int> movementCost;
    for (const Unique& modifier : actionUnique.modifiers) {
        if ((modifier.type == UniqueType::UnitActionMovementCost ||
             modifier.type == UniqueType::UnitActionMovementCostRequired) &&
            !modifier.params.empty()) {
            const int cost = parseIntParam(modifier.params[0]);
            if (!movementCost.has_value() || cost > *movementCost) {
                movementCost = cost;
            }
        }
    }

    if (movementCost.has_value()) {
        return *movementCost;
    }
    return defaultAllMovement ? unit.getMaxMovement() : 1;
}

int UnitActionModifiers::getMovementPointsRequired(const Unique& actionUnique) {
    if (actionUnique.hasModifier(UniqueType::UnitActionMovementCostAll)) {
        return 1;
    }

    std::optional<int> movementCostRequired;
    for (const Unique& modifier :
         actionUnique.getModifiers(UniqueType::UnitActionMovementCostRequired)) {
        if (!modifier.params.empty()) {
            const int cost = parseIntParam(modifier.params[0]);
            if (!movementCostRequired.has_value() || cost < *movementCostRequired) {
                movementCostRequired = cost;
            }
        }
    }
    return movementCostRequired.value_or(1);
}

bool UnitActionModifiers::canSpendStatsCost(const MapUnit& unit, const Unique& actionUnique) {
    const auto hooks = getUnitActionRuntimeHooks();
    const city::City* closestCity = unit.getClosestCity();

    for (const Unique& conditional : actionUnique.getModifiers(UniqueType::UnitActionStatsCost)) {
        for (const auto& [stat, value] : conditional.stats()) {
            const int intValue = static_cast<int>(value);
            if (closestCity != nullptr) {
                if (!resolveHasCityStatToBuy(hooks, *closestCity, unit.civ, stat, intValue)) {
                    return false;
                }
            } else if (StatUtil::hasCivWideField(stat)) {
                if (unit.civ == nullptr ||
                    !resolveHasCivStatToBuy(hooks, *unit.civ, stat, intValue)) {
                    return false;
                }
            } else {
                return false; // no city to spend the Stat
            }
        }
    }

    return true;
}

bool UnitActionModifiers::canSpendStockpileCost(const MapUnit& unit, const Unique& actionUnique) {
    const auto hooks = getUnitActionRuntimeHooks();
    for (const Unique& conditional :
         actionUnique.getModifiers(UniqueType::UnitActionStockpileCost)) {
        if (conditional.params.size() < 2) {
            continue;
        }
        const int amount = parseIntParam(conditional.params[0]);
        const std::string& resourceName = conditional.params[1];
        const int available =
            unit.civ != nullptr ? resolveCivResourceAmount(hooks, *unit.civ, resourceName) : 0;
        if (available < amount) {
            return false;
        }
    }
    return true;
}

bool UnitActionModifiers::canActivateSideEffects(const MapUnit& unit, const Unique& actionUnique) {
    if (!canUse(unit, actionUnique)) {
        return false;
    }
    if (getMovementPointsRequired(actionUnique) >
        static_cast<int>(std::ceil(unit.currentMovement))) {
        return false;
    }
    if (!canSpendStatsCost(unit, actionUnique)) {
        return false;
    }
    if (!canSpendStockpileCost(unit, actionUnique)) {
        return false;
    }
    return true;
}

void UnitActionModifiers::activateSideEffects(MapUnit& unit,
                                              const Unique& actionUnique,
                                              bool defaultAllMovement) {
    const auto hooks = getUnitActionRuntimeHooks();
    const int movementCost = getMovementPointsToUse(unit, actionUnique, defaultAllMovement);
    unit.useMovementPoints(static_cast<float>(movementCost));

    const std::string strippedActionText = removeConditionals(actionUnique.text);

    for (const Unique& conditional : actionUnique.modifiers) {
        if (!conditional.type.has_value()) {
            continue;
        }
        switch (*conditional.type) {
            case UniqueType::UnitActionConsumeUnit:
                unit.consume();
                break;

            case UniqueType::UnitActionLimitedTimes:
            case UniqueType::UnitActionOnce: {
                if (usagesLeft(unit, actionUnique) == std::optional<int>(1) &&
                    actionUnique.hasModifier(UniqueType::UnitActionAfterWhichConsumed)) {
                    unit.consume();
                    continue;
                }
                const int usagesSoFar = unit.abilityToTimesUsed.getOrDefault(strippedActionText, 0);
                unit.abilityToTimesUsed.put(strippedActionText, usagesSoFar + 1);
                break;
            }

            case UniqueType::UnitActionStatsCost: {
                // Apply Stat costs, either Civ-wide or local city
                // (should have validated this does not go negative)
                for (const auto& [stat, value] : conditional.stats()) {
                    const int intValue = static_cast<int>(value);
                    if (StatUtil::hasCivWideField(stat)) {
                        if (unit.civ != nullptr) {
                            resolveAddCivStat(hooks, *unit.civ, stat, -intValue);
                        }
                    } else if (city::City* closestCity = unit.getClosestCity()) {
                        resolveAddCityStat(hooks, *closestCity, stat, -intValue);
                    }
                }
                break;
            }

            case UniqueType::UnitActionStockpileCost: {
                if (conditional.params.size() < 2) {
                    break;
                }
                const int amount = parseIntParam(conditional.params[0]);
                const std::string& resourceName = conditional.params[1];
                if (const Ruleset* ruleset = resolveUnitRuleset(hooks, unit)) {
                    const TileResource* resource = ruleset->tileResources.getPtr(resourceName);
                    if (resource != nullptr && resource->isStockpiled() && unit.civ != nullptr) {
                        resolveGainStockpiledResource(hooks, *unit.civ, *resource, -amount);
                    }
                }
                break;
            }

            case UniqueType::UnitActionRemovingPromotion: {
                if (conditional.params.empty()) {
                    break;
                }
                const std::string& promotionName = conditional.params[0];
                // If the unit has a status with this name, remove that instead - the promotion is safe
                if (unit.hasStatus(promotionName)) {
                    unit.removeStatus(promotionName);
                } else { // Check for real promotion
                    unit.promotions.removePromotion(promotionName);
                }
                break;
            }

            default:
                continue;
        }
    }
}

std::optional<int> UnitActionModifiers::usagesLeft(const MapUnit& unit,
                                                   const Unique& actionUnique) {
    const std::optional<int> usagesTotal = getMaxUsages(unit, actionUnique);
    if (!usagesTotal.has_value()) {
        return std::nullopt;
    }
    const int usagesSoFar =
        unit.abilityToTimesUsed.getOrDefault(removeConditionals(actionUnique.text), 0);
    return *usagesTotal - usagesSoFar;
}

std::optional<int> UnitActionModifiers::getMaxUsages(const MapUnit& unit,
                                                     const Unique& actionUnique) {
    int extraTimes = 0;
    if (actionUnique.type.has_value()) {
        const std::string strippedText = removeConditionals(actionUnique.text);
        for (const Unique* candidate : unit.getMatchingUniques(*actionUnique.type)) {
            if (candidate == nullptr) {
                continue;
            }
            if (removeConditionals(candidate->text) != strippedText) {
                continue;
            }
            for (const Unique& extraMod :
                 candidate->getModifiers(UniqueType::UnitActionExtraLimitedTimes)) {
                if (!extraMod.params.empty()) {
                    extraTimes += parseIntParam(extraMod.params[0]);
                }
            }
        }
    }

    std::optional<int> times;
    for (const Unique& limitMod : actionUnique.getModifiers(UniqueType::UnitActionLimitedTimes)) {
        if (!limitMod.params.empty()) {
            const int parsed = parseIntParam(limitMod.params[0]);
            if (!times.has_value() || parsed > *times) {
                times = parsed;
            }
        }
    }
    if (times.has_value()) {
        return *times + extraTimes;
    }
    if (actionUnique.hasModifier(UniqueType::UnitActionOnce)) {
        return 1 + extraTimes;
    }

    return std::nullopt;
}

std::string UnitActionModifiers::actionTextWithSideEffects(const std::string& originalText,
                                                           const Unique& actionUnique,
                                                           const MapUnit& unit) {
    const std::string sideEffectString = getSideEffectString(unit, actionUnique);
    if (sideEffectString.empty()) {
        return originalText;
    }
    return "{" + originalText + "} " + sideEffectString;
}

std::string UnitActionModifiers::getSideEffectString(const MapUnit& unit,
                                                     const Unique& actionUnique,
                                                     bool defaultAllMovement) {
    const auto hooks = getUnitActionRuntimeHooks();
    std::vector<std::string> effects;

    const std::optional<int> maxUsages = getMaxUsages(unit, actionUnique);
    if (maxUsages.has_value()) {
        const std::optional<int> left = usagesLeft(unit, actionUnique);
        effects.push_back(std::to_string(left.value_or(0)) + "/" + std::to_string(*maxUsages));
    }

    if (actionUnique.hasModifier(UniqueType::UnitActionStatsCost)) {
        Stats statCost;
        for (const Unique& conditional :
             actionUnique.getModifiers(UniqueType::UnitActionStatsCost)) {
            statCost.add(conditional.stats());
        }
        effects.push_back(statCost.toStringOnlyIcons(/*addPlusSign=*/false));
    }

    if (actionUnique.hasModifier(UniqueType::UnitActionStockpileCost)) {
        std::string stockpileString;
        for (const Unique& conditional :
             actionUnique.getModifiers(UniqueType::UnitActionStockpileCost)) {
            if (conditional.params.size() < 2) {
                continue;
            }
            stockpileString += " " + std::to_string(parseIntParam(conditional.params[0])) +
                               " {" + conditional.params[1] + "}";
        }
        effects.push_back(gdx::str::removePrefix(stockpileString, " ")); // drop leading space
    }

    if (actionUnique.hasModifier(UniqueType::UnitActionConsumeUnit) ||
        (actionUnique.hasModifier(UniqueType::UnitActionAfterWhichConsumed) &&
         usagesLeft(unit, actionUnique) == std::optional<int>(1))) {
        effects.emplace_back(kFontsDeathGlyph);
    } else {
        effects.push_back(
            tr(getMovementPointsToUse(unit, actionUnique, defaultAllMovement)) +
            kFontsMovementGlyph);
    }

    for (const Unique& removes :
         actionUnique.getModifiers(UniqueType::UnitActionRemovingPromotion)) {
        if (removes.params.empty()) {
            continue;
        }
        const std::string& promotionName = removes.params[0];
        if (hooks.getRulesetObjectIconChar) {
            if (const auto promotionChar = hooks.getRulesetObjectIconChar(promotionName)) {
                effects.push_back("-" + *promotionChar);
            }
        }
    }

    if (effects.empty()) {
        return "";
    }

    std::vector<std::string> translatedEffects;
    translatedEffects.reserve(effects.size());
    for (const std::string& effect : effects) {
        translatedEffects.push_back(tr(effect));
    }
    return "(" + gdx::str::join(translatedEffects, ", ") + ")";
}

std::optional<float> UnitActionModifiers::getActionPriority(const MapUnit* unit,
                                                            const Unique* actionUnique) {
    if (actionUnique == nullptr) {
        return std::nullopt;
    }
    const auto* priorityMods =
        actionUnique->getModifiersMap().getPtr(UniqueType::UnitActionPriority);
    if (priorityMods == nullptr) {
        return std::nullopt;
    }
    const GameContext& context =
        unit != nullptr ? unit->cache.state : GameContext::ignoreConditionalsContext();
    for (const Unique& mod : *priorityMods) {
        if (mod.conditionalsApply(context)) {
            if (!mod.params.empty()) {
                return gdx::str::toFloatOrNull(mod.params[0]);
            }
            return std::nullopt;
        }
    }
    return std::nullopt;
}

float UnitActionModifiers::getUseFrequency(const MapUnit* unit,
                                           const Unique* actionUnique,
                                           float defaultFrequency) {
    return getActionPriority(unit, actionUnique).value_or(defaultFrequency);
}

} // namespace unciv::logic::map::mapunit::actions
