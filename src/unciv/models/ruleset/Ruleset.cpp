#include "unciv/models/ruleset/Ruleset.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/SubStat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <iostream>
#include <iterator>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::models::ruleset {

namespace {

constexpr std::string_view kConstantsRemovePrefix = "Remove ";
constexpr std::string_view kRoadImprovementName = "Road";
constexpr std::string_view kRailroadImprovementName = "Railroad";
constexpr std::string_view kRemoveRoadAction = "Remove Road";
constexpr std::string_view kRemoveRailroadAction = "Remove Railroad";

bool isConstantsAll(std::string_view filter) noexcept {
    return filter == "All" || filter == "all";
}

// --- RuntimeHooks storage ---

std::mutex& rulesetHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Ruleset::RuntimeHooks& rulesetHooksSlot() {
    static Ruleset::RuntimeHooks hooks;
    return hooks;
}

Ruleset::RuntimeHooks currentRulesetHooks() {
    std::lock_guard<std::mutex> lock(rulesetHooksMutex());
    return rulesetHooksSlot();
}

void ensureStage1RuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { Ruleset::registerRuntimeHooks(); });
}

// --- JSON file parsing helpers ---

nlohmann::json parseRulesetJsonFile(const gdx::FileHandle& file) {
    nlohmann::json parsed = gdx::JsonParser::parseFile(file);
    if (parsed.is_discarded()) {
        throw unciv::json::SerializationException("Could not parse json of file " + file.name());
    }
    return parsed;
}

nlohmann::json parseRulesetJsonArrayFile(const gdx::FileHandle& file) {
    nlohmann::json parsed = parseRulesetJsonFile(file);
    if (!parsed.is_array()) {
        throw unciv::json::SerializationException("Expected JSON array in file " + file.name());
    }
    return parsed;
}

template <typename T>
void setOriginIfSupported(T& item, const std::string& rulesetNameValue) {
    if constexpr (std::is_base_of_v<IRulesetObject, T>) {
        item.originRuleset = rulesetNameValue;
    } else if constexpr (requires { item.originRuleset = rulesetNameValue; }) {
        item.originRuleset = rulesetNameValue;
    } else {
        (void)item;
        (void)rulesetNameValue;
    }
}

template <typename T>
gdx::OrderedMap<std::string, T> createHashmapFromJsonArray(const nlohmann::json& arr,
                                                           const std::string& rulesetNameValue,
                                                           const char* typeDisplayName) {
    gdx::OrderedMap<std::string, T> result;
    if (!arr.is_array()) {
        return result;
    }
    for (const nlohmann::json& elem : arr) {
        T item = T::fromJson(elem);
        const bool hasNameField = elem.is_object() && elem.contains("name") && elem["name"].is_string();
        if (!hasNameField && item.name.empty()) {
            throw std::runtime_error(std::string(typeDisplayName) + " is missing a name!");
        }
        setOriginIfSupported(item, rulesetNameValue);
        std::string key = item.name;
        result.insertOrAssign(std::move(key), std::move(item));
    }
    return result;
}

template <typename T>
void putAllMap(gdx::OrderedMap<std::string, T>& target,
               const gdx::OrderedMap<std::string, T>& source) {
    for (const auto& [key, value] : source) {
        target.insertOrAssign(key, value);
    }
}

template <typename T, typename FilterFn>
void selectiveRemoveMap(gdx::OrderedMap<std::string, T>& map,
                        const gdx::OrderedSet<std::string>& removals,
                        FilterFn&& filterFn) {
    if (removals.empty()) {
        return;
    }
    std::unordered_set<std::string> keysToRemove;
    for (const std::string& removalFilter : removals) {
        for (auto& [key, value] : map) {
            if (filterFn(value, removalFilter)) {
                keysToRemove.insert(key);
            }
        }
    }
    for (const std::string& key : keysToRemove) {
        map.erase(key);
    }
}

template <typename T>
void selectiveRemoveByName(gdx::OrderedMap<std::string, T>& map,
                           const gdx::OrderedSet<std::string>& removals) {
    selectiveRemoveMap(map, removals, [](const T& item, const std::string& filter) {
        return isConstantsAll(filter) || item.name == filter;
    });
}

template <typename MapT>
gdx::OrderedSet<std::string> mapKeysAsOrderedSet(const MapT& map) {
    gdx::OrderedSet<std::string> out;
    for (const auto& [key, val] : map) {
        (void)val;
        out.insert(key);
    }
    return out;
}

// --- RulesetFile metadata tables ---

std::size_t rulesetFileIndex(RulesetFile file) {
    const int raw = static_cast<int>(file);
    if (raw < 0 || raw >= static_cast<int>(RULESET_FILE_COUNT)) {
        throw std::invalid_argument("Invalid RulesetFile enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<RulesetFile, RULESET_FILE_COUNT>& rulesetFileEntriesTable() {
    static const std::array<RulesetFile, RULESET_FILE_COUNT> kEntries = {
        RulesetFile::Beliefs,
        RulesetFile::Buildings,
        RulesetFile::Eras,
        RulesetFile::Religions,
        RulesetFile::Nations,
        RulesetFile::Policies,
        RulesetFile::Techs,
        RulesetFile::Terrains,
        RulesetFile::Tutorials,
        RulesetFile::TileImprovements,
        RulesetFile::TileResources,
        RulesetFile::Specialists,
        RulesetFile::Units,
        RulesetFile::UnitPromotions,
        RulesetFile::UnitNameGroup,
        RulesetFile::UnitTypes,
        RulesetFile::VictoryTypes,
        RulesetFile::CityStateTypes,
        RulesetFile::Personalities,
        RulesetFile::Events,
        RulesetFile::GlobalUniques,
        RulesetFile::ModOptions,
        RulesetFile::Speeds,
        RulesetFile::Difficulties,
        RulesetFile::Quests,
        RulesetFile::Ruins
    };
    return kEntries;
}

const std::array<RulesetFileMetadata, RULESET_FILE_COUNT>& rulesetFileMetadataTable() {
    static const std::array<RulesetFileMetadata, RULESET_FILE_COUNT> kMeta = {{
        {RulesetFile::Beliefs, "Beliefs", "Beliefs.json"},
        {RulesetFile::Buildings, "Buildings", "Buildings.json"},
        {RulesetFile::Eras, "Eras", "Eras.json"},
        {RulesetFile::Religions, "Religions", "Religions.json"},
        {RulesetFile::Nations, "Nations", "Nations.json"},
        {RulesetFile::Policies, "Policies", "Policies.json"},
        {RulesetFile::Techs, "Techs", "Techs.json"},
        {RulesetFile::Terrains, "Terrains", "Terrains.json"},
        {RulesetFile::Tutorials, "Tutorials", "Tutorials.json"},
        {RulesetFile::TileImprovements, "TileImprovements", "TileImprovements.json"},
        {RulesetFile::TileResources, "TileResources", "TileResources.json"},
        {RulesetFile::Specialists, "Specialists", "Specialists.json"},
        {RulesetFile::Units, "Units", "Units.json"},
        {RulesetFile::UnitPromotions, "UnitPromotions", "UnitPromotions.json"},
        {RulesetFile::UnitNameGroup, "UnitNameGroup", "UnitNameGroups.json"},
        {RulesetFile::UnitTypes, "UnitTypes", "UnitTypes.json"},
        {RulesetFile::VictoryTypes, "VictoryTypes", "VictoryTypes.json"},
        {RulesetFile::CityStateTypes, "CityStateTypes", "CityStateTypes.json"},
        {RulesetFile::Personalities, "Personalities", "Personalities.json"},
        {RulesetFile::Events, "Events", "Events.json"},
        {RulesetFile::GlobalUniques, "GlobalUniques", "GlobalUniques.json"},
        {RulesetFile::ModOptions, "ModOptions", "ModOptions.json"},
        {RulesetFile::Speeds, "Speeds", "Speeds.json"},
        {RulesetFile::Difficulties, "Difficulties", "Difficulties.json"},
        {RulesetFile::Quests, "Quests", "Quests.json"},
        {RulesetFile::Ruins, "Ruins", "Ruins.json"}
    }};
    return kMeta;
}

const std::unordered_map<std::string, RulesetFile>& rulesetFileNameMap() {
    static const std::unordered_map<std::string, RulesetFile> kMap = []() {
        std::unordered_map<std::string, RulesetFile> map;
        for (const auto& meta : rulesetFileMetadataTable()) {
            map.emplace(meta.name, meta.file);
        }
        return map;
    }();
    return kMap;
}

const std::unordered_map<std::string, RulesetFile>& rulesetFileFilenameMap() {
    static const std::unordered_map<std::string, RulesetFile> kMap = []() {
        std::unordered_map<std::string, RulesetFile> map;
        for (const auto& meta : rulesetFileMetadataTable()) {
            map.emplace(meta.filename, meta.file);
        }
        return map;
    }();
    return kMap;
}

// --- Built-in Unique compliance check fallback ---

bool checkUniqueParametersValid(const Ruleset& ruleset, const unique::Unique& uniqueObj) {
    if (!uniqueObj.type.has_value()) {
        return !uniqueObj.deprecatedType.has_value();
    }

    const auto paramTypeMap =
        unique::UniqueTypeUtil::parameterTypeMap<unique::UniqueParameterType>(
            *uniqueObj.type,
            [](std::string_view paramName) {
                return unique::UniqueParameterTypeUtil::safeValueOf(paramName);
            });

    if (uniqueObj.params.size() != paramTypeMap.size()) {
        return false;
    }

    for (std::size_t idx = 0; idx < uniqueObj.params.size(); ++idx) {
        const std::string& paramValue = uniqueObj.params[idx];
        const auto& acceptedTypes = paramTypeMap[idx];
        if (acceptedTypes.empty()) {
            continue;
        }
        bool anyAccepted = false;
        for (unique::UniqueParameterType pType : acceptedTypes) {
            if (!unique::UniqueParameterTypeUtil::getErrorSeverity(pType, paramValue, ruleset)
                     .has_value()) {
                anyAccepted = true;
                break;
            }
        }
        if (!anyAccepted) {
            return false;
        }
    }

    for (const unique::Unique& modifier : uniqueObj.modifiers) {
        if (!checkUniqueParametersValid(ruleset, modifier)) {
            return false;
        }
    }
    return true;
}

std::string sanitizeErrorTextBrackets(std::string_view text) {
    // Mirrors RulesetErrorList.getErrorText kludge preventing tr() from re-parsing brackets:
    // '<' -> U+27E8 (\xE2\x9F\xA8), '>' -> U+27E9 (\xE2\x9F\xA9),
    // '[' -> U+27E6 (\xE2\x9F\xA6), ']' -> U+27E7 (\xE2\x9F\xA7).
    std::string out;
    out.reserve(text.size() + 16);
    for (char ch : text) {
        switch (ch) {
            case '<':
                out.append("\xE2\x9F\xA8");
                break;
            case '>':
                out.append("\xE2\x9F\xA9");
                break;
            case '[':
                out.append("\xE2\x9F\xA6");
                break;
            case ']':
                out.append("\xE2\x9F\xA7");
                break;
            default:
                out.push_back(ch);
                break;
        }
    }
    return out;
}

// --- PolicyBranch / TechColumn cloning helpers ---

std::shared_ptr<tech::Technology> cloneTechWithoutColumn(const tech::Technology& tech) {
    auto clone = std::make_shared<tech::Technology>();
    clone->name = tech.name;
    clone->originRuleset = tech.originRuleset;
    clone->uniques.insert(clone->uniques.end(), tech.uniques.begin(), tech.uniques.end());
    clone->civilopediaText = tech.civilopediaText;
    clone->cost = tech.cost;
    for (const std::string& prereq : tech.prerequisites) {
        clone->prerequisites.insert(prereq);
    }
    clone->row = tech.row;
    clone->quote = tech.quote;
    return clone;
}

std::shared_ptr<PolicyBranch> clonePolicyBranchWithReboundPointers(const PolicyBranch& source) {
    auto cloned = std::make_shared<PolicyBranch>(source);
    cloned->bindBranchPointers();
    return cloned;
}

} // namespace

// ============================================================================
// RulesetFileUtil & free functions
// ============================================================================

const std::array<RulesetFile, RULESET_FILE_COUNT>& RulesetFileUtil::entries() {
    return rulesetFileEntriesTable();
}

const std::array<RulesetFile, RULESET_FILE_COUNT>& RulesetFileUtil::values() {
    return rulesetFileEntriesTable();
}

const RulesetFileMetadata& RulesetFileUtil::metadata(RulesetFile file) {
    return rulesetFileMetadataTable()[rulesetFileIndex(file)];
}

const std::string& RulesetFileUtil::name(RulesetFile file) {
    return metadata(file).name;
}

const std::string& RulesetFileUtil::filename(RulesetFile file) {
    return metadata(file).filename;
}

int RulesetFileUtil::ordinal(RulesetFile file) {
    return static_cast<int>(rulesetFileIndex(file));
}

RulesetFile RulesetFileUtil::valueOf(std::string_view enumName) {
    const auto found = safeValueOf(enumName);
    if (!found.has_value()) {
        throw std::invalid_argument("Unknown RulesetFile: " + std::string(enumName));
    }
    return *found;
}

std::optional<RulesetFile> RulesetFileUtil::safeValueOf(std::string_view enumName) {
    const auto& map = rulesetFileNameMap();
    const auto it = map.find(std::string(enumName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<RulesetFile> RulesetFileUtil::fromFilename(std::string_view jsonFilename) {
    const auto& map = rulesetFileFilenameMap();
    const auto it = map.find(std::string(jsonFilename));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool RulesetFileUtil::isValid(std::string_view enumName) {
    return safeValueOf(enumName).has_value();
}

const gdx::OrderedSet<std::string>& RulesetFileUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> set;
        for (const auto& meta : rulesetFileMetadataTable()) {
            set.insert(meta.name);
        }
        return set;
    }();
    return kNames;
}

std::vector<const IRulesetObject*> RulesetFileUtil::getRulesetObjects(RulesetFile file,
                                                                      const Ruleset& ruleset) {
    std::vector<const IRulesetObject*> out;
    switch (file) {
        case RulesetFile::Beliefs:
            out.reserve(ruleset.beliefs.size());
            for (const auto& [k, v] : ruleset.beliefs) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Buildings:
            out.reserve(ruleset.buildings.size());
            for (const auto& [k, v] : ruleset.buildings) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Eras:
            out.reserve(ruleset.eras.size());
            for (const auto& [k, v] : ruleset.eras) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Nations:
            out.reserve(ruleset.nations.size());
            for (const auto& [k, v] : ruleset.nations) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Policies:
            out.reserve(ruleset.policies.size());
            for (const auto& [k, v] : ruleset.policies) {
                (void)k;
                if (v) {
                    out.push_back(v.get());
                }
            }
            break;
        case RulesetFile::Techs:
            out.reserve(ruleset.technologies.size());
            for (const auto& [k, v] : ruleset.technologies) {
                (void)k;
                if (v) {
                    out.push_back(v.get());
                }
            }
            break;
        case RulesetFile::Terrains:
            out.reserve(ruleset.terrains.size());
            for (const auto& [k, v] : ruleset.terrains) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Tutorials:
            out.reserve(ruleset.tutorials.size());
            for (const auto& [k, v] : ruleset.tutorials) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::TileImprovements:
            out.reserve(ruleset.tileImprovements.size());
            for (const auto& [k, v] : ruleset.tileImprovements) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::TileResources:
            out.reserve(ruleset.tileResources.size());
            for (const auto& [k, v] : ruleset.tileResources) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Units:
            out.reserve(ruleset.units.size());
            for (const auto& [k, v] : ruleset.units) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::UnitPromotions:
            out.reserve(ruleset.unitPromotions.size());
            for (const auto& [k, v] : ruleset.unitPromotions) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::UnitNameGroup:
            out.reserve(ruleset.unitNameGroups.size());
            for (const auto& [k, v] : ruleset.unitNameGroups) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::VictoryTypes:
            out.reserve(ruleset.victories.size());
            for (const auto& [k, v] : ruleset.victories) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Personalities:
            out.reserve(ruleset.personalities.size());
            for (const auto& [k, v] : ruleset.personalities) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Events:
            out.reserve(ruleset.events.size());
            for (const auto& [k, v] : ruleset.events) {
                (void)k;
                out.push_back(&v);
            }
            for (const auto& [k, v] : ruleset.events) {
                (void)k;
                for (const EventChoice& choice : v.choices) {
                    out.push_back(&choice);
                }
            }
            break;
        case RulesetFile::GlobalUniques:
            out.push_back(&ruleset.globalUniques);
            break;
        case RulesetFile::Speeds:
            out.reserve(ruleset.speeds.size());
            for (const auto& [k, v] : ruleset.speeds) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Ruins:
            out.reserve(ruleset.ruinRewards.size());
            for (const auto& [k, v] : ruleset.ruinRewards) {
                (void)k;
                out.push_back(&v);
            }
            break;
        case RulesetFile::Religions:
        case RulesetFile::Specialists:
        case RulesetFile::UnitTypes:
        case RulesetFile::CityStateTypes:
        case RulesetFile::ModOptions:
        case RulesetFile::Difficulties:
        case RulesetFile::Quests:
            break;
    }
    return out;
}

std::vector<unique::Unique> RulesetFileUtil::getUniques(RulesetFile file, const Ruleset& ruleset) {
    ensureStage1RuntimeHooksOnce();
    std::vector<unique::Unique> out;

    if (file == RulesetFile::CityStateTypes) {
        for (const auto& [k, cst] : ruleset.cityStateTypes) {
            (void)k;
            const auto appendFromMapOrRaw =
                [&](const std::shared_ptr<unique::UniqueMap>& mapPtr,
                    const std::vector<std::string>& rawList) {
                    if (mapPtr) {
                        for (const unique::Unique* u : mapPtr->getAllUniques()) {
                            if (u != nullptr) {
                                out.push_back(*u);
                            }
                        }
                    } else {
                        for (const std::string& raw : rawList) {
                            out.emplace_back(raw, unique::UniqueTarget::CityState, cst.name);
                        }
                    }
                };
            appendFromMapOrRaw(cst.getAllyBonusUniqueMap(), cst.allyBonusUniques);
            appendFromMapOrRaw(cst.getFriendBonusUniqueMap(), cst.friendBonusUniques);
            appendFromMapOrRaw(cst.getUniqueMap(), cst.uniques);
        }
        return out;
    }

    if (file == RulesetFile::ModOptions) {
        const auto& modUniques = ruleset.modOptions.uniqueObjects();
        out.insert(out.end(), modUniques.begin(), modUniques.end());
        return out;
    }

    if (file == RulesetFile::UnitTypes) {
        for (const auto& [k, unitType] : ruleset.unitTypes) {
            (void)k;
            for (const std::string& raw : unitType.uniques) {
                out.emplace_back(raw, unique::UniqueTarget::UnitType, unitType.name);
            }
        }
        return out;
    }

    for (const IRulesetObject* obj : getRulesetObjects(file, ruleset)) {
        if (obj == nullptr) {
            continue;
        }
        const auto& objs = obj->uniqueObjects();
        out.insert(out.end(), objs.begin(), objs.end());
    }
    return out;
}

std::vector<const stats::INamed*> RulesetFileUtil::getINamed(RulesetFile file,
                                                             const Ruleset& ruleset) {
    std::vector<const stats::INamed*> out;
    switch (file) {
        case RulesetFile::Specialists:
            out.reserve(ruleset.specialists.size());
            for (const auto& [k, v] : ruleset.specialists) {
                (void)k;
                out.push_back(&v);
            }
            return out;
        case RulesetFile::UnitTypes:
            out.reserve(ruleset.unitTypes.size());
            for (const auto& [k, v] : ruleset.unitTypes) {
                (void)k;
                out.push_back(&v);
            }
            return out;
        case RulesetFile::CityStateTypes:
            out.reserve(ruleset.cityStateTypes.size());
            for (const auto& [k, v] : ruleset.cityStateTypes) {
                (void)k;
                out.push_back(&v);
            }
            return out;
        case RulesetFile::Difficulties:
            out.reserve(ruleset.difficulties.size());
            for (const auto& [k, v] : ruleset.difficulties) {
                (void)k;
                out.push_back(&v);
            }
            return out;
        case RulesetFile::Quests:
            out.reserve(ruleset.quests.size());
            for (const auto& [k, v] : ruleset.quests) {
                (void)k;
                out.push_back(&v);
            }
            return out;
        default: {
            const auto objs = getRulesetObjects(file, ruleset);
            out.reserve(objs.size());
            for (const IRulesetObject* obj : objs) {
                out.push_back(obj);
            }
            return out;
        }
    }
}

std::vector<RulesetName> RulesetFileUtil::getNames(RulesetFile file, const Ruleset& ruleset) {
    ensureStage1RuntimeHooksOnce();
    std::vector<RulesetName> out;

    if (file == RulesetFile::Religions) {
        out.reserve(ruleset.religions.size());
        for (const std::string& religion : ruleset.religions) {
            out.push_back(rulesetName(ruleset, religion, "Religion"));
        }
        return out;
    }

    if (file == RulesetFile::Nations) {
        for (const auto& [k, nation] : ruleset.nations) {
            (void)k;
            const std::string& origin =
                nation.originRuleset.empty() ? ruleset.name : nation.originRuleset;
            out.push_back(toRulesetName(nation, ruleset));
            out.push_back(rulesetName(ruleset, nation.leaderName, "Nation.leaderName", origin));
            for (const std::string& cityName : nation.cities) {
                out.push_back(rulesetName(ruleset, cityName, "Nation.cities", origin));
            }
            for (const std::string& spyName : nation.spyNames) {
                out.push_back(rulesetName(ruleset, spyName, "Nation.spyNames", origin));
            }
        }
        return out;
    }

    if (file == RulesetFile::UnitNameGroup) {
        for (const auto& [k, group] : ruleset.unitNameGroups) {
            (void)k;
            const std::string& origin =
                group.originRuleset.empty() ? ruleset.name : group.originRuleset;
            out.push_back(toRulesetName(group, ruleset));
            for (const std::string& unitName : group.unitNames) {
                out.push_back(rulesetName(ruleset, unitName, "UnitNameGroup.unitNames", origin));
            }
        }
        return out;
    }

    const NamedSequenceExtractor extractor = [file](const Ruleset& rs) {
        return RulesetFileUtil::getINamed(file, rs);
    };
    const auto namedEntries = getINamed(file, ruleset);
    out.reserve(namedEntries.size());
    for (const stats::INamed* entry : namedEntries) {
        if (entry != nullptr) {
            out.push_back(toRulesetName(*entry, ruleset, extractor));
        }
    }
    return out;
}

nlohmann::json RulesetFileUtil::toJson(RulesetFile file) {
    return name(file);
}

RulesetFile RulesetFileUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        const std::string& s = j.get_ref<const std::string&>();
        if (auto byName = safeValueOf(s)) {
            return *byName;
        }
        if (auto byFile = fromFilename(s)) {
            return *byFile;
        }
    }
    throw std::invalid_argument("Invalid RulesetFile JSON value: " + j.dump());
}

const RulesetFileMetadata& rulesetFileMetadata(RulesetFile file) {
    return RulesetFileUtil::metadata(file);
}

const std::string& rulesetFileName(RulesetFile file) {
    return RulesetFileUtil::name(file);
}

const std::string& rulesetFileFilename(RulesetFile file) {
    return RulesetFileUtil::filename(file);
}

RulesetFile rulesetFileValueOf(std::string_view enumName) {
    return RulesetFileUtil::valueOf(enumName);
}

std::optional<RulesetFile> rulesetFileSafeValueOf(std::string_view enumName) {
    return RulesetFileUtil::safeValueOf(enumName);
}

std::ostream& operator<<(std::ostream& os, RulesetFile file) {
    return os << RulesetFileUtil::name(file);
}

void to_json(nlohmann::json& j, RulesetFile file) {
    j = RulesetFileUtil::toJson(file);
}

void from_json(const nlohmann::json& j, RulesetFile& file) {
    file = RulesetFileUtil::fromJson(j);
}

// ============================================================================
// Ruleset::ValidationError & Ruleset::ErrorList
// ============================================================================

const std::string& Ruleset::errorSeverityName(ErrorSeverity severity) {
    static const std::string kOK = "OK";
    static const std::string kWarningOptionsOnly = "WarningOptionsOnly";
    static const std::string kWarning = "Warning";
    static const std::string kErrorOptionsOnly = "ErrorOptionsOnly";
    static const std::string kError = "Error";
    switch (severity) {
        case ErrorSeverity::OK:
            return kOK;
        case ErrorSeverity::WarningOptionsOnly:
            return kWarningOptionsOnly;
        case ErrorSeverity::Warning:
            return kWarning;
        case ErrorSeverity::ErrorOptionsOnly:
            return kErrorOptionsOnly;
        case ErrorSeverity::Error:
        default:
            return kError;
    }
}

Ruleset::ValidationError::ValidationError(std::string textValue, ErrorSeverity severity)
    : text(std::move(textValue)), errorSeverityToReport(severity) {}

nlohmann::json Ruleset::ValidationError::toJson() const {
    return nlohmann::json{
        {"text", text},
        {"errorSeverityToReport", Ruleset::errorSeverityName(errorSeverityToReport)}
    };
}

Ruleset::ValidationError Ruleset::ValidationError::fromJson(const nlohmann::json& j) {
    ValidationError err;
    if (!j.is_object()) {
        return err;
    }
    if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
        err.text = it->get<std::string>();
    }
    if (const auto it = j.find("errorSeverityToReport"); it != j.end() && it->is_string()) {
        const std::string& s = it->get_ref<const std::string&>();
        if (s == "OK") {
            err.errorSeverityToReport = ErrorSeverity::OK;
        } else if (s == "WarningOptionsOnly") {
            err.errorSeverityToReport = ErrorSeverity::WarningOptionsOnly;
        } else if (s == "Warning") {
            err.errorSeverityToReport = ErrorSeverity::Warning;
        } else if (s == "ErrorOptionsOnly") {
            err.errorSeverityToReport = ErrorSeverity::ErrorOptionsOnly;
        } else {
            err.errorSeverityToReport = ErrorSeverity::Error;
        }
    }
    return err;
}

Ruleset::ErrorList Ruleset::ErrorList::of(std::string text, ErrorSeverity severity) {
    ErrorList list;
    list.add(std::move(text), severity);
    return list;
}

bool Ruleset::ErrorList::removeLowerSeverityDuplicate(const ValidationError& element) {
    for (auto it = errors_.begin(); it != errors_.end(); ++it) {
        if (it->text == element.text) {
            if (static_cast<int>(it->errorSeverityToReport) >=
                static_cast<int>(element.errorSeverityToReport)) {
                return false;
            }
            errors_.erase(it);
            return true;
        }
    }
    return true;
}

bool Ruleset::ErrorList::add(const ValidationError& element) {
    if (!removeLowerSeverityDuplicate(element)) {
        return false;
    }
    errors_.push_back(element);
    return true;
}

bool Ruleset::ErrorList::add(std::string text, ErrorSeverity severity) {
    return add(ValidationError(std::move(text), severity));
}

bool Ruleset::ErrorList::addAll(const ErrorList& other) {
    return addAll(other.errors_);
}

bool Ruleset::ErrorList::addAll(const std::vector<ValidationError>& elements) {
    bool result = false;
    for (const ValidationError& element : elements) {
        if (add(element)) {
            result = true;
        }
    }
    return result;
}

Ruleset::ErrorSeverity Ruleset::ErrorList::getFinalSeverity() const noexcept {
    if (errors_.empty()) {
        return ErrorSeverity::OK;
    }
    ErrorSeverity maxSev = ErrorSeverity::OK;
    for (const ValidationError& err : errors_) {
        if (static_cast<int>(err.errorSeverityToReport) > static_cast<int>(maxSev)) {
            maxSev = err.errorSeverityToReport;
        }
    }
    return maxSev;
}

std::string Ruleset::ErrorList::getErrorText(bool unfiltered) const {
    return getErrorText([unfiltered](const ValidationError& err) {
        return unfiltered ||
               static_cast<int>(err.errorSeverityToReport) >
                   static_cast<int>(ErrorSeverity::WarningOptionsOnly);
    });
}

std::string Ruleset::ErrorList::getErrorText(
    const std::function<bool(const ValidationError&)>& filter) const {
    std::vector<const ValidationError*> filtered;
    filtered.reserve(errors_.size());
    for (const ValidationError& err : errors_) {
        if (!filter || filter(err)) {
            filtered.push_back(&err);
        }
    }
    std::stable_sort(filtered.begin(), filtered.end(),
                     [](const ValidationError* lhs, const ValidationError* rhs) {
                         return static_cast<int>(lhs->errorSeverityToReport) >
                                static_cast<int>(rhs->errorSeverityToReport);
                     });
    std::string out;
    for (std::size_t i = 0; i < filtered.size(); ++i) {
        if (i > 0) {
            out.push_back('\n');
        }
        out += Ruleset::errorSeverityName(filtered[i]->errorSeverityToReport);
        out += ": ";
        out += sanitizeErrorTextBrackets(filtered[i]->text);
    }
    return out;
}

nlohmann::json Ruleset::ErrorList::toJson() const {
    nlohmann::json arr = nlohmann::json::array();
    for (const ValidationError& err : errors_) {
        arr.push_back(err.toJson());
    }
    return arr;
}

Ruleset::ErrorList Ruleset::ErrorList::fromJson(const nlohmann::json& j) {
    ErrorList list;
    if (j.is_array()) {
        for (const auto& elem : j) {
            list.add(ValidationError::fromJson(elem));
        }
    }
    return list;
}

// ============================================================================
// Ruleset lifecycle
// ============================================================================

Ruleset::Ruleset() {
    ensureStage1RuntimeHooksOnce();
}

Ruleset::Ruleset(const Ruleset& other)
    : folderLocation(other.folderLocation),
      name(other.name),
      mods(other.mods),
      beliefs(other.beliefs),
      buildings(other.buildings),
      difficulties(other.difficulties),
      eras(other.eras),
      speeds(other.speeds),
      globalUniques(other.globalUniques),
      nations(other.nations),
      policies(other.policies),
      policyBranches(other.policyBranches),
      religions(other.religions),
      ruinRewards(other.ruinRewards),
      quests(other.quests),
      specialists(other.specialists),
      technologies(other.technologies),
      techColumns(other.techColumns),
      terrains(other.terrains),
      tileImprovements(other.tileImprovements),
      tileResources(other.tileResources),
      tutorials(other.tutorials),
      units(other.units),
      unitPromotions(other.unitPromotions),
      unitNameGroups(other.unitNameGroups),
      unitTypes(other.unitTypes),
      victories(other.victories),
      cityStateTypes(other.cityStateTypes),
      personalities(other.personalities),
      events(other.events),
      modOptions(other.modOptions),
      cache_() {
    ensureStage1RuntimeHooksOnce();
    rebindInternalPointers();
}

Ruleset& Ruleset::operator=(const Ruleset& other) {
    if (this == &other) {
        return *this;
    }
    folderLocation = other.folderLocation;
    name = other.name;
    mods = other.mods;
    beliefs = other.beliefs;
    buildings = other.buildings;
    difficulties = other.difficulties;
    eras = other.eras;
    speeds = other.speeds;
    globalUniques = other.globalUniques;
    nations = other.nations;
    policies = other.policies;
    policyBranches = other.policyBranches;
    religions = other.religions;
    ruinRewards = other.ruinRewards;
    quests = other.quests;
    specialists = other.specialists;
    technologies = other.technologies;
    techColumns = other.techColumns;
    terrains = other.terrains;
    tileImprovements = other.tileImprovements;
    tileResources = other.tileResources;
    tutorials = other.tutorials;
    units = other.units;
    unitPromotions = other.unitPromotions;
    unitNameGroups = other.unitNameGroups;
    unitTypes = other.unitTypes;
    victories = other.victories;
    cityStateTypes = other.cityStateTypes;
    personalities = other.personalities;
    events = other.events;
    modOptions = other.modOptions;
    cache_.clear();
    rebindInternalPointers();
    return *this;
}

Ruleset::Ruleset(Ruleset&& other) noexcept
    : folderLocation(std::move(other.folderLocation)),
      name(std::move(other.name)),
      mods(std::move(other.mods)),
      beliefs(std::move(other.beliefs)),
      buildings(std::move(other.buildings)),
      difficulties(std::move(other.difficulties)),
      eras(std::move(other.eras)),
      speeds(std::move(other.speeds)),
      globalUniques(std::move(other.globalUniques)),
      nations(std::move(other.nations)),
      policies(std::move(other.policies)),
      policyBranches(std::move(other.policyBranches)),
      religions(std::move(other.religions)),
      ruinRewards(std::move(other.ruinRewards)),
      quests(std::move(other.quests)),
      specialists(std::move(other.specialists)),
      technologies(std::move(other.technologies)),
      techColumns(std::move(other.techColumns)),
      terrains(std::move(other.terrains)),
      tileImprovements(std::move(other.tileImprovements)),
      tileResources(std::move(other.tileResources)),
      tutorials(std::move(other.tutorials)),
      units(std::move(other.units)),
      unitPromotions(std::move(other.unitPromotions)),
      unitNameGroups(std::move(other.unitNameGroups)),
      unitTypes(std::move(other.unitTypes)),
      victories(std::move(other.victories)),
      cityStateTypes(std::move(other.cityStateTypes)),
      personalities(std::move(other.personalities)),
      events(std::move(other.events)),
      modOptions(std::move(other.modOptions)),
      cache_() {
    other.cache_.clear();
    rebindInternalPointers();
}

Ruleset& Ruleset::operator=(Ruleset&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    folderLocation = std::move(other.folderLocation);
    name = std::move(other.name);
    mods = std::move(other.mods);
    beliefs = std::move(other.beliefs);
    buildings = std::move(other.buildings);
    difficulties = std::move(other.difficulties);
    eras = std::move(other.eras);
    speeds = std::move(other.speeds);
    globalUniques = std::move(other.globalUniques);
    nations = std::move(other.nations);
    policies = std::move(other.policies);
    policyBranches = std::move(other.policyBranches);
    religions = std::move(other.religions);
    ruinRewards = std::move(other.ruinRewards);
    quests = std::move(other.quests);
    specialists = std::move(other.specialists);
    technologies = std::move(other.technologies);
    techColumns = std::move(other.techColumns);
    terrains = std::move(other.terrains);
    tileImprovements = std::move(other.tileImprovements);
    tileResources = std::move(other.tileResources);
    tutorials = std::move(other.tutorials);
    units = std::move(other.units);
    unitPromotions = std::move(other.unitPromotions);
    unitNameGroups = std::move(other.unitNameGroups);
    unitTypes = std::move(other.unitTypes);
    victories = std::move(other.victories);
    cityStateTypes = std::move(other.cityStateTypes);
    personalities = std::move(other.personalities);
    events = std::move(other.events);
    modOptions = std::move(other.modOptions);
    cache_.clear();
    other.cache_.clear();
    rebindInternalPointers();
    return *this;
}

void Ruleset::rebindInternalPointers() {
    for (auto& [resName, resource] : tileResources) {
        (void)resName;
        if (resource.getRuleset() != nullptr) {
            resource.setTransients(*this);
        }
    }
    for (auto& [bName, building] : buildings) {
        (void)bName;
        if (building.ruleset != nullptr) {
            building.setRuleset(this);
        }
    }
    for (auto& [uName, baseUnit] : units) {
        (void)uName;
        if (baseUnit.hasRuleset() && unitTypes.contains(baseUnit.unitType)) {
            baseUnit.setRuleset(*this);
        }
    }
}

// ============================================================================
// Lazily cached views
// ============================================================================

const std::vector<const unit::BaseUnit*>& Ruleset::greatGeneralUnits() const {
    if (!cache_.greatGeneralUnits.has_value()) {
        std::vector<const unit::BaseUnit*> result;
        for (const auto& [unitName, baseUnit] : units) {
            (void)unitName;
            if (baseUnit.hasUnique(unique::UniqueType::GreatPersonFromCombat,
                                   unique::GameContext::ignoreConditionalsContext())) {
                result.push_back(&baseUnit);
            }
        }
        cache_.greatGeneralUnits = std::move(result);
    }
    return *cache_.greatGeneralUnits;
}

const std::vector<const tile::TileImprovement*>& Ruleset::tileRemovals() const {
    if (!cache_.tileRemovals.has_value()) {
        std::vector<const tile::TileImprovement*> result;
        for (const auto& [impName, imp] : tileImprovements) {
            (void)impName;
            if (gdx::str::startsWith(imp.name, kConstantsRemovePrefix)) {
                result.push_back(&imp);
            }
        }
        cache_.tileRemovals = std::move(result);
    }
    return *cache_.tileRemovals;
}

const std::vector<const tile::TileImprovement*>& Ruleset::nonRoadTileRemovals() const {
    if (!cache_.nonRoadTileRemovals.has_value()) {
        std::vector<const tile::TileImprovement*> result;
        for (const tile::TileImprovement* imp : tileRemovals()) {
            if (imp != nullptr && imp->name != kRemoveRoadAction &&
                imp->name != kRemoveRailroadAction) {
                result.push_back(imp);
            }
        }
        cache_.nonRoadTileRemovals = std::move(result);
    }
    return *cache_.nonRoadTileRemovals;
}

const gdx::OrderedSet<int>& Ruleset::allHappinessLevelsThatAffectUniques() const {
    if (!cache_.allHappinessLevelsThatAffectUniques.has_value()) {
        gdx::OrderedSet<int> levels;
        for (const unique::Unique& uniqueObj : allUniques()) {
            for (const unique::Unique& conditional : uniqueObj.modifiers) {
                if (!conditional.type.has_value()) {
                    continue;
                }
                const unique::UniqueType cType = *conditional.type;
                if (cType == unique::UniqueType::ConditionalWhenBelowAmountStatResource &&
                    conditional.params.size() >= 2 && conditional.params[1] == "Happiness") {
                    if (const auto val = gdx::str::toIntOrNull(conditional.params[0])) {
                        levels.insert(*val);
                    }
                } else if (cType == unique::UniqueType::ConditionalWhenAboveAmountStatResource &&
                           conditional.params.size() >= 2 && conditional.params[1] == "Happiness") {
                    if (const auto val = gdx::str::toIntOrNull(conditional.params[0])) {
                        levels.insert(*val);
                    }
                } else if (cType == unique::UniqueType::ConditionalWhenBetweenStatResource &&
                           conditional.params.size() >= 3 && conditional.params[2] == "Happiness") {
                    if (const auto low = gdx::str::toIntOrNull(conditional.params[0])) {
                        levels.insert(*low);
                    }
                    if (const auto high = gdx::str::toIntOrNull(conditional.params[1])) {
                        levels.insert(*high + 1);
                    }
                } else if (cType == unique::UniqueType::ConditionalHappy) {
                    levels.insert(0);
                }
            }
        }
        cache_.allHappinessLevelsThatAffectUniques = std::move(levels);
    }
    return *cache_.allHappinessLevelsThatAffectUniques;
}

const tile::TileImprovement* Ruleset::roadImprovement() const {
    if (!cache_.hasRoadImprovement) {
        cache_.roadImprovement = tileImprovements.getPtr(std::string(kRoadImprovementName));
        cache_.hasRoadImprovement = true;
    }
    return cache_.roadImprovement;
}

const tile::TileImprovement* Ruleset::railroadImprovement() const {
    if (!cache_.hasRailroadImprovement) {
        cache_.railroadImprovement = tileImprovements.getPtr(std::string(kRailroadImprovementName));
        cache_.hasRailroadImprovement = true;
    }
    return cache_.railroadImprovement;
}

const gdx::OrderedSet<unique::UniqueType>& Ruleset::resourceLocalUniqueTypes() const {
    if (!cache_.resourceLocalUniqueTypes.has_value()) {
        gdx::OrderedSet<unique::UniqueType> types;
        for (const auto& [resName, resource] : tileResources) {
            (void)resName;
            for (const unique::Unique& uniqueObj : resource.uniqueObjects()) {
                if (uniqueObj.isLocalEffect && uniqueObj.type.has_value()) {
                    types.insert(*uniqueObj.type);
                }
            }
        }
        cache_.resourceLocalUniqueTypes = std::move(types);
    }
    return *cache_.resourceLocalUniqueTypes;
}

void Ruleset::invalidateCaches() const noexcept {
    cache_.clear();
}

const unique::UniqueMap& Ruleset::allUniquesMap() const {
    if (!cache_.allUniquesMap.has_value()) {
        cache_.allUniquesMap.emplace(allUniques());
    }
    return *cache_.allUniquesMap;
}

// ============================================================================
// Core methods
// ============================================================================

Ruleset Ruleset::clone() const {
    Ruleset newRuleset;
    newRuleset.add(*this);
    // Make sure the clone is recognizable - e.g. startNewGame fallback when a base mod was removed.
    newRuleset.name = name;
    newRuleset.modOptions.isBaseRuleset = modOptions.isBaseRuleset;
    return newRuleset;
}

const stats::GameResource* Ruleset::getGameResource(std::string_view resourceName) const {
    if (const auto stat = stats::StatUtil::safeValueOf(resourceName)) {
        return &stats::GameResource::fromStat(*stat);
    }
    if (const auto subStat = stats::SubStatUtil::safeValueOf(resourceName)) {
        return &stats::GameResource::fromSubStat(*subStat);
    }
    return tileResources.getPtr(std::string(resourceName));
}

std::vector<const Victory*> Ruleset::selectableVictories() const {
    std::vector<const Victory*> result;
    result.reserve(victories.size());
    for (const auto& [vName, victory] : victories) {
        (void)vName;
        if (!victory.hasUnique(unique::UniqueType::WillNotBeChosenForNewGames)) {
            result.push_back(&victory);
        }
    }
    return result;
}

void Ruleset::add(const Ruleset& ruleset) {
    ensureStage1RuntimeHooksOnce();

    selectiveRemoveMap(beliefs, ruleset.modOptions.beliefsToRemove,
                       [](const Belief& b, const std::string& filter) {
                           return b.matchesFilter(filter);
                       });
    putAllMap(beliefs, ruleset.beliefs);

    selectiveRemoveMap(buildings, ruleset.modOptions.buildingsToRemove,
                       [](const Building& b, const std::string& filter) {
                           return b.matchesFilter(filter);
                       });
    putAllMap(buildings, ruleset.buildings);

    selectiveRemoveByName(difficulties, ruleset.modOptions.difficultiesToRemove);
    putAllMap(difficulties, ruleset.difficulties);

    putAllMap(eras, ruleset.eras);

    selectiveRemoveByName(speeds, ruleset.modOptions.speedsToRemove);
    putAllMap(speeds, ruleset.speeds);

    globalUniques = GlobalUniques::combine(globalUniques, {&ruleset.globalUniques});

    selectiveRemoveMap(nations, ruleset.modOptions.nationsToRemove,
                       [](const nation::Nation& n, const std::string& filter) {
                           return n.matchesFilter(filter);
                       });
    putAllMap(nations, ruleset.nations);

    mergePolicies(ruleset);

    selectiveRemoveByName(quests, ruleset.modOptions.questsToRemove);
    putAllMap(quests, ruleset.quests);

    // Remove associated Religions, including when they are favored by Nations.
    if (!ruleset.modOptions.religionsToRemove.empty()) {
        religions.erase(std::remove_if(religions.begin(), religions.end(),
                                       [&](const std::string& rel) {
                                           return ruleset.modOptions.religionsToRemove.contains(rel);
                                       }),
                        religions.end());
    }
    religions.insert(religions.end(), ruleset.religions.begin(), ruleset.religions.end());
    for (auto& [nName, nation] : nations) {
        (void)nName;
        if (nation.favoredReligion.has_value() &&
            !gdx::contains(religions, *nation.favoredReligion)) {
            nation.favoredReligion.reset();
        }
    }

    selectiveRemoveByName(ruinRewards, ruleset.modOptions.ruinRewardsToRemove);
    putAllMap(ruinRewards, ruleset.ruinRewards);

    selectiveRemoveByName(specialists, ruleset.modOptions.specialistsToRemove);
    putAllMap(specialists, ruleset.specialists);

    mergeTechnologies(ruleset);

    selectiveRemoveMap(terrains, ruleset.modOptions.terrainsToRemove,
                       [](const tile::Terrain& t, const std::string& filter) {
                           return t.matchesFilter(filter);
                       });
    putAllMap(terrains, ruleset.terrains);

    selectiveRemoveMap(tileImprovements, ruleset.modOptions.improvementsToRemove,
                       [](const tile::TileImprovement& imp, const std::string& filter) {
                           return imp.matchesFilter(filter);
                       });
    putAllMap(tileImprovements, ruleset.tileImprovements);

    selectiveRemoveMap(tileResources, ruleset.modOptions.resourcesToRemove,
                       [](const tile::TileResource& res, const std::string& filter) {
                           return res.matchesFilter(filter);
                       });
    putAllMap(tileResources, ruleset.tileResources);

    selectiveRemoveByName(tutorials, ruleset.modOptions.tutorialsToRemove);
    putAllMap(tutorials, ruleset.tutorials);

    selectiveRemoveMap(unitTypes, ruleset.modOptions.unitTypesToRemove,
                       [](const unit::UnitType& ut, const std::string& filter) {
                           return ut.matchesFilter(filter);
                       });
    putAllMap(unitTypes, ruleset.unitTypes);

    selectiveRemoveByName(victories, ruleset.modOptions.victoriesToRemove);
    putAllMap(victories, ruleset.victories);

    selectiveRemoveByName(cityStateTypes, ruleset.modOptions.cityStateTypesToRemove);
    putAllMap(cityStateTypes, ruleset.cityStateTypes);

    selectiveRemoveMap(units, ruleset.modOptions.unitsToRemove,
                       [this](unit::BaseUnit& u, const std::string& filter) {
                           u.setRuleset(*this);
                           return u.matchesFilter(filter);
                       });
    putAllMap(units, ruleset.units);

    selectiveRemoveByName(personalities, ruleset.modOptions.personalitiesToRemove);
    putAllMap(personalities, ruleset.personalities);

    selectiveRemoveByName(events, ruleset.modOptions.eventsToRemove);
    putAllMap(events, ruleset.events);

    selectiveRemoveByName(unitPromotions, ruleset.modOptions.unitPromotionsToRemove);
    putAllMap(unitPromotions, ruleset.unitPromotions);

    selectiveRemoveByName(unitNameGroups, ruleset.modOptions.unitNameGroupsToRemove);
    putAllMap(unitNameGroups, ruleset.unitNameGroups);

    modOptions.uniques.insert(modOptions.uniques.end(),
                              ruleset.modOptions.uniques.begin(),
                              ruleset.modOptions.uniques.end());
    modOptions.invalidateUniqueCaches();
    modOptions.constants.merge(ruleset.modOptions.constants);

    for (const std::string& modName : ruleset.mods) {
        mods.insert(modName);
    }

    rebindInternalPointers();
    invalidateCaches();
}

void Ruleset::mergePolicies(const Ruleset& ruleset) {
    const bool noRemovals = ruleset.modOptions.policiesToRemove.empty() &&
                            ruleset.modOptions.policyBranchesToRemove.empty();
    if (noRemovals && ruleset.policies.empty() && ruleset.policyBranches.empty()) {
        return;
    }

    // We must remove all policies from a policy branch (as well as the branch opener itself)
    // otherwise we have policies that cannot be picked but are still considered "available".
    auto removePolicyBranch = [this](const std::shared_ptr<PolicyBranch>& policyBranch) {
        if (!policyBranch) {
            return;
        }
        policyBranches.erase(policyBranch->name);
        policies.erase(policyBranch->name);
        for (const Policy& policy : policyBranch->policies) {
            policies.erase(policy.name);
        }
    };

    if (!ruleset.modOptions.policyBranchesToRemove.empty()) {
        std::vector<std::shared_ptr<PolicyBranch>> branchesToRemove;
        std::unordered_set<std::string> seenNames;
        for (const std::string& branchFilter : ruleset.modOptions.policyBranchesToRemove) {
            for (const auto& [branchName, branchPtr] : policyBranches) {
                if (branchPtr && branchPtr->matchesFilter(branchFilter) &&
                    seenNames.insert(branchName).second) {
                    branchesToRemove.push_back(branchPtr);
                }
            }
        }
        for (const auto& branchPtr : branchesToRemove) {
            removePolicyBranch(branchPtr);
        }
    }

    if (!ruleset.policyBranches.empty()) {
        std::vector<std::shared_ptr<PolicyBranch>> overriddenBranches;
        for (const auto& [branchName, branchPtr] : policyBranches) {
            if (ruleset.policyBranches.contains(branchName)) {
                overriddenBranches.push_back(branchPtr);
            }
        }
        for (const auto& branchPtr : overriddenBranches) {
            removePolicyBranch(branchPtr);
        }
    }

    if (!ruleset.modOptions.policiesToRemove.empty()) {
        // Remove matching entries from `policies`.
        selectiveRemoveMap(policies, ruleset.modOptions.policiesToRemove,
                           [](const std::shared_ptr<Policy>& p, const std::string& filter) {
                               return p != nullptr && p->matchesFilter(filter);
                           });

        // Remove matching child policies from existing policy branches without mutating
        // shared PolicyBranch instances owned by source rulesets.
        std::vector<std::string> branchKeys = policyBranches.keys();
        for (const std::string& branchKey : branchKeys) {
            auto* slotPtr = policyBranches.getPtr(branchKey);
            if (slotPtr == nullptr || !(*slotPtr)) {
                continue;
            }
            const std::shared_ptr<PolicyBranch>& existingBranch = *slotPtr;
            bool anyChildRemoved = false;
            for (const Policy& child : existingBranch->policies) {
                for (const std::string& filter : ruleset.modOptions.policiesToRemove) {
                    if (child.matchesFilter(filter)) {
                        anyChildRemoved = true;
                        break;
                    }
                }
                if (anyChildRemoved) {
                    break;
                }
            }
            if (!anyChildRemoved) {
                continue;
            }

            std::shared_ptr<PolicyBranch> clonedBranch =
                clonePolicyBranchWithReboundPointers(*existingBranch);
            clonedBranch->policies.erase(
                std::remove_if(clonedBranch->policies.begin(), clonedBranch->policies.end(),
                               [&](const Policy& child) {
                                   for (const std::string& filter :
                                        ruleset.modOptions.policiesToRemove) {
                                       if (child.matchesFilter(filter)) {
                                           return true;
                                       }
                                   }
                                   return false;
                               }),
                clonedBranch->policies.end());
            clonedBranch->bindBranchPointers();

            policyBranches.insertOrAssign(branchKey, clonedBranch);
            if (policies.contains(clonedBranch->name)) {
                policies.insertOrAssign(clonedBranch->name, clonedBranch);
            }
            for (Policy& child : clonedBranch->policies) {
                if (policies.contains(child.name)) {
                    policies.insertOrAssign(child.name,
                                            std::shared_ptr<Policy>(clonedBranch, &child));
                }
            }
        }
    }

    for (const auto& [branchName, branchPtr] : ruleset.policyBranches) {
        policyBranches.insertOrAssign(branchName, branchPtr);
    }

    for (const auto& [policyName, policyPtr] : ruleset.policies) {
        policies.insertOrAssign(policyName, policyPtr);
    }
}

void Ruleset::mergeTechnologies(const Ruleset& ruleset) {
    // Ensure we are not modifying a mod ruleset directly.
    if (folderLocation.has_value()) {
        throw std::logic_error("Cannot merge technologies into a loaded mod ruleset directly");
    }
    // Ensure existing techColumns are correctly numbered (dense, increasing, 0-based).
    for (std::size_t idx = 0; idx < techColumns.size(); ++idx) {
        if (!techColumns[idx] || techColumns[idx]->columnNumber != static_cast<int>(idx)) {
            throw std::logic_error(
                "Existing techColumns must be dense, increasing, and 0-based before merging");
        }
    }

    const gdx::OrderedSet<std::string>& removals = ruleset.modOptions.techsToRemove;
    if (removals.empty() && ruleset.technologies.empty()) {
        return;
    }

    // Incoming columns need to be ordered by columnNumber, but may have gaps and need not start at 0.
    std::vector<std::shared_ptr<tech::TechColumn>> incomingCols;
    incomingCols.reserve(ruleset.techColumns.size());
    for (const auto& colPtr : ruleset.techColumns) {
        if (colPtr) {
            incomingCols.push_back(colPtr);
        }
    }
    std::stable_sort(incomingCols.begin(), incomingCols.end(),
                     [](const std::shared_ptr<tech::TechColumn>& lhs,
                        const std::shared_ptr<tech::TechColumn>& rhs) {
                         return lhs->columnNumber < rhs->columnNumber;
                     });

    // Builds a new column that owns clones of `techList` (also registered in `technologies`).
    // `props` supplies era and costs.
    auto deriveColumn =
        [this](int columnNumberValue,
               const std::vector<std::shared_ptr<tech::Technology>>& techList,
               const tech::TechColumn& props) -> std::shared_ptr<tech::TechColumn> {
        auto newColumn = std::make_shared<tech::TechColumn>();
        newColumn->columnNumber = columnNumberValue;
        newColumn->era = props.era;
        newColumn->techCost = props.techCost;
        newColumn->buildingCost = props.buildingCost;
        newColumn->wonderCost = props.wonderCost;
        newColumn->techs.reserve(techList.size());
        for (const auto& techPtr : techList) {
            if (!techPtr) {
                continue;
            }
            auto clonedTech = cloneTechWithoutColumn(*techPtr);
            clonedTech->column = newColumn.get();
            newColumn->techs.push_back(clonedTech);
            technologies.insertOrAssign(clonedTech->name, clonedTech);
        }
        return newColumn;
    };

    // Reuse the instance if it is already in the right place.
    auto columnAtPosition =
        [&deriveColumn](const std::shared_ptr<tech::TechColumn>& col,
                        int position) -> std::shared_ptr<tech::TechColumn> {
        if (col->columnNumber == position) {
            return col;
        }
        return deriveColumn(position, col->techs, *col);
    };

    // Drop techs that are removed or superseded by the incoming mod.
    // Only columns that actually lose techs are copied; columns left empty disappear.
    selectiveRemoveMap(technologies, removals,
                       [](const std::shared_ptr<tech::Technology>& techPtr,
                          const std::string& filter) {
                           return techPtr != nullptr && techPtr->matchesFilter(filter);
                       });

    std::vector<std::shared_ptr<tech::TechColumn>> existingCols;
    existingCols.reserve(techColumns.size());
    for (const auto& column : techColumns) {
        if (!column) {
            continue;
        }
        std::vector<std::shared_ptr<tech::Technology>> kept;
        kept.reserve(column->techs.size());
        for (const auto& techPtr : column->techs) {
            if (techPtr && technologies.contains(techPtr->name) &&
                !ruleset.technologies.contains(techPtr->name)) {
                kept.push_back(techPtr);
            }
        }
        if (kept.size() == column->techs.size()) {
            existingCols.push_back(column);
        } else if (!kept.empty()) {
            existingCols.push_back(deriveColumn(column->columnNumber, kept, *column));
        }
    }

    // Add new techs (replaces superseded entries by name).
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        technologies.insertOrAssign(techName, techPtr);
    }

    // Merge both column lists in columnNumber order. The output position becomes the new
    // columnNumber, so the result is dense, increasing, and 0-based again.
    std::vector<std::shared_ptr<tech::TechColumn>> resultCols;
    resultCols.reserve(existingCols.size() + incomingCols.size());
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < existingCols.size() || j < incomingCols.size()) {
        const int position = static_cast<int>(resultCols.size());
        const auto& a = (i < existingCols.size()) ? existingCols[i] : nullptr;
        const auto& b = (j < incomingCols.size()) ? incomingCols[j] : nullptr;
        if (!a && !b) {
            break;
        }
        if (!b || (a && a->columnNumber < b->columnNumber)) {
            resultCols.push_back(columnAtPosition(a, position));
            ++i;
        } else if (!a || b->columnNumber < a->columnNumber) {
            resultCols.push_back(columnAtPosition(b, position));
            ++j;
        } else {
            // Same columnNumber: merge, incoming mod's era and costs win.
            std::vector<std::shared_ptr<tech::Technology>> combinedTechs;
            combinedTechs.reserve(a->techs.size() + b->techs.size());
            combinedTechs.insert(combinedTechs.end(), a->techs.begin(), a->techs.end());
            combinedTechs.insert(combinedTechs.end(), b->techs.begin(), b->techs.end());
            resultCols.push_back(deriveColumn(position, combinedTechs, *b));
            ++i;
            ++j;
        }
    }

    // Invariant checks mirroring Ruleset.kt lines 446-448:
    // Every tech is in exactly one column, and column and map agree on the instances.
    std::size_t totalColumnTechs = 0;
    for (const auto& col : resultCols) {
        totalColumnTechs += col->techs.size();
        for (const auto& techPtr : col->techs) {
            const auto* mapSlot = technologies.getPtr(techPtr->name);
            if (techPtr->column != col.get() || mapSlot == nullptr ||
                mapSlot->get() != techPtr.get()) {
                throw std::logic_error(
                    "Inconsistent technology/column back-references after mergeTechnologies");
            }
        }
    }
    if (totalColumnTechs != technologies.size()) {
        throw std::logic_error(
            "Total tech count in techColumns does not match technologies map size");
    }

    techColumns = std::move(resultCols);
}

void Ruleset::clear() {
    beliefs.clear();
    buildings.clear();
    difficulties.clear();
    eras.clear();
    speeds.clear();
    globalUniques = GlobalUniques();
    mods.clear();
    nations.clear();
    policies.clear();
    policyBranches.clear();
    quests.clear();
    religions.clear();
    ruinRewards.clear();
    specialists.clear();
    technologies.clear();
    techColumns.clear();
    terrains.clear();
    tileImprovements.clear();
    tileResources.clear();
    tutorials.clear();
    unitPromotions.clear();
    unitNameGroups.clear();
    units.clear();
    unitTypes.clear();
    victories.clear();
    cityStateTypes.clear();
    personalities.clear();
    events.clear();
    invalidateCaches();
}

std::vector<const IRulesetObject*> Ruleset::allRulesetObjects() const {
    std::vector<const IRulesetObject*> out;
    for (RulesetFile file : RulesetFileUtil::entries()) {
        auto items = RulesetFileUtil::getRulesetObjects(file, *this);
        out.insert(out.end(), items.begin(), items.end());
    }
    return out;
}

std::vector<unique::Unique> Ruleset::allUniques() const {
    std::vector<unique::Unique> out;
    for (RulesetFile file : RulesetFileUtil::entries()) {
        auto items = RulesetFileUtil::getUniques(file, *this);
        out.insert(out.end(), std::make_move_iterator(items.begin()),
                   std::make_move_iterator(items.end()));
    }
    return out;
}

std::vector<RulesetName> Ruleset::allNames() const {
    std::vector<RulesetName> out;
    for (RulesetFile file : RulesetFileUtil::entries()) {
        for (RulesetName& entry : RulesetFileUtil::getNames(file, *this)) {
            if (!entry.name.empty()) {
                out.push_back(std::move(entry));
            }
        }
    }
    return out;
}

std::vector<const IRulesetObject*> Ruleset::allICivilopediaText() const {
    return allRulesetObjects();
}

std::vector<const unique::Unique*> Ruleset::getMatchingUniques(
    unique::UniqueType uniqueType,
    const unique::GameContext& state) const {
    return allUniquesMap().getMatchingUniques(uniqueType, state);
}

std::vector<const unique::Unique*> Ruleset::getMatchingTagUniques(
    std::string_view uniqueTag,
    const unique::GameContext& state) const {
    return allUniquesMap().getMatchingTagUniques(uniqueTag, state);
}

bool Ruleset::hasUnique(unique::UniqueType uniqueType, const unique::GameContext& state) const {
    return allUniquesMap().hasMatchingUnique(uniqueType, state);
}

void Ruleset::load(const gdx::FileHandle& folderHandle, bool printOutput) {
    ensureStage1RuntimeHooksOnce();
    const auto hooks = currentRulesetHooks();

    auto fileFor = [&folderHandle](RulesetFile file) {
        return folderHandle.child(RulesetFileUtil::filename(file));
    };

    // Note: Most files are loaded using createHashmapFromJsonArray, which sets originRuleset
    // automatically. For other files containing IRulesetObjects we set it manually (e.g. Techs).
    const gdx::FileHandle modOptionsFile = fileFor(RulesetFile::ModOptions);
    if (modOptionsFile.exists()) {
        try {
            const nlohmann::json modOptionsJson = parseRulesetJsonFile(modOptionsFile);
            modOptions = ModOptions::fromJson(modOptionsJson);
            if (hooks.updateModOptionsDeprecations) {
                hooks.updateModOptionsDeprecations(modOptions);
            }
        } catch (const std::exception& ex) {
            utils::Log::error("Failed to get modOptions from json file; Mod name: " + name +
                                  ", folder: " + folderHandle.path(),
                              ex);
        }
    }

    const gdx::FileHandle techFile = fileFor(RulesetFile::Techs);
    if (techFile.exists()) {
        const nlohmann::json techArr = parseRulesetJsonArrayFile(techFile);
        for (const nlohmann::json& colJson : techArr) {
            auto techColumn = std::make_shared<tech::TechColumn>(tech::TechColumn::fromJson(colJson));
            techColumns.push_back(techColumn);
            for (const auto& techPtr : techColumn->techs) {
                if (!techPtr) {
                    continue;
                }
                if (techPtr->cost == 0) {
                    techPtr->cost = techColumn->techCost;
                }
                techPtr->column = techColumn.get();
                techPtr->originRuleset = name;
                technologies.insertOrAssign(techPtr->name, techPtr);
            }
        }
    }

    const gdx::FileHandle buildingsFile = fileFor(RulesetFile::Buildings);
    if (buildingsFile.exists()) {
        putAllMap(buildings, createHashmapFromJsonArray<Building>(
                                 parseRulesetJsonArrayFile(buildingsFile), name, "Building"));
    }

    const gdx::FileHandle terrainsFile = fileFor(RulesetFile::Terrains);
    if (terrainsFile.exists()) {
        putAllMap(terrains, createHashmapFromJsonArray<tile::Terrain>(
                                parseRulesetJsonArrayFile(terrainsFile), name, "Terrain"));
        for (auto& [tName, terrain] : terrains) {
            (void)tName;
            terrain.originRuleset = name;
            terrain.setTransients();
        }
    }

    const gdx::FileHandle resourcesFile = fileFor(RulesetFile::TileResources);
    if (resourcesFile.exists()) {
        putAllMap(tileResources, createHashmapFromJsonArray<tile::TileResource>(
                                     parseRulesetJsonArrayFile(resourcesFile), name, "TileResource"));
    }

    const gdx::FileHandle improvementsFile = fileFor(RulesetFile::TileImprovements);
    if (improvementsFile.exists()) {
        putAllMap(tileImprovements,
                  createHashmapFromJsonArray<tile::TileImprovement>(
                      parseRulesetJsonArrayFile(improvementsFile), name, "TileImprovement"));
    }

    const gdx::FileHandle erasFile = fileFor(RulesetFile::Eras);
    if (erasFile.exists()) {
        putAllMap(eras, createHashmapFromJsonArray<tech::Era>(
                            parseRulesetJsonArrayFile(erasFile), name, "Era"));
    }
    int eraIndex = 0;
    for (auto& [eName, era] : eras) {
        (void)eName;
        era.eraNumber = eraIndex++;
    }

    const gdx::FileHandle speedsFile = fileFor(RulesetFile::Speeds);
    if (speedsFile.exists()) {
        putAllMap(speeds, createHashmapFromJsonArray<Speed>(
                              parseRulesetJsonArrayFile(speedsFile), name, "Speed"));
    }

    const gdx::FileHandle unitTypesFile = fileFor(RulesetFile::UnitTypes);
    if (unitTypesFile.exists()) {
        putAllMap(unitTypes, createHashmapFromJsonArray<unit::UnitType>(
                                 parseRulesetJsonArrayFile(unitTypesFile), name, "UnitType"));
    }

    const gdx::FileHandle unitsFile = fileFor(RulesetFile::Units);
    if (unitsFile.exists()) {
        putAllMap(units, createHashmapFromJsonArray<unit::BaseUnit>(
                             parseRulesetJsonArrayFile(unitsFile), name, "BaseUnit"));
    }

    const gdx::FileHandle promotionsFile = fileFor(RulesetFile::UnitPromotions);
    if (promotionsFile.exists()) {
        putAllMap(unitPromotions, createHashmapFromJsonArray<unit::Promotion>(
                                      parseRulesetJsonArrayFile(promotionsFile), name, "Promotion"));
    }

    const gdx::FileHandle unitNameGroupsFile = fileFor(RulesetFile::UnitNameGroup);
    if (unitNameGroupsFile.exists()) {
        putAllMap(unitNameGroups,
                  createHashmapFromJsonArray<unit::UnitNameGroup>(
                      parseRulesetJsonArrayFile(unitNameGroupsFile), name, "UnitNameGroup"));
    }

    const gdx::FileHandle questsFile = fileFor(RulesetFile::Quests);
    if (questsFile.exists()) {
        putAllMap(quests, createHashmapFromJsonArray<Quest>(
                              parseRulesetJsonArrayFile(questsFile), name, "Quest"));
    }

    const gdx::FileHandle specialistsFile = fileFor(RulesetFile::Specialists);
    if (specialistsFile.exists()) {
        putAllMap(specialists, createHashmapFromJsonArray<Specialist>(
                                   parseRulesetJsonArrayFile(specialistsFile), name, "Specialist"));
    }

    const gdx::FileHandle policiesFile = fileFor(RulesetFile::Policies);
    if (policiesFile.exists()) {
        const nlohmann::json policiesArr = parseRulesetJsonArrayFile(policiesFile);
        for (const nlohmann::json& branchJson : policiesArr) {
            auto branch = std::make_shared<PolicyBranch>(PolicyBranch::fromJson(branchJson));
            const bool hasNameField =
                branchJson.is_object() && branchJson.contains("name") && branchJson["name"].is_string();
            if (!hasNameField && branch->name.empty()) {
                throw std::runtime_error("PolicyBranch is missing a name!");
            }
            branch->originRuleset = name;
            policyBranches.insertOrAssign(branch->name, branch);
        }

        for (auto& [branchName, branch] : policyBranches) {
            (void)branchName;
            if (!branch) {
                continue;
            }
            // Setup this branch.
            branch->requiredPolicies = std::vector<std::string>{};
            branch->branch = branch.get();
            for (const auto& [vName, victoryType] : victories) {
                (void)vName;
                if (!branch->priorities.contains(victoryType.name)) {
                    branch->priorities.insertOrAssign(victoryType.name, 0);
                }
            }
            policies.insertOrAssign(branch->name, branch);

            // Append child policies of this branch.
            for (std::size_t idx = 0; idx < branch->policies.size(); ++idx) {
                Policy& policy = branch->policies[idx];
                policy.branch = branch.get();
                policy.originRuleset = name;
                if (!policy.requiredPolicies.has_value()) {
                    policy.requiredPolicies = std::vector<std::string>{branch->name};
                }

                const bool isLast = (idx + 1 == branch->policies.size());
                if (!isLast) {
                    // If mods override a previous policy's location, remove the conflicting policy
                    // so the policy picker screen does not softlock.
                    std::optional<std::string> conflictingName;
                    for (const auto& [existingKey, existingPtr] : policies) {
                        (void)existingKey;
                        if (existingPtr && existingPtr->branch != nullptr &&
                            existingPtr->branch->name == policy.branch->name &&
                            existingPtr->column == policy.column &&
                            existingPtr->row == policy.row) {
                            conflictingName = existingPtr->name;
                            break;
                        }
                    }
                    if (conflictingName.has_value()) {
                        policies.erase(*conflictingName);
                    }
                }
                policies.insertOrAssign(policy.name, std::shared_ptr<Policy>(branch, &policy));
            }

            // Set the finisher policy name (aliasing shared_ptr in `policies` observes this directly).
            if (!branch->policies.empty()) {
                Policy& finisher = branch->policies.back();
                finisher.name = branch->name + Policy::branchCompleteSuffix;
                finisher.invalidatePolicyBranchTypeCache();
            }
        }
    }

    const gdx::FileHandle beliefsFile = fileFor(RulesetFile::Beliefs);
    if (beliefsFile.exists()) {
        putAllMap(beliefs, createHashmapFromJsonArray<Belief>(
                               parseRulesetJsonArrayFile(beliefsFile), name, "Belief"));
    }

    const gdx::FileHandle religionsFile = fileFor(RulesetFile::Religions);
    if (religionsFile.exists()) {
        const nlohmann::json relArr = parseRulesetJsonArrayFile(religionsFile);
        for (const nlohmann::json& elem : relArr) {
            if (elem.is_string()) {
                religions.push_back(elem.get<std::string>());
            }
        }
    }

    const gdx::FileHandle ruinRewardsFile = fileFor(RulesetFile::Ruins);
    if (ruinRewardsFile.exists()) {
        putAllMap(ruinRewards, createHashmapFromJsonArray<RuinReward>(
                                   parseRulesetJsonArrayFile(ruinRewardsFile), name, "RuinReward"));
    }

    const gdx::FileHandle nationsFile = fileFor(RulesetFile::Nations);
    if (nationsFile.exists()) {
        putAllMap(nations, createHashmapFromJsonArray<nation::Nation>(
                               parseRulesetJsonArrayFile(nationsFile), name, "Nation"));
        for (auto& [nName, nation] : nations) {
            (void)nName;
            nation.setTransients();
        }
    }

    const gdx::FileHandle difficultiesFile = fileFor(RulesetFile::Difficulties);
    if (difficultiesFile.exists()) {
        putAllMap(difficulties,
                  createHashmapFromJsonArray<nation::Difficulty>(
                      parseRulesetJsonArrayFile(difficultiesFile), name, "Difficulty"));
    }

    const gdx::FileHandle globalUniquesFile = fileFor(RulesetFile::GlobalUniques);
    if (globalUniquesFile.exists()) {
        globalUniques = GlobalUniques::fromJson(parseRulesetJsonFile(globalUniquesFile));
        globalUniques.originRuleset = name;
    }

    const gdx::FileHandle victoryTypesFile = fileFor(RulesetFile::VictoryTypes);
    if (victoryTypesFile.exists()) {
        putAllMap(victories, createHashmapFromJsonArray<Victory>(
                                 parseRulesetJsonArrayFile(victoryTypesFile), name, "Victory"));
    }

    const gdx::FileHandle cityStateTypesFile = fileFor(RulesetFile::CityStateTypes);
    if (cityStateTypesFile.exists()) {
        putAllMap(cityStateTypes,
                  createHashmapFromJsonArray<nation::CityStateType>(
                      parseRulesetJsonArrayFile(cityStateTypesFile), name, "CityStateType"));
    }

    const gdx::FileHandle personalitiesFile = fileFor(RulesetFile::Personalities);
    if (personalitiesFile.exists()) {
        putAllMap(personalities,
                  createHashmapFromJsonArray<nation::Personality>(
                      parseRulesetJsonArrayFile(personalitiesFile), name, "Personality"));
    }

    const gdx::FileHandle eventsFile = fileFor(RulesetFile::Events);
    if (eventsFile.exists()) {
        putAllMap(events, createHashmapFromJsonArray<Event>(
                              parseRulesetJsonArrayFile(eventsFile), name, "Event"));
    }

    // Tutorials exist per built-in ruleset or mod, plus a global file loaded for base rulesets.
    if (modOptions.isBaseRuleset && gdx::Gdx::isInitialized()) {
        const gdx::FileHandle globalTutorialsFile =
            gdx::Gdx::files().internal("jsons").child(RulesetFileUtil::filename(RulesetFile::Tutorials));
        if (globalTutorialsFile.exists()) {
            putAllMap(tutorials,
                      createHashmapFromJsonArray<Tutorial>(
                          parseRulesetJsonArrayFile(globalTutorialsFile), name, "Tutorial"));
        }
    }

    const gdx::FileHandle tutorialsFile = fileFor(RulesetFile::Tutorials);
    if (tutorialsFile.exists()) {
        putAllMap(tutorials, createHashmapFromJsonArray<Tutorial>(
                                 parseRulesetJsonArrayFile(tutorialsFile), name, "Tutorial"));
    }

    // Add objects that might not be present in base ruleset mods, but are required.
    // Never look up Civ V - Vanilla from RulesetCache while loading Civ V - Vanilla itself.
    if (modOptions.isBaseRuleset &&
        name != metadata::fullName(metadata::BaseRuleset::Civ_V_Vanilla)) {
        std::optional<Ruleset> fallbackRulesetCache;
        auto getFallbackRuleset = [&]() -> const Ruleset& {
            if (!fallbackRulesetCache.has_value()) {
                fallbackRulesetCache = RulesetCache::instance().getVanillaRuleset();
            }
            return *fallbackRulesetCache;
        };

        if (unitTypes.empty()) {
            putAllMap(unitTypes, getFallbackRuleset().unitTypes);
        }

        if (!ruinRewardsFile.exists()) {
            putAllMap(ruinRewards, getFallbackRuleset().ruinRewards);
        }

        if (!globalUniquesFile.exists()) {
            globalUniques = getFallbackRuleset().globalUniques;
        }

        if (victories.empty()) {
            putAllMap(victories, getFallbackRuleset().victories);
        }

        if (speeds.empty()) {
            putAllMap(speeds, getFallbackRuleset().speeds);
        }

        if (difficulties.empty()) {
            putAllMap(difficulties, getFallbackRuleset().difficulties);
        }

        if (cityStateTypes.empty()) {
            for (const auto& [cstName, fallbackCst] : getFallbackRuleset().cityStateTypes) {
                (void)cstName;
                nation::CityStateType filtered;
                filtered.name = fallbackCst.name;
                filtered.color = fallbackCst.color;
                for (const std::string& u : fallbackCst.uniques) {
                    if (checkUniqueValid(unique::Unique(u))) {
                        filtered.uniques.push_back(u);
                    }
                }
                for (const std::string& u : fallbackCst.friendBonusUniques) {
                    if (checkUniqueValid(unique::Unique(u))) {
                        filtered.friendBonusUniques.push_back(u);
                    }
                }
                for (const std::string& u : fallbackCst.allyBonusUniques) {
                    if (checkUniqueValid(unique::Unique(u))) {
                        filtered.allyBonusUniques.push_back(u);
                    }
                }
                std::string cstKey = filtered.name;
                cityStateTypes.insertOrAssign(std::move(cstKey), std::move(filtered));
            }
        }

        updateResourceTransients();
    }

    invalidateCaches();

    if (printOutput) {
        std::cout << "Loaded ruleset '" << toString() << "' from " << folderHandle.path() << ": "
                  << getSummary() << '\n';
    }
}

void Ruleset::updateBuildingCosts() {
    ensureStage1RuntimeHooksOnce();
    for (auto& [bName, building] : buildings) {
        (void)bName;
        if (building.cost != -1) {
            continue;
        }
        bool hasUnconditionalUnbuildable = false;
        for (const unique::Unique* u :
             building.getMatchingUniques(unique::UniqueType::Unbuildable)) {
            if (u != nullptr && u->modifiers.empty()) {
                hasUnconditionalUnbuildable = true;
                break;
            }
        }
        if (hasUnconditionalUnbuildable) {
            continue;
        }
        const tech::TechColumn* column = building.techColumn(*this);
        if (column == nullptr) {
            continue;
        }
        building.cost = (building.type() != Building::BuildingType::Building)
                            ? column->wonderCost
                            : column->buildingCost;
    }
}

void Ruleset::updateResourceTransients() {
    ensureStage1RuntimeHooksOnce();
    for (auto& [resName, resource] : tileResources) {
        (void)resName;
        resource.setTransients(*this);
    }
}

void Ruleset::addGlobalUniques(std::initializer_list<std::string> newUniques) {
    globalUniques.uniques.insert(globalUniques.uniques.end(), newUniques.begin(), newUniques.end());
    globalUniques.invalidateUniqueCaches();
    invalidateCaches();
}

void Ruleset::addGlobalUniques(const std::vector<std::string>& newUniques) {
    globalUniques.uniques.insert(globalUniques.uniques.end(), newUniques.begin(), newUniques.end());
    globalUniques.invalidateUniqueCaches();
    invalidateCaches();
}

std::string Ruleset::toString() const {
    if (!name.empty()) {
        return name;
    }
    if (mods.size() == 1) {
        const std::string& firstMod = *mods.begin();
        const Ruleset* cached = RulesetCache::instance().get(firstMod);
        if (cached != nullptr && cached->modOptions.isBaseRuleset) {
            return firstMod;
        }
    }
    return "Combined RuleSet ([" + gdx::str::join(mods.toVector(), ", ") + "])";
}

std::string Ruleset::getSummary() const {
    std::vector<std::string> parts;
    if (modOptions.isBaseRuleset) {
        parts.push_back(translations::tr("Base Ruleset"));
    }
    if (!technologies.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(technologies.size()) + "] Techs"));
    }
    if (!nations.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(nations.size()) + "] Nations"));
    }
    if (!units.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(units.size()) + "] Units"));
    }
    if (!buildings.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(buildings.size()) + "] Buildings"));
    }
    if (!tileResources.empty()) {
        parts.push_back(
            translations::tr("[" + std::to_string(tileResources.size()) + "] Resources"));
    }
    if (!tileImprovements.empty()) {
        parts.push_back(
            translations::tr("[" + std::to_string(tileImprovements.size()) + "] Improvements"));
    }
    if (!religions.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(religions.size()) + "] Religions"));
    }
    if (!beliefs.empty()) {
        parts.push_back(translations::tr("[" + std::to_string(beliefs.size()) + "] Beliefs"));
    }
    return gdx::str::join(parts, ", ");
}

bool Ruleset::checkUniqueValid(const unique::Unique& uniqueObj) const {
    ensureStage1RuntimeHooksOnce();
    const auto hooks = currentRulesetHooks();
    if (hooks.isUniqueValid) {
        return hooks.isUniqueValid(*this, uniqueObj);
    }
    return checkUniqueParametersValid(*this, uniqueObj);
}

Ruleset::ErrorList Ruleset::getErrorList(bool tryFixUnknownUniques) const {
    ensureStage1RuntimeHooksOnce();
    const auto hooks = currentRulesetHooks();
    if (hooks.validateRuleset) {
        return hooks.validateRuleset(*this, tryFixUnknownUniques);
    }

    // Standalone validation fallback checking structural integrity and unique parameter compliance.
    ErrorList errors;
    if (modOptions.isBaseRuleset) {
        for (const auto& [unitName, baseUnit] : units) {
            if (!unitTypes.contains(baseUnit.unitType)) {
                errors.add("Unit '" + unitName + "' has unknown unitType '" + baseUnit.unitType + "'",
                           ErrorSeverity::Error);
            }
            if (baseUnit.requiredTech.has_value() &&
                !technologies.contains(*baseUnit.requiredTech)) {
                errors.add("Unit '" + unitName + "' requires unknown tech '" +
                               *baseUnit.requiredTech + "'",
                           ErrorSeverity::Error);
            }
        }
        for (const auto& [bName, building] : buildings) {
            if (building.requiredTech.has_value() &&
                !technologies.contains(*building.requiredTech)) {
                errors.add("Building '" + bName + "' requires unknown tech '" +
                               *building.requiredTech + "'",
                           ErrorSeverity::Error);
            }
        }
        for (const auto& col : techColumns) {
            if (col && !col->era.empty() && !eras.contains(col->era)) {
                errors.add("TechColumn " + std::to_string(col->columnNumber) +
                               " references unknown era '" + col->era + "'",
                           ErrorSeverity::Error);
            }
        }
    }

    for (const unique::Unique& u : allUniques()) {
        if (u.deprecatedType.has_value()) {
            errors.add("Deprecated unique: \"" + u.text + "\"", ErrorSeverity::ErrorOptionsOnly);
        } else if (u.type.has_value() && !checkUniqueParametersValid(*this, u)) {
            errors.add("Unique \"" + u.text + "\" contains invalid parameter(s)",
                       ErrorSeverity::Warning);
        }
    }

    return errors;
}

// ============================================================================
// JSON serialization
// ============================================================================

nlohmann::json Ruleset::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name.empty()) {
        j["name"] = name;
    }
    if (folderLocation.has_value()) {
        j["folderLocation"] = folderLocation->path();
    }
    if (!mods.empty()) {
        j["mods"] = mods.toVector();
    }

    auto writeMap = [&](const char* key, const auto& map) {
        if (map.empty()) {
            return;
        }
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& [entryKey, entryVal] : map) {
            (void)entryKey;
            if constexpr (requires { entryVal->toJson(); }) {
                if (entryVal) {
                    arr.push_back(entryVal->toJson());
                }
            } else {
                arr.push_back(entryVal.toJson());
            }
        }
        j[key] = std::move(arr);
    };

    writeMap("beliefs", beliefs);
    writeMap("buildings", buildings);
    writeMap("difficulties", difficulties);
    writeMap("eras", eras);
    writeMap("speeds", speeds);
    if (globalUniques.hasUniques() || !globalUniques.uniques.empty() ||
        !globalUniques.civilopediaText.empty()) {
        j["globalUniques"] = globalUniques.toJson();
    }
    writeMap("nations", nations);
    writeMap("policyBranches", policyBranches);
    if (!religions.empty()) {
        j["religions"] = religions;
    }
    writeMap("ruinRewards", ruinRewards);
    writeMap("quests", quests);
    writeMap("specialists", specialists);
    if (!techColumns.empty()) {
        nlohmann::json colsArr = nlohmann::json::array();
        for (const auto& col : techColumns) {
            if (col) {
                colsArr.push_back(col->toJson());
            }
        }
        j["techColumns"] = std::move(colsArr);
    }
    writeMap("terrains", terrains);
    writeMap("tileImprovements", tileImprovements);
    writeMap("tileResources", tileResources);
    writeMap("tutorials", tutorials);
    writeMap("units", units);
    writeMap("unitPromotions", unitPromotions);
    writeMap("unitNameGroups", unitNameGroups);
    writeMap("unitTypes", unitTypes);
    writeMap("victories", victories);
    writeMap("cityStateTypes", cityStateTypes);
    writeMap("personalities", personalities);
    writeMap("events", events);
    j["modOptions"] = modOptions.toJson();

    return j;
}

void Ruleset::loadFromJson(const nlohmann::json& j) {
    ensureStage1RuntimeHooksOnce();
    clear();
    folderLocation.reset();
    name.clear();
    modOptions = ModOptions();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
        name = it->get<std::string>();
    }
    if (const auto it = j.find("folderLocation"); it != j.end() && it->is_string()) {
        folderLocation = gdx::FileHandle(it->get<std::string>());
    }
    if (const auto it = j.find("mods"); it != j.end() && it->is_array()) {
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                mods.insert(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("modOptions"); it != j.end() && it->is_object()) {
        modOptions = ModOptions::fromJson(*it);
    }
    if (const auto it = j.find("globalUniques"); it != j.end() && it->is_object()) {
        globalUniques = GlobalUniques::fromJson(*it);
        if (globalUniques.originRuleset.empty()) {
            globalUniques.originRuleset = name;
        }
    }
    if (const auto it = j.find("religions"); it != j.end() && it->is_array()) {
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                religions.push_back(elem.get<std::string>());
            }
        }
    }

    auto readMap = [&](const char* key, auto& targetMap, const char* typeName) {
        using ValT = typename std::remove_reference_t<decltype(targetMap)>::Entry::second_type;
        const auto it = j.find(key);
        if (it != j.end() && it->is_array()) {
            putAllMap(targetMap, createHashmapFromJsonArray<ValT>(*it, name, typeName));
        }
    };

    readMap("beliefs", beliefs, "Belief");
    readMap("buildings", buildings, "Building");
    readMap("difficulties", difficulties, "Difficulty");
    readMap("eras", eras, "Era");
    int eraIdx = 0;
    for (auto& [k, era] : eras) {
        (void)k;
        if (era.eraNumber < 0) {
            era.eraNumber = eraIdx;
        }
        ++eraIdx;
    }
    readMap("speeds", speeds, "Speed");
    readMap("nations", nations, "Nation");
    for (auto& [k, nation] : nations) {
        (void)k;
        nation.setTransients();
    }
    readMap("ruinRewards", ruinRewards, "RuinReward");
    readMap("quests", quests, "Quest");
    readMap("specialists", specialists, "Specialist");
    readMap("terrains", terrains, "Terrain");
    for (auto& [k, terrain] : terrains) {
        (void)k;
        terrain.setTransients();
    }
    readMap("tileImprovements", tileImprovements, "TileImprovement");
    readMap("tileResources", tileResources, "TileResource");
    readMap("tutorials", tutorials, "Tutorial");
    readMap("units", units, "BaseUnit");
    readMap("unitPromotions", unitPromotions, "Promotion");
    readMap("unitNameGroups", unitNameGroups, "UnitNameGroup");
    readMap("unitTypes", unitTypes, "UnitType");
    readMap("victories", victories, "Victory");
    readMap("cityStateTypes", cityStateTypes, "CityStateType");
    readMap("personalities", personalities, "Personality");
    readMap("events", events, "Event");

    if (const auto it = j.find("techColumns"); it != j.end() && it->is_array()) {
        for (const auto& colJson : *it) {
            auto col = std::make_shared<tech::TechColumn>(tech::TechColumn::fromJson(colJson));
            techColumns.push_back(col);
            for (const auto& techPtr : col->techs) {
                if (!techPtr) {
                    continue;
                }
                if (techPtr->cost == 0) {
                    techPtr->cost = col->techCost;
                }
                techPtr->column = col.get();
                if (techPtr->originRuleset.empty()) {
                    techPtr->originRuleset = name;
                }
                technologies.insertOrAssign(techPtr->name, techPtr);
            }
        }
    }

    if (const auto it = j.find("policyBranches"); it != j.end() && it->is_array()) {
        for (const auto& branchJson : *it) {
            auto branch = std::make_shared<PolicyBranch>(PolicyBranch::fromJson(branchJson));
            if (branch->originRuleset.empty()) {
                branch->originRuleset = name;
            }
            branch->bindBranchPointers();
            policyBranches.insertOrAssign(branch->name, branch);
            policies.insertOrAssign(branch->name, branch);
            for (Policy& child : branch->policies) {
                child.branch = branch.get();
                if (child.originRuleset.empty()) {
                    child.originRuleset = name;
                }
                policies.insertOrAssign(child.name, std::shared_ptr<Policy>(branch, &child));
            }
        }
    }

    updateResourceTransients();
    invalidateCaches();
}

Ruleset Ruleset::fromJson(const nlohmann::json& j) {
    Ruleset rs;
    rs.loadFromJson(j);
    return rs;
}

// ============================================================================
// Stage 1 Runtime Hook Registration
// ============================================================================

void Ruleset::registerRuntimeHooks() {
    // 1. TechColumn <-> Technology JSON serialization
    tech::Technology::registerTechColumnJsonHooks();

    // 2. CityStateType UniqueMap builder
    nation::CityStateType::setUniqueMapBuilder(
        [](const std::vector<std::string>& rawUniques,
           const std::string& sourceObjectName) -> std::shared_ptr<unique::UniqueMap> {
            auto map = std::make_shared<unique::UniqueMap>();
            for (const std::string& raw : rawUniques) {
                map->addUnique(
                    unique::Unique(raw, unique::UniqueTarget::CityState, sourceObjectName));
            }
            return map;
        });

    // 3. RulesetName hooks
    {
        RulesetNameHooks rnHooks;
        rnHooks.getRulesetName = [](const Ruleset& rs) { return rs.name; };
        rnHooks.getRulesetMods = [](const Ruleset& rs) { return rs.mods.toVector(); };
        rnHooks.lookupCachedRuleset = [](const std::string& modName) -> const Ruleset* {
            return RulesetCache::instance().get(modName);
        };
        rnHooks.getObjectOriginRuleset = [](const stats::INamed& named) -> std::string {
            if (const auto* ro = dynamic_cast<const IRulesetObject*>(&named)) {
                return ro->originRuleset;
            }
            if (const auto* ut = dynamic_cast<const unit::UnitType*>(&named)) {
                return ut->originRuleset;
            }
            if (const auto* cst = dynamic_cast<const nation::CityStateType*>(&named)) {
                return cst->originRuleset;
            }
            return {};
        };
        rnHooks.getObjectSimpleName = [](const stats::INamed& named) -> std::string {
            return extractSimpleClassName(typeid(named));
        };
        setRulesetNameHooks(std::move(rnHooks));
    }

    // 4. IRulesetObject hooks
    {
        auto roHooks = IRulesetObject::getRuntimeHooks();
        if (!roHooks.getRulesetModsCount) {
            roHooks.getRulesetModsCount = [](const Ruleset& rs) { return rs.mods.size(); };
        }
        IRulesetObject::setRuntimeHooks(std::move(roHooks));
    }

    // 5. IHasUniques hooks
    {
        auto huHooks = unique::IHasUniques::getRuntimeHooks();
        if (!huHooks.getRulesetTechnology) {
            huHooks.getRulesetTechnology = [](const Ruleset& rs,
                                              const std::string& techName)
                -> const tech::Technology* {
                const auto* ptr = rs.technologies.getPtr(techName);
                return ptr ? ptr->get() : nullptr;
            };
        }
        if (!huHooks.getTechnologyEraName) {
            huHooks.getTechnologyEraName = [](const tech::Technology& tech)
                -> std::optional<std::string> {
                if (tech.column == nullptr) {
                    return std::nullopt;
                }
                return tech.column->era;
            };
        }
        if (!huHooks.getTechnologyColumn) {
            huHooks.getTechnologyColumn = [](const tech::Technology& tech) {
                return tech.column;
            };
        }
        if (!huHooks.getRulesetEra) {
            huHooks.getRulesetEra = [](const Ruleset& rs, const std::string& eraName) {
                return rs.eras.getPtr(eraName);
            };
        }
        if (!huHooks.getEraNumber) {
            huHooks.getEraNumber = [](const tech::Era& era) { return era.eraNumber; };
        }
        if (!huHooks.isBaseUnitOrBuilding) {
            huHooks.isBaseUnitOrBuilding = [](const unique::IHasUniques& obj) {
                return dynamic_cast<const Building*>(&obj) != nullptr ||
                       dynamic_cast<const unit::BaseUnit*>(&obj) != nullptr;
            };
        }
        if (!huHooks.matchesBaseUnitOrBuildingFilter) {
            huHooks.matchesBaseUnitOrBuildingFilter =
                [](const unique::IHasUniques& obj, const std::string& filter,
                   const unique::GameContext& gameContext) {
                    if (const auto* building = dynamic_cast<const Building*>(&obj)) {
                        return building->matchesFilter(filter, gameContext);
                    }
                    if (const auto* baseUnit = dynamic_cast<const unit::BaseUnit*>(&obj)) {
                        return baseUnit->matchesFilter(filter, gameContext);
                    }
                    return false;
                };
        }
        if (!huHooks.rulesetHasBeliefs) {
            huHooks.rulesetHasBeliefs = [](const Ruleset& rs) { return !rs.beliefs.empty(); };
        }
        if (!huHooks.rulesetHasEspionageSpyNames) {
            huHooks.rulesetHasEspionageSpyNames = [](const Ruleset& rs) {
                for (const auto& [k, nation] : rs.nations) {
                    (void)k;
                    if (!nation.spyNames.empty()) {
                        return true;
                    }
                }
                return false;
            };
        }
        unique::IHasUniques::setRuntimeHooks(std::move(huHooks));
    }

    // 6. Belief hooks
    {
        auto bHooks = Belief::getRuntimeHooks();
        if (!bHooks.getRulesetBeliefs) {
            bHooks.getRulesetBeliefs = [](const Ruleset& rs) {
                std::vector<const Belief*> out;
                out.reserve(rs.beliefs.size());
                for (const auto& [k, v] : rs.beliefs) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!bHooks.getRulesetReligions) {
            bHooks.getRulesetReligions = [](const Ruleset& rs) { return rs.religions; };
        }
        Belief::setRuntimeHooks(std::move(bHooks));
    }

    // 7. Building hooks
    {
        auto bldHooks = Building::getRuntimeHooks();
        if (!bldHooks.getRulesetTileImprovement) {
            bldHooks.getRulesetTileImprovement = [](const Ruleset& rs,
                                                    const std::string& impName) {
                return rs.tileImprovements.getPtr(impName);
            };
        }
        if (!bldHooks.technologyMatchesFilter) {
            bldHooks.technologyMatchesFilter = [](const tech::Technology& tech,
                                                  std::string_view filter, bool multiFilter) {
                return tech.matchesFilter(filter, nullptr, multiFilter);
            };
        }
        if (!bldHooks.getTechEraSubCategory) {
            bldHooks.getTechEraSubCategory =
                [](const Ruleset& rs,
                   const std::string& techName) -> std::optional<std::pair<int, std::string>> {
                const auto* ptr = rs.technologies.getPtr(techName);
                if (ptr == nullptr || !(*ptr)) {
                    return std::nullopt;
                }
                const tech::Era* eraObj = (*ptr)->era(rs);
                if (eraObj == nullptr) {
                    return std::nullopt;
                }
                return std::make_pair(eraObj->eraNumber, eraObj->name);
            };
        }
        if (!bldHooks.getFirstEraSubCategory) {
            bldHooks.getFirstEraSubCategory =
                [](const Ruleset& rs) -> std::optional<std::pair<int, std::string>> {
                if (rs.eras.empty()) {
                    return std::nullopt;
                }
                const tech::Era& firstEra = rs.eras.begin()->second;
                return std::make_pair(firstEra.eraNumber, firstEra.name);
            };
        }
        if (!bldHooks.getRulesetBuilding) {
            bldHooks.getRulesetBuilding = [](const Ruleset& rs, const std::string& buildingName) {
                return rs.buildings.getPtr(buildingName);
            };
        }
        if (!bldHooks.getRulesetBuildings) {
            bldHooks.getRulesetBuildings = [](const Ruleset& rs) {
                std::vector<const Building*> out;
                out.reserve(rs.buildings.size());
                for (const auto& [k, v] : rs.buildings) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!bldHooks.isRulesetResourceStockpiled) {
            bldHooks.isRulesetResourceStockpiled =
                [](const Ruleset& rs, const std::string& resourceName) -> std::optional<bool> {
                const auto* res = rs.tileResources.getPtr(resourceName);
                return res ? std::optional<bool>(res->isStockpiled()) : std::nullopt;
            };
        }
        Building::setRuntimeHooks(std::move(bldHooks));
    }

    // 8. Policy hooks
    {
        auto pHooks = Policy::getRuntimeHooks();
        if (!pHooks.getRulesetEraNumber) {
            pHooks.getRulesetEraNumber = [](const Ruleset& rs,
                                            const std::string& eraName) -> std::optional<int> {
                const auto* era = rs.eras.getPtr(eraName);
                return era ? std::optional<int>(era->eraNumber) : std::nullopt;
            };
        }
        if (!pHooks.getRulesetEraHexColor) {
            pHooks.getRulesetEraHexColor =
                [](const Ruleset& rs, const std::string& eraName) -> std::optional<std::string> {
                const auto* era = rs.eras.getPtr(eraName);
                return era ? std::optional<std::string>(era->getHexColor()) : std::nullopt;
            };
        }
        if (!pHooks.getRulesetEraMakeLink) {
            pHooks.getRulesetEraMakeLink =
                [](const Ruleset& rs, const std::string& eraName) -> std::optional<std::string> {
                const auto* era = rs.eras.getPtr(eraName);
                return era ? std::optional<std::string>(era->makeLink()) : std::nullopt;
            };
        }
        if (!pHooks.getRulesetPolicyBranchIndex) {
            pHooks.getRulesetPolicyBranchIndex = [](const Ruleset& rs,
                                                    const std::string& branchName) -> int {
                int idx = 0;
                for (const auto& [k, v] : rs.policyBranches) {
                    (void)v;
                    if (k == branchName) {
                        return idx;
                    }
                    ++idx;
                }
                return -1;
            };
        }
        if (!pHooks.getRulesetPolicies) {
            pHooks.getRulesetPolicies = [](const Ruleset& rs) {
                std::vector<const Policy*> out;
                out.reserve(rs.policies.size());
                for (const auto& [k, v] : rs.policies) {
                    (void)k;
                    if (v) {
                        out.push_back(v.get());
                    }
                }
                return out;
            };
        }
        if (!pHooks.getRulesetBuildings) {
            pHooks.getRulesetBuildings = [](const Ruleset& rs) {
                std::vector<const IRulesetObject*> out;
                out.reserve(rs.buildings.size());
                for (const auto& [k, v] : rs.buildings) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!pHooks.getRulesetUnits) {
            pHooks.getRulesetUnits = [](const Ruleset& rs) {
                std::vector<const IRulesetObject*> out;
                out.reserve(rs.units.size());
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        Policy::setRuntimeHooks(std::move(pHooks));
    }

    // 9. Era hooks
    {
        auto eHooks = tech::Era::getRuntimeHooks();
        if (!eHooks.getRulesetTechnologies) {
            eHooks.getRulesetTechnologies = [](const Ruleset& rs) {
                std::vector<const tech::Technology*> out;
                out.reserve(rs.technologies.size());
                for (const auto& [k, v] : rs.technologies) {
                    (void)k;
                    if (v) {
                        out.push_back(v.get());
                    }
                }
                return out;
            };
        }
        if (!eHooks.getRulesetPolicyBranchesInEra) {
            eHooks.getRulesetPolicyBranchesInEra = [](const Ruleset& rs, std::string_view eraName) {
                std::vector<const IRulesetObject*> out;
                for (const auto& [k, branchPtr] : rs.policyBranches) {
                    (void)k;
                    if (branchPtr && branchPtr->era == eraName) {
                        out.push_back(branchPtr.get());
                    }
                }
                return out;
            };
        }
        if (!eHooks.getAllRulesetObjects) {
            eHooks.getAllRulesetObjects = [](const Ruleset& rs) {
                return rs.allRulesetObjects();
            };
        }
        if (!eHooks.hasRulesetUnit) {
            eHooks.hasRulesetUnit = [](const Ruleset& rs, std::string_view unitName) {
                return rs.units.contains(std::string(unitName));
            };
        }
        if (!eHooks.findFirstCityFounderUnitName) {
            eHooks.findFirstCityFounderUnitName =
                [](const Ruleset& rs) -> std::optional<std::string> {
                for (const auto& [k, u] : rs.units) {
                    (void)k;
                    if (u.isCityFounder()) {
                        return u.name;
                    }
                }
                return std::nullopt;
            };
        }
        if (!eHooks.findFirstImprovementBuilderUnitName) {
            eHooks.findFirstImprovementBuilderUnitName =
                [](const Ruleset& rs) -> std::optional<std::string> {
                for (const auto& [k, u] : rs.units) {
                    (void)k;
                    if (u.hasUnique(unique::UniqueType::BuildImprovements)) {
                        return u.name;
                    }
                }
                return std::nullopt;
            };
        }
        if (!eHooks.getRulesetEra) {
            eHooks.getRulesetEra = [](const Ruleset& rs, std::string_view eraName) {
                return rs.eras.getPtr(std::string(eraName));
            };
        }
        tech::Era::setRuntimeHooks(std::move(eHooks));
    }

    // 10. Technology hooks
    {
        auto tHooks = tech::Technology::getRuntimeHooks();
        if (!tHooks.getRulesetEra) {
            tHooks.getRulesetEra = [](const Ruleset& rs, std::string_view eraName) {
                return rs.eras.getPtr(std::string(eraName));
            };
        }
        tech::Technology::setRuntimeHooks(std::move(tHooks));
    }

    // 11. Terrain hooks
    {
        auto terHooks = tile::Terrain::getRuntimeHooks();
        if (!terHooks.getRulesetTerrains) {
            terHooks.getRulesetTerrains = [](const Ruleset& rs) {
                std::vector<const tile::Terrain*> out;
                out.reserve(rs.terrains.size());
                for (const auto& [k, v] : rs.terrains) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!terHooks.getRulesetTerrain) {
            terHooks.getRulesetTerrain = [](const Ruleset& rs, std::string_view terrainName) {
                return rs.terrains.getPtr(std::string(terrainName));
            };
        }
        if (!terHooks.getRulesetTileImprovements) {
            terHooks.getRulesetTileImprovements = [](const Ruleset& rs) {
                std::vector<const tile::TileImprovement*> out;
                out.reserve(rs.tileImprovements.size());
                for (const auto& [k, v] : rs.tileImprovements) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!terHooks.getRulesetTileResources) {
            terHooks.getRulesetTileResources = [](const Ruleset& rs) {
                std::vector<const tile::TileResource*> out;
                out.reserve(rs.tileResources.size());
                for (const auto& [k, v] : rs.tileResources) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!terHooks.getRulesetBuildingsAndUnits) {
            terHooks.getRulesetBuildingsAndUnits = [](const Ruleset& rs) {
                std::vector<const IRulesetObject*> out;
                out.reserve(rs.buildings.size() + rs.units.size());
                for (const auto& [k, v] : rs.buildings) {
                    (void)k;
                    out.push_back(&v);
                }
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!terHooks.getBeliefCivilopediaTextMatching) {
            terHooks.getBeliefCivilopediaTextMatching =
                [](std::string_view targetName, const Ruleset& rs, bool withSeeAlso) {
                    return Belief::getCivilopediaTextMatching(targetName, rs, withSeeAlso);
                };
        }
        tile::Terrain::setRuntimeHooks(std::move(terHooks));
    }

    // 12. TileImprovement hooks
    {
        auto impHooks = tile::TileImprovement::getRuntimeHooks();
        if (!impHooks.getRulesetTileResources) {
            impHooks.getRulesetTileResources = [](const Ruleset& rs) {
                std::vector<const tile::TileResource*> out;
                out.reserve(rs.tileResources.size());
                for (const auto& [k, v] : rs.tileResources) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!impHooks.getRulesetTerrain) {
            impHooks.getRulesetTerrain = [](const Ruleset& rs, std::string_view terrainName) {
                return rs.terrains.getPtr(std::string(terrainName));
            };
        }
        if (!impHooks.getRulesetTileImprovement) {
            impHooks.getRulesetTileImprovement = [](const Ruleset& rs, std::string_view impName) {
                return rs.tileImprovements.getPtr(std::string(impName));
            };
        }
        if (!impHooks.getRulesetUnits) {
            impHooks.getRulesetUnits = [](const Ruleset& rs) {
                std::vector<const unit::BaseUnit*> out;
                out.reserve(rs.units.size());
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!impHooks.getBaseUnitMatchingUniques) {
            impHooks.getBaseUnitMatchingUniques = [](const unit::BaseUnit& u,
                                                     unique::UniqueType uniqueType,
                                                     const unique::GameContext& ctx) {
                return u.getMatchingUniques(uniqueType, ctx);
            };
        }
        if (!impHooks.baseUnitHasUnique) {
            impHooks.baseUnitHasUnique = [](const unit::BaseUnit& u,
                                            unique::UniqueType uniqueType) {
                return u.hasUnique(uniqueType);
            };
        }
        tile::TileImprovement::setRuntimeHooks(std::move(impHooks));
    }

    // 13. TileResource hooks
    {
        auto resHooks = tile::TileResource::getRuntimeHooks();
        if (!resHooks.getRulesetTileImprovements) {
            resHooks.getRulesetTileImprovements = [](const Ruleset& rs) {
                std::vector<const tile::TileImprovement*> out;
                out.reserve(rs.tileImprovements.size());
                for (const auto& [k, v] : rs.tileImprovements) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        tile::TileResource::setRuntimeHooks(std::move(resHooks));
    }

    // 14. Difficulty hooks
    {
        auto diffHooks = nation::Difficulty::getRuntimeHooks();
        if (!diffHooks.getRulesetDifficultyKeys) {
            diffHooks.getRulesetDifficultyKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.difficulties);
            };
        }
        nation::Difficulty::setRuntimeHooks(std::move(diffHooks));
    }

    // 15. Nation hooks
    {
        auto natHooks = nation::Nation::getRuntimeHooks();
        if (!natHooks.getRulesetCityStateType) {
            natHooks.getRulesetCityStateType = [](const Ruleset& rs, const std::string& typeName) {
                return rs.cityStateTypes.getPtr(typeName);
            };
        }
        if (!natHooks.getRulesetPersonality) {
            natHooks.getRulesetPersonality = [](const Ruleset& rs, const std::string& pName) {
                return rs.personalities.getPtr(pName);
            };
        }
        if (!natHooks.getCityStateOnlyResources) {
            natHooks.getCityStateOnlyResources = [](const Ruleset& rs) {
                std::vector<std::pair<std::string, std::string>> out;
                for (const auto& [k, res] : rs.tileResources) {
                    (void)k;
                    if (res.hasUnique(unique::UniqueType::CityStateOnlyResource)) {
                        out.emplace_back(res.name, res.makeLink());
                    }
                }
                return out;
            };
        }
        nation::Nation::setRuntimeHooks(std::move(natHooks));
    }

    // 16. Personality hooks
    {
        auto persHooks = nation::Personality::getRuntimeHooks();
        if (!persHooks.getNationsWithPersonality) {
            persHooks.getNationsWithPersonality = [](const Ruleset& rs,
                                                     const std::string& personalityName) {
                std::vector<const nation::Nation*> out;
                for (const auto& [k, nation] : rs.nations) {
                    (void)k;
                    if (nation.personality.has_value() && *nation.personality == personalityName) {
                        out.push_back(&nation);
                    }
                }
                return out;
            };
        }
        nation::Personality::setRuntimeHooks(std::move(persHooks));
    }

    // 17. BaseUnit hooks
    {
        auto uHooks = unit::BaseUnit::getRuntimeHooks();
        if (!uHooks.getRulesetUnitType) {
            uHooks.getRulesetUnitType = [](const Ruleset& rs, const std::string& typeName) {
                return rs.unitTypes.getPtr(typeName);
            };
        }
        if (!uHooks.getRulesetGlobalUnitUniques) {
            uHooks.getRulesetGlobalUnitUniques = [](const Ruleset& rs) {
                return rs.globalUniques.unitUniques;
            };
        }
        if (!uHooks.getRulesetUnit) {
            uHooks.getRulesetUnit = [](const Ruleset& rs, const std::string& unitName) {
                return rs.units.getPtr(unitName);
            };
        }
        if (!uHooks.getRulesetUnits) {
            uHooks.getRulesetUnits = [](const Ruleset& rs) {
                std::vector<const unit::BaseUnit*> out;
                out.reserve(rs.units.size());
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!uHooks.getRulesetPromotion) {
            uHooks.getRulesetPromotion = [](const Ruleset& rs, const std::string& promoName) {
                return rs.unitPromotions.getPtr(promoName);
            };
        }
        if (!uHooks.getRulesetPromotions) {
            uHooks.getRulesetPromotions = [](const Ruleset& rs) {
                std::vector<const unit::Promotion*> out;
                out.reserve(rs.unitPromotions.size());
                for (const auto& [k, v] : rs.unitPromotions) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!uHooks.getRulesetTechnology) {
            uHooks.getRulesetTechnology = [](const Ruleset& rs,
                                             const std::string& techName)
                -> const tech::Technology* {
                const auto* ptr = rs.technologies.getPtr(techName);
                return ptr ? ptr->get() : nullptr;
            };
        }
        if (!uHooks.technologyMatchesFilter) {
            uHooks.technologyMatchesFilter = [](const tech::Technology& tech,
                                                std::string_view filter,
                                                const unique::GameContext* state,
                                                bool multiFilter) {
                return tech.matchesFilter(filter, state, multiFilter);
            };
        }
        if (!uHooks.getRulesetFirstEraInfo) {
            uHooks.getRulesetFirstEraInfo =
                [](const Ruleset& rs) -> std::optional<std::pair<int, std::string>> {
                if (rs.eras.empty()) {
                    return std::nullopt;
                }
                const tech::Era& firstEra = rs.eras.begin()->second;
                return std::make_pair(firstEra.eraNumber, firstEra.name);
            };
        }
        if (!uHooks.getRulesetEraInfo) {
            uHooks.getRulesetEraInfo =
                [](const Ruleset& rs,
                   const std::string& eraName) -> std::optional<std::pair<int, std::string>> {
                const tech::Era* eraObj = rs.eras.getPtr(eraName);
                if (eraObj == nullptr) {
                    return std::nullopt;
                }
                return std::make_pair(eraObj->eraNumber, eraObj->name);
            };
        }
        if (!uHooks.getRulesetTileResourceIsStockpiled) {
            uHooks.getRulesetTileResourceIsStockpiled =
                [](const Ruleset& rs, const std::string& resourceName) -> std::optional<bool> {
                const tile::TileResource* res = rs.tileResources.getPtr(resourceName);
                return res ? std::optional<bool>(res->isStockpiled()) : std::nullopt;
            };
        }
        unit::BaseUnit::setRuntimeHooks(std::move(uHooks));
    }

    // 18. Promotion hooks
    {
        auto prHooks = unit::Promotion::getRuntimeHooks();
        if (!prHooks.getRulesetPromotion) {
            prHooks.getRulesetPromotion = [](const Ruleset& rs, const std::string& promoName) {
                return rs.unitPromotions.getPtr(promoName);
            };
        }
        if (!prHooks.getRulesetPromotions) {
            prHooks.getRulesetPromotions = [](const Ruleset& rs) {
                std::vector<const unit::Promotion*> out;
                out.reserve(rs.unitPromotions.size());
                for (const auto& [k, v] : rs.unitPromotions) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!prHooks.getRulesetUnit) {
            prHooks.getRulesetUnit = [](const Ruleset& rs, const std::string& unitName) {
                return rs.units.getPtr(unitName);
            };
        }
        if (!prHooks.getRulesetUnits) {
            prHooks.getRulesetUnits = [](const Ruleset& rs) {
                std::vector<const unit::BaseUnit*> out;
                out.reserve(rs.units.size());
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!prHooks.getRulesetUnitType) {
            prHooks.getRulesetUnitType = [](const Ruleset& rs, const std::string& typeName) {
                return rs.unitTypes.getPtr(typeName);
            };
        }
        if (!prHooks.getRulesetUnitTypeKeys) {
            prHooks.getRulesetUnitTypeKeys = [](const Ruleset& rs) {
                return rs.unitTypes.keys();
            };
        }
        if (!prHooks.getRulesetBuildings) {
            prHooks.getRulesetBuildings = [](const Ruleset& rs) {
                std::vector<const IRulesetObject*> out;
                out.reserve(rs.buildings.size());
                for (const auto& [k, v] : rs.buildings) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        if (!prHooks.getRulesetTerrains) {
            prHooks.getRulesetTerrains = [](const Ruleset& rs) {
                std::vector<const IRulesetObject*> out;
                out.reserve(rs.terrains.size());
                for (const auto& [k, v] : rs.terrains) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        unit::Promotion::setRuntimeHooks(std::move(prHooks));
    }

    // 19. UnitNameGroup hooks
    {
        auto ungHooks = unit::UnitNameGroup::getRuntimeHooks();
        if (!ungHooks.getRulesetUnits) {
            ungHooks.getRulesetUnits = [](const Ruleset& rs) {
                std::vector<const unit::BaseUnit*> out;
                out.reserve(rs.units.size());
                for (const auto& [k, v] : rs.units) {
                    (void)k;
                    out.push_back(&v);
                }
                return out;
            };
        }
        unit::UnitNameGroup::setRuntimeHooks(std::move(ungHooks));
    }

    // 20. UnitType hooks
    {
        unit::UnitType::Hooks utHooks;
        utHooks.isUsed = [](const Ruleset& rs, const std::string& unitTypeName) {
            for (const auto& [k, u] : rs.units) {
                (void)k;
                if (u.unitType == unitTypeName) {
                    return true;
                }
            }
            return false;
        };
        utHooks.getRulesetUnitTypes = [](const Ruleset& rs) {
            return rs.unitTypes.values();
        };
        unit::UnitType::setHooks(std::move(utHooks));
    }

    // 21. Milestone hooks
    {
        auto msHooks = Milestone::getRuntimeHooks();
        if (!msHooks.getRulesetPolicyBranchFinishers) {
            msHooks.getRulesetPolicyBranchFinishers = [](const Ruleset& rs) {
                std::vector<std::string> finishers;
                finishers.reserve(rs.policyBranches.size());
                for (const auto& [branchName, branchPtr] : rs.policyBranches) {
                    if (branchPtr && !branchPtr->policies.empty()) {
                        finishers.push_back(branchPtr->policies.back().name);
                    } else {
                        finishers.push_back(branchName + Policy::branchCompleteSuffix);
                    }
                }
                return finishers;
            };
        }
        if (!msHooks.getRulesetBuilding) {
            msHooks.getRulesetBuilding = [](const Ruleset& rs, const std::string& buildingName) {
                return rs.buildings.getPtr(buildingName);
            };
        }
        if (!msHooks.getRulesetUnit) {
            msHooks.getRulesetUnit = [](const Ruleset& rs, const std::string& unitName) {
                return rs.units.getPtr(unitName);
            };
        }
        Milestone::setRuntimeHooks(std::move(msHooks));
    }

    // 22. UniqueParameterTypeUtil hooks (preserve Countables & Suppression hooks)
    {
        auto uptHooks = unique::UniqueParameterTypeUtil::getRuntimeHooks();
        if (!uptHooks.getUnitPromotionKeys) {
            uptHooks.getUnitPromotionKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.unitPromotions);
            };
        }
        if (!uptHooks.getUnitKeys) {
            uptHooks.getUnitKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.units);
            };
        }
        if (!uptHooks.getGreatPersonUnitKeys) {
            uptHooks.getGreatPersonUnitKeys = [](const Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, u] : rs.units) {
                    if (u.isGreatPerson()) {
                        out.insert(k);
                    }
                }
                return out;
            };
        }
        if (!uptHooks.getUnitTypeKeys) {
            uptHooks.getUnitTypeKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.unitTypes);
            };
        }
        if (!uptHooks.getNationKeys) {
            uptHooks.getNationKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.nations);
            };
        }
        if (!uptHooks.getBuildingKeys) {
            uptHooks.getBuildingKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.buildings);
            };
        }
        if (!uptHooks.getSpecialistKeys) {
            uptHooks.getSpecialistKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.specialists);
            };
        }
        if (!uptHooks.getTerrainKeys) {
            uptHooks.getTerrainKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.terrains);
            };
        }
        if (!uptHooks.getBaseTerrainKeys) {
            uptHooks.getBaseTerrainKeys = [](const Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, t] : rs.terrains) {
                    if (tile::TerrainTypeUtil::isBaseTerrain(t.type)) {
                        out.insert(k);
                    }
                }
                return out;
            };
        }
        if (!uptHooks.getRegionTerrainKeys) {
            uptHooks.getRegionTerrainKeys = [](const Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, t] : rs.terrains) {
                    if (t.hasUnique(unique::UniqueType::RegionRequirePercentSingleType) ||
                        t.hasUnique(unique::UniqueType::RegionRequirePercentTwoTypes)) {
                        out.insert(k);
                    }
                }
                return out;
            };
        }
        if (!uptHooks.getTileResourceKeys) {
            uptHooks.getTileResourceKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.tileResources);
            };
        }
        if (!uptHooks.getStockpiledResourceKeys) {
            uptHooks.getStockpiledResourceKeys = [](const Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, res] : rs.tileResources) {
                    if (res.isStockpiled()) {
                        out.insert(k);
                    }
                }
                return out;
            };
        }
        if (!uptHooks.getEraKeys) {
            uptHooks.getEraKeys = [](const Ruleset& rs) { return mapKeysAsOrderedSet(rs.eras); };
        }
        if (!uptHooks.getSpeedKeys) {
            uptHooks.getSpeedKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.speeds);
            };
        }
        if (!uptHooks.getDifficultyKeys) {
            uptHooks.getDifficultyKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.difficulties);
            };
        }
        if (!uptHooks.getTileImprovementKeys) {
            uptHooks.getTileImprovementKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.tileImprovements);
            };
        }
        if (!uptHooks.getBeliefKeys) {
            uptHooks.getBeliefKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.beliefs);
            };
        }
        if (!uptHooks.getReligionNames) {
            uptHooks.getReligionNames = [](const Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const std::string& rel : rs.religions) {
                    out.insert(rel);
                }
                return out;
            };
        }
        if (!uptHooks.getEventKeys) {
            uptHooks.getEventKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.events);
            };
        }
        if (!uptHooks.getTechnologyKeys) {
            uptHooks.getTechnologyKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.technologies);
            };
        }
        if (!uptHooks.getPolicyKeys) {
            uptHooks.getPolicyKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.policies);
            };
        }
        if (!uptHooks.getPolicyBranchKeys) {
            uptHooks.getPolicyBranchKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.policyBranches);
            };
        }
        if (!uptHooks.getVictoryKeys) {
            uptHooks.getVictoryKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.victories);
            };
        }
        if (!uptHooks.getUnitNameGroupKeys) {
            uptHooks.getUnitNameGroupKeys = [](const Ruleset& rs) {
                return mapKeysAsOrderedSet(rs.unitNameGroups);
            };
        }

        if (!uptHooks.hasUnitPromotion) {
            uptHooks.hasUnitPromotion = [](const Ruleset& rs, std::string_view key) {
                return rs.unitPromotions.contains(std::string(key));
            };
        }
        if (!uptHooks.hasUnitType) {
            uptHooks.hasUnitType = [](const Ruleset& rs, std::string_view key) {
                return rs.unitTypes.contains(std::string(key));
            };
        }
        if (!uptHooks.hasNation) {
            uptHooks.hasNation = [](const Ruleset& rs, std::string_view key) {
                return rs.nations.contains(std::string(key));
            };
        }
        if (!uptHooks.hasTerrain) {
            uptHooks.hasTerrain = [](const Ruleset& rs, std::string_view key) {
                return rs.terrains.contains(std::string(key));
            };
        }
        if (!uptHooks.getTerrainType) {
            uptHooks.getTerrainType = [](const Ruleset& rs,
                                         std::string_view key) -> std::optional<tile::TerrainType> {
                const auto* t = rs.terrains.getPtr(std::string(key));
                return t ? std::optional<tile::TerrainType>(t->type) : std::nullopt;
            };
        }
        if (!uptHooks.hasTileResource) {
            uptHooks.hasTileResource = [](const Ruleset& rs, std::string_view key) {
                return rs.tileResources.contains(std::string(key));
            };
        }
        if (!uptHooks.hasReligion) {
            uptHooks.hasReligion = [](const Ruleset& rs, std::string_view key) {
                return gdx::contains(rs.religions, std::string(key));
            };
        }
        if (!uptHooks.hasBelief) {
            uptHooks.hasBelief = [](const Ruleset& rs, std::string_view key) {
                return rs.beliefs.contains(std::string(key));
            };
        }
        if (!uptHooks.hasTechnology) {
            uptHooks.hasTechnology = [](const Ruleset& rs, std::string_view key) {
                return rs.technologies.contains(std::string(key));
            };
        }
        if (!uptHooks.hasPolicy) {
            uptHooks.hasPolicy = [](const Ruleset& rs, std::string_view key) {
                return rs.policies.contains(std::string(key));
            };
        }
        if (!uptHooks.hasPolicyBranch) {
            uptHooks.hasPolicyBranch = [](const Ruleset& rs, std::string_view key) {
                return rs.policyBranches.contains(std::string(key));
            };
        }
        if (!uptHooks.hasUnitNameGroup) {
            uptHooks.hasUnitNameGroup = [](const Ruleset& rs, std::string_view key) {
                return rs.unitNameGroups.contains(std::string(key));
            };
        }

        if (!uptHooks.anyUnitPromotionHasTagUnique) {
            uptHooks.anyUnitPromotionHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, promo] : rs.unitPromotions) {
                    (void)k;
                    if (promo.hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyUnitHasFilteringUnique) {
            uptHooks.anyUnitHasFilteringUnique = [](const Ruleset& rs, std::string_view tag) {
                return unique::UniqueParameterTypeUtil::isFilteringUniqueIn(tag, rs.units);
            };
        }
        if (!uptHooks.anyUnitTypeHasFilteringUnique) {
            uptHooks.anyUnitTypeHasFilteringUnique = [](const Ruleset& rs, std::string_view tag) {
                return unique::UniqueParameterTypeUtil::isFilteringUniqueIn(tag, rs.unitTypes);
            };
        }
        if (!uptHooks.anyNationHasTagUnique) {
            uptHooks.anyNationHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, nat] : rs.nations) {
                    (void)k;
                    if (nat.hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyBuildingHasTagUnique) {
            uptHooks.anyBuildingHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, b] : rs.buildings) {
                    (void)k;
                    if (b.hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyTerrainHasFilteringUnique) {
            uptHooks.anyTerrainHasFilteringUnique = [](const Ruleset& rs, std::string_view tag) {
                return unique::UniqueParameterTypeUtil::isFilteringUniqueIn(tag, rs.terrains);
            };
        }
        if (!uptHooks.anyTileResourceHasFilteringUnique) {
            uptHooks.anyTileResourceHasFilteringUnique = [](const Ruleset& rs,
                                                            std::string_view tag) {
                return unique::UniqueParameterTypeUtil::isFilteringUniqueIn(tag, rs.tileResources);
            };
        }
        if (!uptHooks.anyTileImprovementHasTagUnique) {
            uptHooks.anyTileImprovementHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, imp] : rs.tileImprovements) {
                    (void)k;
                    if (imp.hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyBeliefHasTagUnique) {
            uptHooks.anyBeliefHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, b] : rs.beliefs) {
                    (void)k;
                    if (b.hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyTechnologyHasTagUnique) {
            uptHooks.anyTechnologyHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, t] : rs.technologies) {
                    (void)k;
                    if (t && t->hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyPolicyHasTagUnique) {
            uptHooks.anyPolicyHasTagUnique = [](const Ruleset& rs, std::string_view tag) {
                for (const auto& [k, p] : rs.policies) {
                    (void)k;
                    if (p && p->hasTagUnique(tag)) {
                        return true;
                    }
                }
                return false;
            };
        }
        if (!uptHooks.anyUnitNameGroupHasTagUnique) {
            uptHooks.anyUnitNameGroupHasTagUnique =
                [](const Ruleset& rs, std::string_view tag, const unique::GameContext& state) {
                    for (const auto& [k, g] : rs.unitNameGroups) {
                        (void)k;
                        if (g.hasTagUnique(tag, state)) {
                            return true;
                        }
                    }
                    return false;
                };
        }
        if (!uptHooks.getCachedBaseRuleset) {
            uptHooks.getCachedBaseRuleset = [](std::string_view baseRulesetFullName)
                -> const Ruleset* {
                return RulesetCache::instance().get(std::string(baseRulesetFullName));
            };
        }
        if (!uptHooks.getAllUniques) {
            uptHooks.getAllUniques = [](const Ruleset& rs) {
                const auto all = rs.allUniques();
                std::vector<unique::ScannedUniqueRecord> records;
                records.reserve(all.size());
                for (const unique::Unique& u : all) {
                    records.push_back(unique::ScannedUniqueRecord{u.type, u.params});
                }
                return records;
            };
        }
        unique::UniqueParameterTypeUtil::setRuntimeHooks(std::move(uptHooks));
    }
}

void Ruleset::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(rulesetHooksMutex());
    rulesetHooksSlot() = std::move(hooks);
}

Ruleset::RuntimeHooks Ruleset::getRuntimeHooks() {
    return currentRulesetHooks();
}

void Ruleset::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(rulesetHooksMutex());
    rulesetHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, const Ruleset& ruleset) {
    return os << ruleset.toString();
}

void to_json(nlohmann::json& j, const Ruleset::ValidationError& err) {
    j = err.toJson();
}

void from_json(const nlohmann::json& j, Ruleset::ValidationError& err) {
    err = Ruleset::ValidationError::fromJson(j);
}

void to_json(nlohmann::json& j, const Ruleset::ErrorList& list) {
    j = list.toJson();
}

void from_json(const nlohmann::json& j, Ruleset::ErrorList& list) {
    list = Ruleset::ErrorList::fromJson(j);
}

void to_json(nlohmann::json& j, const Ruleset& ruleset) {
    j = ruleset.toJson();
}

void from_json(const nlohmann::json& j, Ruleset& ruleset) {
    ruleset.loadFromJson(j);
}

} // namespace unciv::models::ruleset
