#include "unciv/models/ruleset/Tutorial.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace unciv::models::ruleset {

namespace {

/**
 * Decodes up to 2 UTF-16 code units from a UTF-8 string and lowercases common
 * ASCII / Latin-1 uppercase characters, mirroring Kotlin's `String.take(2).lowercase()`
 * followed by `Char.code` indexing in `CivilopediaSubCategory.byTutorialCategory`.
 */
std::vector<std::uint16_t> firstTwoLowercaseUtf16CodeUnits(std::string_view utf8) {
    std::vector<std::uint16_t> units;
    units.reserve(2);

    std::size_t i = 0;
    while (i < utf8.size() && units.size() < 2) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        std::uint32_t codePoint = 0;
        std::size_t step = 1;

        if ((lead & 0x80u) == 0u) {
            codePoint = lead;
        } else if ((lead & 0xE0u) == 0xC0u && i + 1 < utf8.size()) {
            const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            if ((b1 & 0xC0u) == 0x80u) {
                codePoint = ((static_cast<std::uint32_t>(lead & 0x1Fu) << 6u) |
                             static_cast<std::uint32_t>(b1 & 0x3Fu));
                step = 2;
            } else {
                codePoint = lead;
            }
        } else if ((lead & 0xF0u) == 0xE0u && i + 2 < utf8.size()) {
            const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            const auto b2 = static_cast<unsigned char>(utf8[i + 2]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                codePoint = ((static_cast<std::uint32_t>(lead & 0x0Fu) << 12u) |
                             (static_cast<std::uint32_t>(b1 & 0x3Fu) << 6u) |
                             static_cast<std::uint32_t>(b2 & 0x3Fu));
                step = 3;
            } else {
                codePoint = lead;
            }
        } else if ((lead & 0xF8u) == 0xF0u && i + 3 < utf8.size()) {
            const auto b1 = static_cast<unsigned char>(utf8[i + 1]);
            const auto b2 = static_cast<unsigned char>(utf8[i + 2]);
            const auto b3 = static_cast<unsigned char>(utf8[i + 3]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
                codePoint = ((static_cast<std::uint32_t>(lead & 0x07u) << 18u) |
                             (static_cast<std::uint32_t>(b1 & 0x3Fu) << 12u) |
                             (static_cast<std::uint32_t>(b2 & 0x3Fu) << 6u) |
                             static_cast<std::uint32_t>(b3 & 0x3Fu));
                step = 4;
            } else {
                codePoint = lead;
            }
        } else {
            codePoint = lead;
        }

        i += step;

        // Lowercase ASCII and Latin-1 Supplement uppercase letters.
        if (codePoint >= 0x41u && codePoint <= 0x5Au) {
            codePoint += 0x20u;
        } else if ((codePoint >= 0xC0u && codePoint <= 0xD6u) ||
                   (codePoint >= 0xD8u && codePoint <= 0xDEu)) {
            codePoint += 0x20u;
        }

        if (codePoint <= 0xFFFFu) {
            units.push_back(static_cast<std::uint16_t>(codePoint));
        } else {
            const std::uint32_t adjusted = codePoint - 0x10000u;
            const auto highSurrogate = static_cast<std::uint16_t>(0xD800u + (adjusted >> 10u));
            const auto lowSurrogate = static_cast<std::uint16_t>(0xDC00u + (adjusted & 0x3FFu));
            units.push_back(highSurrogate);
            if (units.size() < 2) {
                units.push_back(lowSurrogate);
            }
        }
    }

    return units;
}

} // namespace

Tutorial::Tutorial(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget Tutorial::getUniqueTarget() const {
    return unique::UniqueTarget::Tutorial;
}

std::string Tutorial::makeLink() const {
    return "Tutorial/" + name;
}

std::vector<nlohmann::json> Tutorial::getCivilopediaTextLines(const Ruleset& ruleset) const {
    (void)ruleset;
    std::vector<nlohmann::json> lines;
    if (!steps.has_value()) {
        return lines;
    }
    lines.reserve(steps->size());
    for (const std::string& step : *steps) {
        lines.push_back(nlohmann::json{{"text", step}});
    }
    return lines;
}

TutorialSubCategory Tutorial::getSubCategory() const {
    return byTutorialCategory(category);
}

TutorialSubCategory Tutorial::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byTutorialCategory(category);
}

int Tutorial::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

TutorialSubCategory Tutorial::byTutorialCategory(
    const std::optional<std::string>& categoryValue) {
    if (!categoryValue.has_value()) {
        return TutorialSubCategory{-1, "Tutorials"};
    }
    const std::string translatedCategory = translations::tr(*categoryValue);
    const std::vector<std::uint16_t> units = firstTwoLowercaseUtf16CodeUnits(translatedCategory);
    int sort = 0;
    if (units.size() == 1) {
        sort = static_cast<int>(units[0]);
    } else if (units.size() >= 2) {
        sort = static_cast<int>((static_cast<std::uint32_t>(units[0]) << 16u) +
                                static_cast<std::uint32_t>(units[1]));
    }
    return TutorialSubCategory{sort, *categoryValue};
}

std::string Tutorial::tutorialNameForTrigger(TutorialTrigger trigger) {
    std::string_view raw = tutorialTriggerValue(trigger);
    if (!raw.empty() && raw.front() == '_') {
        raw.remove_prefix(1);
    }
    std::string result(raw);
    for (char& ch : result) {
        if (ch == '_') {
            ch = ' ';
        }
    }
    return result;
}

bool Tutorial::matchesTrigger(TutorialTrigger trigger) const {
    return name == tutorialNameForTrigger(trigger);
}

Tutorial Tutorial::clone() const {
    return Tutorial(*this);
}

bool Tutorial::equals(const Tutorial& other) const {
    return equalsRulesetObject(other) &&
           category == other.category &&
           steps == other.steps;
}

nlohmann::json Tutorial::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Tutorial::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (category.has_value()) {
        j["category"] = *category;
    }
    if (steps.has_value()) {
        j["steps"] = *steps;
    }
}

void Tutorial::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    category.reset();
    steps.reset();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("category"); it != j.end() && it->is_string()) {
        category = it->get<std::string>();
    }
    if (const auto it = j.find("steps"); it != j.end() && it->is_array()) {
        std::vector<std::string> parsedSteps;
        parsedSteps.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                parsedSteps.push_back(elem.get<std::string>());
            }
        }
        steps = std::move(parsedSteps);
    }
}

Tutorial Tutorial::fromJson(const nlohmann::json& j) {
    Tutorial result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const Tutorial& tutorial) {
    j = tutorial.toJson();
}

void from_json(const nlohmann::json& j, Tutorial& tutorial) {
    tutorial.loadFromJson(j);
}

} // namespace unciv::models::ruleset
