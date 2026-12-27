#include "unciv/models/ruleset/RuinReward.hpp"

#include "gdx/KotlinCompat.hpp"

#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset {

namespace {

std::mutex& ruinRewardHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RuinReward::RuntimeHooks& ruinRewardHooksSlot() {
    static RuinReward::RuntimeHooks hooks;
    return hooks;
}

RuinReward::RuntimeHooks currentRuinRewardHooks() {
    std::lock_guard<std::mutex> lock(ruinRewardHooksMutex());
    return ruinRewardHooksSlot();
}

void readWeightField(const nlohmann::json& j, int& out) {
    const auto it = j.find("weight");
    if (it == j.end() || it->is_null()) {
        return;
    }
    if (it->is_number_integer()) {
        out = it->get<int>();
    } else if (it->is_number_unsigned()) {
        out = static_cast<int>(it->get<std::uint64_t>());
    } else if (it->is_number_float()) {
        out = static_cast<int>(it->get<double>());
    } else if (it->is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(it->get_ref<const std::string&>())) {
            out = *parsed;
        }
    }
}

} // namespace

RuinReward::RuinReward(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget RuinReward::getUniqueTarget() const {
    return unique::UniqueTarget::Ruins;
}

std::string RuinReward::makeLink() const {
    return "";
}

bool RuinReward::isUnavailableBySettings(const logic::GameInfo& gameInfo) const {
    const auto hooks = currentRuinRewardHooks();
    if (hooks.getGameInfoDifficulty) {
        const std::string difficulty = hooks.getGameInfoDifficulty(gameInfo);
        if (isExcludedForDifficulty(difficulty)) {
            return true;
        }
    }
    return RulesetObject::isUnavailableBySettings(gameInfo);
}

bool RuinReward::isExcludedForDifficulty(std::string_view difficulty) const {
    for (const std::string& excluded : excludedDifficulties) {
        if (excluded == difficulty) {
            return true;
        }
    }
    return false;
}

RuinReward RuinReward::clone() const {
    return RuinReward(*this);
}

bool RuinReward::equals(const RuinReward& other) const {
    return equalsRulesetObject(other) &&
           notification == other.notification &&
           excludedDifficulties == other.excludedDifficulties &&
           weight == other.weight &&
           color == other.color;
}

nlohmann::json RuinReward::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void RuinReward::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!notification.empty()) {
        j["notification"] = notification;
    }
    if (!excludedDifficulties.empty()) {
        j["excludedDifficulties"] = excludedDifficulties;
    }
    if (weight != 1) {
        j["weight"] = weight;
    }
    if (!color.empty()) {
        j["color"] = color;
    }
}

void RuinReward::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    notification.clear();
    excludedDifficulties.clear();
    weight = 1;
    color.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("notification"); it != j.end() && it->is_string()) {
        notification = it->get<std::string>();
    }
    if (const auto it = j.find("excludedDifficulties"); it != j.end() && it->is_array()) {
        excludedDifficulties.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                excludedDifficulties.push_back(elem.get<std::string>());
            }
        }
    }
    readWeightField(j, weight);
    if (const auto it = j.find("color"); it != j.end() && it->is_string()) {
        color = it->get<std::string>();
    }
}

RuinReward RuinReward::fromJson(const nlohmann::json& j) {
    RuinReward result;
    result.loadFromJson(j);
    return result;
}

void RuinReward::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(ruinRewardHooksMutex());
    ruinRewardHooksSlot() = std::move(hooks);
}

RuinReward::RuntimeHooks RuinReward::getRuntimeHooks() {
    return currentRuinRewardHooks();
}

void RuinReward::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(ruinRewardHooksMutex());
    ruinRewardHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const RuinReward& reward) {
    j = reward.toJson();
}

void from_json(const nlohmann::json& j, RuinReward& reward) {
    reward.loadFromJson(j);
}

} // namespace unciv::models::ruleset
