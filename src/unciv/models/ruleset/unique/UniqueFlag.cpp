#include "unciv/models/ruleset/unique/UniqueFlag.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::ruleset::unique {

namespace {

std::size_t flagIndex(UniqueFlag flag) {
    const int raw = static_cast<int>(flag);
    if (raw < 0 || raw >= static_cast<int>(UNIQUE_FLAG_COUNT)) {
        throw std::invalid_argument("Invalid UniqueFlag enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, UNIQUE_FLAG_COUNT>& nameTable() {
    static const std::array<std::string, UNIQUE_FLAG_COUNT> kNames = {
        "HiddenToUsers",
        "NoConditionals",
        "AcceptsSpeedModifier",
        "AcceptsGameProgressModifier"
    };
    return kNames;
}

const std::unordered_map<std::string, UniqueFlag>& valuesAsMap() {
    static const std::unordered_map<std::string, UniqueFlag> kMap = [] {
        std::unordered_map<std::string, UniqueFlag> map;
        map.reserve(UNIQUE_FLAG_COUNT);
        const auto& allEntries = UniqueFlagUtil::entries();
        const auto& allNames = nameTable();
        for (std::size_t i = 0; i < UNIQUE_FLAG_COUNT; ++i) {
            map.emplace(allNames[i], allEntries[i]);
        }
        return map;
    }();
    return kMap;
}

} // namespace

gdx::OrderedSet<UniqueFlag> UniqueFlagSet::toOrderedSet() const {
    gdx::OrderedSet<UniqueFlag> out;
    for (UniqueFlag flag : *this) {
        out.insert(flag);
    }
    return out;
}

std::vector<UniqueFlag> UniqueFlagSet::toVector() const {
    std::vector<UniqueFlag> out;
    out.reserve(size());
    for (UniqueFlag flag : *this) {
        out.push_back(flag);
    }
    return out;
}

const std::array<UniqueFlag, UNIQUE_FLAG_COUNT>& UniqueFlagUtil::entries() {
    static const std::array<UniqueFlag, UNIQUE_FLAG_COUNT> kEntries = {
        UniqueFlag::HiddenToUsers,
        UniqueFlag::NoConditionals,
        UniqueFlag::AcceptsSpeedModifier,
        UniqueFlag::AcceptsGameProgressModifier
    };
    return kEntries;
}

const std::array<UniqueFlag, UNIQUE_FLAG_COUNT>& UniqueFlagUtil::values() {
    return entries();
}

const std::string& UniqueFlagUtil::name(UniqueFlag flag) {
    return nameTable()[flagIndex(flag)];
}

UniqueFlag UniqueFlagUtil::valueOf(std::string_view flagName) {
    const auto parsed = safeValueOf(flagName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::unique::UniqueFlag." +
            std::string(flagName));
    }
    return *parsed;
}

std::optional<UniqueFlag> UniqueFlagUtil::safeValueOf(std::string_view flagName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(flagName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool UniqueFlagUtil::isValid(std::string_view flagName) {
    return safeValueOf(flagName).has_value();
}

const gdx::OrderedSet<std::string>& UniqueFlagUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : nameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

const UniqueFlagSet& UniqueFlagUtil::setOfHiddenToUsers() {
    static const UniqueFlagSet kSet = kSetOfHiddenToUsers;
    return kSet;
}

const UniqueFlagSet& UniqueFlagUtil::setOfNoConditionals() {
    static const UniqueFlagSet kSet = kSetOfNoConditionals;
    return kSet;
}

const UniqueFlagSet& UniqueFlagUtil::setOfHiddenNoConditionals() {
    static const UniqueFlagSet kSet = kSetOfHiddenNoConditionals;
    return kSet;
}

const UniqueFlagSet& UniqueFlagUtil::emptySet() {
    static const UniqueFlagSet kEmpty{};
    return kEmpty;
}

nlohmann::json UniqueFlagUtil::toJson(UniqueFlag flag) {
    return nlohmann::json(name(flag));
}

UniqueFlag UniqueFlagUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for UniqueFlag");
    }
    return valueOf(j.get<std::string>());
}

nlohmann::json UniqueFlagUtil::toJson(const UniqueFlagSet& flags) {
    nlohmann::json arr = nlohmann::json::array();
    for (UniqueFlag flag : flags) {
        arr.push_back(name(flag));
    }
    return arr;
}

UniqueFlagSet UniqueFlagUtil::flagSetFromJson(const nlohmann::json& j) {
    if (!j.is_array()) {
        throw std::invalid_argument("Expected JSON array for UniqueFlagSet");
    }
    UniqueFlagSet result;
    for (const auto& item : j) {
        result.insert(fromJson(item));
    }
    return result;
}

const std::string& uniqueFlagName(UniqueFlag flag) {
    return UniqueFlagUtil::name(flag);
}

std::string toString(UniqueFlag flag) {
    return UniqueFlagUtil::name(flag);
}

UniqueFlag uniqueFlagValueOf(std::string_view flagName) {
    return UniqueFlagUtil::valueOf(flagName);
}

std::optional<UniqueFlag> uniqueFlagSafeValueOf(std::string_view flagName) {
    return UniqueFlagUtil::safeValueOf(flagName);
}

std::ostream& operator<<(std::ostream& os, UniqueFlag flag) {
    return os << UniqueFlagUtil::name(flag);
}

void to_json(nlohmann::json& j, UniqueFlag flag) {
    j = UniqueFlagUtil::name(flag);
}

void from_json(const nlohmann::json& j, UniqueFlag& flag) {
    flag = UniqueFlagUtil::fromJson(j);
}

void to_json(nlohmann::json& j, const UniqueFlagSet& flags) {
    j = UniqueFlagUtil::toJson(flags);
}

void from_json(const nlohmann::json& j, UniqueFlagSet& flags) {
    flags = UniqueFlagUtil::flagSetFromJson(j);
}

} // namespace unciv::models::ruleset::unique
