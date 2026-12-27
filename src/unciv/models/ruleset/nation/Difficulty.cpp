#include "unciv/models/ruleset/nation/Difficulty.hpp"

#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <cstdint>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::nation {

namespace {

// UTF-8 encodings mirroring com.unciv.ui.components.fonts.Fonts:
//   strength = U+2020 (dagger), turn = U+23F3 (hourglass).
constexpr const char* kStrengthFontIconUtf8 = "\xE2\x80\xA0";
constexpr const char* kTurnFontIconUtf8 = "\xE2\x8F\xB3";

std::mutex& difficultyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Difficulty::RuntimeHooks& difficultyHooksSlot() {
    static Difficulty::RuntimeHooks hooks;
    return hooks;
}

Difficulty::RuntimeHooks currentDifficultyHooks() {
    std::lock_guard<std::mutex> lock(difficultyHooksMutex());
    return difficultyHooksSlot();
}

int toPercentInt(float value) {
    return static_cast<int>(value * 100.0f);
}

void readIntField(const nlohmann::json& j, const char* key, int& out) {
    const auto it = j.find(key);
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

void readStringArrayField(const nlohmann::json& j,
                          const char* key,
                          std::vector<std::string>& out) {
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

nlohmann::json makeTextLine(std::string text, int indent = 0, int header = 0) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = std::move(text);
    if (header != 0) {
        line["header"] = header;
    }
    if (indent != 0) {
        line["indent"] = indent;
    }
    return line;
}

nlohmann::json makeUniqueLine(const Ruleset& ruleset,
                              const unique::Unique& unique,
                              int indent,
                              const Difficulty::RuntimeHooks& hooks) {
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
    if (indent != 0) {
        line["indent"] = indent;
    }
    return line;
}

void appendGroupedStartingUnits(std::vector<nlohmann::json>& lines,
                                const Ruleset& ruleset,
                                const std::string& heading,
                                const std::vector<std::string>& unitList,
                                const Difficulty::RuntimeHooks& hooks) {
    if (unitList.empty()) {
        return;
    }
    lines.push_back(nlohmann::json::object());
    lines.push_back(makeTextLine(heading, 1));

    // Preserve first-appearance order matching Kotlin's `groupBy { it }` (LinkedHashMap).
    gdx::OrderedMap<std::string, int> counts;
    for (const std::string& unitName : unitList) {
        counts[unitName] += 1;
    }
    for (const auto& [unitName, count] : counts) {
        // Using a virtual Unique mirrors upstream Difficulty.kt to avoid white icons
        // for placeholders such as eraSpecificUnit.
        const std::string uniqueText =
            (count == 1) ? ("[" + unitName + "]")
                         : (std::to_string(count) + " [" + unitName + "]");
        unique::Unique virtualUnique(uniqueText);
        lines.push_back(makeUniqueLine(ruleset, virtualUnique, 2, hooks));
    }
}

} // namespace

Difficulty::Difficulty(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

unique::UniqueTarget Difficulty::getUniqueTarget() const {
    return unique::UniqueTarget::Difficulty;
}

std::string Difficulty::makeLink() const {
    return "Difficulty/" + name;
}

int Difficulty::getSortGroup(const Ruleset& ruleset) const {
    const auto hooks = currentDifficultyHooks();
    std::optional<gdx::OrderedSet<std::string>> difficultyKeys;
    if (hooks.getRulesetDifficultyKeys) {
        difficultyKeys = hooks.getRulesetDifficultyKeys(ruleset);
    } else {
        const auto paramHooks = unique::UniqueParameterTypeUtil::getRuntimeHooks();
        if (paramHooks.getDifficultyKeys) {
            difficultyKeys = paramHooks.getDifficultyKeys(ruleset);
        }
    }

    if (!difficultyKeys.has_value()) {
        return -1;
    }

    int index = 0;
    for (const std::string& key : *difficultyKeys) {
        if (key == name) {
            return index;
        }
        ++index;
    }
    return -1;
}

std::vector<nlohmann::json> Difficulty::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    lines.reserve(32);

    const auto hooks = currentDifficultyHooks();
    const std::string& happinessIcon = stats::StatUtil::character(stats::Stat::Happiness);
    const std::string& scienceIcon = stats::StatUtil::character(stats::Stat::Science);
    const std::string& productionIcon = stats::StatUtil::character(stats::Stat::Production);
    const std::string& cultureIcon = stats::StatUtil::character(stats::Stat::Culture);
    const std::string& foodIcon = stats::StatUtil::character(stats::Stat::Food);
    const std::string& goldIcon = stats::StatUtil::character(stats::Stat::Gold);

    // Default indent = 1 for player and AI sections (mirrors buildCivilopediaText(defaults = FormattedLine(indent = 1))).
    lines.push_back(makeTextLine("Player settings", 0, 3));
    lines.push_back(makeTextLine(
        "{Base happiness}: " + std::to_string(baseHappiness) + " " + happinessIcon, 1));
    lines.push_back(makeTextLine(
        "{Extra happiness per luxury}: " + std::to_string(static_cast<int>(extraHappinessPerLuxury)) +
            " " + happinessIcon,
        1));
    lines.push_back(makeTextLine(
        "{Research cost modifier}: " + std::to_string(toPercentInt(researchCostModifier)) + "% " +
            scienceIcon,
        1));
    lines.push_back(makeTextLine(
        "{Unit cost modifier}: " + std::to_string(toPercentInt(unitCostModifier)) + "% " +
            productionIcon,
        1));
    lines.push_back(makeTextLine(
        "{Building cost modifier}: " + std::to_string(toPercentInt(buildingCostModifier)) + "% " +
            productionIcon,
        1));
    lines.push_back(makeTextLine(
        "{Policy cost modifier}: " + std::to_string(toPercentInt(policyCostModifier)) + "% " +
            cultureIcon,
        1));
    lines.push_back(makeTextLine(
        "{Unhappiness modifier}: " + std::to_string(toPercentInt(unhappinessModifier)) + "%", 1));
    lines.push_back(makeTextLine(
        "{Bonus vs. Barbarians}: " + std::to_string(toPercentInt(barbarianBonus)) + "% " +
            kStrengthFontIconUtf8,
        1));
    lines.push_back(makeTextLine(
        "{Barbarian spawning delay}: " + std::to_string(barbarianSpawnDelay), 1));

    appendGroupedStartingUnits(lines, ruleset, "{Bonus starting units}:",
                               playerBonusStartingUnits, hooks);

    lines.push_back(nlohmann::json::object());
    lines.push_back(makeTextLine("AI settings", 0, 3));
    lines.push_back(makeTextLine(
        "{AI difficulty level}: {" + aiDifficultyLevel.value_or("null") + "}", 1));
    lines.push_back(makeTextLine(
        "{AI city growth modifier}: " + std::to_string(toPercentInt(aiCityGrowthModifier)) + "% " +
            foodIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI unit cost modifier}: " + std::to_string(toPercentInt(aiUnitCostModifier)) + "% " +
            productionIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI building cost modifier}: " + std::to_string(toPercentInt(aiBuildingCostModifier)) +
            "% " + productionIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI wonder cost modifier}: " + std::to_string(toPercentInt(aiWonderCostModifier)) + "% " +
            productionIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI building maintenance modifier}: " +
            std::to_string(toPercentInt(aiBuildingMaintenanceModifier)) + "% " + goldIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI unit maintenance modifier}: " +
            std::to_string(toPercentInt(aiUnitMaintenanceModifier)) + "% " + goldIcon,
        1));
    lines.push_back(makeTextLine(
        "{AI unhappiness modifier}: " + std::to_string(toPercentInt(aiUnhappinessModifier)) + "%",
        1));

    if (!aiFreeTechs.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(makeTextLine("{AI free techs}:", 1));
        for (const std::string& techName : aiFreeTechs) {
            lines.push_back(nlohmann::json{
                {"text", techName},
                {"link", "Technology/" + techName},
                {"indent", 2}
            });
        }
    }

    appendGroupedStartingUnits(lines, ruleset, "{Major AI civilization bonus starting units}:",
                               aiMajorCivBonusStartingUnits, hooks);
    appendGroupedStartingUnits(lines, ruleset, "{City state bonus starting units}:",
                               aiCityStateBonusStartingUnits, hooks);

    // Reset default indent to 0 (mirrors `defaults(FormattedLine())`).
    lines.push_back(nlohmann::json::object());
    lines.push_back(makeTextLine(
        "{Turns until barbarians enter player tiles}: " +
            std::to_string(turnBarbariansCanEnterPlayerTiles) + " " + kTurnFontIconUtf8));
    lines.push_back(makeTextLine(
        "{Gold reward for clearing barbarian camps}: " +
            std::to_string(clearBarbarianCampReward) + " " + goldIcon));

    // Mirrors `addUniques()` with default leadingSeparator = SeparatorType.Space.
    bool addedLeadingSpace = false;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!addedLeadingSpace) {
            addedLeadingSpace = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueLine(ruleset, unique, 0, hooks));
    }

    return lines;
}

Difficulty Difficulty::clone() const {
    return Difficulty(*this);
}

bool Difficulty::equals(const Difficulty& other) const {
    return equalsRulesetObject(other) &&
           baseHappiness == other.baseHappiness &&
           extraHappinessPerLuxury == other.extraHappinessPerLuxury &&
           researchCostModifier == other.researchCostModifier &&
           unitCostModifier == other.unitCostModifier &&
           unitSupplyBase == other.unitSupplyBase &&
           unitSupplyPerCity == other.unitSupplyPerCity &&
           buildingCostModifier == other.buildingCostModifier &&
           policyCostModifier == other.policyCostModifier &&
           unhappinessModifier == other.unhappinessModifier &&
           barbarianBonus == other.barbarianBonus &&
           barbarianSpawnDelay == other.barbarianSpawnDelay &&
           playerBonusStartingUnits == other.playerBonusStartingUnits &&
           aiDifficultyLevel == other.aiDifficultyLevel &&
           aiCityGrowthModifier == other.aiCityGrowthModifier &&
           aiUnitCostModifier == other.aiUnitCostModifier &&
           aiBuildingCostModifier == other.aiBuildingCostModifier &&
           aiWonderCostModifier == other.aiWonderCostModifier &&
           aiBuildingMaintenanceModifier == other.aiBuildingMaintenanceModifier &&
           aiUnitMaintenanceModifier == other.aiUnitMaintenanceModifier &&
           aiUnitSupplyModifier == other.aiUnitSupplyModifier &&
           aiFreeTechs == other.aiFreeTechs &&
           aiMajorCivBonusStartingUnits == other.aiMajorCivBonusStartingUnits &&
           aiCityStateBonusStartingUnits == other.aiCityStateBonusStartingUnits &&
           aiUnhappinessModifier == other.aiUnhappinessModifier &&
           turnBarbariansCanEnterPlayerTiles == other.turnBarbariansCanEnterPlayerTiles &&
           clearBarbarianCampReward == other.clearBarbarianCampReward;
}

nlohmann::json Difficulty::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Difficulty::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (baseHappiness != 0) {
        j["baseHappiness"] = baseHappiness;
    }
    if (extraHappinessPerLuxury != 0.0f) {
        j["extraHappinessPerLuxury"] = extraHappinessPerLuxury;
    }
    if (researchCostModifier != 1.0f) {
        j["researchCostModifier"] = researchCostModifier;
    }
    if (unitCostModifier != 1.0f) {
        j["unitCostModifier"] = unitCostModifier;
    }
    if (unitSupplyBase != 5) {
        j["unitSupplyBase"] = unitSupplyBase;
    }
    if (unitSupplyPerCity != 2) {
        j["unitSupplyPerCity"] = unitSupplyPerCity;
    }
    if (buildingCostModifier != 1.0f) {
        j["buildingCostModifier"] = buildingCostModifier;
    }
    if (policyCostModifier != 1.0f) {
        j["policyCostModifier"] = policyCostModifier;
    }
    if (unhappinessModifier != 1.0f) {
        j["unhappinessModifier"] = unhappinessModifier;
    }
    if (barbarianBonus != 0.0f) {
        j["barbarianBonus"] = barbarianBonus;
    }
    if (barbarianSpawnDelay != 0) {
        j["barbarianSpawnDelay"] = barbarianSpawnDelay;
    }
    if (!playerBonusStartingUnits.empty()) {
        j["playerBonusStartingUnits"] = playerBonusStartingUnits;
    }
    if (aiDifficultyLevel.has_value()) {
        j["aiDifficultyLevel"] = *aiDifficultyLevel;
    }
    if (aiCityGrowthModifier != 1.0f) {
        j["aiCityGrowthModifier"] = aiCityGrowthModifier;
    }
    if (aiUnitCostModifier != 1.0f) {
        j["aiUnitCostModifier"] = aiUnitCostModifier;
    }
    if (aiBuildingCostModifier != 1.0f) {
        j["aiBuildingCostModifier"] = aiBuildingCostModifier;
    }
    if (aiWonderCostModifier != 1.0f) {
        j["aiWonderCostModifier"] = aiWonderCostModifier;
    }
    if (aiBuildingMaintenanceModifier != 1.0f) {
        j["aiBuildingMaintenanceModifier"] = aiBuildingMaintenanceModifier;
    }
    if (aiUnitMaintenanceModifier != 1.0f) {
        j["aiUnitMaintenanceModifier"] = aiUnitMaintenanceModifier;
    }
    if (aiUnitSupplyModifier != 0.0f) {
        j["aiUnitSupplyModifier"] = aiUnitSupplyModifier;
    }
    if (!aiFreeTechs.empty()) {
        j["aiFreeTechs"] = aiFreeTechs;
    }
    if (!aiMajorCivBonusStartingUnits.empty()) {
        j["aiMajorCivBonusStartingUnits"] = aiMajorCivBonusStartingUnits;
    }
    if (!aiCityStateBonusStartingUnits.empty()) {
        j["aiCityStateBonusStartingUnits"] = aiCityStateBonusStartingUnits;
    }
    if (aiUnhappinessModifier != 1.0f) {
        j["aiUnhappinessModifier"] = aiUnhappinessModifier;
    }
    if (turnBarbariansCanEnterPlayerTiles != 0) {
        j["turnBarbariansCanEnterPlayerTiles"] = turnBarbariansCanEnterPlayerTiles;
    }
    if (clearBarbarianCampReward != 25) {
        j["clearBarbarianCampReward"] = clearBarbarianCampReward;
    }
}

void Difficulty::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    baseHappiness = 0;
    extraHappinessPerLuxury = 0.0f;
    researchCostModifier = 1.0f;
    unitCostModifier = 1.0f;
    unitSupplyBase = 5;
    unitSupplyPerCity = 2;
    buildingCostModifier = 1.0f;
    policyCostModifier = 1.0f;
    unhappinessModifier = 1.0f;
    barbarianBonus = 0.0f;
    barbarianSpawnDelay = 0;
    playerBonusStartingUnits.clear();
    aiDifficultyLevel.reset();
    aiCityGrowthModifier = 1.0f;
    aiUnitCostModifier = 1.0f;
    aiBuildingCostModifier = 1.0f;
    aiWonderCostModifier = 1.0f;
    aiBuildingMaintenanceModifier = 1.0f;
    aiUnitMaintenanceModifier = 1.0f;
    aiUnitSupplyModifier = 0.0f;
    aiFreeTechs.clear();
    aiMajorCivBonusStartingUnits.clear();
    aiCityStateBonusStartingUnits.clear();
    aiUnhappinessModifier = 1.0f;
    turnBarbariansCanEnterPlayerTiles = 0;
    clearBarbarianCampReward = 25;

    if (!j.is_object()) {
        return;
    }

    readIntField(j, "baseHappiness", baseHappiness);
    readFloatField(j, "extraHappinessPerLuxury", extraHappinessPerLuxury);
    readFloatField(j, "researchCostModifier", researchCostModifier);
    readFloatField(j, "unitCostModifier", unitCostModifier);
    readIntField(j, "unitSupplyBase", unitSupplyBase);
    readIntField(j, "unitSupplyPerCity", unitSupplyPerCity);
    readFloatField(j, "buildingCostModifier", buildingCostModifier);
    readFloatField(j, "policyCostModifier", policyCostModifier);
    readFloatField(j, "unhappinessModifier", unhappinessModifier);
    readFloatField(j, "barbarianBonus", barbarianBonus);
    readIntField(j, "barbarianSpawnDelay", barbarianSpawnDelay);
    readStringArrayField(j, "playerBonusStartingUnits", playerBonusStartingUnits);

    if (const auto it = j.find("aiDifficultyLevel"); it != j.end() && it->is_string()) {
        aiDifficultyLevel = it->get<std::string>();
    }

    readFloatField(j, "aiCityGrowthModifier", aiCityGrowthModifier);
    readFloatField(j, "aiUnitCostModifier", aiUnitCostModifier);
    readFloatField(j, "aiBuildingCostModifier", aiBuildingCostModifier);
    readFloatField(j, "aiWonderCostModifier", aiWonderCostModifier);
    readFloatField(j, "aiBuildingMaintenanceModifier", aiBuildingMaintenanceModifier);
    readFloatField(j, "aiUnitMaintenanceModifier", aiUnitMaintenanceModifier);
    readFloatField(j, "aiUnitSupplyModifier", aiUnitSupplyModifier);
    readStringArrayField(j, "aiFreeTechs", aiFreeTechs);
    readStringArrayField(j, "aiMajorCivBonusStartingUnits", aiMajorCivBonusStartingUnits);
    readStringArrayField(j, "aiCityStateBonusStartingUnits", aiCityStateBonusStartingUnits);
    readFloatField(j, "aiUnhappinessModifier", aiUnhappinessModifier);
    readIntField(j, "turnBarbariansCanEnterPlayerTiles", turnBarbariansCanEnterPlayerTiles);
    readIntField(j, "clearBarbarianCampReward", clearBarbarianCampReward);
}

Difficulty Difficulty::fromJson(const nlohmann::json& j) {
    Difficulty result;
    result.loadFromJson(j);
    return result;
}

void Difficulty::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(difficultyHooksMutex());
    difficultyHooksSlot() = std::move(hooks);
}

Difficulty::RuntimeHooks Difficulty::getRuntimeHooks() {
    return currentDifficultyHooks();
}

void Difficulty::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(difficultyHooksMutex());
    difficultyHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Difficulty& difficulty) {
    j = difficulty.toJson();
}

void from_json(const nlohmann::json& j, Difficulty& difficulty) {
    difficulty.loadFromJson(j);
}

} // namespace unciv::models::ruleset::nation
