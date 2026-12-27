#include "unciv/logic/battle/AttackEvent.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <algorithm>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using civilization::managers::TechManager;
using map::HexCoord;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;

std::size_t resolutionIndex(AttackResolution resolution) {
    const int raw = static_cast<int>(resolution);
    if (raw < 0 || raw >= static_cast<int>(ATTACK_RESOLUTION_COUNT)) {
        throw std::invalid_argument("Invalid AttackResolution enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, ATTACK_RESOLUTION_COUNT>& resolutionNameTable() {
    static const std::array<std::string, ATTACK_RESOLUTION_COUNT> kNames = {
        "Completed",
        "Withdrawn"
    };
    return kNames;
}

const std::unordered_map<std::string, AttackResolution>& resolutionLookupMap() {
    static const std::unordered_map<std::string, AttackResolution> kMap = {
        {"Completed", AttackResolution::Completed},
        {"Withdrawn", AttackResolution::Withdrawn}
    };
    return kMap;
}

std::string resolveCivId(const BattleRuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return {};
}

GameInfo* resolveCivGameInfo(const BattleRuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

int resolveGameInfoTurns(const BattleRuntimeHooks& hooks, const GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoTurns) {
        return techHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        return ctxHooks.getGameInfoTurns(&gameInfo).value_or(0);
    }
    return 0;
}

std::vector<const Civilization*> resolveGameInfoCivilizations(const BattleRuntimeHooks& hooks,
                                                              const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        const auto civs = hooks.getGameInfoCivilizations(gameInfo);
        return std::vector<const Civilization*>(civs.begin(), civs.end());
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilizations) {
        const auto civs = cityHooks.getGameInfoCivilizations(gameInfo);
        return std::vector<const Civilization*>(civs.begin(), civs.end());
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        const auto civs = tileHooks.getGameInfoCivilizations(gameInfo);
        return std::vector<const Civilization*>(civs.begin(), civs.end());
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoCivilizations) {
        const auto civs = techHooks.getGameInfoCivilizations(gameInfo);
        return std::vector<const Civilization*>(civs.begin(), civs.end());
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoCivilizations) {
        return condHooks.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

bool resolveCivViewableTilesContains(const BattleRuntimeHooks& hooks,
                                     const Civilization& civ,
                                     const Tile& tile) {
    if (hooks.civViewableTilesContains) {
        return hooks.civViewableTilesContains(civ, tile);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.civViewableTilesContains) {
        return unitHooks.civViewableTilesContains(civ, tile);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civViewableTilesContains) {
        return tileHooks.civViewableTilesContains(civ, tile);
    }
    return false;
}

int readJsonInt(const nlohmann::json& obj, const char* key, int defaultValue) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return defaultValue;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return defaultValue;
}

void readJsonStringSet(const nlohmann::json& obj,
                       const char* key,
                       gdx::OrderedSet<std::string>& out) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
    const nlohmann::json* arrayPtr = nullptr;
    if (unwrapped.is_array()) {
        arrayPtr = &unwrapped;
    } else if (unwrapped.is_object()) {
        if (const auto itemsIt = unwrapped.find("items");
            itemsIt != unwrapped.end() && itemsIt->is_array()) {
            arrayPtr = &(*itemsIt);
        }
    }
    if (arrayPtr == nullptr) {
        return;
    }
    for (const auto& elem : *arrayPtr) {
        const nlohmann::json& elemUnwrapped = unciv::json::detail::unwrapGdxValue(elem);
        if (elemUnwrapped.is_string()) {
            out.add(elemUnwrapped.get<std::string>());
        }
    }
}

} // namespace

// ============================================================================
// AttackResolutionUtil
// ============================================================================

const std::array<AttackResolution, ATTACK_RESOLUTION_COUNT>& AttackResolutionUtil::entries() {
    static const std::array<AttackResolution, ATTACK_RESOLUTION_COUNT> kEntries = {
        AttackResolution::Completed,
        AttackResolution::Withdrawn
    };
    return kEntries;
}

const std::array<AttackResolution, ATTACK_RESOLUTION_COUNT>& AttackResolutionUtil::values() {
    return entries();
}

const std::string& AttackResolutionUtil::name(AttackResolution resolution) {
    return resolutionNameTable()[resolutionIndex(resolution)];
}

int AttackResolutionUtil::ordinal(AttackResolution resolution) {
    return static_cast<int>(resolutionIndex(resolution));
}

AttackResolution AttackResolutionUtil::valueOf(std::string_view resolutionName) {
    const auto parsed = safeValueOf(resolutionName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::battle::AttackResolution." +
            std::string(resolutionName));
    }
    return *parsed;
}

std::optional<AttackResolution> AttackResolutionUtil::safeValueOf(
    std::string_view resolutionName) {
    const auto& map = resolutionLookupMap();
    const auto it = map.find(std::string(resolutionName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool AttackResolutionUtil::isValid(std::string_view resolutionName) {
    return safeValueOf(resolutionName).has_value();
}

const gdx::OrderedSet<std::string>& AttackResolutionUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : resolutionNameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json AttackResolutionUtil::toJson(AttackResolution resolution) {
    return nlohmann::json(name(resolution));
}

AttackResolution AttackResolutionUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for AttackResolution");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& attackResolutionName(AttackResolution resolution) {
    return AttackResolutionUtil::name(resolution);
}

int attackResolutionOrdinal(AttackResolution resolution) {
    return AttackResolutionUtil::ordinal(resolution);
}

AttackResolution attackResolutionValueOf(std::string_view resolutionName) {
    return AttackResolutionUtil::valueOf(resolutionName);
}

std::optional<AttackResolution> attackResolutionSafeValueOf(std::string_view resolutionName) {
    return AttackResolutionUtil::safeValueOf(resolutionName);
}

std::ostream& operator<<(std::ostream& os, AttackResolution resolution) {
    return os << AttackResolutionUtil::name(resolution);
}

void to_json(nlohmann::json& j, AttackResolution resolution) {
    j = AttackResolutionUtil::toJson(resolution);
}

void from_json(const nlohmann::json& j, AttackResolution& resolution) {
    resolution = AttackResolutionUtil::fromJson(j);
}

// ============================================================================
// AttackEvent
// ============================================================================

AttackEvent::AttackEvent(const MapUnitCombatant& attackerCombatant, const Tile& targetTileRef) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    const Civilization& attackingCiv = attackerCombatant.getCivInfo();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, attackingCiv);
    const Tile& sourceTileRef = attackerCombatant.getTile();

    turn = gameInfo != nullptr ? resolveGameInfoTurns(hooks, *gameInfo) : 0;
    sourceTile = sourceTileRef.position;
    targetTile = targetTileRef.position;
    attacker = AttackParticipant(attackerCombatant);

    if (gameInfo != nullptr) {
        const std::vector<MapUnit*> targetUnits = targetTileRef.getUnits();
        for (const Civilization* civ : resolveGameInfoCivilizations(hooks, *gameInfo)) {
            if (civ == nullptr) {
                continue;
            }
            const std::string civId = resolveCivId(hooks, *civ);
            // An attacker knows its own origin and intended target, even if the target is unseen.
            if (civ == &attackingCiv) {
                civIdsKnowingAttackSource.add(civId);
                civIdsKnowingAttackTarget.add(civId);
                continue;
            }
            if (attackerCombatant.isVisibleTo(*civ)) {
                civIdsKnowingAttackSource.add(civId);
            }
            if (resolveCivViewableTilesContains(hooks, *civ, targetTileRef)) {
                const bool anyVisibleTargetUnit = std::any_of(
                    targetUnits.begin(), targetUnits.end(),
                    [civ](const MapUnit* unit) {
                        return unit != nullptr && unit->isVisibleTo(*civ);
                    });
                if (anyVisibleTargetUnit) {
                    civIdsKnowingAttackTarget.add(civId);
                }
            }
        }
    }
}

AttackEvent AttackEvent::clone() const {
    AttackEvent result;
    result.turn = turn;
    result.sourceTile = sourceTile;
    result.targetTile = targetTile;
    result.civIdsKnowingAttackSource = civIdsKnowingAttackSource;
    result.civIdsKnowingAttackTarget = civIdsKnowingAttackTarget;
    result.resolution = resolution;
    if (attacker.has_value()) {
        result.attacker = attacker->clone();
    }
    result.targets.reserve(targets.size());
    for (const AttackParticipant& target : targets) {
        result.targets.push_back(target.clone());
    }
    return result;
}

bool AttackEvent::equals(const AttackEvent& other) const {
    return turn == other.turn &&
           sourceTile == other.sourceTile &&
           targetTile == other.targetTile &&
           civIdsKnowingAttackSource == other.civIdsKnowingAttackSource &&
           civIdsKnowingAttackTarget == other.civIdsKnowingAttackTarget &&
           resolution == other.resolution &&
           attacker == other.attacker &&
           targets == other.targets;
}

nlohmann::json AttackEvent::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (turn != 0) {
        j["turn"] = turn;
    }
    if (sourceTile != HexCoord::Zero) {
        j["sourceTile"] = sourceTile.toJson();
    }
    if (targetTile != HexCoord::Zero) {
        j["targetTile"] = targetTile.toJson();
    }
    if (!civIdsKnowingAttackSource.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& civId : civIdsKnowingAttackSource) {
            arr.push_back(civId);
        }
        j["civIdsKnowingAttackSource"] = std::move(arr);
    }
    if (!civIdsKnowingAttackTarget.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& civId : civIdsKnowingAttackTarget) {
            arr.push_back(civId);
        }
        j["civIdsKnowingAttackTarget"] = std::move(arr);
    }
    if (resolution.has_value()) {
        j["resolution"] = attackResolutionName(*resolution);
    }
    if (attacker.has_value()) {
        j["attacker"] = attacker->toJson();
    }
    if (!targets.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const AttackParticipant& target : targets) {
            arr.push_back(target.toJson());
        }
        j["targets"] = std::move(arr);
    }
    return j;
}

void AttackEvent::loadFromJson(const nlohmann::json& j) {
    turn = 0;
    sourceTile = HexCoord::Zero;
    targetTile = HexCoord::Zero;
    civIdsKnowingAttackSource.clear();
    civIdsKnowingAttackTarget.clear();
    resolution.reset();
    attacker.reset();
    targets.clear();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    turn = readJsonInt(obj, "turn", 0);

    if (const auto srcIt = obj.find("sourceTile"); srcIt != obj.end() && !srcIt->is_null()) {
        sourceTile = HexCoord::fromJson(*srcIt);
    }
    if (const auto dstIt = obj.find("targetTile"); dstIt != obj.end() && !dstIt->is_null()) {
        targetTile = HexCoord::fromJson(*dstIt);
    }

    readJsonStringSet(obj, "civIdsKnowingAttackSource", civIdsKnowingAttackSource);
    readJsonStringSet(obj, "civIdsKnowingAttackTarget", civIdsKnowingAttackTarget);

    if (const auto resIt = obj.find("resolution"); resIt != obj.end() && !resIt->is_null()) {
        const nlohmann::json& resUnwrapped = unciv::json::detail::unwrapGdxValue(*resIt);
        if (!resUnwrapped.is_null()) {
            resolution = AttackResolutionUtil::fromJson(resUnwrapped);
        }
    }

    if (const auto atkIt = obj.find("attacker"); atkIt != obj.end() && !atkIt->is_null()) {
        const nlohmann::json& atkUnwrapped = unciv::json::detail::unwrapGdxValue(*atkIt);
        if (!atkUnwrapped.is_null()) {
            attacker = AttackParticipant::fromJson(atkUnwrapped);
        }
    }

    if (const auto targetsIt = obj.find("targets");
        targetsIt != obj.end() && !targetsIt->is_null()) {
        const nlohmann::json& targetsUnwrapped = unciv::json::detail::unwrapGdxValue(*targetsIt);
        const nlohmann::json* arrayPtr = nullptr;
        if (targetsUnwrapped.is_array()) {
            arrayPtr = &targetsUnwrapped;
        } else if (targetsUnwrapped.is_object()) {
            if (const auto itemsIt = targetsUnwrapped.find("items");
                itemsIt != targetsUnwrapped.end() && itemsIt->is_array()) {
                arrayPtr = &(*itemsIt);
            }
        }
        if (arrayPtr != nullptr) {
            targets.reserve(arrayPtr->size());
            for (const auto& elem : *arrayPtr) {
                if (!elem.is_null()) {
                    targets.push_back(AttackParticipant::fromJson(elem));
                }
            }
        }
    }
}

AttackEvent AttackEvent::fromJson(const nlohmann::json& j) {
    AttackEvent event;
    event.loadFromJson(j);
    return event;
}

void to_json(nlohmann::json& j, const AttackEvent& event) {
    j = event.toJson();
}

void from_json(const nlohmann::json& j, AttackEvent& event) {
    event.loadFromJson(j);
}

} // namespace unciv::logic::battle
