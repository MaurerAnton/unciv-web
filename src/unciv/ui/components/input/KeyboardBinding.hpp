#pragma once

#include "unciv/ui/components/input/KeyCharAndCode.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::components::input {

/**
 * Categories grouping [KeyboardBinding] entries in the Key Bindings options UI and
 * controlling conflict checking between categories.
 *
 * Mirrors `com.unciv.ui.components.input.KeyboardBinding.Category`.
 */
enum class KeyboardBindingCategory {
    None,
    MainMenu,
    WorldScreen,
    AutoPlayMenu,
    NextTurnMenu,
    MapPanning,
    UnitActions,
    CityScreen,
    CityScreenConstructionMenu,
    Civilopedia,
    Popups
};

inline constexpr std::size_t KEYBOARD_BINDING_CATEGORY_COUNT = 11;

/**
 * Database of supported "bindable" keyboard shortcuts.
 *
 * Mirrors `com.unciv.ui.components.input.KeyboardBinding` 1:1 (all 162 enum entries,
 * categories, labels, default keys, conflict rules, and translation entry generation).
 */
enum class KeyboardBinding {
    /** Used by KeyShortcutDispatcher::KeyShortcut to mark an old-style shortcut with a hardcoded key */
    None,

    // MainMenu
    QuitMainMenu,
    Resume,
    Quickstart,
    StartNewGame,
    MainMenuLoad,
    Multiplayer,
    MapEditor,
    ModManager,
    Scenarios,
    MainMenuOptions,

    // WorldScreen
    DeselectOrQuit,
    Menu,
    NextTurn,
    NextTurnAlternate,
    AutoPlayMenu,
    AutoPlay,
    EmpireOverview,
    MusicPlayer,
    DeveloperConsole,
    PrevIdleButton,
    NextIdleButton,
    Cycle,

    // Civ5-inspired WorldScreen bindings
    Civilopedia,
    EmpireOverviewTrades,
    EmpireOverviewUnits,
    EmpireOverviewPolitics,
    SocialPolicies,
    TechnologyTree,
    EmpireOverviewNotifications,
    VictoryScreen,
    EmpireOverviewStats,
    EmpireOverviewResources,
    QuickSave,
    QuickLoad,
    ViewCapitalCity,
    Options,
    SaveGame,
    LoadGame,
    ToggleResourceDisplay,
    ToggleYieldDisplay,

    QuitGame,
    NewGame,
    Diplomacy,
    Espionage,
    Undo,
    ToggleUI,
    ToggleWorkedTilesDisplay,
    ToggleMovementDisplay,
    ToggleImprovementDisplay,
    ZoomIn,
    ZoomOut,

    // Map Panning
    PanUp,
    PanLeft,
    PanDown,
    PanRight,
    PanUpAlternate,
    PanLeftAlternate,
    PanDownAlternate,
    PanRightAlternate,

    // Unit Actions
    SwapUnits,
    Automate,
    ConnectRoad,
    StopAutomation,
    StopMovement,
    ShowUnitDestination,
    Sleep,
    SleepUntilHealed,
    Fortify,
    FortifyUntilHealed,
    Explore,
    StopExploration,
    Promote,
    Upgrade,
    Transform,
    Pillage,
    Paradrop,
    AirSweep,
    SetUp,
    FoundCity,
    ConstructImprovement,
    Repair,
    Create,
    HurryResearch,
    HurryWonder,
    HurryBuilding,
    ConductTradeMission,
    FoundReligion,
    TriggerUnique,
    SpreadReligion,
    RemoveHeresy,
    EnhanceReligion,
    DisbandUnit,
    GiftUnit,
    Skip,
    ShowAdditionalActions,
    HideAdditionalActions,
    AddInCapital,

    // AutoPlayMenu
    AutoPlayMenuEndTurn,
    AutoPlayMenuMilitary,
    AutoPlayMenuCivilians,
    AutoPlayMenuEconomy,

    // NextTurnMenu
    NextTurnMenuNextTurn,
    NextTurnMenuMoveAutomatedUnits,

    // City Screen
    AddConstruction,
    RaisePriority,
    LowerPriority,
    BuyConstruction,
    BuyTile,
    BuildUnits,
    BuildBuildings,
    BuildWonders,
    BuildNationalWonders,
    BuildInternationalProjects,
    BuildOther,
    BuildDisabled,
    NextCity,
    PreviousCity,
    ShowStats,
    ShowStatDetails,
    CitizenManagement,
    GreatPeopleDetail,
    SpecialistDetail,
    ReligionDetail,
    BuildingsDetail,
    ResetCitizens,
    AvoidGrowth,
    NoFocus,
    FoodFocus,
    ProductionFocus,
    GoldFocus,
    ScienceFocus,
    CultureFocus,
    FaithFocus,

    // CityScreenConstructionMenu
    AddConstructionTop,
    AddConstructionAll,
    AddConstructionAllTop,
    RemoveConstructionAll,

    // Civilopedia
    PediaBuildings,
    PediaWonders,
    PediaResources,
    PediaTerrains,
    PediaImprovements,
    PediaUnits,
    PediaUnitTypes,
    PediaNations,
    PediaTechnologies,
    PediaPromotions,
    PediaPolicies,
    PediaBeliefs,
    PediaUnitNameGroups,
    PediaTutorials,
    PediaVictoryTypes,
    PediaDifficulties,
    PediaEras,
    PediaSpeeds,
    PediaBack,
    PediaHistory,
    PediaSearch,

    // Popups
    Confirm,
    Cancel,
    UpgradeAll
};

inline constexpr std::size_t KEYBOARD_BINDING_COUNT = 162;

/** Static metadata for a [KeyboardBindingCategory] entry. */
struct KeyboardBindingCategoryInfo {
    KeyboardBindingCategory category;
    std::string name;
    std::string label;
    std::vector<KeyboardBindingCategory> conflictsIn;
};

/** Static metadata for a [KeyboardBinding] entry. */
struct KeyboardBindingInfo {
    KeyboardBinding binding;
    std::string name;
    KeyboardBindingCategory category;
    std::string label;
    KeyCharAndCode defaultKey;
    bool hidden;
};

/**
 * Companion and member utilities mirroring `KeyboardBinding` and `KeyboardBinding.Category`.
 */
class KeyboardBindingUtil {
public:
    using Category = KeyboardBindingCategory;

    static const std::array<KeyboardBindingCategory, KEYBOARD_BINDING_CATEGORY_COUNT>& categoryEntries();
    static const KeyboardBindingCategoryInfo& categoryInfo(KeyboardBindingCategory category);
    static const std::string& categoryName(KeyboardBindingCategory category);
    static const std::string& categoryLabel(KeyboardBindingCategory category);
    static const std::vector<KeyboardBindingCategory>& checkConflictsIn(KeyboardBindingCategory category);
    static std::optional<KeyboardBindingCategory> categoryFromName(std::string_view name);

    static const std::array<KeyboardBinding, KEYBOARD_BINDING_COUNT>& entries();
    static const KeyboardBindingInfo& info(KeyboardBinding binding);
    static const std::string& name(KeyboardBinding binding);
    static KeyboardBindingCategory category(KeyboardBinding binding);
    static const std::string& label(KeyboardBinding binding);
    static KeyCharAndCode defaultKey(KeyboardBinding binding);
    static bool hidden(KeyboardBinding binding);

    static std::optional<KeyboardBinding> safeValueOf(std::string_view name);
    static KeyboardBinding valueOf(std::string_view name);

    /** Debug helper mirroring `override fun toString() = "$category.$name($defaultKey)"`. */
    static std::string toString(KeyboardBinding binding);

    /**
     * Generates all translation keys for categories and bindings, mirroring
     * `KeyboardBinding.getTranslationEntries()`.
     */
    static std::vector<std::string> getTranslationEntries();

    /** Registers `getTranslationEntries()` with `TranslationFileWriter::setKeyboardBindingsProvider`. */
    static void registerTranslationProvider();
};

// Free helper functions mirroring Kotlin enum property access.
inline const std::string& bindingName(KeyboardBinding b) { return KeyboardBindingUtil::name(b); }
inline KeyboardBindingCategory bindingCategory(KeyboardBinding b) { return KeyboardBindingUtil::category(b); }
inline const std::string& bindingLabel(KeyboardBinding b) { return KeyboardBindingUtil::label(b); }
inline KeyCharAndCode bindingDefaultKey(KeyboardBinding b) { return KeyboardBindingUtil::defaultKey(b); }
inline bool bindingHidden(KeyboardBinding b) { return KeyboardBindingUtil::hidden(b); }

std::ostream& operator<<(std::ostream& os, KeyboardBindingCategory category);
std::ostream& operator<<(std::ostream& os, KeyboardBinding binding);

} // namespace unciv::ui::components::input
