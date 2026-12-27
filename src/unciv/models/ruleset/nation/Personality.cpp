#include "unciv/models/ruleset/nation/Personality.hpp"

#include "unciv/models/ruleset/nation/Nation.hpp"

#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::nation {

namespace {

std::mutex& personalityHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Personality::RuntimeHooks& personalityHooksSlot() {
    static Personality::RuntimeHooks hooks;
    return hooks;
}

Personality::RuntimeHooks currentPersonalityHooks() {
    std::lock_guard<std::mutex> lock(personalityHooksMutex());
    return personalityHooksSlot();
}

void readFloatField(const nlohmann::json& j, const char* key, float& out) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return;
    }
    if (it->is_number()) {
        out = it->get<float>();
    } else if (it->is_string()) {
        if (const auto parsed = gdx::str::toFloatOrNull(it->get_ref<const std::string&>())) {
            out = *parsed;
        }
    }
}

int parseJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return 0;
}

int biasToPercentInt(float value) {
    return static_cast<int>((value - 5.0f) * 20.0f);
}

} // namespace

Personality::Personality(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

const Personality& Personality::neutralPersonality() {
    static const Personality kNeutral = [] {
        Personality base;
        base.isNeutralPersonality = true;
        return base;
    }();
    return kNeutral;
}

float& Personality::nameToVariable(PersonalityValue value) {
    return PersonalityValueUtil::getProperty(value, *this);
}

const float& Personality::nameToVariable(PersonalityValue value) const {
    return PersonalityValueUtil::getProperty(value, *this);
}

float Personality::scaledFocus(PersonalityValue value) const {
    return nameToVariable(value) / 5.0f;
}

float Personality::inverseScaledFocus(PersonalityValue value) const {
    return (10.0f - nameToVariable(value)) / 5.0f;
}

float Personality::modifierFocus(PersonalityValue value, float weight) const {
    return 1.0f + (scaledFocus(value) - 1.0f) * weight;
}

float Personality::inverseModifierFocus(PersonalityValue value, float weight) const {
    return 1.0f + (inverseScaledFocus(value) - 1.0f) * weight;
}

stats::Stats& Personality::scaleStats(stats::Stats& stats, float weight) const {
    for (stats::Stat stat : stats::StatUtil::entries()) {
        stats[stat] *= modifierFocus(PersonalityValueUtil::get(stat), weight);
    }
    return stats;
}

stats::Stats Personality::scaleStats(stats::Stats&& stats, float weight) const {
    scaleStats(stats, weight);
    return stats;
}

float Personality::get(PersonalityValue value) const {
    return nameToVariable(value);
}

void Personality::set(PersonalityValue personalityValue, float value) {
    nameToVariable(personalityValue) = value;
}

float& Personality::operator[](PersonalityValue value) {
    return nameToVariable(value);
}

float Personality::operator[](PersonalityValue value) const {
    return nameToVariable(value);
}

unique::UniqueTarget Personality::getUniqueTarget() const {
    return unique::UniqueTarget::Personality;
}

std::string Personality::makeLink() const {
    return "Personality/" + name;
}

std::string Personality::getIconName() const {
    return "";
}

std::optional<nlohmann::json> Personality::getCivilopediaTextHeader() const {
    const auto hooks = currentPersonalityHooks();
    if (hooks.getCivilopediaTextHeader) {
        return hooks.getCivilopediaTextHeader(*this);
    }

    // Mirrors NationDescriptions.getCivilopediaTextHeaderImpl().
    nlohmann::json header = nlohmann::json::object();
    header["text"] = "[" + name + "]'s personality";
    header["icon"] = makeLink();
    header["header"] = 2;
    return header;
}

std::vector<nlohmann::json> Personality::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentPersonalityHooks();
    if (hooks.getPersonalityCivilopediaTextLines) {
        return hooks.getPersonalityCivilopediaTextLines(*this, ruleset);
    }

    // Mirrors NationDescriptions.getPersonalityCivilopediaTextLines(ruleset).
    std::vector<nlohmann::json> lines;
    if (isNeutralPersonality) {
        lines.push_back(nlohmann::json{{"text", "Neutral personality"}});
        return lines;
    }

    if (hooks.getNationsWithPersonality) {
        const auto nations = hooks.getNationsWithPersonality(ruleset, name);
        bool addedAnyNation = false;
        for (const Nation* nation : nations) {
            if (nation == nullptr) {
                continue;
            }
            addedAnyNation = true;
            lines.push_back(nlohmann::json{
                {"text", "See also: [" + nation->name + "]"},
                {"link", nation->makeLink()}
            });
        }
        if (addedAnyNation) {
            lines.push_back(nlohmann::json::object());
        }
    }

    if (!preferredVictoryType.empty() && preferredVictoryType != NEUTRAL_VICTORY_TYPE) {
        lines.push_back(nlohmann::json{
            {"text", "Preferred victory type: [" + preferredVictoryType + "]"}
        });
        lines.push_back(nlohmann::json::object());
    }

    std::vector<nlohmann::json> biases;
    for (PersonalityValue focus : PersonalityValueUtil::entries()) {
        const float value = get(focus);
        if (value == 5.0f) {
            continue;
        }
        biases.push_back(nlohmann::json{
            {"text", "{" + PersonalityValueUtil::description(focus) + "}: " +
                         std::to_string(biasToPercentInt(value)) + "%"},
            {"indent", 1}
        });
    }
    if (!biases.empty()) {
        lines.push_back(nlohmann::json{{"text", "Biases:"}});
        for (auto& biasLine : biases) {
            lines.push_back(std::move(biasLine));
        }
        lines.push_back(nlohmann::json::object());
    }

    if (priorities.empty()) {
        return lines;
    }

    lines.push_back(nlohmann::json{{"text", "Policy priorities:"}});
    for (const auto& [policyName, priorityValue] : priorities) {
        lines.push_back(nlohmann::json{
            {"text", "[" + policyName + "]: [" + std::to_string(priorityValue) + "]"},
            {"indent", 1}
        });
    }

    return lines;
}

std::string Personality::getShortDescription() const {
    gdx::OrderedSet<std::string> parts;
    if (!preferredVictoryType.empty() && preferredVictoryType != NEUTRAL_VICTORY_TYPE) {
        parts.insert(preferredVictoryType);
    }

    const auto& entries = PersonalityValueUtil::entries();
    float maxFocus = get(entries.front());
    for (PersonalityValue focus : entries) {
        const float val = get(focus);
        if (val > maxFocus) {
            maxFocus = val;
        }
    }
    for (PersonalityValue focus : entries) {
        if (get(focus) == maxFocus) {
            parts.insert(PersonalityValueUtil::description(focus));
        }
    }

    std::vector<std::string> formatted;
    formatted.reserve(parts.size());
    for (const std::string& item : parts) {
        formatted.push_back("[" + item + "]");
    }
    return gdx::str::join(formatted, ", ");
}

std::string Personality::toString() const {
    return getShortDescription();
}

Personality Personality::clone() const {
    return Personality(*this);
}

bool Personality::equals(const Personality& other) const {
    return equalsRulesetObject(other) &&
           production == other.production &&
           food == other.food &&
           gold == other.gold &&
           science == other.science &&
           culture == other.culture &&
           happiness == other.happiness &&
           faith == other.faith &&
           military == other.military &&
           aggressive == other.aggressive &&
           declareWar == other.declareWar &&
           commerce == other.commerce &&
           diplomacy == other.diplomacy &&
           loyal == other.loyal &&
           expansion == other.expansion &&
           denounceWillingness == other.denounceWillingness &&
           priorities == other.priorities &&
           preferredVictoryType == other.preferredVictoryType &&
           isNeutralPersonality == other.isNeutralPersonality;
}

nlohmann::json Personality::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Personality::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (production != 5.0f) {
        j["production"] = production;
    }
    if (food != 5.0f) {
        j["food"] = food;
    }
    if (gold != 5.0f) {
        j["gold"] = gold;
    }
    if (science != 5.0f) {
        j["science"] = science;
    }
    if (culture != 5.0f) {
        j["culture"] = culture;
    }
    if (happiness != 5.0f) {
        j["happiness"] = happiness;
    }
    if (faith != 5.0f) {
        j["faith"] = faith;
    }
    if (military != 5.0f) {
        j["military"] = military;
    }
    if (aggressive != 5.0f) {
        j["aggressive"] = aggressive;
    }
    if (declareWar != 5.0f) {
        j["declareWar"] = declareWar;
    }
    if (commerce != 5.0f) {
        j["commerce"] = commerce;
    }
    if (diplomacy != 5.0f) {
        j["diplomacy"] = diplomacy;
    }
    if (loyal != 5.0f) {
        j["loyal"] = loyal;
    }
    if (expansion != 5.0f) {
        j["expansion"] = expansion;
    }
    if (denounceWillingness != 5.0f) {
        j["denounceWillingness"] = denounceWillingness;
    }
    if (!priorities.empty()) {
        nlohmann::json prioObj = nlohmann::json::object();
        for (const auto& [policyName, value] : priorities) {
            prioObj[policyName] = value;
        }
        j["priorities"] = std::move(prioObj);
    }
    if (preferredVictoryType != NEUTRAL_VICTORY_TYPE) {
        j["preferredVictoryType"] = preferredVictoryType;
    }
    if (isNeutralPersonality) {
        j["isNeutralPersonality"] = true;
    }
}

void Personality::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    production = 5.0f;
    food = 5.0f;
    gold = 5.0f;
    science = 5.0f;
    culture = 5.0f;
    happiness = 5.0f;
    faith = 5.0f;
    military = 5.0f;
    aggressive = 5.0f;
    declareWar = 5.0f;
    commerce = 5.0f;
    diplomacy = 5.0f;
    loyal = 5.0f;
    expansion = 5.0f;
    denounceWillingness = 5.0f;
    priorities.clear();
    preferredVictoryType = NEUTRAL_VICTORY_TYPE;
    isNeutralPersonality = false;

    if (!j.is_object()) {
        return;
    }

    readFloatField(j, "production", production);
    readFloatField(j, "food", food);
    readFloatField(j, "gold", gold);
    readFloatField(j, "science", science);
    readFloatField(j, "culture", culture);
    readFloatField(j, "happiness", happiness);
    readFloatField(j, "faith", faith);
    readFloatField(j, "military", military);
    readFloatField(j, "aggressive", aggressive);
    readFloatField(j, "declareWar", declareWar);
    readFloatField(j, "commerce", commerce);
    readFloatField(j, "diplomacy", diplomacy);
    readFloatField(j, "loyal", loyal);
    readFloatField(j, "expansion", expansion);
    readFloatField(j, "denounceWillingness", denounceWillingness);

    if (const auto it = j.find("priorities"); it != j.end() && it->is_object()) {
        for (const auto& [policyName, value] : it->items()) {
            priorities.insertOrAssign(policyName, parseJsonInt(value));
        }
    }
    if (const auto it = j.find("preferredVictoryType"); it != j.end() && it->is_string()) {
        preferredVictoryType = it->get<std::string>();
    }
    if (const auto it = j.find("isNeutralPersonality"); it != j.end() && it->is_boolean()) {
        isNeutralPersonality = it->get<bool>();
    }
}

Personality Personality::fromJson(const nlohmann::json& j) {
    Personality result;
    result.loadFromJson(j);
    return result;
}

void Personality::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(personalityHooksMutex());
    personalityHooksSlot() = std::move(hooks);
}

Personality::RuntimeHooks Personality::getRuntimeHooks() {
    return currentPersonalityHooks();
}

void Personality::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(personalityHooksMutex());
    personalityHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Personality& personality) {
    j = personality.toJson();
}

void from_json(const nlohmann::json& j, Personality& personality) {
    personality.loadFromJson(j);
}

} // namespace unciv::models::ruleset::nation
