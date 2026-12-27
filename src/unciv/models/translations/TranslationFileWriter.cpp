#include "unciv/models/translations/TranslationFileWriter.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/stats/SubStat.hpp"
#include "unciv/models/translations/TranslationEntry.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/models/translations/TranslationFileReader.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::models::translations {

namespace {

constexpr std::string_view kHiddenFromCivilopediaText = "Will not be displayed in Civilopedia";
constexpr std::string_view kModifierHiddenFromUsers = "hidden from users";
constexpr std::string_view kCancelImprovementOrder = "Cancel improvement order";

struct WriterHooksState {
    std::mutex mutex;
    TranslationFileWriter::LocalFileProvider localFileProvider;
    TranslationFileWriter::ModFolderProvider modFolderProvider;
    TranslationFileWriter::UniqueTypesProvider uniqueTypesProvider;
    TranslationFileWriter::UniqueParameterTypesProvider uniqueParameterTypesProvider;
    TranslationFileWriter::UniqueAnalyzer uniqueAnalyzer;
    TranslationFileWriter::StringListProvider countablesProvider;
    TranslationFileWriter::StringListProvider spyActionsProvider;
    TranslationFileWriter::StringListProvider diplomaticModifiersProvider;
    TranslationFileWriter::DemandsProvider demandsProvider;
    TranslationFileWriter::StringListProvider personalityValuesProvider;
    TranslationFileWriter::StringListProvider keyboardBindingsProvider;
};

WriterHooksState& writerHooks() {
    static WriterHooksState state;
    return state;
}

std::string buildLanguageFilePath(std::string_view language, bool isBackup) {
    std::string path(TranslationFileWriter::LANGUAGE_FILE_DIR);
    path.append(language);
    path.append(isBackup ? TranslationFileWriter::BACKUP_FILE_SUFFIX
                         : TranslationFileWriter::LANGUAGE_FILE_SUFFIX);
    return path;
}

bool isAllKeyword(std::string_view value) noexcept {
    return value == "All" || value == "all";
}

// ============================================================================
// Built-in default gameplay / parameter translation providers
// (exact 1:1 mirrors of upstream Countables, SpyAction, DiplomaticModifiers,
//  Demand, PersonalityValue, KeyboardBinding, and UniqueParameterType)
// ============================================================================

std::vector<std::string> defaultCountablesLines() {
    return {
        "turns",
        "year",
        "Cities",
        "Units",
        "[stat/resource] Per Turn",
        "Completed Policy branches",
        "[cityFilter] Cities",
        "[mapUnitFilter] Units",
        "Carried [mapUnitFilter] units",
        "[buildingFilter] Buildings",
        "[buildingFilter] Buildings by [civFilter] Civilizations",
        "[populationFilter] in [cityFilter] Cities",
        "[cityFilter] Cities of [civFilter] Civilizations",
        "Adopted [policyFilter] Policies",
        "Adopted [policyFilter] Policies by [civFilter] Civilizations",
        "Researched [techFilter] Technologies",
        "Known [civFilter] Civilizations",
        "Remaining [civFilter] Civilizations",
        "Worked [tileFilter] Tiles in this city",
        "Worked [tileFilter] Tiles",
        "Owned [tileFilter] Tiles",
        "[tileFilter] Tiles",
        "[resourceFilter] resource of [civFilter] Civilizations",
        "City-States",
        "Era number",
        "Speed modifier for [stat]"
    };
}

std::vector<std::string> defaultSpyActionLines() {
    return {
        "None",
        "Moving",
        "Establishing Network",
        "Observing City",
        "Stealing Tech",
        "Rigging Elections",
        "Coup",
        "Counter-intelligence",
        "Dead"
    };
}

std::vector<std::string> defaultDiplomaticModifierLines() {
    return {
        // Negative
        "You declared war on us!",
        "Your warmongering ways are unacceptable to us.",
        "You have captured our cities!",
        "You have declared friendship with our enemies!",
        "Your so-called 'friendship' is worth nothing.",
        "You have signed a defensive pact with our enemy!",
        "Your so-called 'defensive pact' is worth nothing.",
        "You have publicly denounced us!",
        "You have denounced our allies",
        "You refused to stop settling cities near us",
        "You refused to stop spreading religion to us",
        "You refused to stop spying on us",
        "You declared war on us after we questioned the positioning of your military.",
        "You betrayed your promise to not settle cities near us",
        "You betrayed your promise to not spread your religion to us",
        "You betrayed your promise to stop spying on us",
        "You betrayed your promise to not attack us!",
        "You were observed betraying your promise to not declare war!",
        "Your arrogant demands are in bad taste",
        "Your use of nuclear weapons is disgusting!",
        "You have stolen our lands!",
        "You destroyed City-States that were under our protection!",
        "You attacked City-States that were under our protection!",
        "You attacked our allied City-States!",
        "You demanded tribute from City-States that were under our protection!",
        "You sided with a City-State over us",
        "You spied on us!",
        "You took the alliance we had with a City-State",
        // Positive
        "We have an embassy in your capital",
        "You have an embassy in our capital",
        "We have shared embassies",
        "Years of peace have strengthened our relations.",
        "Our mutual military struggle brings us closer together.",
        "We applaud your liberation of conquered cities!",
        "We have signed a public declaration of friendship",
        "You have declared friendship with our allies",
        "We have signed a promise to protect each other.",
        "You have signed a defensive pact with our ally",
        "You have denounced our enemies",
        "Our open borders have brought us closer together.",
        "You fulfilled your promise to stop settling cities near us!",
        "You fulfilled your promise to stop spreading religion to us!",
        "You fulfilled your promise to stop spying on us!",
        "You fulfilled your promise to not attack us!",
        "You gave us units!",
        "We appreciate your gifts",
        "You returned captured units to us",
        "We believe in the same religion"
    };
}

std::vector<TranslationFileWriter::DemandTranslationGroup> defaultDemandGroups() {
    return {
        {
            "DontSpyOnUs",
            {
                "Stop spying on us.",
                "We see our people are not welcome in your lands... we will take our attention elsewhere.",
                "I'll do what's necessary for my empire to survive.",
                "Take back your spy and your broken promises.",
                "[civName] agreed to stop spying on us!",
                "[civName] refused to stop spying on us!",
                "We promised not to send spies to them ([turns] turns remaining)",
                "They promised not to send spies to us ([turns] turns remaining)"
            }
        },
        {
            "DoNotSpreadReligion",
            {
                "Please don't spread your religion to us.",
                "Very well, we shall spread our faith elsewhere.",
                "We shall do as we please.",
                "We noticed you have continued spreading your religion to us, despite your promise. This will have....consequences.",
                "[civName] agreed to stop spreading religion to us!",
                "[civName] refused to stop spreading religion to us!",
                "We promised not to spread religion to them ([turns] turns remaining)",
                "They promised not to spread religion to us ([turns] turns remaining)"
            }
        },
        {
            "DoNotSettleNearUs",
            {
                "Please don't settle new cities near us.",
                "Very well, we shall look for new lands to settle.",
                "We shall do as we please.",
                "We noticed your new city near our borders, despite your promise. This will have....implications.",
                "[civName] agreed to stop settling cities near us!",
                "[civName] refused to stop settling cities near us!",
                "We promised not to settle near them ([turns] turns remaining)",
                "They promised not to settle near us ([turns] turns remaining)"
            }
        },
        {
            "DoNotAttackUs",
            {
                "We have noticed substantial military activity near our borders. How should we interpret this?",
                "Do not worry. Our soldiers are merely passing by.",
                "Our military stands ready to finish what diplomacy could not! (DECLARE WAR)",
                "You have exposed yourself as a treacherous warmonger.",
                "[civName] has promised not to attack us!",
                "[civName] declared war on us after we questioned the positioning of their military!",
                "We promised not to attack them ([turns] turns remaining)",
                "They promised not to attack us ([turns] turns remaining)"
            }
        }
    };
}

std::vector<std::string> defaultPersonalityValueLines() {
    return {
        "Productive",
        "Prolific",
        "Greedy",
        "Rational",
        "Cultured",
        "Hedonistic",
        "Religious",
        "Militaristic",
        "Pushy",
        "Warmonger",
        "Trader",
        "Negotiator",
        "Stalwart",
        "Expansionistic",
        "Denouncer"
    };
}

std::vector<std::string> defaultKeyboardBindingLines() {
    return {
        // Categories (KeyboardBinding.Category.entries)
        "None",
        "Main Menu",
        "World Screen",
        "AutoPlay menu",
        "NextTurn menu",
        "Map Panning",
        "Unit Actions",
        "City Screen",
        "City Screen Construction Menu",
        "Civilopedia",
        "Popups",
        // Bindings without '[' placeholders (KeyboardBinding.entries)
        "None",
        "Quit",
        "Resume",
        "Quickstart",
        "Start new game",
        "Load game",
        "Multiplayer",
        "Map editor",
        "Mods",
        "Scenarios",
        "Options",
        "Deselect then Quit",
        "Menu",
        "Next Turn",
        "Next Turn Alternate",
        "Open AutoPlay menu",
        "Start AutoPlay",
        "Empire Overview",
        "Music Player",
        "Developer Console",
        "Idle Prev",
        "Idle Next",
        "Cycle",
        "Civilopedia",
        "Empire Overview Trades",
        "Empire Overview Units",
        "Empire Overview Politics",
        "Social Policies",
        "Technology Tree",
        "Empire Overview Notifications",
        "Victory status",
        "Empire Overview Stats",
        "Empire Overview Resources",
        "Quick Save",
        "Quick Load",
        "View Capital City",
        "Options",
        "Save Game",
        "Load Game",
        "Toggle Resource Display",
        "Toggle Yield Display",
        "Quit Game",
        "New Game",
        "Diplomacy",
        "Espionage",
        "Undo",
        "Toggle UI",
        "Toggle Worked Tiles Display",
        "Toggle Movement Display",
        "Toggle Improvement Display",
        "Zoom In",
        "Zoom Out",
        "Pan Up",
        "Pan Left",
        "Pan Down",
        "Pan Right",
        "Pan Up Alternate",
        "Pan Left Alternate",
        "Pan Down Alternate",
        "Pan Right Alternate",
        "Swap units",
        "Automate",
        "Connect road",
        "Stop automation",
        "Stop movement",
        "Show unit destination",
        "Sleep",
        "Sleep until healed",
        "Fortify",
        "Fortify until healed",
        "Explore",
        "Stop exploration",
        "Promote",
        "Upgrade",
        "Transform",
        "Pillage",
        "Paradrop",
        "Air Sweep",
        "Set up",
        "Found city",
        "Construct improvement",
        "Repair",
        "Create",
        "Hurry Research",
        "Hurry Wonder",
        "Hurry Construction",
        "Conduct Trade Mission",
        "Found a Religion",
        "Trigger unique",
        "Spread Religion",
        "Remove Heresy",
        "Enhance a Religion",
        "Disband unit",
        "Gift unit",
        "Skip",
        "Show more",
        "Back",
        "Add in capital",
        "AutoPlay End Turn",
        "AutoPlay Military Once",
        "AutoPlay Civilians Once",
        "AutoPlay Economy Once",
        "Next Turn",
        "Move Automated Units",
        "Add to or remove from queue",
        "Raise queue priority",
        "Lower queue priority",
        "Buy Construction",
        "Buy Tile",
        "Buildable Units",
        "Buildable Buildings",
        "Buildable Wonders",
        "Buildable National Wonders",
        "International Projects",
        "Other Constructions",
        "Disabled Constructions",
        "Next City",
        "Previous City",
        "Show Stats",
        "Toggle Stat Details",
        "Citizen Management",
        "Great People Detail",
        "Specialist Detail",
        "Religion Detail",
        "Buildings Detail",
        "Reset Citizens",
        "Avoid Growth",
        "Default Focus",
        "Add to the top of the queue",
        "Add to the queue in all cities",
        "Add or move to the top in all cities",
        "Remove from the queue in all cities",
        "Buildings",
        "Wonders",
        "Resources",
        "Terrains",
        "Tile Improvements",
        "Units",
        "Unit types",
        "Nations",
        "Technologies",
        "Promotions",
        "Policies",
        "Religions and Beliefs",
        "Unit Names",
        "Tutorials",
        "Victory Types",
        "Difficulty levels",
        "Eras",
        "Speeds",
        "Back in history",
        "Show history",
        "Open the Search Dialog",
        "Confirm Dialog",
        "Cancel Dialog",
        "Upgrade All",
        // Focus template
        "[stat] Focus"
    };
}

std::vector<TranslationFileWriter::ParameterTypeGroup> defaultUniqueParameterTypeGroups() {
    std::vector<std::string> civWideStats;
    for (stats::Stat stat : stats::StatUtil::statsWithCivWideField()) {
        civWideStats.push_back(stats::StatUtil::name(stat));
    }

    std::vector<std::string> buildingFilterVals = {
        "Building", "Buildings", "Wonder", "Wonders", "National Wonder",
        "National", "World Wonder", "World", "International Project"
    };
    for (const std::string& statName : stats::StatUtil::names()) {
        buildingFilterVals.push_back(statName);
    }
    buildingFilterVals.push_back("All");
    buildingFilterVals.push_back("all");

    std::vector<std::string> stockpileVals;
    for (const std::string& statName : stats::StatUtil::names()) {
        stockpileVals.push_back(statName);
    }
    for (const std::string& subStatName : stats::SubStatUtil::names()) {
        stockpileVals.push_back(subStatName);
    }

    return {
        {"'all'", {"All", "all"}},
        {"combatantFilter", {"City"}},
        {"Map Unit Filters", {"Wounded", "Fortified", "Barbarians", "Barbarian", "City-State", "Embarked", "Non-City", "other"}},
        {"baseUnitFilter", {"Melee", "Ranged", "Civilian", "Military", "non-air", "Nuclear Weapon", "Great Person", "Religious", "relevant", "All", "all"}},
        {"Unit Type Filters", {"Land", "Water", "Air"}},
        {"civWideStat", std::move(civWideStats)},
        {"civFilter", {"AI player", "Human player", "Open Borders", "Friendly", "Hostile", "Known"}},
        {"nationFilter", {"City-States", "City-State", "Major", "All", "all"}},
        {"City filters", {"Your", "Coastal", "Capital", "Non-occupied", "Garrisoned", "Enemy", "Foreign", "Annexed", "Puppeted", "Resisting", "Razing", "Holy", "All", "all"}},
        {"In City Filters", {
            "in this city", "in all cities", "in your cities", "in all coastal cities",
            "in capital", "in all non-occupied cities", "in all cities with a world wonder",
            "in all cities connected to capital", "in all cities with a garrison",
            "in all cities in which the majority religion is a major religion",
            "in all cities in which the majority religion is an enhanced religion",
            "in non-enemy foreign cities", "in enemy cities", "in foreign cities",
            "in annexed cities", "in puppeted cities", "in resisting cities",
            "in cities being razed", "in holy cities", "in City-State cities",
            "in cities following this religion", "in cities following our religion",
            "All", "all"
        }},
        {"buildingFilter", std::move(buildingFilterVals)},
        {"Population Filters", {"Population", "Specialists", "Unemployed", "Followers of the Majority Religion", "Followers of this Religion"}},
        {"Terrain Filters", {
            "Terrain", "Coastal", "River", "Open terrain", "Rough terrain", "Water resource",
            "resource", "Foreign Land", "Foreign", "Friendly Land", "Friendly", "Enemy Land",
            "Enemy", "your", "Unowned", "Terrain Feature", "Featureless", "Fresh Water",
            "non-fresh water", "Natural Wonder", "Impassable", "Land", "Water",
            "Luxury resource", "Strategic resource", "Bonus resource", "All", "all"
        }},
        {"Tile Filters", {"unimproved", "improved", "worked", "pillaged", "All Road", "Great Improvement"}},
        {"simpleTerrain", {"Elevated", "Water", "Land"}},
        {"Region Types", {"Hybrid"}},
        {"Terrain Quality", {"Undesirable", "Food", "Desirable", "Production"}},
        {"eraFilter", {"any era", "Starting Era"}},
        {"Improvement Filters", {"Improvement", "All Road", "Great Improvement", "Great", "All", "all"}},
        {"stockpile", std::move(stockpileVals)},
        {"resourceFilter", {"any", "All", "all"}},
        {"beliefType", {"None", "Pantheon", "Founder", "Follower", "Enhancer", "Any"}},
        {"spyAction", defaultSpyActionLines()},
        {"religionFilter", {"any", "major", "enhanced", "your", "foreign", "enemy"}},
        {"Prophet Action Filters", {"founding", "enhancing"}},
        {"techFilter", {"All", "all"}},
        {"policyFilter", {"All", "all"}},
        {"costOrStrength", {"Cost", "Strength"}},
        {"unitTriggerTarget", {"This Unit", "Target Unit"}}
    };
}

// Static filter lookup sets used by the default untyped-unique parameter guesser.
const std::unordered_set<std::string>& staticUnitTypeFilters() {
    static const std::unordered_set<std::string> kSet = {"Land", "Water", "Air"};
    return kSet;
}

const std::unordered_set<std::string>& staticBuildingFilters() {
    static const std::unordered_set<std::string> kSet = {
        "Building", "Buildings", "Wonder", "Wonders", "National Wonder",
        "National", "World Wonder", "World", "International Project",
        "Production", "Food", "Gold", "Science", "Culture", "Happiness", "Faith"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticImprovementFilters() {
    static const std::unordered_set<std::string> kSet = {
        "Improvement", "All Road", "Great Improvement", "Great"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticCityFilters() {
    static const std::unordered_set<std::string> kSet = {
        "Your", "Coastal", "Capital", "Non-occupied", "Garrisoned",
        "Enemy", "Foreign", "Annexed", "Puppeted", "Resisting", "Razing", "Holy",
        "All", "all"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticInCityFilters() {
    static const std::unordered_set<std::string> kSet = {
        "in this city", "in all cities", "in your cities", "in all coastal cities",
        "in capital", "in all non-occupied cities", "in all cities with a world wonder",
        "in all cities connected to capital", "in all cities with a garrison",
        "in all cities in which the majority religion is a major religion",
        "in all cities in which the majority religion is an enhanced religion",
        "in non-enemy foreign cities", "in enemy cities", "in foreign cities",
        "in annexed cities", "in puppeted cities", "in resisting cities",
        "in cities being razed", "in holy cities", "in City-State cities",
        "in cities following this religion", "in cities following our religion",
        "All", "all"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticTerrainFilters() {
    static const std::unordered_set<std::string> kSet = {
        "Terrain", "Coastal", "River", "Open terrain", "Rough terrain", "Water resource",
        "resource", "Foreign Land", "Foreign", "Friendly Land", "Friendly", "Enemy Land",
        "Enemy", "your", "Unowned", "Terrain Feature", "Featureless", "Fresh Water",
        "non-fresh water", "Natural Wonder", "Impassable", "Land", "Water",
        "Luxury resource", "Strategic resource", "Bonus resource", "All", "all"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticTileFilters() {
    static const std::unordered_set<std::string> kSet = {
        "unimproved", "improved", "worked", "pillaged", "All Road", "Great Improvement"
    };
    return kSet;
}

const std::unordered_set<std::string>& staticCivFilters() {
    static const std::unordered_set<std::string> kSet = {
        "AI player", "Human player", "Open Borders", "Friendly", "Hostile", "Known",
        "City-States", "City-State", "Major", "All", "all"
    };
    return kSet;
}

// Lightweight MultiFilter matcher supporting `{a} {b}` (AND) and `non-[x]` (NOT).
template <typename Predicate>
bool matchMultiFilter(std::string_view filter, const Predicate& singleMatch) {
    if (filter.empty()) return false;
    if (filter.find('{') != std::string_view::npos) {
        const std::vector<std::string> parts = getPartsInsideCurlies(filter);
        if (!parts.empty()) {
            for (const auto& part : parts) {
                if (!matchMultiFilter(part, singleMatch)) return false;
            }
            return true;
        }
    }
    if (gdx::str::startsWith(filter, "non-[") && filter.size() > 6 && filter.back() == ']') {
        const std::string_view inner = filter.substr(5, filter.size() - 6);
        return matchMultiFilter(inner, singleMatch);
    }
    return singleMatch(filter);
}

std::string readWholeFileOrThrow(const std::filesystem::path& filePath) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Cannot open file: " + filePath.generic_string());
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

void writeWholeFileOrThrow(const std::filesystem::path& filePath, const std::string& content) {
    std::error_code ec;
    if (filePath.has_parent_path()) {
        std::filesystem::create_directories(filePath.parent_path(), ec);
    }
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Cannot write file: " + filePath.generic_string());
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) {
        throw std::runtime_error("Failed writing file: " + filePath.generic_string());
    }
}

void collectNamesAndUniquesFromJsonArray(const gdx::FileHandle& file,
                                         std::unordered_set<std::string>& namesOut,
                                         std::unordered_set<std::string>* uniquesOut = nullptr) {
    if (!file.exists()) return;
    try {
        const nlohmann::json data = unciv::json::json().fromJsonFile(file);
        if (!data.is_array()) return;
        for (const auto& elem : data) {
            if (!elem.is_object()) continue;
            if (auto it = elem.find("name"); it != elem.end() && it->is_string()) {
                namesOut.insert(it->get<std::string>());
            }
            if (uniquesOut != nullptr) {
                if (auto uit = elem.find("uniques"); uit != elem.end() && uit->is_array()) {
                    for (const auto& u : *uit) {
                        if (u.is_string()) uniquesOut->insert(u.get<std::string>());
                    }
                }
            }
        }
    } catch (...) {
        // Ignore malformed optional ruleset JSON files while building the parameter-guessing index.
    }
}

} // namespace

// ============================================================================
// TranslationFileWriter::GenerateStringsFromJSONs
// ============================================================================

const std::unordered_set<std::string>&
TranslationFileWriter::GenerateStringsFromJSONs::untranslatableFieldSet() {
    static const std::unordered_set<std::string> kSet = {
        "aiFreeTechs", "aiFreeUnits", "attackSound", "building", "cannotBeBuiltWith",
        "cultureBuildings", "excludedDifficulties", "improvement", "improvingTech",
        "obsoleteTech", "occursOn", "prerequisites", "promotions",
        "providesFreeBuilding", "replaces", "requiredBuilding", "requiredBuildingInAllCities",
        "requiredNearbyImprovedResources", "requiredResource", "requiredTech", "requires",
        "revealedBy", "startBias", "techRequired", "terrainsCanBeBuiltOn",
        "terrainsCanBeFoundOn", "turnsInto", "uniqueTo", "upgradesTo",
        "link", "icon", "extraImage", "color", // FormattedLine
        "RuinReward.uniques", "TerrainType.name",
        "CityStateType.friendBonusUniques", "CityStateType.allyBonusUniques",
        "Era.citySound",
        "keyShortcut",
        "originRuleset"
    };
    return kSet;
}

const std::unordered_set<std::string>&
TranslationFileWriter::GenerateStringsFromJSONs::preTranslatableFieldSet() {
    static const std::unordered_set<std::string> kSet = {
        "Nation.cities",
        "Nation.spyNames",
        "UnitNameGroup.unitNames"
    };
    return kSet;
}

const std::unordered_set<std::string>&
TranslationFileWriter::GenerateStringsFromJSONs::translatableEnumsSet() {
    static const std::unordered_set<std::string> kSet = {"BeliefType"};
    return kSet;
}

const std::unordered_set<std::string>&
TranslationFileWriter::GenerateStringsFromJSONs::fieldsToProcessParameters() {
    static const std::unordered_set<std::string> kSet = {
        "uniques",
        // Promotion names are not uniques, but "[unitName] ability" needs placeholder processing.
        "Promotion.name",
        "promotions",
        // Same for victory milestones.
        "milestones",
        // e.g. "See also: [rulesetobject]" in civilopediaText.
        "FormattedLine.text"
    };
    return kSet;
}

std::optional<std::string>
TranslationFileWriter::GenerateStringsFromJSONs::getClassNameForJsonFile(
    std::string_view fileNameWithoutExt) {
    static const std::unordered_map<std::string, std::string> kMap = {
        {"Beliefs", "Belief"},
        {"Buildings", "Building"},
        {"CityStateTypes", "CityStateType"},
        {"Difficulties", "Difficulty"},
        {"Eras", "Era"},
        {"Events", "Event"},
        {"GlobalUniques", "GlobalUniques"},
        {"UnitNameGroups", "UnitNameGroup"},
        {"Nations", "Nation"},
        {"Personalities", "Personality"},
        {"Policies", "PolicyBranch"},
        {"Quests", "Quest"},
        {"Religions", "String"},
        {"Ruins", "RuinReward"},
        {"Specialists", "Specialist"},
        {"Speeds", "Speed"},
        {"Techs", "TechColumn"},
        {"Terrains", "Terrain"},
        {"TileImprovements", "TileImprovement"},
        {"TileResources", "TileResource"},
        {"Tutorials", "Tutorial"},
        {"UnitPromotions", "Promotion"},
        {"Units", "BaseUnit"},
        {"UnitTypes", "UnitType"},
        {"VictoryTypes", "Victory"}
    };
    const auto it = kMap.find(std::string(fileNameWithoutExt));
    if (it == kMap.end()) return std::nullopt;
    return it->second;
}

TranslationFileWriter::GenerateStringsFromJSONs::GenerateStringsFromJSONs(
    metadata::BaseRuleset baseRuleset)
    : GenerateStringsFromJSONs(metadata::fullName(baseRuleset),
                               TranslationFileWriter::jsonFolder(baseRuleset),
                               defaultFileFilter) {}

TranslationFileWriter::GenerateStringsFromJSONs::GenerateStringsFromJSONs(
    const gdx::FileHandle& jsonsFolder, FileFilter fileFilter)
    : GenerateStringsFromJSONs(
          jsonsFolder.parent().name().empty()
              ? metadata::fullName(metadata::BaseRuleset::Civ_V_GnK)
              : jsonsFolder.parent().name(),
          jsonsFolder,
          std::move(fileFilter)) {}

TranslationFileWriter::GenerateStringsFromJSONs::GenerateStringsFromJSONs(
    std::string rulesetName,
    const gdx::FileHandle& jsonsFolder,
    FileFilter fileFilter)
    : rulesetName_(std::move(rulesetName)) {
    buildRulesetIndex(jsonsFolder);
    runScan(jsonsFolder, fileFilter ? fileFilter : FileFilter(defaultFileFilter));
}

void TranslationFileWriter::GenerateStringsFromJSONs::buildRulesetIndex(
    const gdx::FileHandle& jsonsFolder) {
    // Load ruleset object names from the target folder first, then enrich with GnK base ruleset
    // (mirroring RulesetCache fallback when scanning mods or global Tutorials).
    auto indexFolder = [&](const gdx::FileHandle& folder) {
        if (!folder.exists() || !folder.isDirectory()) return;
        collectNamesAndUniquesFromJsonArray(folder.child("Units.json"), rulesetIndex_.units);
        collectNamesAndUniquesFromJsonArray(folder.child("UnitTypes.json"), rulesetIndex_.unitTypes,
                                            &rulesetIndex_.filteringUniquesUnitTypes);
        collectNamesAndUniquesFromJsonArray(folder.child("Buildings.json"), rulesetIndex_.buildings,
                                            &rulesetIndex_.filteringUniquesBuildings);
        collectNamesAndUniquesFromJsonArray(folder.child("TileImprovements.json"),
                                            rulesetIndex_.tileImprovements,
                                            &rulesetIndex_.filteringUniquesImprovements);
        collectNamesAndUniquesFromJsonArray(folder.child("TileResources.json"),
                                            rulesetIndex_.tileResources,
                                            &rulesetIndex_.filteringUniquesResources);
        collectNamesAndUniquesFromJsonArray(folder.child("UnitPromotions.json"),
                                            rulesetIndex_.unitPromotions);
        collectNamesAndUniquesFromJsonArray(folder.child("Terrains.json"), rulesetIndex_.terrains,
                                            &rulesetIndex_.filteringUniquesTerrains);
        collectNamesAndUniquesFromJsonArray(folder.child("Eras.json"), rulesetIndex_.eras);
        collectNamesAndUniquesFromJsonArray(folder.child("Nations.json"), rulesetIndex_.nations);
        collectNamesAndUniquesFromJsonArray(folder.child("Specialists.json"), rulesetIndex_.specialists);

        // Technologies live inside TechColumn.techs arrays in Techs.json.
        const gdx::FileHandle techsFile = folder.child("Techs.json");
        if (techsFile.exists()) {
            try {
                const nlohmann::json data = unciv::json::json().fromJsonFile(techsFile);
                if (data.is_array()) {
                    for (const auto& col : data) {
                        if (!col.is_object()) continue;
                        if (auto it = col.find("techs"); it != col.end() && it->is_array()) {
                            for (const auto& tech : *it) {
                                if (tech.is_object()) {
                                    if (auto nit = tech.find("name"); nit != tech.end() && nit->is_string()) {
                                        rulesetIndex_.technologies.insert(nit->get<std::string>());
                                    }
                                }
                            }
                        }
                    }
                }
            } catch (...) {}
        }

        // Policies live inside PolicyBranch + PolicyBranch.policies in Policies.json.
        const gdx::FileHandle policiesFile = folder.child("Policies.json");
        if (policiesFile.exists()) {
            try {
                const nlohmann::json data = unciv::json::json().fromJsonFile(policiesFile);
                if (data.is_array()) {
                    for (const auto& branch : data) {
                        if (!branch.is_object()) continue;
                        if (auto nit = branch.find("name"); nit != branch.end() && nit->is_string()) {
                            rulesetIndex_.policies.insert(nit->get<std::string>());
                        }
                        if (auto pit = branch.find("policies"); pit != branch.end() && pit->is_array()) {
                            for (const auto& pol : *pit) {
                                if (pol.is_object()) {
                                    if (auto pnit = pol.find("name"); pnit != pol.end() && pnit->is_string()) {
                                        rulesetIndex_.policies.insert(pnit->get<std::string>());
                                    }
                                }
                            }
                        }
                    }
                }
            } catch (...) {}
        }
    };

    indexFolder(jsonsFolder);
    if (rulesetIndex_.units.empty() && rulesetIndex_.buildings.empty()) {
        const gdx::FileHandle fallbackFolder = jsonFolder(metadata::BaseRuleset::Civ_V_GnK);
        if (fallbackFolder.path() != jsonsFolder.path()) {
            indexFolder(fallbackFolder);
        }
    }
}

void TranslationFileWriter::GenerateStringsFromJSONs::addNewLine() {
    if (currentResultStrings_ == nullptr) return;
    // Small hack matching upstream: insert unique comment lines into the set, which cannot contain duplicates.
    currentResultStrings_->insert(std::string(SPECIAL_NEW_LINE_CODE) + " " +
                                  std::to_string(uniqueIndexOfNewLine_++));
}

void TranslationFileWriter::GenerateStringsFromJSONs::runScan(
    const gdx::FileHandle& jsonsFolder, const FileFilter& fileFilter) {
    const std::int64_t startMillis = gdx::currentTimeMillis();
    uniqueIndexOfNewLine_ = 0;

    std::vector<gdx::FileHandle> listOfJsonFiles;
    for (const auto& file : jsonsFolder.list()) {
        if (!file.isDirectory() && fileFilter(file)) {
            listOfJsonFiles.push_back(file);
        }
    }
    std::sort(listOfJsonFiles.begin(), listOfJsonFiles.end(),
              [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                  return a.name() < b.name();
              });

    for (const auto& jsonFile : listOfJsonFiles) {
        const std::string filename = jsonFile.nameWithoutExtension();
        const std::optional<std::string> className = getClassNameForJsonFile(filename);
        if (!className.has_value()) {
            continue; // Unknown JSON, skip it.
        }

        const nlohmann::json data = unciv::json::json().fromJsonFile(jsonFile);

        gdx::OrderedSet<std::string>& sectionSet = (*this)[filename];
        currentResultStrings_ = &sectionSet;

        if (data.is_array()) {
            for (const auto& element : data) {
                if (element.is_null()) continue;
                serializeElement(element, *className);
                addNewLine();
            }
        } else if (!data.is_null()) {
            serializeElement(data, *className);
            addNewLine();
        }
    }

    currentResultStrings_ = nullptr;

    std::string displayName;
    if (jsonsFolder.name() != "jsons") {
        displayName = jsonsFolder.name();
    } else {
        const std::string parentName = jsonsFolder.parent().name();
        displayName = parentName.empty() ? "Tutorials" : parentName;
    }
    utils::debug("Translation writer took %sms for %s",
                 gdx::currentTimeMillis() - startMillis, displayName);
}

void TranslationFileWriter::GenerateStringsFromJSONs::submitString(std::string_view str) {
    if (str.empty() || currentResultStrings_ == nullptr) return;
    if (str.find('{') != std::string_view::npos) {
        const std::vector<std::string> matches = getPartsInsideCurlies(str);
        if (!matches.empty()) {
            // Ignore outer string; only translate the parts within `{}`.
            for (const auto& match : matches) {
                submitString(match);
            }
            return;
        }
    }
    currentResultStrings_->insert(std::string(str) + " = ");
}

void TranslationFileWriter::GenerateStringsFromJSONs::submitPretranslatableString(
    std::string_view str) {
    if (str.empty() || currentResultStrings_ == nullptr) return;
    std::string entry;
    entry.reserve(str.size() * 2 + 3);
    entry.append(str);
    entry.append(" = ");
    entry.append(str);
    currentResultStrings_->insert(std::move(entry));
}

void TranslationFileWriter::GenerateStringsFromJSONs::submitUnique(std::string_view uniqueText) {
    if (uniqueText.empty() || currentResultStrings_ == nullptr) return;
    const std::string uniqueStr(uniqueText);

    // Consult optional runtime UniqueAnalyzer hook first (populated by Phase 2 UniqueType/Ruleset).
    UniqueAnalyzer analyzer;
    {
        auto& hooks = writerHooks();
        std::lock_guard<std::mutex> lock(hooks.mutex);
        analyzer = hooks.uniqueAnalyzer;
    }

    std::optional<UniqueAnalysis> analysis;
    if (analyzer) {
        analysis = analyzer(uniqueStr, rulesetName_);
    }

    if (analysis.has_value()) {
        if (analysis->isHiddenToUsers) return;

        const std::string stringToTranslate = removeConditionals(uniqueStr);
        for (const std::string& conditional : getModifierTexts(uniqueStr)) {
            submitUnique(conditional);
        }

        const std::vector<std::string> params = getPlaceholderParameters(uniqueStr);
        if (params.empty()) {
            submitString(stringToTranslate);
            return;
        }

        if (analysis->isComment) {
            if (!params.empty()) {
                const std::optional<UniqueAnalysis> subAnalysis = analyzer(params[0], rulesetName_);
                if (subAnalysis.has_value() && subAnalysis->typedTranslatable.has_value()) {
                    for (const auto& extra : subAnalysis->extraTranslatableParams) {
                        currentResultStrings_->insert(extra + " = ");
                    }
                    currentResultStrings_->insert(*subAnalysis->typedTranslatable + " = ");
                } else {
                    currentResultStrings_->insert(params[0] + " = ");
                }
            }
            return; // Do NOT add a template for Comment unique itself (TFR injects it).
        }

        if (analysis->typedTranslatable.has_value()) {
            for (const auto& extra : analysis->extraTranslatableParams) {
                currentResultStrings_->insert(extra + " = ");
            }
            currentResultStrings_->insert(*analysis->typedTranslatable + " = ");
            return;
        }

        if (analysis->guessedParameterNames.size() == params.size()) {
            std::vector<std::string> numberedNames;
            numberedNames.reserve(params.size());
            for (std::size_t i = 0; i < params.size(); ++i) {
                addNumberedParameter(numberedNames, analysis->guessedParameterNames[i]);
                if (i < analysis->guessedParamIsTranslatable.size() &&
                    analysis->guessedParamIsTranslatable[i]) {
                    currentResultStrings_->insert(params[i] + " = ");
                }
            }
            currentResultStrings_->insert(fillPlaceholders(stringToTranslate, numberedNames) + " = ");
            return;
        }
    }

    // Built-in standalone analysis when no runtime UniqueAnalyzer is registered.
    const std::vector<std::string> modifiers = getModifierTexts(uniqueStr);
    for (const auto& mod : modifiers) {
        if (mod == kModifierHiddenFromUsers) {
            return; // Hidden to users via ModifierHiddenFromUsers.
        }
    }

    const std::string stringToTranslate = removeConditionals(uniqueStr);
    if (stringToTranslate == kHiddenFromCivilopediaText) {
        return; // HiddenToUsers flag on HiddenFromCivilopedia.
    }

    for (const auto& conditional : modifiers) {
        submitUnique(conditional);
    }

    const std::vector<std::string> params = getPlaceholderParameters(uniqueStr);
    if (params.empty()) {
        submitString(stringToTranslate);
        return;
    }

    // Special case for UniqueType.Comment ("Comment [comment]").
    if (getPlaceholderText(stringToTranslate) == "Comment []") {
        currentResultStrings_->insert(params[0] + " = ");
        return;
    }

    std::vector<std::string> parameterNames;
    parameterNames.reserve(params.size());
    for (const std::string& parameter : params) {
        const std::string paramTypeName = guessParameterTypeName(parameter);
        addNumberedParameter(parameterNames, paramTypeName);
        if (paramTypeName == "param" || paramTypeName == "comment") {
            currentResultStrings_->insert(parameter + " = ");
        }
    }
    currentResultStrings_->insert(fillPlaceholders(stringToTranslate, parameterNames) + " = ");
}

std::string TranslationFileWriter::GenerateStringsFromJSONs::guessParameterTypeName(
    const std::string& parameter) const {
    // Mirrors UniqueParameterType.translationWriterGuessingOrder 1:1:
    // Number, StatName, UnitName, ImprovementName, Resource, Technology, Promotion,
    // BuildingFilter, UnitTypeFilter, Stats, ImprovementFilter, CityFilter,
    // InCityFilter, TileFilter, Unknown.

    // 1. Number ("amount")
    if (gdx::str::toIntOrNull(parameter).has_value()) {
        return "amount";
    }
    // 2. StatName ("stat")
    if (stats::StatUtil::isStat(parameter)) {
        return "stat";
    }
    // 3. UnitName ("unit")
    if (rulesetIndex_.units.contains(parameter)) {
        return "unit";
    }
    // 4. ImprovementName ("improvementName")
    if (parameter != kCancelImprovementOrder &&
        rulesetIndex_.tileImprovements.contains(parameter)) {
        return "improvementName";
    }
    // 5. Resource ("resource")
    if (rulesetIndex_.tileResources.contains(parameter)) {
        return "resource";
    }
    // 6. Technology ("tech")
    if (rulesetIndex_.technologies.contains(parameter)) {
        return "tech";
    }
    // 7. Promotion ("promotion")
    if (rulesetIndex_.unitPromotions.contains(parameter)) {
        return "promotion";
    }

    auto matchesEraFilter = [&](std::string_view token) -> bool {
        if (token == "any era" || token == "Starting Era") return true;
        if (rulesetIndex_.eras.contains(std::string(token))) return true;
        if ((gdx::str::startsWith(token, "pre-[") || gdx::str::startsWith(token, "post-[")) &&
            token.back() == ']') {
            const std::size_t open = token.find('[');
            const std::string inner(token.substr(open + 1, token.size() - open - 2));
            return rulesetIndex_.eras.contains(inner);
        }
        return false;
    };

    auto matchesTechFilter = [&](std::string_view token) -> bool {
        return isAllKeyword(token) ||
               rulesetIndex_.technologies.contains(std::string(token)) ||
               matchesEraFilter(token);
    };

    // 8. BuildingFilter ("buildingFilter") — excludes Constants.all per isTranslationWriterGuess
    if (!isAllKeyword(parameter)) {
        const bool isBuilding = matchMultiFilter(parameter, [&](std::string_view token) {
            const std::string s(token);
            return staticBuildingFilters().contains(s) ||
                   isAllKeyword(token) ||
                   rulesetIndex_.buildings.contains(s) ||
                   rulesetIndex_.filteringUniquesBuildings.contains(s) ||
                   matchesTechFilter(token);
        });
        if (isBuilding) return "buildingFilter";
    }

    // 9. UnitTypeFilter ("unitType")
    if (rulesetIndex_.unitTypes.contains(parameter) ||
        staticUnitTypeFilters().contains(parameter)) {
        return "unitType";
    }

    // 10. Stats ("stats")
    if (stats::Stats::isStats(parameter)) {
        return "stats";
    }

    // 11. ImprovementFilter ("improvementFilter") — excludes Constants.all
    if (!isAllKeyword(parameter)) {
        const bool isImprovement = matchMultiFilter(parameter, [&](std::string_view token) {
            const std::string s(token);
            return staticImprovementFilters().contains(s) ||
                   isAllKeyword(token) ||
                   (s != kCancelImprovementOrder && rulesetIndex_.tileImprovements.contains(s)) ||
                   rulesetIndex_.filteringUniquesImprovements.contains(s);
        });
        if (isImprovement) return "improvementFilter";
    }

    // 12. CityFilter ("cityFilter")
    {
        const bool isCity = matchMultiFilter(parameter, [&](std::string_view token) {
            const std::string s(token);
            return staticCityFilters().contains(s) || staticInCityFilters().contains(s);
        });
        if (isCity) return "cityFilter";
    }

    // 13. InCityFilter ("inCityFilter")
    {
        if (staticInCityFilters().contains(parameter)) {
            return "inCityFilter";
        }
        if (parameter.size() >= 12 &&
            gdx::str::startsWith(parameter, "in [") &&
            gdx::str::endsWith(parameter, "] cities")) {
            const std::string_view inner =
                std::string_view(parameter).substr(4, parameter.size() - 12);
            const bool innerOk = matchMultiFilter(inner, [&](std::string_view token) {
                return staticCityFilters().contains(std::string(token));
            });
            if (innerOk) return "inCityFilter";
        }
    }

    // 14. TileFilter ("tileFilter")
    {
        const bool isTile = matchMultiFilter(parameter, [&](std::string_view token) {
            const std::string s(token);
            return staticTileFilters().contains(s) ||
                   staticImprovementFilters().contains(s) ||
                   staticTerrainFilters().contains(s) ||
                   staticCivFilters().contains(s) ||
                   (s != kCancelImprovementOrder && rulesetIndex_.tileImprovements.contains(s)) ||
                   rulesetIndex_.filteringUniquesImprovements.contains(s) ||
                   rulesetIndex_.terrains.contains(s) ||
                   rulesetIndex_.tileResources.contains(s) ||
                   rulesetIndex_.filteringUniquesTerrains.contains(s) ||
                   rulesetIndex_.filteringUniquesResources.contains(s) ||
                   rulesetIndex_.nations.contains(s);
        });
        if (isTile) return "tileFilter";
    }

    // 15. Unknown ("param")
    return "param";
}

bool TranslationFileWriter::GenerateStringsFromJSONs::containsPotentiallyQualifiedName(
    const std::unordered_set<std::string>& set,
    const std::string& className,
    const std::string& fieldName) {
    return set.contains(fieldName) || set.contains(className + "." + fieldName);
}

bool TranslationFileWriter::GenerateStringsFromJSONs::isExcludedNonTranslatableJsonField(
    const std::string& className, const std::string& fieldName) {
    // Fields serialized as JSON strings that in Kotlin are non-translatable enums or Char
    // (filtered out by `isFieldTypeRelevant` / `translatableEnumsSet` in JVM reflection).
    static const std::unordered_set<std::string> kNonTranslatableTypedFields = {
        "Event.presentation",
        "Quest.type",
        "Terrain.type",
        "TileResource.resourceType",
        "UnitType.movementType",
        "TileImprovement.shortcutKey",
        "FormattedLine.linkType",
        "FormattedLine.display"
    };
    return kNonTranslatableTypedFields.contains(className + "." + fieldName);
}

std::string TranslationFileWriter::GenerateStringsFromJSONs::childClassNameForField(
    const std::string& parentClassName, const std::string& fieldName) {
    if (fieldName == "civilopediaText") return "FormattedLine";
    if (parentClassName == "Event" && fieldName == "choices") return "EventChoice";
    if (parentClassName == "PolicyBranch" && fieldName == "policies") return "Policy";
    if (parentClassName == "TechColumn" && fieldName == "techs") return "Technology";
    if (parentClassName == "Speed" && fieldName == "turns") return "PerTurn";
    return parentClassName;
}

bool TranslationFileWriter::GenerateStringsFromJSONs::isFieldTranslatable(
    const std::string& className,
    const std::string& fieldName,
    const nlohmann::json& fieldValue) {
    if (fieldValue.is_null()) return false;
    if (fieldValue.is_string() && fieldValue.get_ref<const std::string&>().empty()) return false;
    // Only JSON strings and JSON arrays correspond to Kotlin String / ArrayList / List / HashSet / Enum.
    if (!fieldValue.is_string() && !fieldValue.is_array()) return false;
    if (isExcludedNonTranslatableJsonField(className, fieldName)) return false;
    return !containsPotentiallyQualifiedName(untranslatableFieldSet(), className, fieldName);
}

bool TranslationFileWriter::GenerateStringsFromJSONs::isFieldPreTranslatable(
    const std::string& className, const std::string& fieldName) {
    return containsPotentiallyQualifiedName(preTranslatableFieldSet(), className, fieldName);
}

bool TranslationFileWriter::GenerateStringsFromJSONs::isFieldParameterized(
    const std::string& className, const std::string& fieldName) {
    return containsPotentiallyQualifiedName(fieldsToProcessParameters(), className, fieldName);
}

void TranslationFileWriter::GenerateStringsFromJSONs::submitCollectionItem(
    const nlohmann::json& item,
    const std::string& itemClassName,
    bool isPreTranslatable,
    bool isParameterized) {
    if (item.is_null()) return;
    if (!item.is_string()) {
        serializeElement(item, itemClassName);
        return;
    }
    const std::string& str = item.get_ref<const std::string&>();
    if (isPreTranslatable) {
        submitPretranslatableString(str);
    } else if (isParameterized) {
        submitUnique(str);
    } else {
        submitString(str);
    }
}

void TranslationFileWriter::GenerateStringsFromJSONs::serializeElement(
    const nlohmann::json& element, const std::string& className) {
    if (element.is_string()) {
        submitString(element.get_ref<const std::string&>());
        return;
    }
    if (!element.is_object()) {
        return;
    }

    // Check Tutorial HiddenFromCivilopedia special rule (lines 700-702 of upstream).
    bool tutorialNameHidden = false;
    if (className == "Tutorial") {
        if (auto uit = element.find("uniques"); uit != element.end() && uit->is_array()) {
            for (const auto& u : *uit) {
                if (u.is_string() && u.get_ref<const std::string&>() == kHiddenFromCivilopediaText) {
                    tutorialNameHidden = true;
                    break;
                }
            }
        }
    }

    // Emit "name" first when present (mirroring RulesetObject / Tutorial declaration ordering),
    // followed by all remaining fields in deterministic key order.
    std::vector<std::string> fieldOrder;
    fieldOrder.reserve(element.size());
    if (element.contains("name")) {
        fieldOrder.emplace_back("name");
    }
    for (const auto& item : element.items()) {
        if (item.key() != "name") {
            fieldOrder.push_back(item.key());
        }
    }

    for (const std::string& fieldName : fieldOrder) {
        const nlohmann::json& fieldValue = element.at(fieldName);
        if (!isFieldTranslatable(className, fieldName, fieldValue)) {
            continue;
        }
        if (tutorialNameHidden && fieldName == "name") {
            continue;
        }

        const bool isPreTranslatable = isFieldPreTranslatable(className, fieldName);
        const bool isParameterized = isFieldParameterized(className, fieldName);

        if (fieldValue.is_array()) {
            const std::string childClass = childClassNameForField(className, fieldName);
            for (const auto& item : fieldValue) {
                submitCollectionItem(item, childClass, isPreTranslatable, isParameterized);
            }
        } else if (fieldValue.is_string()) {
            const std::string& strVal = fieldValue.get_ref<const std::string&>();
            if (isParameterized) {
                submitUnique(strVal);
            } else {
                submitString(strVal);
            }
        }
    }
}

// ============================================================================
// TranslationFileWriter — Hooks & File Helpers
// ============================================================================

void TranslationFileWriter::setLocalFileProvider(LocalFileProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.localFileProvider = std::move(provider);
}

void TranslationFileWriter::setModFolderProvider(ModFolderProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.modFolderProvider = std::move(provider);
}

void TranslationFileWriter::setUniqueTypesProvider(UniqueTypesProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.uniqueTypesProvider = std::move(provider);
}

void TranslationFileWriter::setUniqueParameterTypesProvider(UniqueParameterTypesProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.uniqueParameterTypesProvider = std::move(provider);
}

void TranslationFileWriter::setUniqueAnalyzer(UniqueAnalyzer analyzer) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.uniqueAnalyzer = std::move(analyzer);
}

void TranslationFileWriter::setCountablesProvider(StringListProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.countablesProvider = std::move(provider);
}

void TranslationFileWriter::setSpyActionsProvider(StringListProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.spyActionsProvider = std::move(provider);
}

void TranslationFileWriter::setDiplomaticModifiersProvider(StringListProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.diplomaticModifiersProvider = std::move(provider);
}

void TranslationFileWriter::setDemandsProvider(DemandsProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.demandsProvider = std::move(provider);
}

void TranslationFileWriter::setPersonalityValuesProvider(StringListProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.personalityValuesProvider = std::move(provider);
}

void TranslationFileWriter::setKeyboardBindingsProvider(StringListProvider provider) {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.keyboardBindingsProvider = std::move(provider);
}

void TranslationFileWriter::resetHooks() {
    auto& hooks = writerHooks();
    std::lock_guard<std::mutex> lock(hooks.mutex);
    hooks.localFileProvider = nullptr;
    hooks.modFolderProvider = nullptr;
    hooks.uniqueTypesProvider = nullptr;
    hooks.uniqueParameterTypesProvider = nullptr;
    hooks.uniqueAnalyzer = nullptr;
    hooks.countablesProvider = nullptr;
    hooks.spyActionsProvider = nullptr;
    hooks.diplomaticModifiersProvider = nullptr;
    hooks.demandsProvider = nullptr;
    hooks.personalityValuesProvider = nullptr;
    hooks.keyboardBindingsProvider = nullptr;
}

std::string TranslationFileWriter::jsonFolderName(metadata::BaseRuleset baseRuleset) {
    return "jsons/" + metadata::fullName(baseRuleset);
}

gdx::FileHandle TranslationFileWriter::jsonFolder(metadata::BaseRuleset baseRuleset) {
    return getLocalFile(jsonFolderName(baseRuleset));
}

bool TranslationFileWriter::defaultFileFilter(const gdx::FileHandle& file) {
    return gdx::str::endsWith(file.name(), ".json", true);
}

gdx::FileHandle TranslationFileWriter::getLocalFile(const std::string& fileLocation) {
    LocalFileProvider provider;
    {
        auto& hooks = writerHooks();
        std::lock_guard<std::mutex> lock(hooks.mutex);
        provider = hooks.localFileProvider;
    }
    if (provider) {
        return provider(fileLocation);
    }
    return gdx::Gdx::files().local(fileLocation);
}

gdx::FileHandle TranslationFileWriter::getModFolder(const std::string& modName) {
    ModFolderProvider provider;
    {
        auto& hooks = writerHooks();
        std::lock_guard<std::mutex> lock(hooks.mutex);
        provider = hooks.modFolderProvider;
    }
    if (provider) {
        return provider(modName);
    }
    return getLocalFile("mods").child(modName);
}

gdx::FileHandle TranslationFileWriter::getFileHandle(
    const std::optional<gdx::FileHandle>& modFolder, const std::string& fileLocation) {
    if (modFolder.has_value()) {
        return modFolder->child(fileLocation);
    }
    return getLocalFile(fileLocation);
}

// ============================================================================
// TranslationFileWriter — Main Generation Pipeline
// ============================================================================

std::string TranslationFileWriter::writeNewTranslationFiles(const std::string& modSelection,
                                                            bool backup) {
    const bool allSelected = (modSelection == "All mods");
    bool baseSelected = allSelected;
    if (!baseSelected) {
        for (metadata::BaseRuleset br : metadata::allBaseRulesets()) {
            if (metadata::fullName(br) == modSelection) {
                baseSelected = true;
                break;
            }
        }
    }

    try {
        Translations translations;
        translations.readAllLanguagesTranslation();
        const bool modSelected =
            !baseSelected &&
            translations.modsWithTranslations.find(modSelection) !=
                translations.modsWithTranslations.end();

        std::string fastlaneOutput;
        // Skip regenerating base game and fastlane files when running from a packaged dist build.
        if (baseSelected && !utils::isRunFromJar()) {
            const auto percentages = generateTranslationFiles(translations);
            writeLanguagePercentages(percentages);
            fastlaneOutput = "\n" + writeTranslatedFastlaneFiles(translations);
        }

        auto processMod = [&](const std::string& modName, const Translations& modTranslations) {
            const gdx::FileHandle modFolder = getModFolder(modName);
            const auto modPercentages =
                generateTranslationFiles(modTranslations, modFolder, &translations, backup);
            // Unused by the game, but helpful for mod developers.
            writeLanguagePercentages(modPercentages, modFolder);
        };

        if (allSelected) {
            std::vector<std::function<void()>> tasks;
            tasks.reserve(translations.modsWithTranslations.size());
            for (const auto& entry : translations.modsWithTranslations) {
                const std::string modName = entry.first;
                const std::shared_ptr<Translations> modTranslationsPtr = entry.second;
                if (!modTranslationsPtr) continue;
                tasks.emplace_back([&, modName, modTranslationsPtr]() {
                    processMod(modName, *modTranslationsPtr);
                });
            }
            utils::Concurrency::parallelize(tasks);
        } else if (modSelected) {
            const auto it = translations.modsWithTranslations.find(modSelection);
            if (it != translations.modsWithTranslations.end() && it->second) {
                processMod(modSelection, *it->second);
            }
        }

        return tr("Translation files are generated successfully.") + fastlaneOutput;
    } catch (const std::exception& ex) {
        utils::Log::error("Failed to generate translation files", ex);
        return ex.what() ? std::string(ex.what()) : std::string("std::exception");
    } catch (...) {
        utils::Log::error("Failed to generate translation files: unknown error");
        return "Unknown exception";
    }
}

std::unordered_map<std::string, CompletionPercentage>
TranslationFileWriter::generateTranslationFiles(
    const Translations& translations,
    const std::optional<gdx::FileHandle>& modFolder,
    const Translations* baseTranslations,
    bool backup) {
    std::vector<std::string> linesToTranslate;
    linesToTranslate.reserve(static_cast<std::size_t>(
        std::llround(static_cast<double>(translations.size()) * EMPIRIC_LINES_TO_KEYS_FACTOR)));

    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> fileNameToGeneratedStrings;
    if (!modFolder.has_value()) {
        collectTemplateLines(linesToTranslate);
        collectUniqueSystemLines(linesToTranslate);
        collectGameplayDataLines(linesToTranslate);
        fileNameToGeneratedStrings = collectBaseGameJsonStrings();
    } else {
        fileNameToGeneratedStrings = GenerateStringsFromJSONs(modFolder->child("jsons"));
    }
    appendGeneratedStringsSections(linesToTranslate, fileNameToGeneratedStrings);

    const std::vector<ParsedLine> parsedLines = parseLines(linesToTranslate);
    const std::vector<std::string> languages = translations.getLanguages();

    // The "total translatable lines" denominator is derived from a reference language's
    // resolution state; countsTowardTotal is independent of which language is picked.
    const int countOfTranslatableLines =
        languages.empty()
            ? 0
            : countTranslatableLines(parsedLines, languages.front(), translations, baseTranslations);

    std::unordered_map<std::string, int> countOfTranslatedLines;
    std::mutex countsMutex;

    // Each language writes its own independent file, so this can run in parallel.
    std::vector<std::function<void()>> tasks;
    tasks.reserve(languages.size());
    for (const std::string& language : languages) {
        tasks.emplace_back([&, language]() {
            const int translatedCount = writeLanguageFile(
                language, parsedLines, translations, baseTranslations, modFolder, backup);
            std::lock_guard<std::mutex> lock(countsMutex);
            countOfTranslatedLines[language] = translatedCount;
        });
    }
    utils::Concurrency::parallelize(tasks);

    std::unordered_map<std::string, CompletionPercentage> result;
    result.reserve(countOfTranslatedLines.size());
    for (const auto& [language, translatedCount] : countOfTranslatedLines) {
        result.insert_or_assign(
            language, CompletionPercentage::of(translatedCount, countOfTranslatableLines));
    }
    return result;
}

void TranslationFileWriter::collectTemplateLines(std::vector<std::string>& linesToTranslate) {
    TranslationFileReader::readTemplates([&](const std::vector<std::string>& lines) {
        linesToTranslate.insert(linesToTranslate.end(), lines.begin(), lines.end());
    });
}

void TranslationFileWriter::collectUniqueSystemLines(std::vector<std::string>& linesToTranslate) {
    linesToTranslate.emplace_back(
        "\n\n#################### Lines from Unique Types #######################\n");

    UniqueTypesProvider uniqueTypesProvider;
    UniqueParameterTypesProvider paramTypesProvider;
    {
        auto& hooks = writerHooks();
        std::lock_guard<std::mutex> lock(hooks.mutex);
        uniqueTypesProvider = hooks.uniqueTypesProvider;
        paramTypesProvider = hooks.uniqueParameterTypesProvider;
    }

    if (uniqueTypesProvider) {
        for (const std::string& uniqueText : uniqueTypesProvider()) {
            linesToTranslate.push_back(makeNumberedTranslatable(uniqueText) + " = ");
        }
    }

    const std::vector<ParameterTypeGroup> paramGroups =
        paramTypesProvider ? paramTypesProvider() : defaultUniqueParameterTypeGroups();
    for (const auto& group : paramGroups) {
        if (group.strings.empty()) continue;
        linesToTranslate.push_back("\n######### " + group.displayName + " ###########\n");
        for (const std::string& str : group.strings) {
            linesToTranslate.push_back(str + " = ");
        }
    }
}

void TranslationFileWriter::collectGameplayDataLines(std::vector<std::string>& linesToTranslate) {
    StringListProvider countablesProvider;
    StringListProvider spyActionsProvider;
    StringListProvider diplomaticModifiersProvider;
    DemandsProvider demandsProvider;
    StringListProvider personalityValuesProvider;
    StringListProvider keyboardBindingsProvider;
    {
        auto& hooks = writerHooks();
        std::lock_guard<std::mutex> lock(hooks.mutex);
        countablesProvider = hooks.countablesProvider;
        spyActionsProvider = hooks.spyActionsProvider;
        diplomaticModifiersProvider = hooks.diplomaticModifiersProvider;
        demandsProvider = hooks.demandsProvider;
        personalityValuesProvider = hooks.personalityValuesProvider;
        keyboardBindingsProvider = hooks.keyboardBindingsProvider;
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from Countables #######################\n");
    for (const std::string& countableText :
         (countablesProvider ? countablesProvider() : defaultCountablesLines())) {
        if (!countableText.empty()) {
            linesToTranslate.push_back(countableText + " = ");
        }
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from spy actions #######################\n");
    for (const std::string& spyAction :
         (spyActionsProvider ? spyActionsProvider() : defaultSpyActionLines())) {
        linesToTranslate.push_back(spyAction + " = ");
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from diplomatic modifiers #######################\n");
    for (const std::string& modifierText :
         (diplomaticModifiersProvider ? diplomaticModifiersProvider()
                                      : defaultDiplomaticModifierLines())) {
        linesToTranslate.push_back(modifierText + " = ");
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from demands #######################\n");
    for (const DemandTranslationGroup& demand :
         (demandsProvider ? demandsProvider() : defaultDemandGroups())) {
        linesToTranslate.push_back("\n### " + demand.name + " \n");
        for (const std::string& uiText : demand.uiTexts) {
            linesToTranslate.push_back(uiText + " = ");
        }
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from personality biases #######################\n");
    for (const std::string& description :
         (personalityValuesProvider ? personalityValuesProvider()
                                    : defaultPersonalityValueLines())) {
        linesToTranslate.push_back(description + " = ");
    }

    linesToTranslate.emplace_back(
        "\n\n#################### Lines from key bindings #######################\n");
    for (const std::string& bindingLabel :
         (keyboardBindingsProvider ? keyboardBindingsProvider()
                                   : defaultKeyboardBindingLines())) {
        linesToTranslate.push_back(bindingLabel + " = ");
    }
}

gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>
TranslationFileWriter::collectBaseGameJsonStrings() {
    gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>> fileNameToGeneratedStrings;

    for (metadata::BaseRuleset baseRuleset : metadata::allBaseRulesets()) {
        GenerateStringsFromJSONs generatedStrings(baseRuleset);
        const std::string& rulesetFullName = metadata::fullName(baseRuleset);
        for (const auto& [fileKey, stringSet] : generatedStrings) {
            fileNameToGeneratedStrings.put(fileKey + " from " + rulesetFullName, stringSet);
        }
    }

    // Global Tutorials reside one level above the base rulesets in `jsons/Tutorials.json`.
    GenerateStringsFromJSONs tutorialStrings(
        getLocalFile("jsons"),
        [](const gdx::FileHandle& file) { return file.name() == "Tutorials.json"; });
    if (!tutorialStrings.empty()) {
        fileNameToGeneratedStrings.put("Global Tutorials", tutorialStrings.begin()->second);
    }

    return fileNameToGeneratedStrings;
}

void TranslationFileWriter::appendGeneratedStringsSections(
    std::vector<std::string>& linesToTranslate,
    const gdx::OrderedMap<std::string, gdx::OrderedSet<std::string>>& fileNameToGeneratedStrings) {
    for (const auto& [sectionKey, lines] : fileNameToGeneratedStrings) {
        if (lines.empty()) continue;
        linesToTranslate.push_back("\n#################### Lines from " + sectionKey +
                                   " ####################\n");
        for (const std::string& line : lines) {
            linesToTranslate.push_back(line);
        }
    }
}

// ============================================================================
// Parsing, Resolving, Autocorrecting, and Writing Language Files
// ============================================================================

std::string TranslationFileWriter::unEscapeNewLines(std::string_view str) {
    return gdx::str::replaceAll(str, "\\n", "\n");
}

std::string TranslationFileWriter::escapeNewLines(std::string_view str) {
    return gdx::str::replaceAll(str, "\n", "\\n");
}

std::string TranslationFileWriter::collapseExcessNewlines(std::string_view str) {
    // Replaces 4 or more consecutive '\n' characters with "\n\n\n" (matching Regex("\n{4,}")).
    std::string out;
    out.reserve(str.size());
    std::size_t consecutiveNewlines = 0;
    for (char c : str) {
        if (c == '\n') {
            ++consecutiveNewlines;
            if (consecutiveNewlines <= 3) {
                out.push_back(c);
            }
        } else {
            consecutiveNewlines = 0;
            out.push_back(c);
        }
    }
    return out;
}

std::vector<TranslationFileWriter::ParsedLine> TranslationFileWriter::parseLines(
    const std::vector<std::string>& linesToTranslate) {
    const std::size_t expectedCount = static_cast<std::size_t>(std::llround(
        static_cast<double>(linesToTranslate.size()) / EMPIRIC_LINES_TO_KEYS_FACTOR *
        EMPIRIC_PARSED_TO_KEYS_FACTOR));

    std::unordered_set<std::string> existingTranslationKeys;
    existingTranslationKeys.reserve(expectedCount);

    std::vector<ParsedLine> result;
    result.reserve(expectedCount);

    constexpr std::string_view sep = TranslationFileReader::keyValueSeparator;

    for (const std::string& line : linesToTranslate) {
        if (TranslationFileReader::isCommentLine(line)) {
            result.push_back(ParsedLine{line, false, {}, {}, {}});
            continue;
        }

        const std::size_t eqIndex = line.find(sep);
        if (eqIndex == std::string::npos) {
            result.push_back(ParsedLine{line, false, {}, {}, {}});
            continue;
        }

        const std::string translationKey =
            unEscapeNewLines(std::string_view(line).substr(0, eqIndex));
        const std::string hashMapKey = getPlaceholderText(translationKey);
        if (!existingTranslationKeys.insert(hashMapKey).second) {
            continue; // Do not add duplicate keys twice.
        }

        const std::string defaultValue = line.substr(eqIndex + sep.size());
        result.push_back(ParsedLine{line, true, translationKey, hashMapKey, defaultValue});
    }

    return result;
}

std::optional<TranslationFileWriter::LineResolution> TranslationFileWriter::resolveLine(
    const ParsedLine& parsedLine,
    const std::string& language,
    const Translations& translations,
    const Translations* baseTranslations) {
    const bool countsTowardTotal =
        (parsedLine.translationKey != Translations::conditionalOrderingKey);

    if (const TranslationEntry* existingTranslation = translations.get(parsedLine.hashMapKey)) {
        if (const std::string* existingValue = existingTranslation->getPtr(language)) {
            return LineResolution{*existingValue, true, countsTowardTotal};
        }
    }

    if (baseTranslations != nullptr) {
        if (const TranslationEntry* baseEntry = baseTranslations->get(parsedLine.hashMapKey)) {
            if (baseEntry->containsKey(language)) {
                // String is used in the mod but already exists in base translations — ignore.
                return std::nullopt;
            }
        }
    }

    if (!parsedLine.defaultValue.empty()) {
        return LineResolution{parsedLine.defaultValue, true, countsTowardTotal};
    }

    // String is not translated either here or in base.
    return LineResolution{"", false, countsTowardTotal};
}

int TranslationFileWriter::countTranslatableLines(const std::vector<ParsedLine>& parsedLines,
                                                  const std::string& referenceLanguage,
                                                  const Translations& translations,
                                                  const Translations* baseTranslations) {
    int count = 0;
    for (const ParsedLine& parsedLine : parsedLines) {
        if (!parsedLine.isTranslatable) continue;
        const std::optional<LineResolution> resolution =
            resolveLine(parsedLine, referenceLanguage, translations, baseTranslations);
        if (!resolution.has_value()) continue;
        if (resolution->countsTowardTotal) {
            ++count;
        }
    }
    return count;
}

int TranslationFileWriter::writeLanguageFile(const std::string& language,
                                             const std::vector<ParsedLine>& parsedLines,
                                             const Translations& translations,
                                             const Translations* baseTranslations,
                                             const std::optional<gdx::FileHandle>& modFolder,
                                             bool backup) {
    int translationsOfThisLanguage = 0;
    std::string stringBuilder;
    stringBuilder.reserve(parsedLines.size() * 40);

    // When treating a Mod, ensure we do not delete modder work for keys missing from JSON scans.
    std::unordered_set<std::string> oldTranslationsForLanguage;
    if (baseTranslations != nullptr) {
        for (const auto& [key, entry] : translations) {
            if (entry.containsKey(language)) {
                oldTranslationsForLanguage.insert(key);
            }
        }
    }

    for (const ParsedLine& parsedLine : parsedLines) {
        if (!parsedLine.isTranslatable) {
            if (gdx::str::startsWith(parsedLine.raw, SPECIAL_NEW_LINE_CODE)) {
                stringBuilder.push_back('\n');
            } else {
                stringBuilder.append(parsedLine.raw);
                stringBuilder.push_back('\n');
            }
            continue;
        }

        oldTranslationsForLanguage.erase(parsedLine.hashMapKey);

        const std::optional<LineResolution> resolution =
            resolveLine(parsedLine, language, translations, baseTranslations);
        if (!resolution.has_value()) continue;

        if (resolution->isTranslated) {
            ++translationsOfThisLanguage;
        } else if (resolution->countsTowardTotal) {
            stringBuilder.append(" # Requires translation!\n");
        }

        const std::string translationValue =
            autocorrectSingleParamMismatch(parsedLine.translationKey, resolution->value);
        appendTranslation(stringBuilder, parsedLine.translationKey, translationValue,
                          resolution->isTranslated);
    }

    const gdx::FileHandle file = getFileHandle(modFolder, buildLanguageFilePath(language, false));

    // Ensure we do not lose any modder's work that is missing templates.
    if (!oldTranslationsForLanguage.empty()) {
        appendUnusedOldTranslations(stringBuilder, file, oldTranslationsForLanguage);
    }

    // Collapse any sequence of 4+ newlines down to 3.
    const std::string finalFileText = collapseExcessNewlines(stringBuilder);

    if (backup) {
        const gdx::FileHandle backupFile =
            getFileHandle(modFolder, buildLanguageFilePath(language, true));
        if (backupFile.exists()) {
            backupFile.deleteFile();
        }
        if (file.exists()) {
            file.moveTo(backupFile);
        }
    }
    file.writeString(finalFileText, false, std::string(TranslationFileReader::charset));

    return translationsOfThisLanguage;
}

std::string TranslationFileWriter::autocorrectSingleParamMismatch(
    const std::string& translationKey, const std::string& translationValue) {
    if (translationValue.find('[') == std::string::npos) {
        return translationValue;
    }

    const std::vector<std::string> paramsOfKey = getPlaceholderParameters(translationKey);
    const std::vector<std::string> paramsOfValue = getPlaceholderParameters(translationValue);

    std::vector<std::string> paramsOfKeyNotInValue;
    for (const std::string& p : paramsOfKey) {
        if (!gdx::contains(paramsOfValue, p)) {
            paramsOfKeyNotInValue.push_back(p);
        }
    }

    std::vector<std::string> paramsOfValueNotInKey;
    for (const std::string& p : paramsOfValue) {
        if (!gdx::contains(paramsOfKey, p)) {
            paramsOfValueNotInKey.push_back(p);
        }
    }

    if (paramsOfKeyNotInValue.size() != 1 || paramsOfValueNotInKey.size() != 1) {
        return translationValue;
    }

    return gdx::str::replaceAll(translationValue,
                                "[" + paramsOfValueNotInKey.front() + "]",
                                "[" + paramsOfKeyNotInValue.front() + "]");
}

void TranslationFileWriter::appendUnusedOldTranslations(
    std::string& stringBuilder,
    const gdx::FileHandle& file,
    const std::unordered_set<std::string>& keysToPreserve) {
    stringBuilder.append("\n");
    stringBuilder.append("#################### Possibly unused ####################\n");
    stringBuilder.append(
        "# These were found in the original translation file, but not as required translation from the json scan.\n");
    stringBuilder.append("\n");

    const gdx::OrderedMap<std::string, std::string> oldTranslations =
        TranslationFileReader::read(file);

    // Mirror Kotlin `associateBy { it.key.getPlaceholderText() }`: preserves insertion order
    // while overwriting duplicate hashKey values with the last occurrence.
    gdx::OrderedMap<std::string, std::pair<std::string, std::string>> oldEntriesWithHashKey;
    for (const auto& [entryKey, entryVal] : oldTranslations) {
        oldEntriesWithHashKey.put(getPlaceholderText(entryKey), {entryKey, entryVal});
    }

    for (const auto& [hashKey, kv] : oldEntriesWithHashKey) {
        if (!keysToPreserve.contains(hashKey)) continue;
        appendTranslation(stringBuilder, kv.first, kv.second, true);
    }
}

void TranslationFileWriter::appendTranslation(std::string& stringBuilder,
                                              const std::string& key,
                                              const std::string& value,
                                              bool isTranslated) {
    stringBuilder.append(escapeNewLines(key));
    stringBuilder.append(TranslationFileReader::keyValueSeparator);
    if (isTranslated && value.empty()) {
        stringBuilder.append("\"\"\n");
    } else {
        stringBuilder.append(escapeNewLines(value));
        stringBuilder.push_back('\n');
    }
}

void TranslationFileWriter::writeLanguagePercentages(
    const std::unordered_map<std::string, CompletionPercentage>& percentages,
    const std::optional<gdx::FileHandle>& modFolder) {
    std::string output = "# Automatically generated - ";
    output.append(modFolder.has_value() ? "for your info only" : "do not edit manually");
    output.append("\n\n");

    std::vector<std::pair<std::string, CompletionPercentage>> sortedEntries(
        percentages.begin(), percentages.end());
    std::sort(sortedEntries.begin(), sortedEntries.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    for (std::size_t i = 0; i < sortedEntries.size(); ++i) {
        if (i > 0) output.push_back('\n');
        output.append(sortedEntries[i].first);
        output.append(" = ");
        output.append(sortedEntries[i].second.toFileString());
    }
    output.push_back('\n');

    getFileHandle(modFolder, std::string(TranslationFileReader::percentagesFileLocation))
        .writeString(output, false);
}

int TranslationFileWriter::getGeneratedStringsSize() {
    GenerateStringsFromJSONs generated(gdx::Gdx::files().local("jsons/Civ V - Vanilla"));
    int total = 0;
    for (const auto& section : generated) {
        for (const std::string& line : section.second) {
            if (!gdx::str::startsWith(line, SPECIAL_NEW_LINE_CODE)) {
                ++total;
            }
        }
    }
    return total;
}

std::string TranslationFileWriter::makeNumberedTranslatable(std::string_view uniqueText) {
    const std::vector<std::string> placeholderParameters = getPlaceholderParameters(uniqueText);
    if (placeholderParameters.empty()) {
        return std::string(uniqueText);
    }
    std::vector<std::string> newPlaceholders;
    newPlaceholders.reserve(placeholderParameters.size());
    for (const std::string& placeholderText : placeholderParameters) {
        addNumberedParameter(newPlaceholders, placeholderText);
    }
    return fillPlaceholders(uniqueText, newPlaceholders);
}

void TranslationFileWriter::addNumberedParameter(std::vector<std::string>& params,
                                                 const std::string& name) {
    if (!gdx::contains(params, name)) {
        params.push_back(name);
        return;
    }
    int suffix = 2;
    while (gdx::contains(params, name + std::to_string(suffix))) {
        ++suffix;
    }
    params.push_back(name + std::to_string(suffix));
}

// ============================================================================
// TranslationFileWriter — Fastlane Metadata & Changelog
// ============================================================================

std::string TranslationFileWriter::writeTranslatedFastlaneFiles(const Translations& translations) {
    try {
        writeFastlaneFiles(SHORT_DESCRIPTION_FILE,
                           translations.get(std::string(SHORT_DESCRIPTION_KEY)), false);
        writeFastlaneFiles(FULL_DESCRIPTION_FILE,
                           translations.get(std::string(FULL_DESCRIPTION_KEY)), true);
        updateFastlaneChangelog();

        return tr("Fastlane files are generated successfully.");
    } catch (const std::exception& ex) {
        utils::Log::error("Failed to generate fastlane files", ex);
        return ex.what() ? std::string(ex.what()) : std::string("std::exception");
    } catch (...) {
        utils::Log::error("Failed to generate fastlane files: unknown error");
        return "Unknown exception";
    }
}

void TranslationFileWriter::writeFastlaneFiles(std::string_view fileName,
                                               const TranslationEntry* translationEntry,
                                               bool endWithNewline) {
    if (translationEntry == nullptr) return;
    for (const auto& [language, translated] : *translationEntry) {
        std::string fileContent = translated;
        if (endWithNewline && !gdx::str::endsWith(fileContent, "\n")) {
            fileContent.push_back('\n');
        } else if (!endWithNewline && gdx::str::endsWith(fileContent, "\n")) {
            fileContent.pop_back();
        }
        const std::filesystem::path dirPath =
            std::filesystem::path(std::string(FASTLANE_PATH) +
                                  metadata::fastlaneFolderForLanguage(language));
        std::error_code ec;
        std::filesystem::create_directories(dirPath, ec);
        writeWholeFileOrThrow(dirPath / std::string(fileName), fileContent);
    }
}

void TranslationFileWriter::updateFastlaneChangelog() {
    // Relative paths assume working directory is android/assets, matching upstream.
    const std::string changelogText = readWholeFileOrThrow("../../changelog.md");
    const std::size_t headerPos = changelogText.find("## ");
    if (headerPos == std::string::npos) {
        throw std::runtime_error("Could not find '## ' version header in ../../changelog.md");
    }

    // Match Regex("## \\S*([^#]*)"): skip "## " and non-whitespace version token.
    std::size_t bodyStart = headerPos + 3;
    while (bodyStart < changelogText.size() &&
           !std::isspace(static_cast<unsigned char>(changelogText[bodyStart]))) {
        ++bodyStart;
    }
    const std::size_t nextHash = changelogText.find('#', bodyStart);
    const std::string_view rawSection =
        nextHash == std::string::npos
            ? std::string_view(changelogText).substr(bodyStart)
            : std::string_view(changelogText).substr(bodyStart, nextHash - bodyStart);
    const std::string versionChangelog = gdx::str::trim(rawSection);

    const std::string buildConfigText =
        readWholeFileOrThrow("../../buildSrc/src/main/kotlin/BuildConfig.kt");
    constexpr std::string_view kAppCodePrefix = "appCodeNumber = ";
    const std::size_t codePos = buildConfigText.find(kAppCodePrefix);
    if (codePos == std::string::npos) {
        throw std::runtime_error("Could not find 'appCodeNumber = ' in BuildConfig.kt");
    }
    std::size_t digitPos = codePos + kAppCodePrefix.size();
    std::string versionNumber;
    while (digitPos < buildConfigText.size() &&
           buildConfigText[digitPos] >= '0' && buildConfigText[digitPos] <= '9') {
        versionNumber.push_back(buildConfigText[digitPos]);
        ++digitPos;
    }

    const std::filesystem::path outFile =
        std::filesystem::path(std::string(FASTLANE_PATH) + "en-US/changelogs/" +
                              versionNumber + ".txt");
    writeWholeFileOrThrow(outFile, versionChangelog);
}

} // namespace unciv::models::translations
