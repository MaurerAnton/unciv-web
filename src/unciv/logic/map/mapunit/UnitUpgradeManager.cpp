#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit {

namespace {

constexpr float toPercentMultiplier(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

GameInfo* resolveCivGameInfo(const MapUnit::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

float resolveCivSpeedModifier(const MapUnit::RuntimeHooks& hooks,
                              const civilization::Civilization& civ) {
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedModifier) {
            return hooks.getGameInfoSpeedModifier(*gameInfo);
        }
        const auto tileHooks = tile::Tile::getRuntimeHooks();
        if (tileHooks.getGameInfoSpeedModifier) {
            return tileHooks.getGameInfoSpeedModifier(*gameInfo);
        }
        const auto constructionHooks = models::ruleset::IConstruction::getRuntimeHooks();
        if (constructionHooks.getGameInfoSpeedModifier) {
            return constructionHooks.getGameInfoSpeedModifier(*gameInfo);
        }
        const auto impHooks = models::ruleset::tile::TileImprovement::getRuntimeHooks();
        if (impHooks.getGameInfoSpeedModifier) {
            return impHooks.getGameInfoSpeedModifier(*gameInfo);
        }
        const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gameInfo)) {
                return mods->modifier;
            }
        }
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedModifier) {
        return triggerHooks.getSpeedModifier(&civ);
    }
    return 1.0f;
}

const models::ruleset::unit::BaseUnit* resolveCivEquivalentUnit(
    const MapUnit::RuntimeHooks& hooks,
    const MapUnit& unit,
    const std::string& unitName) {
    if (unit.civ != nullptr) {
        if (hooks.getCivEquivalentUnit) {
            if (const auto* eq = hooks.getCivEquivalentUnit(*unit.civ, unitName)) {
                return eq;
            }
        }
        const auto triggerHooks =
            models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (triggerHooks.getCivEquivalentUnitByName) {
            if (const auto* eq = triggerHooks.getCivEquivalentUnitByName(unit.civ, unitName)) {
                return eq;
            }
        }
    }
    if (const auto* ruleset = unit.getRulesetOrNull()) {
        return ruleset->units.getPtr(unitName);
    }
    return nullptr;
}

int resolveCivGold(const MapUnit::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivStatReserve) {
        return ctxHooks.getCivStatReserve(&civ, models::stats::Stat::Gold);
    }
    return 0;
}

void resolveAddCivGold(const MapUnit::RuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto triggerHooks = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCivStat) {
        triggerHooks.addCivStat(&civ, models::stats::Stat::Gold, amount);
    }
}

MapUnit* resolvePlaceUnitNearTile(const MapUnit::RuntimeHooks& hooks,
                                  civilization::Civilization& civ,
                                  const HexCoord& position,
                                  const models::ruleset::unit::BaseUnit& baseUnit,
                                  std::optional<int> unitId,
                                  MapUnit* copiedFrom) {
    if (hooks.placeUnitNearTile) {
        return hooks.placeUnitNearTile(civ, position, baseUnit, unitId, copiedFrom);
    }
    if (copiedFrom != nullptr && copiedFrom->hasTile() &&
        copiedFrom->currentTile->tileMap != nullptr) {
        MapUnit* placed = copiedFrom->currentTile->tileMap->placeUnitNearTile(
            position, baseUnit, civ, unitId);
        if (placed != nullptr) {
            copiedFrom->copyStatisticsTo(*placed);
        }
        return placed;
    }
    return nullptr;
}

} // namespace

// ============================================================================
// UpgradeAvailability utilities
// ============================================================================

const std::string& upgradeAvailabilityName(UpgradeAvailability availability) {
    static const std::string kAvailable = "Available";
    static const std::string kAvailableExceptResources = "AvailableExceptResources";
    static const std::string kAvailableOnlyForFreeUpgrades = "AvailableOnlyForFreeUpgrades";
    static const std::string kUnavailable = "Unavailable";
    switch (availability) {
        case UpgradeAvailability::Available:
            return kAvailable;
        case UpgradeAvailability::AvailableExceptResources:
            return kAvailableExceptResources;
        case UpgradeAvailability::AvailableOnlyForFreeUpgrades:
            return kAvailableOnlyForFreeUpgrades;
        case UpgradeAvailability::Unavailable:
            return kUnavailable;
    }
    return kUnavailable;
}

std::optional<UpgradeAvailability> upgradeAvailabilitySafeValueOf(std::string_view name) {
    if (name == "Available") return UpgradeAvailability::Available;
    if (name == "AvailableExceptResources") return UpgradeAvailability::AvailableExceptResources;
    if (name == "AvailableOnlyForFreeUpgrades") {
        return UpgradeAvailability::AvailableOnlyForFreeUpgrades;
    }
    if (name == "Unavailable") return UpgradeAvailability::Unavailable;
    return std::nullopt;
}

std::ostream& operator<<(std::ostream& os, UpgradeAvailability availability) {
    return os << upgradeAvailabilityName(availability);
}

void to_json(nlohmann::json& j, UpgradeAvailability availability) {
    j = upgradeAvailabilityName(availability);
}

void from_json(const nlohmann::json& j, UpgradeAvailability& availability) {
    if (j.is_string()) {
        if (const auto parsed = upgradeAvailabilitySafeValueOf(j.get_ref<const std::string&>())) {
            availability = *parsed;
            return;
        }
    }
    throw std::invalid_argument("Invalid UpgradeAvailability JSON value");
}

// ============================================================================
// PossibleUpgrade
// ============================================================================

const models::ruleset::unit::BaseUnit& PossibleUpgrade::getUpgradedUnit() const {
    if (upgradedUnit == nullptr) {
        throw std::logic_error("PossibleUpgrade::getUpgradedUnit: upgradedUnit pointer is null");
    }
    return *upgradedUnit;
}

bool PossibleUpgrade::operator==(const PossibleUpgrade& other) const {
    const bool unitEqual =
        upgradedUnit == other.upgradedUnit ||
        (upgradedUnit != nullptr && other.upgradedUnit != nullptr &&
         *upgradedUnit == *other.upgradedUnit);
    return unitEqual &&
           unique == other.unique &&
           isSpecial == other.isSpecial &&
           availability == other.availability &&
           goldCostOfUpgrade == other.goldCostOfUpgrade &&
           newResourceRequirements == other.newResourceRequirements;
}

// ============================================================================
// UnitUpgradeManager
// ============================================================================

MapUnit& UnitUpgradeManager::unit() {
    if (unit_ == nullptr) {
        throw std::logic_error("UnitUpgradeManager::unit: unit pointer is null");
    }
    return *unit_;
}

const MapUnit& UnitUpgradeManager::unit() const {
    if (unit_ == nullptr) {
        throw std::logic_error("UnitUpgradeManager::unit: unit pointer is null");
    }
    return *unit_;
}

models::Counter<std::string> UnitUpgradeManager::getNewResourceRequirements(
    const models::ruleset::unit::BaseUnit& upgradedUnit) const {
    const MapUnit& u = unit();
    models::Counter<std::string> resourceRequirementsDelta;

    for (const auto& [resource, amount] : u.getResourceRequirementsPerTurn()) {
        resourceRequirementsDelta.add(resource, -amount);
    }
    for (const auto& [resource, amount] : upgradedUnit.getResourceRequirementsPerTurn(u.cache.state)) {
        resourceRequirementsDelta.add(resource, amount);
    }

    // Collect negative entries first to avoid mutating during iteration
    std::vector<std::string> negativeResources;
    for (const auto& [resource, amount] : resourceRequirementsDelta) {
        if (amount < 0) {
            negativeResources.push_back(resource);
        }
    }
    for (const std::string& resource : negativeResources) {
        resourceRequirementsDelta[resource] = 0;
    }
    return resourceRequirementsDelta;
}

std::vector<PossibleUpgrade> UnitUpgradeManager::getUpgrades() const {
    const MapUnit& u = unit();
    const auto hooks = MapUnit::getRuntimeHooks();
    const models::ruleset::unit::BaseUnit& base = u.getBaseUnit();

    using models::ruleset::unique::Unique;
    using models::ruleset::unique::UniqueType;

    std::vector<std::tuple<std::string, std::optional<Unique>, bool>> rawUpgrades;

    for (const Unique* unique : base.getMatchingUniques(UniqueType::RuinsUpgrade, u.cache.state)) {
        if (unique != nullptr && !unique->params.empty()) {
            rawUpgrades.emplace_back(unique->params[0], *unique, true);
        }
    }
    for (const Unique* unique : base.getMatchingUniques(UniqueType::CanUpgrade, u.cache.state)) {
        if (unique != nullptr && !unique->params.empty()) {
            rawUpgrades.emplace_back(unique->params[0], *unique, false);
        }
    }
    if (base.upgradesTo.has_value()) {
        rawUpgrades.emplace_back(*base.upgradesTo, std::nullopt, false);
    }

    std::vector<PossibleUpgrade> result;
    result.reserve(rawUpgrades.size());
    for (const auto& [targetName, uniqueObj, isSpecial] : rawUpgrades) {
        const models::ruleset::unit::BaseUnit* upgradedUnit =
            resolveCivEquivalentUnit(hooks, u, targetName);
        if (upgradedUnit == nullptr) {
            continue;
        }
        result.emplace_back(
            *upgradedUnit,
            uniqueObj,
            isSpecial,
            canUpgrade(*upgradedUnit),
            getCostOfUpgrade(*upgradedUnit),
            getNewResourceRequirements(*upgradedUnit));
    }
    return result;
}

std::vector<PossibleUpgrade> UnitUpgradeManager::getUpgradesOfKind(bool isSpecial) const {
    const std::vector<PossibleUpgrade> allUpgrades = getUpgrades();
    if (isSpecial) {
        for (const PossibleUpgrade& upgrade : allUpgrades) {
            if (upgrade.isSpecial) {
                return {upgrade};
            }
        }
    }
    std::vector<PossibleUpgrade> normalUpgrades;
    for (const PossibleUpgrade& upgrade : allUpgrades) {
        if (!upgrade.isSpecial) {
            normalUpgrades.push_back(upgrade);
        }
    }
    return normalUpgrades;
}

UpgradeAvailability UnitUpgradeManager::canUpgrade(
    const models::ruleset::unit::BaseUnit& unitToUpgradeTo) const {
    const MapUnit& u = unit();
    if (u.name == unitToUpgradeTo.name) {
        return UpgradeAvailability::Unavailable;
    }
    if (u.civ == nullptr) {
        return UpgradeAvailability::Unavailable;
    }

    const auto allReasons = unitToUpgradeTo.getRejectionReasons(
        *u.civ, nullptr, u.getResourceRequirementsPerTurn());

    std::vector<models::ruleset::RejectionReason> rejectionReasons;
    for (const auto& reason : allReasons) {
        if (!reason.isConstructionRejection() &&
            reason.type != models::ruleset::RejectionReasonType::Obsoleted) {
            rejectionReasons.push_back(reason);
        }
    }

    std::vector<models::ruleset::RejectionReason> withoutResources;
    for (const auto& reason : rejectionReasons) {
        if (reason.type != models::ruleset::RejectionReasonType::ConsumesResources) {
            withoutResources.push_back(reason);
        }
    }

    if (rejectionReasons.empty()) {
        return UpgradeAvailability::Available;
    }
    if (withoutResources.empty()) {
        return UpgradeAvailability::AvailableExceptResources;
    }
    const bool onlyTechPolicyEraWonder = std::none_of(
        withoutResources.begin(),
        withoutResources.end(),
        [](const models::ruleset::RejectionReason& reason) {
            return !reason.techPolicyEraWonderRequirements();
        });
    if (onlyTechPolicyEraWonder) {
        return UpgradeAvailability::AvailableOnlyForFreeUpgrades;
    }
    return UpgradeAvailability::Unavailable;
}

int UnitUpgradeManager::getCostOfUpgrade(
    const models::ruleset::unit::BaseUnit& unitToUpgradeTo) const {
    const MapUnit& u = unit();
    const auto hooks = MapUnit::getRuntimeHooks();

    int goldCostOfUpgrade = 0;

    const models::ruleset::Ruleset* ruleset = u.getRulesetOrNull();
    const models::ModConstants::UnitUpgradeCost constants =
        ruleset != nullptr ? ruleset->modOptions.constants.unitUpgradeCost
                           : models::ModConstants::UnitUpgradeCost{};

    // Apply modifiers: Wonders (Pentagon), Policies (Professional Army)
    float civModifier = 1.0f;
    const auto& stateForConditionals = u.cache.state;
    u.forEachCivMatchingUnique(
        models::ruleset::unique::UniqueType::UnitUpgradeCost,
        stateForConditionals,
        [&](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                if (const auto pct = gdx::str::toFloatOrNull(unique.params[0])) {
                    civModifier *= toPercentMultiplier(*pct);
                }
            }
        });

    float cost = constants.base;
    cost += std::max(0.0f,
                     constants.perProduction *
                         static_cast<float>(unitToUpgradeTo.cost - u.getBaseUnit().cost));
    if (ruleset != nullptr) {
        if (const auto* era = unitToUpgradeTo.era(*ruleset)) {
            cost *= (1.0f + static_cast<float>(era->eraNumber) * constants.eraMultiplier);
        }
    }
    cost = std::pow(cost * civModifier, constants.exponent);
    if (u.civ != nullptr) {
        cost *= resolveCivSpeedModifier(hooks, *u.civ);
    }
    if (constants.roundTo != 0) {
        goldCostOfUpgrade +=
            static_cast<int>(cost / static_cast<float>(constants.roundTo)) * constants.roundTo;
    } else {
        goldCostOfUpgrade += static_cast<int>(cost);
    }

    return goldCostOfUpgrade;
}

bool UnitUpgradeManager::canPerformUpgrade(const PossibleUpgrade& upgrade, bool isFree) const {
    const MapUnit& u = unit();
    if (isFree) {
        return upgrade.availability != UpgradeAvailability::Unavailable;
    }
    if (u.civ == nullptr || !u.hasTile()) {
        return false;
    }
    const auto hooks = MapUnit::getRuntimeHooks();
    return upgrade.availability == UpgradeAvailability::Available &&
           resolveCivGold(hooks, *u.civ) >= upgrade.goldCostOfUpgrade &&
           u.hasMovement() &&
           u.currentTile->getOwner() == u.civ &&
           !u.hasUnique(models::ruleset::unique::UniqueType::CannotUpgrade);
}

void UnitUpgradeManager::performUpgrade(const PossibleUpgrade& upgrade, bool isFree) {
    MapUnit& u = unit();
    const models::ruleset::unit::BaseUnit& upgradedUnit = upgrade.getUpgradedUnit();

    // Prevent double-upgrade if two upgrade actions were queued
    if (u.isDestroyed) {
        return;
    }

    if (!canPerformUpgrade(upgrade, isFree)) {
        throw std::logic_error("Cannot upgrade " + u.name + " to " + upgradedUnit.name);
    }

    const auto hooks = MapUnit::getRuntimeHooks();
    const bool wasEscorting = u.isEscorting();
    u.destroy(/*destroyTransportedUnit=*/false);
    civilization::Civilization* civ = u.civ;
    const HexCoord position = u.currentTile->position;
    MapUnit* newUnit =
        resolvePlaceUnitNearTile(hooks, *civ, position, upgradedUnit, u.id, &u);

    // Unable to place the new unit (e.g. land unit upgrading to water unit with no valid tile):
    // resurrect the original unit.
    if (newUnit == nullptr) {
        MapUnit* resurrected =
            resolvePlaceUnitNearTile(hooks, *civ, position, u.getBaseUnit(), std::nullopt, &u);
        if (resurrected == nullptr) {
            throw std::runtime_error("Failed to resurrect unit " + u.name + " after upgrade failure");
        }
        return;
    }

    // Managed to upgrade
    if (!isFree) {
        resolveAddCivGold(hooks, *civ, -upgrade.goldCostOfUpgrade);
    }
    newUnit->currentMovement = 0.0f;
    // Wake up if lost ability to fortify
    if (newUnit->isFortified() && !newUnit->canFortify(/*ignoreAlreadyFortified=*/true)) {
        newUnit->action.reset();
    }
    // Wake up from Guarding if cannot Withdraw
    if (newUnit->isGuarding() &&
        !newUnit->hasUnique(models::ruleset::unique::UniqueType::WithdrawsBeforeMeleeCombat)) {
        newUnit->action.reset();
    }
    // Re-escort if it was escorting
    if (newUnit->hasTile() && newUnit->currentTile->position == position && wasEscorting) {
        newUnit->startEscorting();
    }
}

} // namespace unciv::logic::map::mapunit
