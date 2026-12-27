#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/UnitAction.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen::unit::actions {

class UnitActionsTable;

/**
 * The unit action types the UI knows about, with all their UI properties: icon, sound,
 * key binding, default use frequency, and preferred page.
 *
 * Most are backed by a logic [models::UnitActionType] (taking `value` from there); the UI-only
 * ones (see [UiOnlyUnitActions]) are not.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.actions.UiUnitActionType` 1:1 in exact
 * declaration order.
 */
enum class UiUnitActionType {
    StopEscortFormation,
    EscortFormation,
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
    Guard,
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
    CreateImprovement,
    HurryResearch,
    HurryPolicy,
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
    AddInCapital
};

inline constexpr std::size_t UI_UNIT_ACTION_TYPE_COUNT = 42;

/**
 * Companion utilities, per-entry metadata, icon getters, sound, key bindings, dynamic use
 * frequency, and dynamic page preference for [UiUnitActionType].
 *
 * Mirrors the properties, methods, and companion object of `UiUnitActionType` 1:1.
 */
class UiUnitActionTypeUtil {
public:
    using ImageGetterFn = std::function<std::shared_ptr<gdx::Actor>()>;

    UiUnitActionTypeUtil() = delete;

    static const std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT>& entries();
    static const std::array<UiUnitActionType, UI_UNIT_ACTION_TYPE_COUNT>& values();

    /** Canonical Kotlin enum constant name (e.g. `"SwapUnits"`, `"FoundCity"`). */
    static const std::string& name(UiUnitActionType actionType);

    /** Zero-based declaration ordinal matching Kotlin `Enum.ordinal`. */
    static int ordinal(UiUnitActionType actionType) noexcept;

    /** Backing logic [models::UnitActionType], or `std::nullopt` for UI-only action types. */
    static std::optional<models::UnitActionType> type(UiUnitActionType actionType);

    /** Default label / translation template (`UiUnitActionType.value`). */
    static const std::string& value(UiUnitActionType actionType);

    /** Optional portrait factory; empty for types whose icon depends on outside factors. */
    static ImageGetterFn imageGetter(UiUnitActionType actionType);

    /** If "Auto Unit Cycle" and this flag are on, the action skips to the next unit. */
    static bool isSkippingToNextUnit(UiUnitActionType actionType);

    /** Sound played on activation. */
    static const models::UncivSound& uncivSound(UiUnitActionType actionType);

    /** Base default use frequency before dynamic or unique overrides. */
    static float defaultUseFrequency(UiUnitActionType actionType);

    /** Keyboard binding of the same name (or `Create` for `CreateImprovement`), else `None`. */
    static components::input::KeyboardBinding binding(UiUnitActionType actionType);

    /**
     * The use frequency for [actionType], before `UnitActionModifiers::getUseFrequency` applies
     * the modifiers of the action's unique.
     */
    static float getDefaultUseFrequency(UiUnitActionType actionType,
                                        const view::MapUnitView& unit,
                                        const view::UnitActionView* unitAction = nullptr);

    /**
     * How often this action is used: higher means more frequent and earlier page placement.
     * 100 is very frequent, 50 is somewhat frequent, < 25 is press-once multi-turn movement,
     * and > 100 highlights rare high-attention actions like Promote or Upgrade.
     */
    static float getUseFrequency(UiUnitActionType actionType,
                                 const view::MapUnitView& unit,
                                 const view::UnitActionView* unitAction = nullptr);

    /** The preferred 0-based page for [actionType], for [unit] in its current state. */
    static int getPage(UiUnitActionType actionType, const view::MapUnitView& unit);

    /** Looks up the [UiUnitActionType] backed by logic [logicType], or `std::nullopt`. */
    static std::optional<UiUnitActionType> forType(models::UnitActionType logicType);

    /** Looks up the [UiUnitActionType] backed by logic [logicType], throwing if missing. */
    static UiUnitActionType of(models::UnitActionType logicType);

    /** Lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static UiUnitActionType valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum name; returns `std::nullopt` if absent. */
    static std::optional<UiUnitActionType> safeValueOf(std::string_view enumName);

    /** Wires `UnitUpgradeMenu::RuntimeHooks::getUpgradeSound` to `UiUnitActionType::Upgrade`. */
    static void registerRuntimeHooks();
};

std::ostream& operator<<(std::ostream& os, UiUnitActionType actionType);

/**
 * UI Unit Action - what the UI works with, instead of calling `UnitActions` directly.
 *
 * Either wraps a [view::UnitActionView] (via the secondary constructor) or is UI-only
 * (see [UiOnlyUnitActions]).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.actions.UiUnitAction` 1:1.
 */
class UiUnitAction {
public:
    UiUnitActionType uiType = UiUnitActionType::Skip;
    float useFrequency = 0.0f;
    std::string title;
    bool isCurrentAction = false;
    models::UncivSound uncivSound = models::UncivSound::Click;
    std::optional<view::UnitActionView> unitAction;
    std::optional<models::UnitActionConfirmation> confirmation;
    std::function<void()> action;

    explicit UiUnitAction(
        UiUnitActionType uiTypeVal,
        std::optional<float> useFrequencyVal = std::nullopt,
        std::optional<std::string> titleVal = std::nullopt,
        bool isCurrentActionVal = false,
        std::optional<models::UncivSound> uncivSoundVal = std::nullopt,
        std::optional<view::UnitActionView> unitActionVal = std::nullopt,
        std::optional<models::UnitActionConfirmation> confirmationVal = std::nullopt,
        std::function<void()> actionVal = nullptr);

    /** Convenience constructor mirroring Kotlin trailing-lambda `UiUnitAction(uiType) { ... }`. */
    UiUnitAction(UiUnitActionType uiTypeVal, std::function<void()> actionVal);

    /** Wraps a logic [view::UnitActionView] for [unit]. */
    UiUnitAction(const view::MapUnitView& unit, const view::UnitActionView& unitActionView);

    UiUnitAction(const UiUnitAction&) = default;
    UiUnitAction& operator=(const UiUnitAction&) = default;
    UiUnitAction(UiUnitAction&&) noexcept = default;
    UiUnitAction& operator=(UiUnitAction&&) noexcept = default;
    ~UiUnitAction() = default;

    /** Builds the icon [gdx::Actor] for this action at [size] (defaults to 20.0f). */
    std::shared_ptr<gdx::Actor> getIcon(float size = 20.0f) const;
};

/**
 * Entry point for the UI to get [UiUnitAction]s.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.actions.UiUnitActions` 1:1.
 */
class UiUnitActions {
public:
    UiUnitActions() = delete;

    static std::vector<UiUnitAction> getUnitActions(const view::MapUnitView& unit);

    /**
     * Gets the preferred "page" to display a [UiUnitAction] of type [uiUnitActionType] on,
     * possibly dynamic depending on the state or situation [unit] is in.
     * Note the returned page numbers are suggestions; buttons may be redistributed when space is scarce.
     */
    static int getActionDefaultPage(const view::MapUnitView& unit,
                                    UiUnitActionType uiUnitActionType);

    /**
     * The "paging" actions: `first` page forward, `second` page back.
     * Not part of [getUnitActions].
     */
    static std::pair<UiUnitAction, UiUnitAction> getPagingActions(
        const view::MapUnitView& unit, UnitActionsTable& actionsTable);
};

} // namespace unciv::ui::screens::worldscreen::unit::actions

namespace std {

template <>
struct hash<unciv::ui::screens::worldscreen::unit::actions::UiUnitActionType> {
    std::size_t operator()(
        unciv::ui::screens::worldscreen::unit::actions::UiUnitActionType t) const noexcept {
        return std::hash<int>{}(static_cast<int>(t));
    }
};

} // namespace std
