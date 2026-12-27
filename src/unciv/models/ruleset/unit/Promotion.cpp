#include "unciv/models/ruleset/unit/Promotion.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::models::ruleset::unit {

namespace {

std::mutex& promotionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Promotion::RuntimeHooks& promotionHooksSlot() {
    static Promotion::RuntimeHooks hooks;
    return hooks;
}

Promotion::RuntimeHooks currentPromotionHooks() {
    std::lock_guard<std::mutex> lock(promotionHooksMutex());
    return promotionHooksSlot();
}

/**
 * Mirrors `private class UnlinkedName(override var name: String) : RulesetObject()`
 * for displaying invalid available-for entries so a modder can spot mistakes too.
 */
class UnlinkedName final : public RulesetObject {
public:
    explicit UnlinkedName(std::string nameValue) {
        this->name = std::move(nameValue);
    }

    unique::UniqueTarget getUniqueTarget() const override {
        return unique::UniqueTarget::MetaModifier;
    }

    std::string makeLink() const override {
        return "";
    }
};

struct LinkedEntry {
    std::string name;
    std::string link;
};

int parseJsonInt(const nlohmann::json& elem, int fallback = 0) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        if (const auto it = elem.find("value"); it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

void readStringArray(const nlohmann::json& obj,
                     const char* key,
                     std::vector<std::string>& out) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
}

std::optional<std::vector<int>> readOptionalIntArray(const nlohmann::json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_array()) {
        return std::nullopt;
    }
    std::vector<int> values;
    values.reserve(it->size());
    for (const auto& elem : *it) {
        values.push_back(parseJsonInt(elem, 0));
    }
    return values;
}

nlohmann::json makeFormattedLineJson(const std::string& text,
                                     const std::string& link = "",
                                     int indent = 0) {
    nlohmann::json line = nlohmann::json::object();
    if (!text.empty()) {
        line["text"] = text;
    }
    if (!link.empty()) {
        line["link"] = link;
    }
    if (indent != 0) {
        line["indent"] = indent;
    }
    return line;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& uniqueObj,
                                           const Promotion::RuntimeHooks& hooks) {
    std::string link;
    const auto& explicitLinks = uniqueObj.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, uniqueObj);
    }
    return makeFormattedLineJson(uniqueObj.getDisplayText(), link, 0);
}

void appendEntriesList(std::vector<nlohmann::json>& lines,
                       const std::vector<LinkedEntry>& entries,
                       int indent = 1) {
    for (const LinkedEntry& entry : entries) {
        lines.push_back(makeFormattedLineJson(entry.name, entry.link, indent));
    }
}

} // namespace

Promotion::Promotion(std::string nameValue) {
    this->name = std::move(nameValue);
}

Promotion::Promotion(const Promotion& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      RulesetObject(other),
      prerequisites(other.prerequisites),
      unitTypes(other.unitTypes),
      innerColor(other.innerColor),
      outerColor(other.outerColor),
      row(other.row),
      column(other.column) {}

Promotion& Promotion::operator=(const Promotion& other) {
    if (this != &other) {
        name = other.name;
        uniques = other.uniques;
        originRuleset = other.originRuleset;
        civilopediaText = other.civilopediaText;
        invalidateUniqueCaches();

        prerequisites = other.prerequisites;
        unitTypes = other.unitTypes;
        innerColor = other.innerColor;
        outerColor = other.outerColor;
        row = other.row;
        column = other.column;
        invalidateColorCaches();
    }
    return *this;
}

Promotion::Promotion(Promotion&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      RulesetObject(std::move(other)),
      prerequisites(std::move(other.prerequisites)),
      unitTypes(std::move(other.unitTypes)),
      innerColor(std::move(other.innerColor)),
      outerColor(std::move(other.outerColor)),
      row(other.row),
      column(other.column) {
    other.invalidateColorCaches();
}

Promotion& Promotion::operator=(Promotion&& other) noexcept {
    if (this != &other) {
        name = std::move(other.name);
        uniques = std::move(other.uniques);
        originRuleset = std::move(other.originRuleset);
        civilopediaText = std::move(other.civilopediaText);
        invalidateUniqueCaches();
        other.invalidateUniqueCaches();

        prerequisites = std::move(other.prerequisites);
        unitTypes = std::move(other.unitTypes);
        innerColor = std::move(other.innerColor);
        outerColor = std::move(other.outerColor);
        row = other.row;
        column = other.column;
        invalidateColorCaches();
        other.invalidateColorCaches();
    }
    return *this;
}

const std::optional<gdx::Color>& Promotion::innerColorObject() const {
    if (!hasInnerColorCache_ || cachedInnerColorSource_ != innerColor) {
        if (!innerColor.has_value()) {
            innerColorObjectCache_.reset();
        } else {
            innerColorObjectCache_ = colorFromRGB(*innerColor);
        }
        cachedInnerColorSource_ = innerColor;
        hasInnerColorCache_ = true;
    }
    return innerColorObjectCache_;
}

const std::optional<gdx::Color>& Promotion::outerColorObject() const {
    if (!hasOuterColorCache_ || cachedOuterColorSource_ != outerColor) {
        if (!outerColor.has_value()) {
            outerColorObjectCache_.reset();
        } else {
            outerColorObjectCache_ = colorFromRGB(*outerColor);
        }
        cachedOuterColorSource_ = outerColor;
        hasOuterColorCache_ = true;
    }
    return outerColorObjectCache_;
}

void Promotion::invalidateColorCaches() const noexcept {
    hasInnerColorCache_ = false;
    cachedInnerColorSource_.reset();
    innerColorObjectCache_.reset();
    hasOuterColorCache_ = false;
    cachedOuterColorSource_.reset();
    outerColorObjectCache_.reset();
}

gdx::Color Promotion::colorFromRGB(int r, int g, int b) {
    return gdx::Color::fromRGB(r, g, b, 255);
}

gdx::Color Promotion::colorFromRGB(const std::vector<int>& rgb) {
    const int r = rgb.size() > 0 ? rgb[0] : 255;
    const int g = rgb.size() > 1 ? rgb[1] : 255;
    const int b = rgb.size() > 2 ? rgb[2] : 255;
    return colorFromRGB(r, g, b);
}

Promotion Promotion::clone() const {
    return Promotion(*this);
}

unique::UniqueTarget Promotion::getUniqueTarget() const {
    return unique::UniqueTarget::Promotion;
}

std::string Promotion::getDescription(const std::vector<Promotion>& promotionsForUnitType) const {
    std::vector<const Promotion*> ptrs;
    ptrs.reserve(promotionsForUnitType.size());
    for (const Promotion& promo : promotionsForUnitType) {
        ptrs.push_back(&promo);
    }
    return getDescription(ptrs);
}

std::string Promotion::getDescription(
    const std::vector<const Promotion*>& promotionsForUnitType) const {
    std::vector<std::string> textList;

    // Mirrors uniquesToDescription(textList)
    for (const unique::Unique& uniqueObj : uniqueObjects()) {
        if (uniqueObj.isHiddenToUsers()) {
            continue;
        }
        textList.push_back(translations::tr(uniqueObj.getDisplayText()));
    }

    if (!prerequisites.empty()) {
        std::vector<std::string> prerequisitesString;
        for (const std::string& prereq : prerequisites) {
            const bool isAvailableForUnitType = std::any_of(
                promotionsForUnitType.begin(),
                promotionsForUnitType.end(),
                [&prereq](const Promotion* promotion) {
                    return promotion != nullptr && promotion->name == prereq;
                });
            if (isAvailableForUnitType) {
                prerequisitesString.push_back(translations::tr(prereq));
            }
        }
        textList.push_back(translations::tr("{Requires}: ") +
                           gdx::str::join(prerequisitesString, translations::tr(" OR ")));
    }

    return gdx::str::join(textList, "\n");
}

std::string Promotion::makeLink() const {
    return "Promotion/" + name;
}

std::vector<nlohmann::json> Promotion::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto hooks = currentPromotionHooks();

    // addUniques(FormattedLineListBuilder.SeparatorType.None)
    for (const unique::Unique& uniqueObj : uniqueObjects()) {
        if (uniqueObj.isHiddenToUsers()) {
            continue;
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, uniqueObj, hooks));
    }

    // Prerequisites
    std::vector<LinkedEntry> filteredPrerequisites;
    if (hooks.getRulesetPromotion) {
        for (const std::string& prereqName : prerequisites) {
            if (const Promotion* promo = hooks.getRulesetPromotion(ruleset, prereqName);
                promo != nullptr) {
                filteredPrerequisites.push_back({promo->name, promo->makeLink()});
            }
        }
    }
    if (!filteredPrerequisites.empty()) {
        lines.push_back(nlohmann::json::object());
        if (filteredPrerequisites.size() == 1) {
            const LinkedEntry& single = filteredPrerequisites.front();
            lines.push_back(makeFormattedLineJson("Requires [" + single.name + "]", single.link));
        } else {
            lines.push_back(makeFormattedLineJson("Requires at least one of the following:"));
            appendEntriesList(lines, filteredPrerequisites, 1);
        }
    }

    // Enables ("Leads to")
    std::vector<LinkedEntry> enables;
    if (hooks.getRulesetPromotions) {
        for (const Promotion* promo : hooks.getRulesetPromotions(ruleset)) {
            if (promo != nullptr && gdx::contains(promo->prerequisites, name)) {
                enables.push_back({promo->name, promo->makeLink()});
            }
        }
    }
    if (!enables.empty()) {
        lines.push_back(nlohmann::json::object());
        if (enables.size() == 1) {
            const LinkedEntry& single = enables.front();
            lines.push_back(makeFormattedLineJson("Leads to [" + single.name + "]", single.link));
        } else {
            lines.push_back(makeFormattedLineJson("Leads to:"));
            appendEntriesList(lines, enables, 1);
        }
    }

    // Available for (BaseUnit matches first, then UnitType matches, then UnlinkedName; distinctBy name)
    if (!unitTypes.empty()) {
        lines.push_back(nlohmann::json::object());
        std::vector<LinkedEntry> availableFor;
        std::unordered_set<std::string> seenNames;

        auto pushUnique = [&](std::string entryName, std::string entryLink) {
            if (seenNames.insert(entryName).second) {
                availableFor.push_back({std::move(entryName), std::move(entryLink)});
            }
        };

        if (hooks.getRulesetUnit) {
            for (const std::string& ut : unitTypes) {
                if (const BaseUnit* unit = hooks.getRulesetUnit(ruleset, ut); unit != nullptr) {
                    pushUnique(unit->name, unit->makeLink());
                }
            }
        }
        if (hooks.getRulesetUnitType) {
            for (const std::string& ut : unitTypes) {
                if (const UnitType* unitTypeObj = hooks.getRulesetUnitType(ruleset, ut);
                    unitTypeObj != nullptr) {
                    pushUnique(unitTypeObj->name, unitTypeObj->makeLink());
                }
            }
        }
        for (const std::string& ut : unitTypes) {
            UnlinkedName unlinked(ut);
            pushUnique(unlinked.name, unlinked.makeLink());
        }

        if (availableFor.size() == 1) {
            const LinkedEntry& single = availableFor.front();
            lines.push_back(
                makeFormattedLineJson("Available for [" + single.name + "]", single.link));
        } else if (!availableFor.empty()) {
            lines.push_back(makeFormattedLineJson("Available for:"));
            appendEntriesList(lines, availableFor, 1);
        }
    }

    // Free for units
    std::vector<LinkedEntry> freeForUnits;
    if (hooks.getRulesetUnits) {
        for (const BaseUnit* unit : hooks.getRulesetUnits(ruleset)) {
            if (unit != nullptr && unit->promotions.contains(name)) {
                freeForUnits.push_back({unit->name, unit->makeLink()});
            }
        }
    }
    if (!freeForUnits.empty()) {
        lines.push_back(nlohmann::json::object());
        if (freeForUnits.size() == 1) {
            const LinkedEntry& single = freeForUnits.front();
            lines.push_back(makeFormattedLineJson("Free for [" + single.name + "]", single.link));
        } else {
            lines.push_back(makeFormattedLineJson("Free for:"));
            appendEntriesList(lines, freeForUnits, 1);
        }
    }

    // Grantors (buildings with UnitStartingPromotions + terrains with TerrainGrantsPromotion)
    std::vector<LinkedEntry> grantors;
    if (hooks.getRulesetBuildings) {
        for (const IRulesetObject* building : hooks.getRulesetBuildings(ruleset)) {
            if (building == nullptr) {
                continue;
            }
            const auto startingPromos =
                building->getMatchingUniques(unique::UniqueType::UnitStartingPromotions);
            const bool grantsThis = std::any_of(
                startingPromos.begin(),
                startingPromos.end(),
                [this](const unique::Unique* u) {
                    return u != nullptr && u->params.size() > 2 && u->params[2] == name;
                });
            if (grantsThis) {
                grantors.push_back({building->name, building->makeLink()});
            }
        }
    }
    if (hooks.getRulesetTerrains) {
        for (const IRulesetObject* terrain : hooks.getRulesetTerrains(ruleset)) {
            if (terrain == nullptr) {
                continue;
            }
            const auto terrainPromos =
                terrain->getMatchingUniques(unique::UniqueType::TerrainGrantsPromotion);
            const bool grantsThis = std::any_of(
                terrainPromos.begin(),
                terrainPromos.end(),
                [this](const unique::Unique* u) {
                    return u != nullptr && !u->params.empty() && u->params[0] == name;
                });
            if (grantsThis) {
                grantors.push_back({terrain->name, terrain->makeLink()});
            }
        }
    }
    if (!grantors.empty()) {
        lines.push_back(nlohmann::json::object());
        if (grantors.size() == 1) {
            const LinkedEntry& single = grantors.front();
            lines.push_back(makeFormattedLineJson("Granted by [" + single.name + "]", single.link));
        } else {
            lines.push_back(makeFormattedLineJson("Granted by:"));
            appendEntriesList(lines, grantors, 1);
        }
    }

    return lines;
}

PromotionSubCategory Promotion::getSubCategory(const Ruleset& ruleset) const {
    if (unitTypes.empty()) {
        return PromotionSubCategory{2000, "Other"};
    }
    const std::string& unitTypeName = unitTypes.front();
    int index = -1;
    const auto hooks = currentPromotionHooks();
    if (hooks.getRulesetUnitTypeKeys) {
        const std::vector<std::string> keys = hooks.getRulesetUnitTypeKeys(ruleset);
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (keys[i] == unitTypeName) {
                index = static_cast<int>(i);
                break;
            }
        }
    }
    return PromotionSubCategory{index, unitTypeName};
}

int Promotion::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

Promotion::PromotionBaseNameAndLevel Promotion::getBaseNameAndLevel(
    std::string_view promotionName) {
    std::string nameWithoutBrackets = gdx::str::replaceAll(promotionName, "[", "");
    nameWithoutBrackets = gdx::str::replaceAll(nameWithoutBrackets, "]", "");

    int level = 0;
    if (gdx::str::endsWith(nameWithoutBrackets, " I")) {
        level = 1;
    } else if (gdx::str::endsWith(nameWithoutBrackets, " II")) {
        level = 2;
    } else if (gdx::str::endsWith(nameWithoutBrackets, " III")) {
        level = 3;
    }

    const std::size_t dropCount = level == 0 ? 0u : static_cast<std::size_t>(level + 1);
    std::string basePromotionName =
        dropCount >= nameWithoutBrackets.size()
            ? std::string{}
            : nameWithoutBrackets.substr(0, nameWithoutBrackets.size() - dropCount);

    return PromotionBaseNameAndLevel{
        std::move(nameWithoutBrackets),
        level,
        std::move(basePromotionName)
    };
}

bool Promotion::equals(const Promotion& other) const {
    return equalsRulesetObject(other) &&
           prerequisites == other.prerequisites &&
           unitTypes == other.unitTypes &&
           innerColor == other.innerColor &&
           outerColor == other.outerColor &&
           row == other.row &&
           column == other.column;
}

nlohmann::json Promotion::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Promotion::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!prerequisites.empty()) {
        j["prerequisites"] = prerequisites;
    }
    if (!unitTypes.empty()) {
        j["unitTypes"] = unitTypes;
    }
    if (innerColor.has_value()) {
        j["innerColor"] = *innerColor;
    }
    if (outerColor.has_value()) {
        j["outerColor"] = *outerColor;
    }
    if (row != -1) {
        j["row"] = row;
    }
    if (column != 0) {
        j["column"] = column;
    }
}

void Promotion::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    prerequisites.clear();
    unitTypes.clear();
    innerColor.reset();
    outerColor.reset();
    row = -1;
    column = 0;
    invalidateColorCaches();

    if (!j.is_object()) {
        return;
    }

    readStringArray(j, "prerequisites", prerequisites);
    readStringArray(j, "unitTypes", unitTypes);
    innerColor = readOptionalIntArray(j, "innerColor");
    outerColor = readOptionalIntArray(j, "outerColor");

    if (const auto it = j.find("row"); it != j.end() && !it->is_null()) {
        row = parseJsonInt(*it, -1);
    }
    if (const auto it = j.find("column"); it != j.end() && !it->is_null()) {
        column = parseJsonInt(*it, 0);
    }
}

Promotion Promotion::fromJson(const nlohmann::json& j) {
    Promotion result;
    result.loadFromJson(j);
    return result;
}

void Promotion::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(promotionHooksMutex());
    promotionHooksSlot() = std::move(hooks);
}

Promotion::RuntimeHooks Promotion::getRuntimeHooks() {
    return currentPromotionHooks();
}

void Promotion::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(promotionHooksMutex());
    promotionHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Promotion& promotion) {
    j = promotion.toJson();
}

void from_json(const nlohmann::json& j, Promotion& promotion) {
    promotion.loadFromJson(j);
}

} // namespace unciv::models::ruleset::unit
