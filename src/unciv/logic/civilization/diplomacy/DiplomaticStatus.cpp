#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::civilization::diplomacy {

namespace {

std::size_t diplomaticStatusIndex(DiplomaticStatus status) {
    const int raw = static_cast<int>(status);
    if (raw < 0 || raw >= static_cast<int>(DIPLOMATIC_STATUS_COUNT)) {
        throw std::invalid_argument("Invalid DiplomaticStatus enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, DIPLOMATIC_STATUS_COUNT>& nameTable() {
    static const std::array<std::string, DIPLOMATIC_STATUS_COUNT> kNames = {
        "Peace",
        "Protector",
        "War",
        "DefensivePact"
    };
    return kNames;
}

const std::unordered_map<std::string, DiplomaticStatus>& valuesAsMap() {
    static const std::unordered_map<std::string, DiplomaticStatus> kMap = {
        {"Peace", DiplomaticStatus::Peace},
        {"Protector", DiplomaticStatus::Protector},
        {"War", DiplomaticStatus::War},
        {"DefensivePact", DiplomaticStatus::DefensivePact}
    };
    return kMap;
}

} // namespace

const std::array<DiplomaticStatus, DIPLOMATIC_STATUS_COUNT>& DiplomaticStatusUtil::entries() {
    static const std::array<DiplomaticStatus, DIPLOMATIC_STATUS_COUNT> kEntries = {
        DiplomaticStatus::Peace,
        DiplomaticStatus::Protector,
        DiplomaticStatus::War,
        DiplomaticStatus::DefensivePact
    };
    return kEntries;
}

const std::array<DiplomaticStatus, DIPLOMATIC_STATUS_COUNT>& DiplomaticStatusUtil::values() {
    return entries();
}

const std::string& DiplomaticStatusUtil::name(DiplomaticStatus status) {
    return nameTable()[diplomaticStatusIndex(status)];
}

int DiplomaticStatusUtil::ordinal(DiplomaticStatus status) {
    return static_cast<int>(diplomaticStatusIndex(status));
}

DiplomaticStatus DiplomaticStatusUtil::valueOf(std::string_view statusName) {
    const auto parsed = safeValueOf(statusName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::DiplomaticStatus." +
            std::string(statusName));
    }
    return *parsed;
}

std::optional<DiplomaticStatus> DiplomaticStatusUtil::safeValueOf(std::string_view statusName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(statusName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool DiplomaticStatusUtil::isValid(std::string_view statusName) {
    return safeValueOf(statusName).has_value();
}

const gdx::OrderedSet<std::string>& DiplomaticStatusUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : nameTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json DiplomaticStatusUtil::toJson(DiplomaticStatus status) {
    return nlohmann::json(name(status));
}

DiplomaticStatus DiplomaticStatusUtil::fromJson(const nlohmann::json& j) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        return fromJson(j.at("value"));
    }
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for DiplomaticStatus");
    }
    return valueOf(j.get_ref<const std::string&>());
}

const std::string& diplomaticStatusName(DiplomaticStatus status) {
    return DiplomaticStatusUtil::name(status);
}

int diplomaticStatusOrdinal(DiplomaticStatus status) {
    return DiplomaticStatusUtil::ordinal(status);
}

DiplomaticStatus diplomaticStatusValueOf(std::string_view statusName) {
    return DiplomaticStatusUtil::valueOf(statusName);
}

std::optional<DiplomaticStatus> diplomaticStatusSafeValueOf(std::string_view statusName) {
    return DiplomaticStatusUtil::safeValueOf(statusName);
}

std::ostream& operator<<(std::ostream& os, DiplomaticStatus status) {
    return os << DiplomaticStatusUtil::name(status);
}

void to_json(nlohmann::json& j, DiplomaticStatus status) {
    j = DiplomaticStatusUtil::name(status);
}

void from_json(const nlohmann::json& j, DiplomaticStatus& status) {
    status = DiplomaticStatusUtil::fromJson(j);
}

} // namespace unciv::logic::civilization::diplomacy
