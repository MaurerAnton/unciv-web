#include "unciv/models/ruleset/GlobalUniques.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset {

namespace {

constexpr const char* kDefaultGlobalUniquesName = "Global Uniques";

std::mutex& globalUniquesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GlobalUniques::RuntimeHooks& globalUniquesHooksSlot() {
    static GlobalUniques::RuntimeHooks hooks;
    return hooks;
}

GlobalUniques::RuntimeHooks currentGlobalUniquesHooks() {
    std::lock_guard<std::mutex> lock(globalUniquesHooksMutex());
    return globalUniquesHooksSlot();
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const GlobalUniques::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = unique.getDisplayText();

    std::string link;
    const auto& explicitLinks = unique.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, unique);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    return line;
}

void appendUniqueSectionLines(std::vector<nlohmann::json>& out,
                              const Ruleset& ruleset,
                              const std::vector<unique::Unique>& uniques,
                              const char* sectionHeader,
                              const GlobalUniques::RuntimeHooks& hooks) {
    bool wroteHeader = false;
    for (const unique::Unique& unique : uniques) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!wroteHeader) {
            wroteHeader = true;
            // Mirrors FormattedLineListBuilder.addUniques default leadingSeparator = SeparatorType.Space
            // followed by extraSeparator = { add(sectionHeader, header = 4) }.
            out.push_back(nlohmann::json::object());
            out.push_back(nlohmann::json{
                {"text", sectionHeader},
                {"header", 4}
            });
        }
        out.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }
}

} // namespace

GlobalUniques::GlobalUniques() {
    this->name = kDefaultGlobalUniquesName;
}

std::string GlobalUniques::makeLink() const {
    return "Tutorial/Global Uniques";
}

unique::UniqueTarget GlobalUniques::getUniqueTarget() const {
    return unique::UniqueTarget::GlobalUniques;
}

bool GlobalUniques::hasUniques() const {
    const auto& objects = uniqueObjects();
    return std::any_of(objects.begin(), objects.end(),
                       [](const unique::Unique& u) { return !u.isHiddenToUsers(); }) ||
           !unitUniques.empty();
}

std::vector<nlohmann::json> GlobalUniques::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto hooks = currentGlobalUniquesHooks();

    appendUniqueSectionLines(lines, ruleset, uniqueObjects(), "Global Effect", hooks);

    std::vector<unique::Unique> parsedUnitUniques;
    parsedUnitUniques.reserve(unitUniques.size());
    for (const std::string& rawUnique : unitUniques) {
        parsedUnitUniques.emplace_back(rawUnique);
    }
    appendUniqueSectionLines(lines, ruleset, parsedUnitUniques, "Units", hooks);

    return lines;
}

std::string GlobalUniques::getUniqueSourceDescription(const unique::Unique& unique) {
    if (unique.modifiers.empty() || !unique.modifiers.front().type.has_value()) {
        return "Global Effect";
    }

    switch (*unique.modifiers.front().type) {
        case unique::UniqueType::ConditionalGoldenAge:
            return "Golden Age";
        case unique::UniqueType::ConditionalHappy:
            return "Happiness";
        case unique::UniqueType::ConditionalWLTKD:
            return "We Love The King Day";
        default:
            return "Global Effect";
    }
}

GlobalUniques GlobalUniques::combine(const GlobalUniques& globalUniques,
                                     const std::vector<const unique::IHasUniques*>& otherSources) {
    // Populate uniques, unitUniques, and civilopediaText before triggering uniqueMap/uniqueObjects.
    // Intentionally does not copy `name`, matching upstream GlobalUniques.combine semantics.
    GlobalUniques combined;

    auto appendSource = [&](const unique::IHasUniques* source) {
        if (source == nullptr) {
            return;
        }
        combined.uniques.insert(combined.uniques.end(),
                                source->uniques.begin(),
                                source->uniques.end());
        const auto* otherGlobal = dynamic_cast<const GlobalUniques*>(source);
        if (otherGlobal == nullptr) {
            return;
        }
        combined.unitUniques.insert(combined.unitUniques.end(),
                                    otherGlobal->unitUniques.begin(),
                                    otherGlobal->unitUniques.end());
        combined.civilopediaText.insert(combined.civilopediaText.end(),
                                        otherGlobal->civilopediaText.begin(),
                                        otherGlobal->civilopediaText.end());
    };

    appendSource(&globalUniques);
    for (const unique::IHasUniques* source : otherSources) {
        appendSource(source);
    }

    return combined;
}

GlobalUniques GlobalUniques::combine(
    const GlobalUniques& globalUniques,
    std::initializer_list<const unique::IHasUniques*> otherSources) {
    return combine(globalUniques,
                   std::vector<const unique::IHasUniques*>(otherSources.begin(),
                                                           otherSources.end()));
}

GlobalUniques GlobalUniques::clone() const {
    return GlobalUniques(*this);
}

bool GlobalUniques::equals(const GlobalUniques& other) const {
    return equalsRulesetObject(other) && unitUniques == other.unitUniques;
}

nlohmann::json GlobalUniques::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void GlobalUniques::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!unitUniques.empty()) {
        j["unitUniques"] = unitUniques;
    }
}

void GlobalUniques::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    unitUniques.clear();

    if (!j.is_object()) {
        name = kDefaultGlobalUniquesName;
        return;
    }

    if (const auto nameIt = j.find("name"); nameIt == j.end() || !nameIt->is_string()) {
        name = kDefaultGlobalUniquesName;
    }

    if (const auto it = j.find("unitUniques"); it != j.end() && it->is_array()) {
        unitUniques.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                unitUniques.push_back(elem.get<std::string>());
            }
        }
    }
}

GlobalUniques GlobalUniques::fromJson(const nlohmann::json& j) {
    GlobalUniques result;
    result.loadFromJson(j);
    return result;
}

void GlobalUniques::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(globalUniquesHooksMutex());
    globalUniquesHooksSlot() = std::move(hooks);
}

GlobalUniques::RuntimeHooks GlobalUniques::getRuntimeHooks() {
    return currentGlobalUniquesHooks();
}

void GlobalUniques::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(globalUniquesHooksMutex());
    globalUniquesHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const GlobalUniques& globalUniques) {
    j = globalUniques.toJson();
}

void from_json(const nlohmann::json& j, GlobalUniques& globalUniques) {
    globalUniques.loadFromJson(j);
}

} // namespace unciv::models::ruleset
