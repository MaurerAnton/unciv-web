#include "unciv/logic/map/tile/TileHistory.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::logic::map::tile {

namespace {

using CityCenterType = TileHistory::TileHistoryState::CityCenterType;

std::mutex& historyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileHistory::RuntimeHooks& historyHooksSlot() {
    static TileHistory::RuntimeHooks hooks;
    return hooks;
}

TileHistory::RuntimeHooks currentHistoryHooks() {
    std::lock_guard<std::mutex> lock(historyHooksMutex());
    return historyHooksSlot();
}

std::size_t cityCenterTypeIndex(CityCenterType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 ||
        raw >= static_cast<int>(TileHistory::TileHistoryState::CITY_CENTER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid CityCenterType enum value");
    }
    return static_cast<std::size_t>(raw);
}

std::optional<std::string> resolveTileOwnerCivId(const Tile& tile,
                                                 const TileHistory::RuntimeHooks& hooks) {
    if (hooks.getTileOwnerCivId) {
        return hooks.getTileOwnerCivId(tile);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getTileCity && ctxHooks.getCityCiv && ctxHooks.getCivId) {
        if (const auto* city = ctxHooks.getTileCity(&tile)) {
            if (const auto* civ = ctxHooks.getCityCiv(city)) {
                return ctxHooks.getCivId(civ);
            }
        }
    }
    return std::nullopt;
}

CityCenterType resolveTileCityCenterType(const Tile& tile,
                                         const TileHistory::RuntimeHooks& hooks) {
    const bool isCityCenter = hooks.isTileCityCenter && hooks.isTileCityCenter(tile);
    if (!isCityCenter) {
        return CityCenterType::None;
    }
    if (hooks.isTileCityCapital && hooks.isTileCityCapital(tile)) {
        return CityCenterType::Capital;
    }
    return CityCenterType::Regular;
}

int resolveTileTurn(const Tile& tile, const TileHistory::RuntimeHooks& hooks) {
    if (hooks.getTileTurn) {
        return hooks.getTileTurn(tile);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getTileMapGameInfo && ctxHooks.getGameInfoTurns) {
        if (const auto* gameInfo = ctxHooks.getTileMapGameInfo(&tile)) {
            if (const auto turns = ctxHooks.getGameInfoTurns(gameInfo)) {
                return *turns;
            }
        }
    }
    return 0;
}

std::optional<std::string> parseNullableNonEmptyString(const nlohmann::json& elem) {
    if (elem.is_string()) {
        const std::string& raw = elem.get_ref<const std::string&>();
        if (!raw.empty()) {
            return unciv::json::internString(raw);
        }
        return std::nullopt;
    }
    if (elem.is_object() && elem.contains("value") && elem.at("value").is_string()) {
        const std::string& raw = elem.at("value").get_ref<const std::string&>();
        if (!raw.empty()) {
            return unciv::json::internString(raw);
        }
        return std::nullopt;
    }
    return std::nullopt;
}

std::string parseStringField(const nlohmann::json& elem) {
    if (elem.is_string()) {
        return elem.get<std::string>();
    }
    if (elem.is_object() && elem.contains("value") && elem.at("value").is_string()) {
        return elem.at("value").get<std::string>();
    }
    if (elem.is_null()) {
        return {};
    }
    return elem.dump();
}

} // namespace

// --- TileHistory::TileHistoryState ---

TileHistory::TileHistoryState::TileHistoryState(std::optional<std::string> owningCivNameValue,
                                                CityCenterType cityCenterTypeValue)
    : owningCivName(std::move(owningCivNameValue)), cityCenterType(cityCenterTypeValue) {}

TileHistory::TileHistoryState::TileHistoryState(const Tile& tile) {
    const auto hooks = currentHistoryHooks();
    owningCivName = resolveTileOwnerCivId(tile, hooks);
    cityCenterType = resolveTileCityCenterType(tile, hooks);
}

bool TileHistory::TileHistoryState::equals(const TileHistoryState& other) const noexcept {
    return owningCivName == other.owningCivName && cityCenterType == other.cityCenterType;
}

const std::array<CityCenterType, TileHistory::TileHistoryState::CITY_CENTER_TYPE_COUNT>&
TileHistory::TileHistoryState::cityCenterTypeEntries() {
    static const std::array<CityCenterType, CITY_CENTER_TYPE_COUNT> kEntries = {
        CityCenterType::None,
        CityCenterType::Regular,
        CityCenterType::Capital
    };
    return kEntries;
}

const std::string& TileHistory::TileHistoryState::serializedRepresentation(CityCenterType type) {
    static const std::array<std::string, CITY_CENTER_TYPE_COUNT> kCodes = {"N", "R", "C"};
    return kCodes[cityCenterTypeIndex(type)];
}

const std::string& TileHistory::TileHistoryState::cityCenterTypeName(CityCenterType type) {
    static const std::array<std::string, CITY_CENTER_TYPE_COUNT> kNames = {
        "None", "Regular", "Capital"
    };
    return kNames[cityCenterTypeIndex(type)];
}

CityCenterType TileHistory::TileHistoryState::deserializeCityCenterType(std::string_view s) {
    for (CityCenterType candidate : cityCenterTypeEntries()) {
        if (serializedRepresentation(candidate) == s) {
            return candidate;
        }
    }
    return CityCenterType::None;
}

nlohmann::json TileHistory::TileHistoryState::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    if (owningCivName.has_value()) {
        arr.push_back(*owningCivName);
    } else {
        arr.push_back(nullptr);
    }
    arr.push_back(serializedRepresentation(cityCenterType));
    return arr;
}

TileHistory::TileHistoryState TileHistory::TileHistoryState::fromJson(const nlohmann::json& j) {
    if (j.is_null()) {
        return TileHistoryState();
    }
    if (j.is_array()) {
        if (j.size() < 2) {
            throw unciv::json::SerializationException(
                "Expected 2-element JSON array for TileHistoryState, got: " + j.dump());
        }
        auto owner = parseNullableNonEmptyString(j.at(0));
        const CityCenterType centerType = deserializeCityCenterType(parseStringField(j.at(1)));
        return TileHistoryState(std::move(owner), centerType);
    }
    if (j.is_object()) {
        std::optional<std::string> owner = std::nullopt;
        if (j.contains("owningCivName")) {
            owner = parseNullableNonEmptyString(j.at("owningCivName"));
        }
        CityCenterType centerType = CityCenterType::None;
        if (j.contains("cityCenterType")) {
            const std::string repr = parseStringField(j.at("cityCenterType"));
            if (repr == "Regular") {
                centerType = CityCenterType::Regular;
            } else if (repr == "Capital") {
                centerType = CityCenterType::Capital;
            } else if (repr == "None") {
                centerType = CityCenterType::None;
            } else {
                centerType = deserializeCityCenterType(repr);
            }
        }
        return TileHistoryState(std::move(owner), centerType);
    }
    throw unciv::json::SerializationException(
        "Expected JSON array or object for TileHistoryState, got: " + j.dump());
}

// --- TileHistory ---

TileHistory::TileHistory(MapType history) : history_(std::move(history)) {}

void TileHistory::recordTakeOwnership(const Tile& tile) {
    const auto hooks = currentHistoryHooks();
    const int turn = resolveTileTurn(tile, hooks);
    history_[turn] = TileHistoryState(
        resolveTileOwnerCivId(tile, hooks),
        resolveTileCityCenterType(tile, hooks));
}

void TileHistory::recordRelinquishOwnership(const Tile& tile) {
    const auto hooks = currentHistoryHooks();
    const int turn = resolveTileTurn(tile, hooks);
    history_[turn] = TileHistoryState();
}

TileHistory::TileHistoryState TileHistory::getState(int turn) const {
    auto it = history_.upper_bound(turn);
    if (it == history_.begin()) {
        return TileHistoryState();
    }
    --it;
    return it->second;
}

TileHistory TileHistory::clone() const {
    return TileHistory(history_);
}

void TileHistory::write(unciv::json::UncivJson& json) const {
    for (const auto& [turn, entry] : history_) {
        json.writeArrayStart(std::to_string(turn));
        json.writeValue(entry.owningCivName);
        json.writeValue(TileHistoryState::serializedRepresentation(entry.cityCenterType));
        json.writeArrayEnd();
    }
}

void TileHistory::read(const unciv::json::UncivJson& json, const nlohmann::json& jsonData) {
    (void)json;
    if (jsonData.is_null()) {
        return;
    }
    if (!jsonData.is_object()) {
        throw unciv::json::SerializationException(
            "Expected JSON object for TileHistory, got: " + jsonData.dump());
    }

    for (const auto& [turnKey, entry] : jsonData.items()) {
        const auto parsedTurn = gdx::str::toIntOrNull(turnKey);
        if (!parsedTurn.has_value()) {
            throw unciv::json::SerializationException(
                "Invalid turn key in TileHistory: " + turnKey);
        }
        if (!entry.is_array() || entry.size() < 2) {
            throw unciv::json::SerializationException(
                "Expected 2-element JSON array for TileHistory entry at turn " + turnKey +
                ", got: " + entry.dump());
        }
        auto owningCivName = parseNullableNonEmptyString(entry.at(0));
        const CityCenterType cityCenterType =
            TileHistoryState::deserializeCityCenterType(parseStringField(entry.at(1)));
        history_[*parsedTurn] = TileHistoryState(std::move(owningCivName), cityCenterType);
    }
}

nlohmann::json TileHistory::toJson() const {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [turn, entry] : history_) {
        obj[std::to_string(turn)] = entry.toJson();
    }
    return obj;
}

TileHistory TileHistory::fromJson(const nlohmann::json& jsonData) {
    TileHistory result;
    unciv::json::UncivJson dummy(unciv::json::OutputType::Json);
    result.read(dummy, jsonData);
    return result;
}

void TileHistory::addTestEntry(int turn, TileHistoryState entry) {
    history_[turn] = std::move(entry);
}

bool TileHistory::equals(const TileHistory& other) const noexcept {
    if (this == &other) {
        return true;
    }
    return history_ == other.history_;
}

void TileHistory::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(historyHooksMutex());
    historyHooksSlot() = std::move(hooks);
}

TileHistory::RuntimeHooks TileHistory::getRuntimeHooks() {
    return currentHistoryHooks();
}

void TileHistory::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(historyHooksMutex());
    historyHooksSlot() = RuntimeHooks{};
}

// --- CityCenterTypeUtil ---

const std::array<CityCenterType, TileHistory::TileHistoryState::CITY_CENTER_TYPE_COUNT>&
CityCenterTypeUtil::entries() {
    return TileHistory::TileHistoryState::cityCenterTypeEntries();
}

const std::string& CityCenterTypeUtil::serializedRepresentation(CityCenterType type) {
    return TileHistory::TileHistoryState::serializedRepresentation(type);
}

const std::string& CityCenterTypeUtil::name(CityCenterType type) {
    return TileHistory::TileHistoryState::cityCenterTypeName(type);
}

int CityCenterTypeUtil::ordinal(CityCenterType type) {
    return static_cast<int>(cityCenterTypeIndex(type));
}

CityCenterType CityCenterTypeUtil::deserialize(std::string_view s) {
    return TileHistory::TileHistoryState::deserializeCityCenterType(s);
}

nlohmann::json CityCenterTypeUtil::toJson(CityCenterType type) {
    return nlohmann::json(serializedRepresentation(type));
}

CityCenterType CityCenterTypeUtil::fromJson(const nlohmann::json& j) {
    const std::string repr = parseStringField(j);
    if (repr == "Regular") {
        return CityCenterType::Regular;
    }
    if (repr == "Capital") {
        return CityCenterType::Capital;
    }
    if (repr == "None") {
        return CityCenterType::None;
    }
    return deserialize(repr);
}

std::ostream& operator<<(std::ostream& os, CityCenterType type) {
    return os << TileHistory::TileHistoryState::cityCenterTypeName(type);
}

void to_json(nlohmann::json& j, CityCenterType type) {
    j = TileHistory::TileHistoryState::serializedRepresentation(type);
}

void from_json(const nlohmann::json& j, CityCenterType& type) {
    type = CityCenterTypeUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const TileHistory::TileHistoryState& state) {
    j = state.toJson();
}

void from_json(const nlohmann::json& j, TileHistory::TileHistoryState& state) {
    state = TileHistory::TileHistoryState::fromJson(j);
}

void to_json(nlohmann::json& j, const TileHistory& history) {
    j = history.toJson();
}

void from_json(const nlohmann::json& j, TileHistory& history) {
    history = TileHistory::fromJson(j);
}

} // namespace unciv::logic::map::tile
