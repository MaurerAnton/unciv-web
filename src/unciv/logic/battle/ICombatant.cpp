#include "unciv/logic/battle/ICombatant.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <functional>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>

namespace unciv::logic::battle {

namespace {

std::size_t combatActionIndex(CombatAction action) {
    const int raw = static_cast<int>(action);
    if (raw < 0 || raw >= static_cast<int>(COMBAT_ACTION_COUNT)) {
        throw std::invalid_argument("Invalid CombatAction enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, COMBAT_ACTION_COUNT>& combatActionNameTable() {
    static const std::array<std::string, COMBAT_ACTION_COUNT> kNames = {
        "Attack",
        "Defend",
        "Intercept"
    };
    return kNames;
}

const std::unordered_map<std::string, CombatAction>& combatActionLookupMap() {
    static const std::unordered_map<std::string, CombatAction> kMap = {
        {"Attack", CombatAction::Attack},
        {"Defend", CombatAction::Defend},
        {"Intercept", CombatAction::Intercept}
    };
    return kMap;
}

std::mutex& battleHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BattleRuntimeHooks& battleHooksSlot() {
    static BattleRuntimeHooks hooks;
    return hooks;
}

} // namespace

// ============================================================================
// CombatActionUtil
// ============================================================================

const std::array<CombatAction, COMBAT_ACTION_COUNT>& CombatActionUtil::entries() {
    static const std::array<CombatAction, COMBAT_ACTION_COUNT> kEntries = {
        CombatAction::Attack,
        CombatAction::Defend,
        CombatAction::Intercept
    };
    return kEntries;
}

const std::array<CombatAction, COMBAT_ACTION_COUNT>& CombatActionUtil::values() {
    return entries();
}

const std::string& CombatActionUtil::name(CombatAction action) {
    return combatActionNameTable()[combatActionIndex(action)];
}

int CombatActionUtil::ordinal(CombatAction action) {
    return static_cast<int>(combatActionIndex(action));
}

CombatAction CombatActionUtil::valueOf(std::string_view actionName) {
    const auto parsed = safeValueOf(actionName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::battle::CombatAction." + std::string(actionName));
    }
    return *parsed;
}

std::optional<CombatAction> CombatActionUtil::safeValueOf(std::string_view actionName) {
    const auto& map = combatActionLookupMap();
    const auto it = map.find(std::string(actionName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool CombatActionUtil::isValid(std::string_view actionName) {
    return safeValueOf(actionName).has_value();
}

const gdx::OrderedSet<std::string>& CombatActionUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : combatActionNameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json CombatActionUtil::toJson(CombatAction action) {
    return nlohmann::json(name(action));
}

CombatAction CombatActionUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for CombatAction");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& combatActionName(CombatAction action) {
    return CombatActionUtil::name(action);
}

int combatActionOrdinal(CombatAction action) {
    return CombatActionUtil::ordinal(action);
}

CombatAction combatActionValueOf(std::string_view actionName) {
    return CombatActionUtil::valueOf(actionName);
}

std::optional<CombatAction> combatActionSafeValueOf(std::string_view actionName) {
    return CombatActionUtil::safeValueOf(actionName);
}

std::ostream& operator<<(std::ostream& os, CombatAction action) {
    return os << CombatActionUtil::name(action);
}

void to_json(nlohmann::json& j, CombatAction action) {
    j = CombatActionUtil::toJson(action);
}

void from_json(const nlohmann::json& j, CombatAction& action) {
    action = CombatActionUtil::fromJson(j);
}

// ============================================================================
// BattleRuntimeHooks management
// ============================================================================

void setBattleRuntimeHooks(BattleRuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(battleHooksMutex());
    battleHooksSlot() = std::move(hooks);
}

BattleRuntimeHooks getBattleRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleHooksMutex());
    return battleHooksSlot();
}

void resetBattleRuntimeHooks() {
    std::lock_guard<std::mutex> lock(battleHooksMutex());
    battleHooksSlot() = BattleRuntimeHooks{};
}

// ============================================================================
// ICombatant default implementations & hook registration
// ============================================================================

bool ICombatant::isMelee() const {
    return !isRanged();
}

bool ICombatant::isRanged() const {
    if (dynamic_cast<const CityCombatant*>(this) != nullptr) {
        return true;
    }
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(this);
    if (unitCombatant == nullptr) {
        throw std::bad_cast();
    }
    return unitCombatant->getUnit().getBaseUnit().isRanged();
}

bool ICombatant::isAirUnit() const {
    if (dynamic_cast<const CityCombatant*>(this) != nullptr) {
        return false;
    }
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(this);
    if (unitCombatant == nullptr) {
        throw std::bad_cast();
    }
    return unitCombatant->getUnit().getBaseUnit().isAirUnit();
}

bool ICombatant::isWaterUnit() const {
    if (dynamic_cast<const CityCombatant*>(this) != nullptr) {
        return false;
    }
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(this);
    if (unitCombatant == nullptr) {
        throw std::bad_cast();
    }
    return unitCombatant->getUnit().getBaseUnit().isWaterUnit();
}

bool ICombatant::isLandUnit() const {
    if (dynamic_cast<const CityCombatant*>(this) != nullptr) {
        return false;
    }
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(this);
    if (unitCombatant == nullptr) {
        throw std::bad_cast();
    }
    return unitCombatant->getUnit().getBaseUnit().isLandUnit();
}

bool ICombatant::isCity() const {
    return dynamic_cast<const CityCombatant*>(this) != nullptr;
}

bool ICombatant::isCivilian() const {
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(this);
    return unitCombatant != nullptr && unitCombatant->getUnit().isCivilian();
}

std::string ICombatant::getNotificationDisplay(std::string_view leadingText) const {
    (void)leadingText;
    return {};
}

std::string ICombatant::toString() const {
    return getName();
}

bool ICombatant::equals(const ICombatant& other) const {
    return this == &other;
}

std::size_t ICombatant::hashCode() const noexcept {
    return std::hash<const ICombatant*>{}(this);
}

void ICombatant::registerRuntimeHooks() {
    using models::ruleset::unique::Conditionals;
    using models::ruleset::unique::GameContext;

    // 1. GameContext::RuntimeHooks
    {
        auto hooks = GameContext::getRuntimeHooks();
        if (!hooks.getCombatantCivInfo) {
            hooks.getCombatantCivInfo =
                [](const ICombatant* combatant) -> civilization::Civilization* {
                    if (combatant == nullptr) {
                        return nullptr;
                    }
                    if (const auto* unitCombatant =
                            dynamic_cast<const MapUnitCombatant*>(combatant)) {
                        return unitCombatant->unit != nullptr ? unitCombatant->unit->civ : nullptr;
                    }
                    if (const auto* cityCombatant =
                            dynamic_cast<const CityCombatant*>(combatant)) {
                        return cityCombatant->city != nullptr ? cityCombatant->city->civ : nullptr;
                    }
                    return &combatant->getCivInfo();
                };
        }
        if (!hooks.getCombatantTile) {
            hooks.getCombatantTile = [](const ICombatant* combatant) -> map::tile::Tile* {
                if (combatant == nullptr) {
                    return nullptr;
                }
                if (const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(combatant)) {
                    return (unitCombatant->unit != nullptr && unitCombatant->unit->hasTile())
                               ? &unitCombatant->unit->getTile()
                               : nullptr;
                }
                if (const auto* cityCombatant = dynamic_cast<const CityCombatant*>(combatant)) {
                    return cityCombatant->city != nullptr
                               ? cityCombatant->city->getCenterTileOrNull()
                               : nullptr;
                }
                return &combatant->getTile();
            };
        }
        if (!hooks.asCityCombatantCity) {
            hooks.asCityCombatantCity = [](const ICombatant* combatant) -> city::City* {
                const auto* cityCombatant = dynamic_cast<const CityCombatant*>(combatant);
                return cityCombatant != nullptr ? cityCombatant->city : nullptr;
            };
        }
        if (!hooks.asMapUnitCombatantUnit) {
            hooks.asMapUnitCombatantUnit =
                [](const ICombatant* combatant) -> map::mapunit::MapUnit* {
                    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(combatant);
                    return unitCombatant != nullptr ? unitCombatant->unit : nullptr;
                };
        }
        if (!hooks.getCombatantName) {
            hooks.getCombatantName = [](const ICombatant* combatant) -> std::string {
                return combatant != nullptr ? combatant->getName() : std::string{};
            };
        }
        if (!hooks.getCombatActionName) {
            hooks.getCombatActionName = [](CombatAction action) -> std::string {
                return combatActionName(action);
            };
        }
        GameContext::setRuntimeHooks(std::move(hooks));
    }

    // 2. Conditionals::RuntimeHooks
    {
        auto hooks = Conditionals::getRuntimeHooks();
        if (!hooks.combatantMatchesFilter) {
            hooks.combatantMatchesFilter =
                [](const ICombatant& combatant, std::string_view filter, bool multiFilter) {
                    return combatant.matchesFilter(filter, multiFilter);
                };
        }
        if (!hooks.getCombatantHealth) {
            hooks.getCombatantHealth = [](const ICombatant& combatant) {
                return combatant.getHealth();
            };
        }
        if (!hooks.getCombatantCivInfo) {
            hooks.getCombatantCivInfo =
                [](const ICombatant& combatant) -> const civilization::Civilization* {
                    return &combatant.getCivInfo();
                };
        }
        if (!hooks.getCombatActionName) {
            hooks.getCombatActionName = [](CombatAction action) -> std::string {
                return combatActionName(action);
            };
        }
        Conditionals::setRuntimeHooks(std::move(hooks));
    }
}

void ICombatant::setRuntimeHooks(BattleRuntimeHooks hooks) {
    setBattleRuntimeHooks(std::move(hooks));
}

BattleRuntimeHooks ICombatant::getRuntimeHooks() {
    return getBattleRuntimeHooks();
}

void ICombatant::resetRuntimeHooks() {
    resetBattleRuntimeHooks();
}

std::ostream& operator<<(std::ostream& os, const ICombatant& combatant) {
    return os << combatant.toString();
}

} // namespace unciv::logic::battle
