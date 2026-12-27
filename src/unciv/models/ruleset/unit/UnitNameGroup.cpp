#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"

#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::unit {

namespace {

std::mutex& unitNameGroupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitNameGroup::RuntimeHooks& unitNameGroupHooksSlot() {
    static UnitNameGroup::RuntimeHooks hooks;
    return hooks;
}

UnitNameGroup::RuntimeHooks currentUnitNameGroupHooks() {
    std::lock_guard<std::mutex> lock(unitNameGroupHooksMutex());
    return unitNameGroupHooksSlot();
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& uniqueObj,
                                           const UnitNameGroup::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = uniqueObj.getDisplayText();

    std::string link;
    const auto& explicitLinks = uniqueObj.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, uniqueObj);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    return line;
}

std::pair<metadata::LocaleCollator, std::string> resolveCollatorAndLanguage(
    const UnitNameGroup::RuntimeHooks& hooks) {
    if (hooks.getCollatorAndLanguage) {
        auto result = hooks.getCollatorAndLanguage();
        if (result.second.empty()) {
            result.second = "en";
        }
        return result;
    }

    if (hooks.getGameSettings) {
        if (metadata::GameSettings* settings = hooks.getGameSettings(); settings != nullptr) {
            metadata::LocaleCollator collator = settings->getCollatorFromLocale();
            std::string language = collator.getLocale().language;
            if (language.empty() && settings->locale.has_value()) {
                language = settings->locale->language;
            }
            if (language.empty()) {
                language = "en";
            }
            return {std::move(collator), std::move(language)};
        }
    }

    metadata::Locale defaultLocale = metadata::Locale::getDefault();
    std::string language = defaultLocale.language.empty() ? std::string("en") : defaultLocale.language;
    return {metadata::LocaleCollator(std::move(defaultLocale)), std::move(language)};
}

} // namespace

UnitNameGroup::UnitNameGroup(std::string nameValue) {
    this->name = std::move(nameValue);
}

UnitNameGroup UnitNameGroup::clone() const {
    UnitNameGroup copy;

    // RulesetObject fields
    copy.name = name;
    copy.originRuleset = originRuleset;
    copy.uniques = uniques;
    copy.civilopediaText = civilopediaText;

    // UnitNameGroup fields
    copy.unitNames = unitNames;
    return copy;
}

std::vector<const BaseUnit*> UnitNameGroup::getUnits(
    const Ruleset& ruleset,
    const unique::GameContext& gameContext) const {
    const auto hooks = currentUnitNameGroupHooks();
    if (!hooks.getRulesetUnits) {
        return {};
    }
    return getUnits(hooks.getRulesetUnits(ruleset), gameContext);
}

std::vector<const BaseUnit*> UnitNameGroup::getUnits(
    const std::vector<const BaseUnit*>& allUnits,
    const unique::GameContext& gameContext) const {
    std::vector<const BaseUnit*> result;
    for (const BaseUnit* unit : allUnits) {
        if (unit == nullptr) {
            continue;
        }
        const auto matching = unit->getMatchingUniques(unique::UniqueType::OneTimeUnitGetsName);
        for (const unique::Unique* uniqueObj : matching) {
            if (uniqueObj == nullptr || uniqueObj->params.size() < 2) {
                continue;
            }
            // Match by using either the direct name, or a tag
            if (uniqueObj->params[1] == name || hasTagUnique(uniqueObj->params[1], gameContext)) {
                result.push_back(unit);
                break;
            }
        }
    }
    return result;
}

unique::UniqueTarget UnitNameGroup::getUniqueTarget() const {
    return unique::UniqueTarget::EventChoice;
}

std::string UnitNameGroup::makeLink() const {
    return "Unit Names/" + name;
}

std::string UnitNameGroup::urlEncodeUtf8(std::string_view input) {
    static constexpr char kHexDigits[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(input.size());
    for (const char ch : input) {
        const auto byte = static_cast<unsigned char>(ch);
        if ((byte >= 'a' && byte <= 'z') ||
            (byte >= 'A' && byte <= 'Z') ||
            (byte >= '0' && byte <= '9') ||
            byte == '-' || byte == '_' || byte == '.' || byte == '*') {
            encoded.push_back(ch);
        } else if (byte == ' ') {
            encoded.push_back('+');
        } else {
            encoded.push_back('%');
            encoded.push_back(kHexDigits[(byte >> 4) & 0x0Fu]);
            encoded.push_back(kHexDigits[byte & 0x0Fu]);
        }
    }
    return encoded;
}

std::vector<nlohmann::json> UnitNameGroup::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto hooks = currentUnitNameGroupHooks();

    // Mirrors uniquesToCivilopediaTextLines(lines) with default leading empty FormattedLine()
    bool emittedLeadingSpace = false;
    for (const unique::Unique& uniqueObj : uniqueObjects()) {
        if (uniqueObj.isHiddenToUsers()) {
            continue;
        }
        if (!emittedLeadingSpace) {
            emittedLeadingSpace = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, uniqueObj, hooks));
    }

    // Units
    const std::vector<const BaseUnit*> units = getUnits(ruleset);
    if (!units.empty()) {
        lines.push_back(nlohmann::json{
            {"text", "Units"},
            {"header", 4}
        });
        for (const BaseUnit* unit : units) {
            if (unit == nullptr) {
                continue;
            }
            lines.push_back(nlohmann::json{
                {"text", unit->name},
                {"link", unit->makeLink()}
            });
        }
    }

    // Names
    if (!unitNames.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{
            {"text", "Unit Names"},
            {"header", 4}
        });

        const auto collatorAndLanguage = resolveCollatorAndLanguage(hooks);
        const metadata::LocaleCollator& collator = collatorAndLanguage.first;
        const std::string& language = collatorAndLanguage.second;
        std::vector<std::string> sortedNames = unitNames;
        std::stable_sort(sortedNames.begin(), sortedNames.end(),
                         [&collator](const std::string& a, const std::string& b) {
                             return collator.compare(a, b) < 0;
                         });

        for (const std::string& unitName : sortedNames) {
            const std::string encoded = urlEncodeUtf8(translations::tr(unitName));
            const std::string link =
                "https://" + language + ".wikipedia.org/w/index.php?search=" + encoded;
            lines.push_back(nlohmann::json{
                {"text", unitName},
                {"link", link}
            });
        }
    }

    return lines;
}

UnitNameGroupSubCategory UnitNameGroup::getSubCategory(const Ruleset& ruleset) const {
    const auto hooks = currentUnitNameGroupHooks();
    if (hooks.getSubCategory) {
        return hooks.getSubCategory(ruleset, *this);
    }

    const std::vector<const BaseUnit*> units = getUnits(ruleset);
    if (units.empty() || units.front() == nullptr) {
        return UnitNameGroupSubCategory{2000, "Other"};
    }

    const BaseUnitSubCategory unitSubCategory = units.front()->getSubCategory(ruleset);
    return UnitNameGroupSubCategory{unitSubCategory.sortGroup, unitSubCategory.label};
}

int UnitNameGroup::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

bool UnitNameGroup::equals(const UnitNameGroup& other) const {
    return equalsRulesetObject(other) && unitNames == other.unitNames;
}

nlohmann::json UnitNameGroup::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void UnitNameGroup::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!unitNames.empty()) {
        j["unitNames"] = unitNames;
    }
}

void UnitNameGroup::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    unitNames.clear();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("unitNames"); it != j.end() && it->is_array()) {
        unitNames.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                unitNames.push_back(elem.get<std::string>());
            }
        }
    }
}

UnitNameGroup UnitNameGroup::fromJson(const nlohmann::json& j) {
    UnitNameGroup result;
    result.loadFromJson(j);
    return result;
}

void UnitNameGroup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitNameGroupHooksMutex());
    unitNameGroupHooksSlot() = std::move(hooks);
}

UnitNameGroup::RuntimeHooks UnitNameGroup::getRuntimeHooks() {
    return currentUnitNameGroupHooks();
}

void UnitNameGroup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitNameGroupHooksMutex());
    unitNameGroupHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const UnitNameGroup& group) {
    j = group.toJson();
}

void from_json(const nlohmann::json& j, UnitNameGroup& group) {
    group.loadFromJson(j);
}

} // namespace unciv::models::ruleset::unit
