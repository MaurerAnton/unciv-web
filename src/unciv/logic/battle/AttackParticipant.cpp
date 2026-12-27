#include "unciv/logic/battle/AttackParticipant.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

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

std::size_t outcomeIndex(AttackParticipantOutcome outcome) {
    const int raw = static_cast<int>(outcome);
    if (raw < 0 || raw >= static_cast<int>(ATTACK_PARTICIPANT_OUTCOME_COUNT)) {
        throw std::invalid_argument("Invalid AttackParticipantOutcome enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, ATTACK_PARTICIPANT_OUTCOME_COUNT>& outcomeNameTable() {
    static const std::array<std::string, ATTACK_PARTICIPANT_OUTCOME_COUNT> kNames = {
        "Survived",
        "Destroyed",
        "Captured",
        "Withdrew"
    };
    return kNames;
}

const std::unordered_map<std::string, AttackParticipantOutcome>& outcomeLookupMap() {
    static const std::unordered_map<std::string, AttackParticipantOutcome> kMap = {
        {"Survived", AttackParticipantOutcome::Survived},
        {"Destroyed", AttackParticipantOutcome::Destroyed},
        {"Captured", AttackParticipantOutcome::Captured},
        {"Withdrew", AttackParticipantOutcome::Withdrew}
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

std::optional<int> readJsonOptionalInt(const nlohmann::json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return std::nullopt;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
    if (unwrapped.is_null()) {
        return std::nullopt;
    }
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
    return std::nullopt;
}

int readJsonInt(const nlohmann::json& obj, const char* key, int defaultValue) {
    return readJsonOptionalInt(obj, key).value_or(defaultValue);
}

std::optional<std::string> readJsonOptionalString(const nlohmann::json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return std::nullopt;
    }
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(*it);
    if (unwrapped.is_null()) {
        return std::nullopt;
    }
    if (unwrapped.is_string()) {
        return unwrapped.get<std::string>();
    }
    return std::nullopt;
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
// AttackParticipantOutcomeUtil
// ============================================================================

const std::array<AttackParticipantOutcome, ATTACK_PARTICIPANT_OUTCOME_COUNT>&
AttackParticipantOutcomeUtil::entries() {
    static const std::array<AttackParticipantOutcome, ATTACK_PARTICIPANT_OUTCOME_COUNT> kEntries = {
        AttackParticipantOutcome::Survived,
        AttackParticipantOutcome::Destroyed,
        AttackParticipantOutcome::Captured,
        AttackParticipantOutcome::Withdrew
    };
    return kEntries;
}

const std::array<AttackParticipantOutcome, ATTACK_PARTICIPANT_OUTCOME_COUNT>&
AttackParticipantOutcomeUtil::values() {
    return entries();
}

const std::string& AttackParticipantOutcomeUtil::name(AttackParticipantOutcome outcome) {
    return outcomeNameTable()[outcomeIndex(outcome)];
}

int AttackParticipantOutcomeUtil::ordinal(AttackParticipantOutcome outcome) {
    return static_cast<int>(outcomeIndex(outcome));
}

AttackParticipantOutcome AttackParticipantOutcomeUtil::valueOf(std::string_view outcomeName) {
    const auto parsed = safeValueOf(outcomeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::battle::AttackParticipantOutcome." +
            std::string(outcomeName));
    }
    return *parsed;
}

std::optional<AttackParticipantOutcome> AttackParticipantOutcomeUtil::safeValueOf(
    std::string_view outcomeName) {
    const auto& map = outcomeLookupMap();
    const auto it = map.find(std::string(outcomeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool AttackParticipantOutcomeUtil::isValid(std::string_view outcomeName) {
    return safeValueOf(outcomeName).has_value();
}

const gdx::OrderedSet<std::string>& AttackParticipantOutcomeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : outcomeNameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json AttackParticipantOutcomeUtil::toJson(AttackParticipantOutcome outcome) {
    return nlohmann::json(name(outcome));
}

AttackParticipantOutcome AttackParticipantOutcomeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for AttackParticipantOutcome");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& attackParticipantOutcomeName(AttackParticipantOutcome outcome) {
    return AttackParticipantOutcomeUtil::name(outcome);
}

int attackParticipantOutcomeOrdinal(AttackParticipantOutcome outcome) {
    return AttackParticipantOutcomeUtil::ordinal(outcome);
}

AttackParticipantOutcome attackParticipantOutcomeValueOf(std::string_view outcomeName) {
    return AttackParticipantOutcomeUtil::valueOf(outcomeName);
}

std::optional<AttackParticipantOutcome> attackParticipantOutcomeSafeValueOf(
    std::string_view outcomeName) {
    return AttackParticipantOutcomeUtil::safeValueOf(outcomeName);
}

std::ostream& operator<<(std::ostream& os, AttackParticipantOutcome outcome) {
    return os << AttackParticipantOutcomeUtil::name(outcome);
}

void to_json(nlohmann::json& j, AttackParticipantOutcome outcome) {
    j = AttackParticipantOutcomeUtil::toJson(outcome);
}

void from_json(const nlohmann::json& j, AttackParticipantOutcome& outcome) {
    outcome = AttackParticipantOutcomeUtil::fromJson(j);
}

// ============================================================================
// AttackParticipant
// ============================================================================

AttackParticipant::AttackParticipant(const MapUnitCombatant& combatant) {
    const BattleRuntimeHooks hooks = getBattleRuntimeHooks();
    const Civilization& owner = combatant.getCivInfo();
    const MapUnit& u = combatant.getUnit();

    civID = resolveCivId(hooks, owner);
    if (civID.empty()) {
        civID = u.owner;
    }
    name = combatant.getName();
    position = combatant.getTile().position;
    healthBefore = combatant.getHealth();
    unitID = u.id;
    instanceName = u.instanceName;

    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, owner)) {
        for (const Civilization* civ : resolveGameInfoCivilizations(hooks, *gameInfo)) {
            if (civ != nullptr && combatant.isVisibleTo(*civ)) {
                civIdsThatKnowMe.add(resolveCivId(hooks, *civ));
            }
        }
    }
}

AttackParticipant AttackParticipant::clone() const {
    AttackParticipant result;
    result.unitID = unitID;
    result.civID = civID;
    result.name = name;
    result.instanceName = instanceName;
    result.position = position;
    result.healthBefore = healthBefore;
    result.healthAfter = healthAfter;
    result.damageReceived = damageReceived;
    result.outcome = outcome;
    result.civIdsThatKnowMe = civIdsThatKnowMe;
    return result;
}

bool AttackParticipant::equals(const AttackParticipant& other) const {
    return unitID == other.unitID &&
           civID == other.civID &&
           name == other.name &&
           instanceName == other.instanceName &&
           position == other.position &&
           healthBefore == other.healthBefore &&
           healthAfter == other.healthAfter &&
           damageReceived == other.damageReceived &&
           outcome == other.outcome &&
           civIdsThatKnowMe == other.civIdsThatKnowMe;
}

nlohmann::json AttackParticipant::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (unitID.has_value()) {
        j["unitID"] = *unitID;
    }
    if (!civID.empty()) {
        j["civID"] = civID;
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (instanceName.has_value()) {
        j["instanceName"] = *instanceName;
    }
    if (position != HexCoord::Zero) {
        j["position"] = position.toJson();
    }
    if (healthBefore != 0) {
        j["healthBefore"] = healthBefore;
    }
    if (healthAfter.has_value()) {
        j["healthAfter"] = *healthAfter;
    }
    if (damageReceived != 0) {
        j["damageReceived"] = damageReceived;
    }
    if (outcome.has_value()) {
        j["outcome"] = attackParticipantOutcomeName(*outcome);
    }
    if (!civIdsThatKnowMe.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& civId : civIdsThatKnowMe) {
            arr.push_back(civId);
        }
        j["civIdsThatKnowMe"] = std::move(arr);
    }
    return j;
}

void AttackParticipant::loadFromJson(const nlohmann::json& j) {
    unitID.reset();
    civID.clear();
    name.clear();
    instanceName.reset();
    position = HexCoord::Zero;
    healthBefore = 0;
    healthAfter.reset();
    damageReceived = 0;
    outcome.reset();
    civIdsThatKnowMe.clear();

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    unitID = readJsonOptionalInt(obj, "unitID");
    civID = readJsonOptionalString(obj, "civID").value_or("");
    name = readJsonOptionalString(obj, "name").value_or("");
    instanceName = readJsonOptionalString(obj, "instanceName");

    if (const auto posIt = obj.find("position"); posIt != obj.end() && !posIt->is_null()) {
        position = HexCoord::fromJson(*posIt);
    }

    healthBefore = readJsonInt(obj, "healthBefore", 0);
    healthAfter = readJsonOptionalInt(obj, "healthAfter");
    damageReceived = readJsonInt(obj, "damageReceived", 0);

    if (const auto outIt = obj.find("outcome"); outIt != obj.end() && !outIt->is_null()) {
        const nlohmann::json& outUnwrapped = unciv::json::detail::unwrapGdxValue(*outIt);
        if (!outUnwrapped.is_null()) {
            outcome = AttackParticipantOutcomeUtil::fromJson(outUnwrapped);
        }
    }

    readJsonStringSet(obj, "civIdsThatKnowMe", civIdsThatKnowMe);
}

AttackParticipant AttackParticipant::fromJson(const nlohmann::json& j) {
    AttackParticipant participant;
    participant.loadFromJson(j);
    return participant;
}

void to_json(nlohmann::json& j, const AttackParticipant& participant) {
    j = participant.toJson();
}

void from_json(const nlohmann::json& j, AttackParticipant& participant) {
    participant.loadFromJson(j);
}

} // namespace unciv::logic::battle
