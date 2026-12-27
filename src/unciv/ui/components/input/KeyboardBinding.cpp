#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include "gdx/Input.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationFileWriter.hpp"

#include <ostream>
#include <regex>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::ui::components::input {

namespace {

std::string unCamelCase(const std::string& name) {
    // Mirrors: private val unCamelCaseRegex = Regex("([A-Z])([A-Z])([a-z])|([a-z])([A-Z])")
    //          unCamelCaseRegex.replace(name, "$1$4 $2$3$5")
    static const std::regex kRegex("([A-Z])([A-Z])([a-z])|([a-z])([A-Z])");
    return std::regex_replace(name, kRegex, "$1$4 $2$3$5");
}

KeyboardBindingInfo makeInfo(
    KeyboardBinding binding,
    const char* nameStr,
    KeyboardBindingCategory cat,
    std::optional<std::string> explicitLabel = std::nullopt,
    std::optional<KeyCharAndCode> explicitKey = std::nullopt
) {
    std::string name(nameStr);
    std::string lbl = explicitLabel.has_value() ? std::move(*explicitLabel) : unCamelCase(name);
    KeyCharAndCode key = explicitKey.has_value()
        ? *explicitKey
        : KeyCharAndCode(name.empty() ? '\0' : name[0]);
    return KeyboardBindingInfo{
        binding,
        std::move(name),
        cat,
        std::move(lbl),
        key,
        cat == KeyboardBindingCategory::None
    };
}

// Overload helpers matching Kotlin helper constructors 1:1.
KeyboardBindingInfo makeInfoKey(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat, KeyCharAndCode key) {
    return makeInfo(binding, nameStr, cat, std::nullopt, key);
}

KeyboardBindingInfo makeInfoChar(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat, char ch) {
    return makeInfo(binding, nameStr, cat, std::nullopt, KeyCharAndCode(ch));
}

KeyboardBindingInfo makeInfoCode(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat, int keyCode) {
    return makeInfo(binding, nameStr, cat, std::nullopt, KeyCharAndCode(keyCode));
}

KeyboardBindingInfo makeInfoLabelKey(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat,
    std::string label, KeyCharAndCode key) {
    return makeInfo(binding, nameStr, cat, std::move(label), key);
}

KeyboardBindingInfo makeInfoLabelChar(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat,
    std::string label, char ch) {
    return makeInfo(binding, nameStr, cat, std::move(label), KeyCharAndCode(ch));
}

KeyboardBindingInfo makeInfoLabelCode(
    KeyboardBinding binding, const char* nameStr, KeyboardBindingCategory cat,
    std::string label, int keyCode) {
    return makeInfo(binding, nameStr, cat, std::move(label), KeyCharAndCode(keyCode));
}

const std::array<KeyboardBindingCategoryInfo, KEYBOARD_BINDING_CATEGORY_COUNT>& categoryTable() {
    using Cat = KeyboardBindingCategory;
    static const std::array<KeyboardBindingCategoryInfo, KEYBOARD_BINDING_CATEGORY_COUNT> kTable = {{
        {Cat::None, "None", unCamelCase("None"), {Cat::None}},
        {Cat::MainMenu, "MainMenu", unCamelCase("MainMenu"), {Cat::MainMenu}},
        {Cat::WorldScreen, "WorldScreen", unCamelCase("WorldScreen"),
            {Cat::WorldScreen, Cat::MapPanning, Cat::UnitActions}},
        {Cat::AutoPlayMenu, "AutoPlayMenu", "AutoPlay menu", {Cat::AutoPlayMenu}},
        {Cat::NextTurnMenu, "NextTurnMenu", "NextTurn menu", {Cat::NextTurnMenu}},
        {Cat::MapPanning, "MapPanning", unCamelCase("MapPanning"),
            {Cat::MapPanning, Cat::WorldScreen}},
        {Cat::UnitActions, "UnitActions", unCamelCase("UnitActions"),
            {Cat::WorldScreen}},
        {Cat::CityScreen, "CityScreen", unCamelCase("CityScreen"), {Cat::CityScreen}},
        {Cat::CityScreenConstructionMenu, "CityScreenConstructionMenu",
            unCamelCase("CityScreenConstructionMenu"), {Cat::CityScreenConstructionMenu}},
        {Cat::Civilopedia, "Civilopedia", unCamelCase("Civilopedia"), {Cat::Civilopedia}},
        {Cat::Popups, "Popups", unCamelCase("Popups"), {Cat::Popups}},
    }};
    return kTable;
}

const std::array<KeyboardBindingInfo, KEYBOARD_BINDING_COUNT>& bindingTable() {
    using B = KeyboardBinding;
    using Cat = KeyboardBindingCategory;
    using Keys = gdx::Input::Keys;
    using Stat = unciv::models::stats::Stat;
    using StatUtil = unciv::models::stats::StatUtil;

    static const std::array<KeyboardBindingInfo, KEYBOARD_BINDING_COUNT> kTable = {{
        makeInfoKey(B::None, "None", Cat::None, KeyCharAndCode::UNKNOWN),

        // MainMenu
        makeInfoLabelKey(B::QuitMainMenu, "QuitMainMenu", Cat::MainMenu, "Quit", KeyCharAndCode::BACK),
        makeInfo(B::Resume, "Resume", Cat::MainMenu),
        makeInfo(B::Quickstart, "Quickstart", Cat::MainMenu),
        makeInfoLabelKey(B::StartNewGame, "StartNewGame", Cat::MainMenu, "Start new game", KeyCharAndCode('N')),
        makeInfoLabelKey(B::MainMenuLoad, "MainMenuLoad", Cat::MainMenu, "Load game", KeyCharAndCode('L')),
        makeInfo(B::Multiplayer, "Multiplayer", Cat::MainMenu),
        makeInfoLabelKey(B::MapEditor, "MapEditor", Cat::MainMenu, "Map editor", KeyCharAndCode('E')),
        makeInfoLabelKey(B::ModManager, "ModManager", Cat::MainMenu, "Mods", KeyCharAndCode('D')),
        makeInfoLabelKey(B::Scenarios, "Scenarios", Cat::MainMenu, "Scenarios", KeyCharAndCode('S')),
        makeInfoLabelKey(B::MainMenuOptions, "MainMenuOptions", Cat::MainMenu, "Options", KeyCharAndCode('O')),

        // WorldScreen
        makeInfoLabelKey(B::DeselectOrQuit, "DeselectOrQuit", Cat::WorldScreen, "Deselect then Quit", KeyCharAndCode::BACK),
        makeInfoKey(B::Menu, "Menu", Cat::WorldScreen, KeyCharAndCode::TAB),
        makeInfo(B::NextTurn, "NextTurn", Cat::WorldScreen),
        makeInfoKey(B::NextTurnAlternate, "NextTurnAlternate", Cat::WorldScreen, KeyCharAndCode::SPACE),
        makeInfoLabelKey(B::AutoPlayMenu, "AutoPlayMenu", Cat::WorldScreen, "Open AutoPlay menu", KeyCharAndCode::UNKNOWN),
        makeInfoLabelKey(B::AutoPlay, "AutoPlay", Cat::WorldScreen, "Start AutoPlay", KeyCharAndCode::ctrl('a')),
        makeInfo(B::EmpireOverview, "EmpireOverview", Cat::WorldScreen),
        makeInfoKey(B::MusicPlayer, "MusicPlayer", Cat::WorldScreen, KeyCharAndCode::ctrl('m')),
        makeInfoChar(B::DeveloperConsole, "DeveloperConsole", Cat::WorldScreen, '`'),
        makeInfoLabelChar(B::PrevIdleButton, "PrevIdleButton", Cat::WorldScreen, "Idle Prev", ','),
        makeInfoLabelChar(B::NextIdleButton, "NextIdleButton", Cat::WorldScreen, "Idle Next", '.'),
        makeInfoChar(B::Cycle, "Cycle", Cat::WorldScreen, ';'),

        // Civ5-inspired WorldScreen bindings
        makeInfoCode(B::Civilopedia, "Civilopedia", Cat::WorldScreen, Keys::F1),
        makeInfoCode(B::EmpireOverviewTrades, "EmpireOverviewTrades", Cat::WorldScreen, Keys::F2),
        makeInfoCode(B::EmpireOverviewUnits, "EmpireOverviewUnits", Cat::WorldScreen, Keys::F3),
        makeInfoCode(B::EmpireOverviewPolitics, "EmpireOverviewPolitics", Cat::WorldScreen, Keys::F4),
        makeInfoCode(B::SocialPolicies, "SocialPolicies", Cat::WorldScreen, Keys::F5),
        makeInfoCode(B::TechnologyTree, "TechnologyTree", Cat::WorldScreen, Keys::F6),
        makeInfoCode(B::EmpireOverviewNotifications, "EmpireOverviewNotifications", Cat::WorldScreen, Keys::F7),
        makeInfoLabelCode(B::VictoryScreen, "VictoryScreen", Cat::WorldScreen, "Victory status", Keys::F8),
        makeInfoCode(B::EmpireOverviewStats, "EmpireOverviewStats", Cat::WorldScreen, Keys::F9),
        makeInfoCode(B::EmpireOverviewResources, "EmpireOverviewResources", Cat::WorldScreen, Keys::F10),
        makeInfoCode(B::QuickSave, "QuickSave", Cat::WorldScreen, Keys::F11),
        makeInfoCode(B::QuickLoad, "QuickLoad", Cat::WorldScreen, Keys::F12),
        makeInfoCode(B::ViewCapitalCity, "ViewCapitalCity", Cat::WorldScreen, Keys::HOME),
        makeInfoKey(B::Options, "Options", Cat::WorldScreen, KeyCharAndCode::ctrl('o')),
        makeInfoKey(B::SaveGame, "SaveGame", Cat::WorldScreen, KeyCharAndCode::ctrl('s')),
        makeInfoKey(B::LoadGame, "LoadGame", Cat::WorldScreen, KeyCharAndCode::ctrl('l')),
        makeInfoKey(B::ToggleResourceDisplay, "ToggleResourceDisplay", Cat::WorldScreen, KeyCharAndCode::ctrl('r')),
        makeInfoKey(B::ToggleYieldDisplay, "ToggleYieldDisplay", Cat::WorldScreen, KeyCharAndCode::ctrl('y')),

        makeInfoKey(B::QuitGame, "QuitGame", Cat::WorldScreen, KeyCharAndCode::ctrl('q')),
        makeInfoKey(B::NewGame, "NewGame", Cat::WorldScreen, KeyCharAndCode::ctrl('n')),
        makeInfoKey(B::Diplomacy, "Diplomacy", Cat::WorldScreen, KeyCharAndCode::UNKNOWN),
        makeInfoKey(B::Espionage, "Espionage", Cat::WorldScreen, KeyCharAndCode::UNKNOWN),
        makeInfoKey(B::Undo, "Undo", Cat::WorldScreen, KeyCharAndCode::ctrl('z')),
        makeInfoLabelKey(B::ToggleUI, "ToggleUI", Cat::WorldScreen, "Toggle UI", KeyCharAndCode::ctrl('u')),
        makeInfoKey(B::ToggleWorkedTilesDisplay, "ToggleWorkedTilesDisplay", Cat::WorldScreen, KeyCharAndCode::UNKNOWN),
        makeInfoKey(B::ToggleMovementDisplay, "ToggleMovementDisplay", Cat::WorldScreen, KeyCharAndCode::UNKNOWN),
        makeInfoKey(B::ToggleImprovementDisplay, "ToggleImprovementDisplay", Cat::WorldScreen, KeyCharAndCode::UNKNOWN),
        makeInfoCode(B::ZoomIn, "ZoomIn", Cat::WorldScreen, Keys::NUMPAD_ADD),
        makeInfoCode(B::ZoomOut, "ZoomOut", Cat::WorldScreen, Keys::NUMPAD_SUBTRACT),

        // Map Panning
        makeInfoCode(B::PanUp, "PanUp", Cat::MapPanning, Keys::UP),
        makeInfoCode(B::PanLeft, "PanLeft", Cat::MapPanning, Keys::LEFT),
        makeInfoCode(B::PanDown, "PanDown", Cat::MapPanning, Keys::DOWN),
        makeInfoCode(B::PanRight, "PanRight", Cat::MapPanning, Keys::RIGHT),
        makeInfoChar(B::PanUpAlternate, "PanUpAlternate", Cat::MapPanning, 'W'),
        makeInfoChar(B::PanLeftAlternate, "PanLeftAlternate", Cat::MapPanning, 'A'),
        makeInfoChar(B::PanDownAlternate, "PanDownAlternate", Cat::MapPanning, 'S'),
        makeInfoChar(B::PanRightAlternate, "PanRightAlternate", Cat::MapPanning, 'D'),

        // Unit Actions
        makeInfoLabelChar(B::SwapUnits, "SwapUnits", Cat::UnitActions, "Swap units", 'y'),
        makeInfoChar(B::Automate, "Automate", Cat::UnitActions, 'm'),
        makeInfoLabelChar(B::ConnectRoad, "ConnectRoad", Cat::UnitActions, "Connect road", 'c'),
        makeInfoLabelChar(B::StopAutomation, "StopAutomation", Cat::UnitActions, "Stop automation", 'm'),
        makeInfoLabelChar(B::StopMovement, "StopMovement", Cat::UnitActions, "Stop movement", 'm'),
        makeInfoLabelChar(B::ShowUnitDestination, "ShowUnitDestination", Cat::UnitActions, "Show unit destination", 'j'),
        makeInfoChar(B::Sleep, "Sleep", Cat::UnitActions, 'f'),
        makeInfoLabelChar(B::SleepUntilHealed, "SleepUntilHealed", Cat::UnitActions, "Sleep until healed", 'h'),
        makeInfoChar(B::Fortify, "Fortify", Cat::UnitActions, 'f'),
        makeInfoLabelChar(B::FortifyUntilHealed, "FortifyUntilHealed", Cat::UnitActions, "Fortify until healed", 'h'),
        makeInfoChar(B::Explore, "Explore", Cat::UnitActions, 'x'),
        makeInfoLabelChar(B::StopExploration, "StopExploration", Cat::UnitActions, "Stop exploration", 'x'),
        makeInfoChar(B::Promote, "Promote", Cat::UnitActions, 'o'),
        makeInfoChar(B::Upgrade, "Upgrade", Cat::UnitActions, 'u'),
        makeInfoChar(B::Transform, "Transform", Cat::UnitActions, 'k'),
        makeInfoChar(B::Pillage, "Pillage", Cat::UnitActions, 'p'),
        makeInfoChar(B::Paradrop, "Paradrop", Cat::UnitActions, 'p'),
        makeInfoChar(B::AirSweep, "AirSweep", Cat::UnitActions, 'a'),
        makeInfoLabelChar(B::SetUp, "SetUp", Cat::UnitActions, "Set up", 't'),
        makeInfoLabelChar(B::FoundCity, "FoundCity", Cat::UnitActions, "Found city", 'c'),
        makeInfoLabelChar(B::ConstructImprovement, "ConstructImprovement", Cat::UnitActions, "Construct improvement", 'i'),
        makeInfoLabelChar(B::Repair, "Repair", Cat::UnitActions, Constants::repair, 'r'),
        makeInfoChar(B::Create, "Create", Cat::UnitActions, 'i'),
        makeInfoChar(B::HurryResearch, "HurryResearch", Cat::UnitActions, 'g'),
        makeInfoChar(B::HurryWonder, "HurryWonder", Cat::UnitActions, 'g'),
        makeInfoLabelChar(B::HurryBuilding, "HurryBuilding", Cat::UnitActions, "Hurry Construction", 'g'),
        makeInfoChar(B::ConductTradeMission, "ConductTradeMission", Cat::UnitActions, 'g'),
        makeInfoLabelChar(B::FoundReligion, "FoundReligion", Cat::UnitActions, "Found a Religion", 'g'),
        makeInfoLabelChar(B::TriggerUnique, "TriggerUnique", Cat::UnitActions, "Trigger unique", 'g'),
        makeInfoChar(B::SpreadReligion, "SpreadReligion", Cat::UnitActions, 'g'),
        makeInfoChar(B::RemoveHeresy, "RemoveHeresy", Cat::UnitActions, 'h'),
        makeInfoLabelChar(B::EnhanceReligion, "EnhanceReligion", Cat::UnitActions, "Enhance a Religion", 'g'),
        makeInfoLabelKey(B::DisbandUnit, "DisbandUnit", Cat::UnitActions, "Disband unit", KeyCharAndCode::DEL),
        makeInfoLabelKey(B::GiftUnit, "GiftUnit", Cat::UnitActions, "Gift unit", KeyCharAndCode::UNKNOWN),
        makeInfoChar(B::Skip, "Skip", Cat::UnitActions, 'z'),
        makeInfoLabelCode(B::ShowAdditionalActions, "ShowAdditionalActions", Cat::UnitActions, "Show more", Keys::PAGE_DOWN),
        makeInfoLabelCode(B::HideAdditionalActions, "HideAdditionalActions", Cat::UnitActions, "Back", Keys::PAGE_UP),
        makeInfoLabelChar(B::AddInCapital, "AddInCapital", Cat::UnitActions, "Add in capital", 'g'),

        // AutoPlayMenu
        makeInfoLabelChar(B::AutoPlayMenuEndTurn, "AutoPlayMenuEndTurn", Cat::AutoPlayMenu, "AutoPlay End Turn", 't'),
        makeInfoLabelChar(B::AutoPlayMenuMilitary, "AutoPlayMenuMilitary", Cat::AutoPlayMenu, "AutoPlay Military Once", 'm'),
        makeInfoLabelChar(B::AutoPlayMenuCivilians, "AutoPlayMenuCivilians", Cat::AutoPlayMenu, "AutoPlay Civilians Once", 'c'),
        makeInfoLabelChar(B::AutoPlayMenuEconomy, "AutoPlayMenuEconomy", Cat::AutoPlayMenu, "AutoPlay Economy Once", 'e'),

        // NextTurnMenu
        makeInfoLabelChar(B::NextTurnMenuNextTurn, "NextTurnMenuNextTurn", Cat::NextTurnMenu, "Next Turn", 'n'),
        makeInfoLabelChar(B::NextTurnMenuMoveAutomatedUnits, "NextTurnMenuMoveAutomatedUnits", Cat::NextTurnMenu, "Move Automated Units", 'm'),

        // City Screen
        makeInfoLabelKey(B::AddConstruction, "AddConstruction", Cat::CityScreen, "Add to or remove from queue", KeyCharAndCode::RETURN),
        makeInfoLabelCode(B::RaisePriority, "RaisePriority", Cat::CityScreen, "Raise queue priority", Keys::UP),
        makeInfoLabelCode(B::LowerPriority, "LowerPriority", Cat::CityScreen, "Lower queue priority", Keys::DOWN),
        makeInfoChar(B::BuyConstruction, "BuyConstruction", Cat::CityScreen, 'b'),
        makeInfoChar(B::BuyTile, "BuyTile", Cat::CityScreen, 't'),
        makeInfoLabelChar(B::BuildUnits, "BuildUnits", Cat::CityScreen, "Buildable Units", 'u'),
        makeInfoLabelChar(B::BuildBuildings, "BuildBuildings", Cat::CityScreen, "Buildable Buildings", 'l'),
        makeInfoLabelChar(B::BuildWonders, "BuildWonders", Cat::CityScreen, "Buildable Wonders", 'w'),
        makeInfoLabelChar(B::BuildNationalWonders, "BuildNationalWonders", Cat::CityScreen, "Buildable National Wonders", 'n'),
        makeInfoLabelChar(B::BuildInternationalProjects, "BuildInternationalProjects", Cat::CityScreen, "International Projects", 'i'),
        makeInfoLabelChar(B::BuildOther, "BuildOther", Cat::CityScreen, "Other Constructions", 'o'),
        makeInfoLabelKey(B::BuildDisabled, "BuildDisabled", Cat::CityScreen, "Disabled Constructions", KeyCharAndCode::ctrl('h')),
        makeInfoCode(B::NextCity, "NextCity", Cat::CityScreen, Keys::RIGHT),
        makeInfoCode(B::PreviousCity, "PreviousCity", Cat::CityScreen, Keys::LEFT),
        makeInfoChar(B::ShowStats, "ShowStats", Cat::CityScreen, 's'),
        makeInfoLabelCode(B::ShowStatDetails, "ShowStatDetails", Cat::CityScreen, "Toggle Stat Details", Keys::NUMPAD_ADD),
        makeInfoChar(B::CitizenManagement, "CitizenManagement", Cat::CityScreen, 'c'),
        makeInfoChar(B::GreatPeopleDetail, "GreatPeopleDetail", Cat::CityScreen, 'g'),
        makeInfoChar(B::SpecialistDetail, "SpecialistDetail", Cat::CityScreen, 'p'),
        makeInfoChar(B::ReligionDetail, "ReligionDetail", Cat::CityScreen, 'r'),
        makeInfoChar(B::BuildingsDetail, "BuildingsDetail", Cat::CityScreen, 'd'),
        makeInfoKey(B::ResetCitizens, "ResetCitizens", Cat::CityScreen, KeyCharAndCode::ctrl('r')),
        makeInfoKey(B::AvoidGrowth, "AvoidGrowth", Cat::CityScreen, KeyCharAndCode::ctrl('a')),
        makeInfoLabelKey(B::NoFocus, "NoFocus", Cat::CityScreen, "Default Focus", KeyCharAndCode::ctrl('d')),
        makeInfoLabelKey(B::FoodFocus, "FoodFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Food) + "] Focus", KeyCharAndCode::ctrl('f')),
        makeInfoLabelKey(B::ProductionFocus, "ProductionFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Production) + "] Focus", KeyCharAndCode::ctrl('p')),
        makeInfoLabelKey(B::GoldFocus, "GoldFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Gold) + "] Focus", KeyCharAndCode::ctrl('g')),
        makeInfoLabelKey(B::ScienceFocus, "ScienceFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Science) + "] Focus", KeyCharAndCode::ctrl('s')),
        makeInfoLabelKey(B::CultureFocus, "CultureFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Culture) + "] Focus", KeyCharAndCode::ctrl('c')),
        makeInfoLabelKey(B::FaithFocus, "FaithFocus", Cat::CityScreen, "[" + StatUtil::name(Stat::Faith) + "] Focus", KeyCharAndCode::UNKNOWN),

        // CityScreenConstructionMenu
        makeInfoLabelChar(B::AddConstructionTop, "AddConstructionTop", Cat::CityScreenConstructionMenu, "Add to the top of the queue", 't'),
        makeInfoLabelKey(B::AddConstructionAll, "AddConstructionAll", Cat::CityScreenConstructionMenu, "Add to the queue in all cities", KeyCharAndCode::ctrl('a')),
        makeInfoLabelKey(B::AddConstructionAllTop, "AddConstructionAllTop", Cat::CityScreenConstructionMenu, "Add or move to the top in all cities", KeyCharAndCode::ctrl('t')),
        makeInfoLabelKey(B::RemoveConstructionAll, "RemoveConstructionAll", Cat::CityScreenConstructionMenu, "Remove from the queue in all cities", KeyCharAndCode::ctrl('r')),

        // Civilopedia
        makeInfoLabelChar(B::PediaBuildings, "PediaBuildings", Cat::Civilopedia, "Buildings", 'b'),
        makeInfoLabelChar(B::PediaWonders, "PediaWonders", Cat::Civilopedia, "Wonders", 'w'),
        makeInfoLabelChar(B::PediaResources, "PediaResources", Cat::Civilopedia, "Resources", 'r'),
        makeInfoLabelChar(B::PediaTerrains, "PediaTerrains", Cat::Civilopedia, "Terrains", 't'),
        makeInfoLabelChar(B::PediaImprovements, "PediaImprovements", Cat::Civilopedia, "Tile Improvements", 'i'),
        makeInfoLabelChar(B::PediaUnits, "PediaUnits", Cat::Civilopedia, "Units", 'u'),
        makeInfoLabelChar(B::PediaUnitTypes, "PediaUnitTypes", Cat::Civilopedia, "Unit types", 'y'),
        makeInfoLabelChar(B::PediaNations, "PediaNations", Cat::Civilopedia, "Nations", 'n'),
        makeInfoLabelKey(B::PediaTechnologies, "PediaTechnologies", Cat::Civilopedia, "Technologies", KeyCharAndCode::ctrl('t')),
        makeInfoLabelChar(B::PediaPromotions, "PediaPromotions", Cat::Civilopedia, "Promotions", 'p'),
        makeInfoLabelChar(B::PediaPolicies, "PediaPolicies", Cat::Civilopedia, "Policies", 'o'),
        makeInfoLabelChar(B::PediaBeliefs, "PediaBeliefs", Cat::Civilopedia, "Religions and Beliefs", 'f'),
        makeInfoLabelChar(B::PediaUnitNameGroups, "PediaUnitNameGroups", Cat::Civilopedia, "Unit Names", 'g'),
        makeInfoLabelCode(B::PediaTutorials, "PediaTutorials", Cat::Civilopedia, "Tutorials", Keys::F1),
        makeInfoLabelChar(B::PediaVictoryTypes, "PediaVictoryTypes", Cat::Civilopedia, "Victory Types", 'v'),
        makeInfoLabelChar(B::PediaDifficulties, "PediaDifficulties", Cat::Civilopedia, "Difficulty levels", 'd'),
        makeInfoLabelChar(B::PediaEras, "PediaEras", Cat::Civilopedia, "Eras", 'e'),
        makeInfoLabelChar(B::PediaSpeeds, "PediaSpeeds", Cat::Civilopedia, "Speeds", 's'),
        makeInfoLabelCode(B::PediaBack, "PediaBack", Cat::Civilopedia, "Back in history", Keys::BACKSPACE),
        makeInfoLabelCode(B::PediaHistory, "PediaHistory", Cat::Civilopedia, "Show history", Keys::F10),
        makeInfoLabelKey(B::PediaSearch, "PediaSearch", Cat::Civilopedia, "Open the Search Dialog", KeyCharAndCode::ctrl('f')),

        // Popups
        makeInfoLabelChar(B::Confirm, "Confirm", Cat::Popups, "Confirm Dialog", 'y'),
        makeInfoLabelChar(B::Cancel, "Cancel", Cat::Popups, "Cancel Dialog", 'n'),
        makeInfoKey(B::UpgradeAll, "UpgradeAll", Cat::Popups, KeyCharAndCode::ctrl('a')),
    }};
    return kTable;
}

const std::unordered_map<std::string, KeyboardBinding>& bindingByNameMap() {
    static const std::unordered_map<std::string, KeyboardBinding> kMap = [] {
        std::unordered_map<std::string, KeyboardBinding> m;
        m.reserve(KEYBOARD_BINDING_COUNT);
        for (const auto& info : bindingTable()) {
            m.emplace(info.name, info.binding);
        }
        return m;
    }();
    return kMap;
}

const std::unordered_map<std::string, KeyboardBindingCategory>& categoryByNameMap() {
    static const std::unordered_map<std::string, KeyboardBindingCategory> kMap = [] {
        std::unordered_map<std::string, KeyboardBindingCategory> m;
        m.reserve(KEYBOARD_BINDING_CATEGORY_COUNT);
        for (const auto& info : categoryTable()) {
            m.emplace(info.name, info.category);
        }
        return m;
    }();
    return kMap;
}

} // namespace

const std::array<KeyboardBindingCategory, KEYBOARD_BINDING_CATEGORY_COUNT>&
KeyboardBindingUtil::categoryEntries() {
    static const std::array<KeyboardBindingCategory, KEYBOARD_BINDING_CATEGORY_COUNT> kEntries = [] {
        std::array<KeyboardBindingCategory, KEYBOARD_BINDING_CATEGORY_COUNT> arr{};
        const auto& table = categoryTable();
        for (std::size_t i = 0; i < KEYBOARD_BINDING_CATEGORY_COUNT; ++i) {
            arr[i] = table[i].category;
        }
        return arr;
    }();
    return kEntries;
}

const KeyboardBindingCategoryInfo& KeyboardBindingUtil::categoryInfo(KeyboardBindingCategory cat) {
    const std::size_t idx = static_cast<std::size_t>(cat);
    if (idx >= KEYBOARD_BINDING_CATEGORY_COUNT) {
        throw std::out_of_range("Invalid KeyboardBindingCategory value");
    }
    return categoryTable()[idx];
}

const std::string& KeyboardBindingUtil::categoryName(KeyboardBindingCategory cat) {
    return categoryInfo(cat).name;
}

const std::string& KeyboardBindingUtil::categoryLabel(KeyboardBindingCategory cat) {
    return categoryInfo(cat).label;
}

const std::vector<KeyboardBindingCategory>& KeyboardBindingUtil::checkConflictsIn(
    KeyboardBindingCategory cat) {
    return categoryInfo(cat).conflictsIn;
}

std::optional<KeyboardBindingCategory> KeyboardBindingUtil::categoryFromName(std::string_view name) {
    const auto& map = categoryByNameMap();
    auto it = map.find(std::string(name));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

const std::array<KeyboardBinding, KEYBOARD_BINDING_COUNT>& KeyboardBindingUtil::entries() {
    static const std::array<KeyboardBinding, KEYBOARD_BINDING_COUNT> kEntries = [] {
        std::array<KeyboardBinding, KEYBOARD_BINDING_COUNT> arr{};
        const auto& table = bindingTable();
        for (std::size_t i = 0; i < KEYBOARD_BINDING_COUNT; ++i) {
            arr[i] = table[i].binding;
        }
        return arr;
    }();
    return kEntries;
}

const KeyboardBindingInfo& KeyboardBindingUtil::info(KeyboardBinding binding) {
    const std::size_t idx = static_cast<std::size_t>(binding);
    if (idx >= KEYBOARD_BINDING_COUNT) {
        throw std::out_of_range("Invalid KeyboardBinding value");
    }
    return bindingTable()[idx];
}

const std::string& KeyboardBindingUtil::name(KeyboardBinding binding) {
    return info(binding).name;
}

KeyboardBindingCategory KeyboardBindingUtil::category(KeyboardBinding binding) {
    return info(binding).category;
}

const std::string& KeyboardBindingUtil::label(KeyboardBinding binding) {
    return info(binding).label;
}

KeyCharAndCode KeyboardBindingUtil::defaultKey(KeyboardBinding binding) {
    return info(binding).defaultKey;
}

bool KeyboardBindingUtil::hidden(KeyboardBinding binding) {
    return info(binding).hidden;
}

std::optional<KeyboardBinding> KeyboardBindingUtil::safeValueOf(std::string_view name) {
    const auto& map = bindingByNameMap();
    auto it = map.find(std::string(name));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

KeyboardBinding KeyboardBindingUtil::valueOf(std::string_view name) {
    if (auto found = safeValueOf(name)) return *found;
    throw std::invalid_argument("Unknown KeyboardBinding: " + std::string(name));
}

std::string KeyboardBindingUtil::toString(KeyboardBinding binding) {
    const auto& bi = info(binding);
    return categoryName(bi.category) + "." + bi.name + "(" + bi.defaultKey.toString() + ")";
}

std::vector<std::string> KeyboardBindingUtil::getTranslationEntries() {
    std::vector<std::string> out;
    out.reserve(KEYBOARD_BINDING_CATEGORY_COUNT + KEYBOARD_BINDING_COUNT + 1);
    for (const auto& catInfo : categoryTable()) {
        out.push_back(catInfo.label);
    }
    for (const auto& bi : bindingTable()) {
        if (bi.label.find('[') == std::string::npos) {
            out.push_back(bi.label);
        }
    }
    out.emplace_back("[stat] Focus");
    return out;
}

void KeyboardBindingUtil::registerTranslationProvider() {
    unciv::models::translations::TranslationFileWriter::setKeyboardBindingsProvider(
        []() { return KeyboardBindingUtil::getTranslationEntries(); });
}

std::ostream& operator<<(std::ostream& os, KeyboardBindingCategory category) {
    return os << KeyboardBindingUtil::categoryName(category);
}

std::ostream& operator<<(std::ostream& os, KeyboardBinding binding) {
    return os << KeyboardBindingUtil::toString(binding);
}

} // namespace unciv::ui::components::input
