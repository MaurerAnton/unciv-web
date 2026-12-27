#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <iosfwd>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::mapunit {

/**
 * Degree to which a [MapUnit] can upgrade to a target [BaseUnit].
 *
 * Mirrors `com.unciv.logic.map.mapunit.UpgradeAvailability` 1:1.
 */
enum class UpgradeAvailability {
    /** Passes all requirements, including resources. */
    Available,
    /** Passes all requirements (tech, policy, etc.) except resources - shown, but cannot be performed. */
    AvailableExceptResources,
    /** Passes only when tech/policy/era/wonder requirements and resources are ignored - only free upgrades can be performed. */
    AvailableOnlyForFreeUpgrades,
    Unavailable
};

const std::string& upgradeAvailabilityName(UpgradeAvailability availability);
std::optional<UpgradeAvailability> upgradeAvailabilitySafeValueOf(std::string_view name);
std::ostream& operator<<(std::ostream& os, UpgradeAvailability availability);
void to_json(nlohmann::json& j, UpgradeAvailability availability);
void from_json(const nlohmann::json& j, UpgradeAvailability& availability);

/**
 * A unit this [MapUnit] could upgrade to, as found by [UnitUpgradeManager::getUpgrades].
 *
 * Mirrors `com.unciv.logic.map.mapunit.PossibleUpgrade` 1:1.
 */
class PossibleUpgrade {
public:
    /** Civ-specific equivalent of the target unit. */
    const models::ruleset::unit::BaseUnit* upgradedUnit = nullptr;
    /** The `CanUpgrade` or `RuinsUpgrade` unique granting this upgrade, or `std::nullopt` for the base unit's normal `upgradesTo`. */
    std::optional<models::ruleset::unique::Unique> unique;
    /** `true` if granted by `UniqueType::RuinsUpgrade` (ancient ruins). */
    bool isSpecial = false;
    /** How far this upgrade is available. */
    UpgradeAvailability availability = UpgradeAvailability::Unavailable;
    /** Regular gold cost - free upgrades pay 0 instead. */
    int goldCostOfUpgrade = 0;
    /** Additional resources per turn the upgraded unit needs (never negative). */
    models::Counter<std::string> newResourceRequirements;

    PossibleUpgrade() = default;

    PossibleUpgrade(const models::ruleset::unit::BaseUnit* upgradedUnitPtr,
                    std::optional<models::ruleset::unique::Unique> uniqueVal,
                    bool isSpecialVal,
                    UpgradeAvailability availabilityVal,
                    int goldCostVal,
                    models::Counter<std::string> newResourceRequirementsVal)
        : upgradedUnit(upgradedUnitPtr),
          unique(std::move(uniqueVal)),
          isSpecial(isSpecialVal),
          availability(availabilityVal),
          goldCostOfUpgrade(goldCostVal),
          newResourceRequirements(std::move(newResourceRequirementsVal)) {}

    PossibleUpgrade(const models::ruleset::unit::BaseUnit& upgradedUnitRef,
                    std::optional<models::ruleset::unique::Unique> uniqueVal,
                    bool isSpecialVal,
                    UpgradeAvailability availabilityVal,
                    int goldCostVal,
                    models::Counter<std::string> newResourceRequirementsVal)
        : upgradedUnit(&upgradedUnitRef),
          unique(std::move(uniqueVal)),
          isSpecial(isSpecialVal),
          availability(availabilityVal),
          goldCostOfUpgrade(goldCostVal),
          newResourceRequirements(std::move(newResourceRequirementsVal)) {}

    /** Dereferences [upgradedUnit]; throws `std::logic_error` if null. */
    const models::ruleset::unit::BaseUnit& getUpgradedUnit() const;

    /** Worth listing for the player - disabled if we only lack resources. */
    bool isShownToPlayer() const noexcept {
        return availability == UpgradeAvailability::Available ||
               availability == UpgradeAvailability::AvailableExceptResources;
    }

    bool operator==(const PossibleUpgrade& other) const;
    bool operator!=(const PossibleUpgrade& other) const { return !(*this == other); }
};

/**
 * Evaluates upgrade paths, resource deltas, gold costs, and execution for a [MapUnit].
 *
 * Mirrors `com.unciv.logic.map.mapunit.UnitUpgradeManager` 1:1.
 */
class UnitUpgradeManager {
public:
    explicit UnitUpgradeManager(MapUnit& unitRef) noexcept : unit_(&unitRef) {}
    explicit UnitUpgradeManager(MapUnit* unitPtr) noexcept : unit_(unitPtr) {}
    UnitUpgradeManager(const UnitUpgradeManager&) = default;
    UnitUpgradeManager& operator=(const UnitUpgradeManager&) = default;
    UnitUpgradeManager(UnitUpgradeManager&&) noexcept = default;
    UnitUpgradeManager& operator=(UnitUpgradeManager&&) noexcept = default;
    ~UnitUpgradeManager() = default;

    void rebindUnit(MapUnit& unitRef) noexcept { unit_ = &unitRef; }
    MapUnit& unit();
    const MapUnit& unit() const;
    MapUnit* getUnitPtr() const noexcept { return unit_; }

    /** Lists every upgrade this unit has, regardless of location, cost, or movement. */
    std::vector<PossibleUpgrade> getUpgrades() const;

    /**
     * [getUpgrades] narrowed to the kind requested: if [isSpecial] and a special (ruins)
     * upgrade exists, only the first of those; otherwise only the normal ones.
     */
    std::vector<PossibleUpgrade> getUpgradesOfKind(bool isSpecial) const;

    /**
     * Checks whether this unit can upgrade to [unitToUpgradeTo]. Does not check or follow
     * the normal upgrade chain defined by `BaseUnit::getUpgradeUnits`.
     */
    UpgradeAvailability canUpgrade(const models::ruleset::unit::BaseUnit& unitToUpgradeTo) const;

    /**
     * Determines gold cost of a unit upgrade, rounded to `unitUpgradeCost.roundTo`.
     */
    int getCostOfUpgrade(const models::ruleset::unit::BaseUnit& unitToUpgradeTo) const;

    /**
     * Whether [upgrade] can be performed right now: free upgrades only need to be available at all;
     * paid ones also need gold, movement, own territory, no `CannotUpgrade` unique, and all
     * requirements and resources met.
     */
    bool canPerformUpgrade(const PossibleUpgrade& upgrade, bool isFree) const;

    /**
     * Performs an upgrade, assuming validity checks were already passed.
     * Throws `std::logic_error` if [canPerformUpgrade] is false.
     *
     * Note: The upgraded unit is a new instance and may be placed on a nearby tile.
     * If placement fails, the original unit is resurrected as a new instance.
     */
    void performUpgrade(const PossibleUpgrade& upgrade, bool isFree);

private:
    models::Counter<std::string> getNewResourceRequirements(
        const models::ruleset::unit::BaseUnit& upgradedUnit) const;

    MapUnit* unit_ = nullptr;
};

} // namespace unciv::logic::map::mapunit
