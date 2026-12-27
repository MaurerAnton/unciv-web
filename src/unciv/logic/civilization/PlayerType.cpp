#include "unciv/logic/civilization/PlayerType.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::civilization {

namespace {

std::size_t playerTypeIndex(PlayerType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(PLAYER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid PlayerType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, PLAYER_TYPE_COUNT>& nameTable() {
    static const std::array<std::string, PLAYER_TYPE_COUNT> kNames = {
        "AI",
        "Human"
    };
    return kNames;
}

const std::unordered_map<std::string, PlayerType>& valuesAsMap() {
    static const std::unordered_map<std::string, PlayerType> kMap = {
        {"AI", PlayerType::AI},
        {"Human", PlayerType::Human}
    };
    return kMap;
}

} // namespace

const std::array<PlayerType, PLAYER_TYPE_COUNT>& PlayerTypeUtil::entries() {
    static const std::array<PlayerType, PLAYER_TYPE_COUNT> kEntries = {
        PlayerType::AI,
        PlayerType::Human
    };
    return kEntries;
}

const std::array<PlayerType, PLAYER_TYPE_COUNT>& PlayerTypeUtil::values() {
    return entries();
}

const std::string& PlayerTypeUtil::name(PlayerType type) {
    return nameTable()[playerTypeIndex(type)];
}

int PlayerTypeUtil::ordinal(PlayerType type) {
    return static_cast<int>(playerTypeIndex(type));
}

PlayerType PlayerTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::PlayerType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<PlayerType> PlayerTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool PlayerTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& PlayerTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : nameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json PlayerTypeUtil::toJson(PlayerType type) {
    return nlohmann::json(name(type));
}

PlayerType PlayerTypeUtil::fromJson(const nlohmann::json& j) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        return fromJson(j.at("value"));
    }
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for PlayerType");
    }
    return valueOf(j.get_ref<const std::string&>());
}

const std::string& playerTypeName(PlayerType type) {
    return PlayerTypeUtil::name(type);
}

int playerTypeOrdinal(PlayerType type) {
    return PlayerTypeUtil::ordinal(type);
}

PlayerType playerTypeValueOf(std::string_view typeName) {
    return PlayerTypeUtil::valueOf(typeName);
}

std::optional<PlayerType> playerTypeSafeValueOf(std::string_view typeName) {
    return PlayerTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, PlayerType type) {
    return os << PlayerTypeUtil::name(type);
}

void to_json(nlohmann::json& j, PlayerType type) {
    j = PlayerTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, PlayerType& type) {
    type = PlayerTypeUtil::fromJson(j);
}

} // namespace unciv::logic::civilization
