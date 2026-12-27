#include "unciv/models/ruleset/tech/Era.hpp"

#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::models::ruleset::tech {

namespace {

// UTF-8 encodings mirroring com.unciv.ui.components.fonts.Fonts:
//   Fonts.strength = U+2020 (dagger), Fonts.gold = U+00A4 (currency sign).
constexpr const char* kStrengthFontIconUtf8 = "\xE2\x80\xA0";
constexpr const char* kGoldFontIconUtf8 = "\xC2\xA4";

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& eraHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Era::RuntimeHooks& eraHooksSlot() {
    static Era::RuntimeHooks hooks;
    return hooks;
}

Era::RuntimeHooks currentEraHooks() {
    std::lock_guard<std::mutex> lock(eraHooksMutex());
    return eraHooksSlot();
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

int parseJsonInt(const nlohmann::json& elem, int fallback) {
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
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

void readIntField(const nlohmann::json& j, const char* key, int& out) {
    const auto it = j.find(key);
    if (it != j.end() && !it->is_null()) {
        out = parseJsonInt(*it, out);
    }
}

void readStringField(const nlohmann::json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void readStringArray(const nlohmann::json& j, const char* key, std::vector<std::string>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
}

void readBonusMap(const nlohmann::json& j,
                  const char* key,
                  gdx::OrderedMap<std::string, std::vector<std::string>>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_object()) {
        return;
    }
    for (auto entryIt = it->begin(); entryIt != it->end(); ++entryIt) {
        if (!entryIt.value().is_array()) {
            continue;
        }
        std::vector<std::string> bonuses;
        bonuses.reserve(entryIt.value().size());
        for (const auto& elem : entryIt.value()) {
            if (elem.is_string()) {
                bonuses.push_back(elem.get<std::string>());
            }
        }
        out.put(entryIt.key(), std::move(bonuses));
    }
}

nlohmann::json bonusMapToJson(const gdx::OrderedMap<std::string, std::vector<std::string>>& map) {
    nlohmann::json obj = nlohmann::json::object();
    for (const auto& [k, v] : map) {
        obj[k] = v;
    }
    return obj;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const Era::RuntimeHooks& hooks) {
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

} // namespace

Era::Era(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget Era::getUniqueTarget() const {
    return unique::UniqueTarget::Era;
}

std::string Era::makeLink() const {
    return "Era/" + name;
}

std::optional<nlohmann::json> Era::getCivilopediaTextHeader() const {
    return nlohmann::json{
        {"text", name},
        {"header", 2},
        {"color", getHexColor()}
    };
}

std::vector<nlohmann::json> Era::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentEraHooks();
    std::vector<nlohmann::json> lines;
    lines.reserve(16);

    lines.push_back(nlohmann::json{
        {"text", "Embarked strength: [" + std::to_string(embarkDefense) + "]" + kStrengthFontIconUtf8}
    });
    lines.push_back(nlohmann::json{
        {"text", "Base unit buy cost: [" + std::to_string(baseUnitBuyCost) + "]" + kGoldFontIconUtf8}
    });
    lines.push_back(nlohmann::json{
        {"text", "Research agreement cost: [" + std::to_string(researchAgreementCost) + "]" +
                     kGoldFontIconUtf8}
    });
    lines.push_back(nlohmann::json::object());

    if (hooks.getRulesetTechnologies) {
        for (const Technology* tech : hooks.getRulesetTechnologies(ruleset)) {
            if (tech != nullptr && tech->column != nullptr && tech->era() == name) {
                lines.push_back(nlohmann::json{
                    {"text", tech->name},
                    {"link", tech->makeLink()},
                    {"indent", 1}
                });
            }
        }
    }

    // Mirrors FormattedLineListBuilder.addUniques() default leadingSeparator = SeparatorType.Space.
    bool addedUniquesSeparator = false;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!addedUniquesSeparator) {
            addedUniquesSeparator = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    // Mirrors FormattedLineListBuilder.addSeeAlso(getEraGatedObjects(ruleset)).
    const std::vector<const IRulesetObject*> eraGated = getEraGatedObjects(ruleset);
    if (!eraGated.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{{"text", "{See also}:"}});
        for (const IRulesetObject* obj : eraGated) {
            if (obj == nullptr) {
                continue;
            }
            lines.push_back(nlohmann::json{
                {"text", obj->name},
                {"link", obj->makeLink()},
                {"indent", 1}
            });
        }
    }

    return lines;
}

int Era::getSortGroup(const Ruleset& ruleset) const {
    (void)ruleset;
    return eraNumber;
}

std::vector<const IRulesetObject*> Era::getEraGatedObjects(const Ruleset& ruleset) const {
    const auto hooks = currentEraHooks();
    std::vector<const IRulesetObject*> result;

    if (hooks.getRulesetPolicyBranchesInEra) {
        const auto policyBranches = hooks.getRulesetPolicyBranchesInEra(ruleset, name);
        for (const IRulesetObject* branch : policyBranches) {
            if (branch != nullptr) {
                result.push_back(branch);
            }
        }
    }

    if (hooks.getAllRulesetObjects) {
        const auto& conditionals = eraConditionals();
        std::unordered_set<const IRulesetObject*> seen;
        for (const IRulesetObject* obj : hooks.getAllRulesetObjects(ruleset)) {
            if (obj == nullptr || seen.contains(obj)) {
                continue;
            }
            const auto onlyAvailableUniques = obj->getMatchingUniques(
                unique::UniqueType::OnlyAvailable,
                unique::GameContext::ignoreConditionalsContext());
            bool hasEraConditional = false;
            for (const unique::Unique* unique : onlyAvailableUniques) {
                if (unique == nullptr) {
                    continue;
                }
                for (const unique::Unique& mod : unique->modifiers) {
                    if (mod.type.has_value() && conditionals.contains(*mod.type)) {
                        hasEraConditional = true;
                        break;
                    }
                }
                if (hasEraConditional) {
                    break;
                }
            }
            if (hasEraConditional) {
                seen.insert(obj);
                result.push_back(obj);
            }
        }
    }

    return result;
}

std::vector<std::string> Era::getStartingUnits(const Ruleset& ruleset) const {
    const auto hooks = currentEraHooks();
    std::vector<std::string> startingUnits;

    std::string startingSettlerName;
    if (hooks.hasRulesetUnit && hooks.hasRulesetUnit(ruleset, startingSettlerUnit)) {
        startingSettlerName = startingSettlerUnit;
    } else if (hooks.findFirstCityFounderUnitName) {
        if (auto fallback = hooks.findFirstCityFounderUnitName(ruleset); fallback.has_value()) {
            startingSettlerName = std::move(*fallback);
        } else {
            throw std::runtime_error("No Settler unit found for era " + name);
        }
    } else {
        throw std::runtime_error("No Settler unit found for era " + name);
    }

    std::string startingWorkerName;
    if (startingWorkerCount == 0 ||
        (hooks.hasRulesetUnit && hooks.hasRulesetUnit(ruleset, startingWorkerUnit))) {
        startingWorkerName = startingWorkerUnit;
    } else if (hooks.findFirstImprovementBuilderUnitName) {
        if (auto fallback = hooks.findFirstImprovementBuilderUnitName(ruleset);
            fallback.has_value()) {
            startingWorkerName = std::move(*fallback);
        } else {
            throw std::runtime_error("No Worker unit found for era " + name);
        }
    } else {
        throw std::runtime_error("No Worker unit found for era " + name);
    }

    const int settlerCount = startingSettlerCount > 0 ? startingSettlerCount : 0;
    const int workerCount = startingWorkerCount > 0 ? startingWorkerCount : 0;
    const int militaryCount = startingMilitaryUnitCount > 0 ? startingMilitaryUnitCount : 0;
    startingUnits.reserve(static_cast<std::size_t>(settlerCount + workerCount + militaryCount));

    for (int i = 0; i < settlerCount; ++i) {
        startingUnits.push_back(startingSettlerName);
    }
    for (int i = 0; i < workerCount; ++i) {
        startingUnits.push_back(startingWorkerName);
    }
    for (int i = 0; i < militaryCount; ++i) {
        startingUnits.push_back(startingMilitaryUnit);
    }

    return startingUnits;
}

gdx::Color Era::getColor() const {
    if (!iconRGB.has_value() || iconRGB->size() < 3) {
        return gdx::Color::WHITE.cpy();
    }
    return gdx::Color::fromRGB((*iconRGB)[0], (*iconRGB)[1], (*iconRGB)[2], 255);
}

std::string Era::getHexColor() const {
    return "#" + getColor().toHexString(false);
}

bool Era::matchesFilter(std::string_view filter,
                        const unique::GameContext* state,
                        bool multiFilter) const {
    if (multiFilter) {
        return evalMultiFilter(filter, [&](std::string_view single) {
            return matchesSingleFilter(single, state);
        });
    }
    return matchesSingleFilter(filter, state);
}

bool Era::matchesFilter(std::string_view filter,
                        const unique::GameContext& state,
                        bool multiFilter) const {
    return matchesFilter(filter, &state, multiFilter);
}

bool Era::matchesSingleFilter(std::string_view filter,
                              const unique::GameContext* state) const {
    if (filter == "any era" || filter == name) {
        return true;
    }

    const auto hooks = currentEraHooks();
    const logic::GameInfo* gameInfo = (state != nullptr) ? state->gameInfo : nullptr;
    if (gameInfo == nullptr) {
        if (hooks.getCurrentGameInfo) {
            gameInfo = hooks.getCurrentGameInfo();
        } else {
            const auto uniqueHooks = unique::IHasUniques::getRuntimeHooks();
            if (uniqueHooks.getCurrentGameInfoOrNull) {
                gameInfo = uniqueHooks.getCurrentGameInfoOrNull();
            }
        }
    }

    if (gameInfo == nullptr) {
        return false;
    }

    if (filter == "Starting Era") {
        if (hooks.getGameInfoStartingEra) {
            return name == hooks.getGameInfoStartingEra(*gameInfo);
        }
        const auto condHooks = unique::Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoParameters) {
            const metadata::GameParameters* params = condHooks.getGameInfoParameters(*gameInfo);
            if (params != nullptr) {
                return name == params->startingEra;
            }
        }
        return false;
    }

    auto resolveTargetEra = [&](const std::string& targetEraName) -> const Era* {
        const Ruleset* ruleset = nullptr;
        if (hooks.getGameInfoRuleset) {
            ruleset = hooks.getGameInfoRuleset(*gameInfo);
        } else {
            const auto condHooks = unique::Conditionals::getRuntimeHooks();
            if (condHooks.getGameInfoRuleset) {
                ruleset = condHooks.getGameInfoRuleset(*gameInfo);
            }
        }
        if (ruleset == nullptr) {
            return nullptr;
        }
        if (hooks.getRulesetEra) {
            return hooks.getRulesetEra(*ruleset, targetEraName);
        }
        const auto uniqueHooks = unique::IHasUniques::getRuntimeHooks();
        if (uniqueHooks.getRulesetEra) {
            return uniqueHooks.getRulesetEra(*ruleset, targetEraName);
        }
        return nullptr;
    };

    if (gdx::str::startsWith(filter, "pre-[")) {
        const std::string targetEraName =
            gdx::str::removeSuffix(gdx::str::removePrefix(filter, "pre-["), "]");
        const Era* targetEra = resolveTargetEra(targetEraName);
        return targetEra != nullptr && eraNumber < targetEra->eraNumber;
    }

    if (gdx::str::startsWith(filter, "post-[")) {
        const std::string targetEraName =
            gdx::str::removeSuffix(gdx::str::removePrefix(filter, "post-["), "]");
        const Era* targetEra = resolveTargetEra(targetEraName);
        return targetEra != nullptr && eraNumber > targetEra->eraNumber;
    }

    return false;
}

bool Era::matchesSingleFilter(std::string_view filter, const unique::GameContext& state) const {
    return matchesSingleFilter(filter, &state);
}

const gdx::OrderedSet<unique::UniqueType>& Era::eraConditionals() {
    static const gdx::OrderedSet<unique::UniqueType> kConditionals = {
        unique::UniqueType::ConditionalBeforeEra,
        unique::UniqueType::ConditionalDuringEra,
        unique::UniqueType::ConditionalStartingFromEra,
        unique::UniqueType::ConditionalIfStartingInEra
    };
    return kConditionals;
}

Era Era::clone() const {
    return Era(*this);
}

bool Era::equals(const Era& other) const {
    return equalsRulesetObject(other) &&
           eraNumber == other.eraNumber &&
           researchAgreementCost == other.researchAgreementCost &&
           startingSettlerCount == other.startingSettlerCount &&
           startingSettlerUnit == other.startingSettlerUnit &&
           startingWorkerCount == other.startingWorkerCount &&
           startingWorkerUnit == other.startingWorkerUnit &&
           startingMilitaryUnitCount == other.startingMilitaryUnitCount &&
           startingMilitaryUnit == other.startingMilitaryUnit &&
           startingGold == other.startingGold &&
           startingCulture == other.startingCulture &&
           settlerPopulation == other.settlerPopulation &&
           settlerBuildings == other.settlerBuildings &&
           startingObsoleteWonders == other.startingObsoleteWonders &&
           baseUnitBuyCost == other.baseUnitBuyCost &&
           embarkDefense == other.embarkDefense &&
           startPercent == other.startPercent &&
           citySound == other.citySound &&
           friendBonus == other.friendBonus &&
           allyBonus == other.allyBonus &&
           iconRGB == other.iconRGB;
}

nlohmann::json Era::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Era::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (eraNumber != -1) {
        j["eraNumber"] = eraNumber;
    }
    if (researchAgreementCost != 300) {
        j["researchAgreementCost"] = researchAgreementCost;
    }
    if (startingSettlerCount != 1) {
        j["startingSettlerCount"] = startingSettlerCount;
    }
    if (startingSettlerUnit != "Settler") {
        j["startingSettlerUnit"] = startingSettlerUnit;
    }
    if (startingWorkerCount != 0) {
        j["startingWorkerCount"] = startingWorkerCount;
    }
    if (startingWorkerUnit != "Worker") {
        j["startingWorkerUnit"] = startingWorkerUnit;
    }
    if (startingMilitaryUnitCount != 1) {
        j["startingMilitaryUnitCount"] = startingMilitaryUnitCount;
    }
    if (startingMilitaryUnit != "Warrior") {
        j["startingMilitaryUnit"] = startingMilitaryUnit;
    }
    if (startingGold != 0) {
        j["startingGold"] = startingGold;
    }
    if (startingCulture != 0) {
        j["startingCulture"] = startingCulture;
    }
    if (settlerPopulation != 1) {
        j["settlerPopulation"] = settlerPopulation;
    }
    if (!settlerBuildings.empty()) {
        j["settlerBuildings"] = settlerBuildings;
    }
    if (!startingObsoleteWonders.empty()) {
        j["startingObsoleteWonders"] = startingObsoleteWonders;
    }
    if (baseUnitBuyCost != 200) {
        j["baseUnitBuyCost"] = baseUnitBuyCost;
    }
    if (embarkDefense != 3) {
        j["embarkDefense"] = embarkDefense;
    }
    if (startPercent != 0) {
        j["startPercent"] = startPercent;
    }
    if (citySound != "cityClassical") {
        j["citySound"] = citySound;
    }
    if (!friendBonus.empty()) {
        j["friendBonus"] = bonusMapToJson(friendBonus);
    }
    if (!allyBonus.empty()) {
        j["allyBonus"] = bonusMapToJson(allyBonus);
    }
    if (iconRGB.has_value()) {
        j["iconRGB"] = *iconRGB;
    }
}

void Era::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    eraNumber = -1;
    researchAgreementCost = 300;
    startingSettlerCount = 1;
    startingSettlerUnit = "Settler";
    startingWorkerCount = 0;
    startingWorkerUnit = "Worker";
    startingMilitaryUnitCount = 1;
    startingMilitaryUnit = "Warrior";
    startingGold = 0;
    startingCulture = 0;
    settlerPopulation = 1;
    settlerBuildings.clear();
    startingObsoleteWonders.clear();
    baseUnitBuyCost = 200;
    embarkDefense = 3;
    startPercent = 0;
    citySound = "cityClassical";
    friendBonus.clear();
    allyBonus.clear();
    iconRGB.reset();

    if (!j.is_object()) {
        return;
    }

    readIntField(j, "eraNumber", eraNumber);
    readIntField(j, "researchAgreementCost", researchAgreementCost);
    readIntField(j, "startingSettlerCount", startingSettlerCount);
    readStringField(j, "startingSettlerUnit", startingSettlerUnit);
    readIntField(j, "startingWorkerCount", startingWorkerCount);
    readStringField(j, "startingWorkerUnit", startingWorkerUnit);
    readIntField(j, "startingMilitaryUnitCount", startingMilitaryUnitCount);
    readStringField(j, "startingMilitaryUnit", startingMilitaryUnit);
    readIntField(j, "startingGold", startingGold);
    readIntField(j, "startingCulture", startingCulture);
    readIntField(j, "settlerPopulation", settlerPopulation);
    readStringArray(j, "settlerBuildings", settlerBuildings);
    readStringArray(j, "startingObsoleteWonders", startingObsoleteWonders);
    readIntField(j, "baseUnitBuyCost", baseUnitBuyCost);
    readIntField(j, "embarkDefense", embarkDefense);
    readIntField(j, "startPercent", startPercent);
    readStringField(j, "citySound", citySound);
    readBonusMap(j, "friendBonus", friendBonus);
    readBonusMap(j, "allyBonus", allyBonus);

    if (const auto it = j.find("iconRGB"); it != j.end() && it->is_array()) {
        std::vector<int> rgb;
        rgb.reserve(it->size());
        for (const auto& elem : *it) {
            rgb.push_back(parseJsonInt(elem, 0));
        }
        iconRGB = std::move(rgb);
    }
}

Era Era::fromJson(const nlohmann::json& j) {
    Era result;
    result.loadFromJson(j);
    return result;
}

void Era::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(eraHooksMutex());
    eraHooksSlot() = std::move(hooks);
}

Era::RuntimeHooks Era::getRuntimeHooks() {
    return currentEraHooks();
}

void Era::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(eraHooksMutex());
    eraHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Era& era) {
    j = era.toJson();
}

void from_json(const nlohmann::json& j, Era& era) {
    era.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tech
