#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace unciv::models {

/**
 * Unit Actions - generic enum with static, UI-independent properties
 * (icon, sound, key binding and page preference are in the UI layer, see `UiUnitActionType`).
 *
 * Mirrors `com.unciv.models.UnitActionType` 1:1 in exact declaration order.
 */
enum class UnitActionType {
    StopEscortFormation,
    EscortFormation,
    Automate,
    StopAutomation,
    StopMovement,
    Sleep,
    SleepUntilHealed,
    Fortify,
    FortifyUntilHealed,
    Guard,
    Explore,
    StopExploration,
    Upgrade,
    Transform,
    Pillage,
    Paradrop,
    AirSweep,
    SetUp,
    FoundCity,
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
    GiftUnit,
    Skip,
    AddInCapital
};

inline constexpr std::size_t UNIT_ACTION_TYPE_COUNT = 34;

/** Static metadata describing a [UnitActionType] enumerator. */
struct UnitActionTypeMetadata {
    UnitActionType type;
    /** Canonical Kotlin enum constant name (e.g. `"FoundCity"`). */
    std::string name;
    /** Default label to display; translation template when overridden in `UnitAction`. */
    std::string value;
};

/**
 * Companion utilities, metadata accessors, and JSON helpers for [UnitActionType].
 */
class UnitActionTypeUtil {
public:
    static const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& entries();
    static const std::array<UnitActionType, UNIT_ACTION_TYPE_COUNT>& values();
    static const UnitActionTypeMetadata& metadata(UnitActionType type);

    /** Canonical Kotlin enum constant name (`UnitActionType.name`). */
    static const std::string& name(UnitActionType type);

    /** Default label / translation template (`UnitActionType.value`). */
    static const std::string& value(UnitActionType type);

    /** Zero-based declaration ordinal. */
    static int ordinal(UnitActionType type);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static UnitActionType valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<UnitActionType> safeValueOf(std::string_view enumName);

    /** Lookup by `UnitActionType.value` string, returning `std::nullopt` if absent. */
    static std::optional<UnitActionType> fromValue(std::string_view valueStr);

    static bool isValid(std::string_view enumName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(UnitActionType type);
    static UnitActionType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models` for ergonomic ADL access.
const UnitActionTypeMetadata& unitActionTypeMetadata(UnitActionType type);
const std::string& unitActionTypeName(UnitActionType type);
const std::string& unitActionTypeValue(UnitActionType type);
UnitActionType unitActionTypeValueOf(std::string_view enumName);
std::optional<UnitActionType> unitActionTypeSafeValueOf(std::string_view enumName);
std::optional<UnitActionType> unitActionTypeFromValue(std::string_view valueStr);

std::ostream& operator<<(std::ostream& os, UnitActionType type);
void to_json(nlohmann::json& j, UnitActionType type);
void from_json(const nlohmann::json& j, UnitActionType& type);

/**
 * Asks the player to confirm before a unit action is executed.
 * Handled by the UI; direct invocation (e.g. automation) skips it.
 *
 * Mirrors `com.unciv.models.UnitActionConfirmation` 1:1.
 */
struct UnitActionConfirmation {
    /** The text shown in the popup. */
    std::string question;
    /** The text for the confirm button. */
    std::string confirmText;

    UnitActionConfirmation() = default;
    UnitActionConfirmation(std::string questionVal, std::string confirmTextVal)
        : question(std::move(questionVal)), confirmText(std::move(confirmTextVal)) {}

    bool operator==(const UnitActionConfirmation& other) const = default;
    bool operator!=(const UnitActionConfirmation& other) const = default;

    nlohmann::json toJson() const;
    static UnitActionConfirmation fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const UnitActionConfirmation& confirmation);
void from_json(const nlohmann::json& j, UnitActionConfirmation& confirmation);

/**
 * Unit Actions - carries dynamic data and actual execution.
 * Static properties are in [UnitActionType].
 * Note this is for the buttons offering actions, not the ongoing action stored with a [MapUnit].
 *
 * Mirrors `com.unciv.models.UnitAction` 1:1.
 * Declared as `struct` to match `src/unciv/ForwardDecls.hpp`.
 */
struct UnitAction {
    using ActionCallback = std::function<void()>;

    /**
     * Named-parameter aggregate mirroring Kotlin's default constructor arguments
     * for ergonomic designated-initializer construction.
     */
    struct Params {
        UnitActionType type = UnitActionType::Skip;
        std::optional<std::string> title = std::nullopt;
        bool isCurrentAction = false;
        std::optional<ruleset::unique::Unique> associatedUnique = std::nullopt;
        std::optional<UnitActionConfirmation> confirmation = std::nullopt;
        std::optional<std::string> id = std::nullopt;
        ActionCallback action = nullptr;
    };

    UnitActionType type = UnitActionType::Skip;
    std::string title;
    bool isCurrentAction = false;
    /** The unique this action stems from, if any - the UI takes its `UnitActionPriority` modifiers from here. */
    std::optional<ruleset::unique::Unique> associatedUnique;
    /** If set, the UI asks for confirmation before invoking [action]. */
    std::optional<UnitActionConfirmation> confirmation;
    /**
     * Distinguishes between several actions of the same [type] - `std::nullopt` for types
     * that yield at most one action. Stable between calls so the view API can look the action
     * up again by `(type, id)` to invoke it.
     */
    std::optional<std::string> id;
    /** Null/empty if this unit *can* execute the action, but *not right now* (embarked, out of moves, etc.). */
    ActionCallback action;

    UnitAction();
    explicit UnitAction(UnitActionType actionType);
    explicit UnitAction(Params params);

    UnitAction(UnitActionType actionType,
               std::string titleVal,
               bool currentAction = false,
               std::optional<ruleset::unique::Unique> unique = std::nullopt,
               std::optional<UnitActionConfirmation> confirm = std::nullopt,
               std::optional<std::string> actionId = std::nullopt,
               ActionCallback callback = nullptr);

    UnitAction(const UnitAction&) = default;
    UnitAction& operator=(const UnitAction&) = default;
    UnitAction(UnitAction&&) noexcept = default;
    UnitAction& operator=(UnitAction&&) noexcept = default;
    virtual ~UnitAction() = default;

    /** Convenience factory mirroring Kotlin `UnitAction(type) { ... }`. */
    static UnitAction withAction(UnitActionType actionType,
                                 ActionCallback callback,
                                 bool currentAction = false);

    /** Returns `true` iff [action] is callable (non-null). */
    bool isEnabled() const noexcept { return static_cast<bool>(action); }

    /**
     * Mirrors `UnitAction.equals`: compares `type`, `isCurrentAction`, and action availability.
     */
    virtual bool equals(const UnitAction& other) const noexcept;
    bool operator==(const UnitAction& other) const noexcept { return equals(other); }
    bool operator!=(const UnitAction& other) const noexcept { return !equals(other); }

    /** Mirrors `UnitAction.hashCode()` using `unciv::utils::hashOf`. */
    virtual std::int32_t hashCode() const noexcept;

    /** Mirrors `UnitAction.toString()`. */
    virtual std::string toString() const;

    /** Serializes the non-callback metadata fields of this action to JSON. */
    virtual nlohmann::json toJson() const;
    static UnitAction fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, const UnitAction& action);
void to_json(nlohmann::json& j, const UnitAction& action);
void from_json(const nlohmann::json& j, UnitAction& action);

/**
 * Specialized [UnitAction] for unit upgrades.
 *
 * Transports [unitToUpgradeTo] from `UnitActionsUpgrade.getUpgradeActions`
 * to UI (`UnitActionsTable.update`).
 *
 * Mirrors `com.unciv.models.UpgradeUnitAction` 1:1.
 * Defined after [UnitAction] is complete for strict cross-platform C++20 compliance.
 */
struct UpgradeUnitAction : public UnitAction {
    logic::map::mapunit::PossibleUpgrade upgrade;

    UpgradeUnitAction(std::string titleVal,
                      logic::map::mapunit::PossibleUpgrade upgradeVal,
                      ActionCallback callback = nullptr);

    UpgradeUnitAction(const UpgradeUnitAction&) = default;
    UpgradeUnitAction& operator=(const UpgradeUnitAction&) = default;
    UpgradeUnitAction(UpgradeUnitAction&&) noexcept = default;
    UpgradeUnitAction& operator=(UpgradeUnitAction&&) noexcept = default;
    ~UpgradeUnitAction() override = default;

    /** Mirrors `val unitToUpgradeTo: BaseUnit get() = upgrade.upgradedUnit`. */
    const ruleset::unit::BaseUnit& unitToUpgradeTo() const;

    /** Non-throwing pointer accessor to `upgrade.upgradedUnit`. */
    const ruleset::unit::BaseUnit* unitToUpgradeToPtr() const noexcept {
        return upgrade.upgradedUnit;
    }

    nlohmann::json toJson() const override;
};

} // namespace unciv::models

namespace std {

template <>
struct hash<unciv::models::UnitActionType> {
    std::size_t operator()(unciv::models::UnitActionType type) const noexcept {
        return std::hash<int>{}(static_cast<int>(type));
    }
};

template <>
struct hash<unciv::models::UnitAction> {
    std::size_t operator()(const unciv::models::UnitAction& action) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(action.hashCode()));
    }
};

} // namespace std
