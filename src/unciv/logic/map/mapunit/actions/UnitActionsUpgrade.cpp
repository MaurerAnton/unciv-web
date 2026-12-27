#include "unciv/logic/map/mapunit/actions/UnitActionsUpgrade.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

std::vector<UnitActionData> UnitActionsUpgrade::getUpgradeActions(MapUnit& unit) {
    return getUpgradeActions(unit, unit.getTile());
}

std::vector<UnitActionData> UnitActionsUpgrade::getUpgradeActions(MapUnit& unit,
                                                                  tile::Tile& tile) {
    std::vector<UpgradeUnitActionData> typedActions = getUpgradeUnitActions(unit, tile);
    std::vector<UnitActionData> result;
    result.reserve(typedActions.size());
    for (auto& upgradeAction : typedActions) {
        result.push_back(std::move(upgradeAction));
    }
    return result;
}

std::vector<UpgradeUnitActionData> UnitActionsUpgrade::getUpgradeUnitActions(MapUnit& unit) {
    return getUpgradeUnitActions(unit, unit.getTile());
}

std::vector<UpgradeUnitActionData> UnitActionsUpgrade::getUpgradeUnitActions(MapUnit& unit,
                                                                             tile::Tile& tile) {
    std::vector<UpgradeUnitActionData> result;
    if (tile.getOwner() != unit.civ) {
        return result;
    }

    for (const PossibleUpgrade& upgrade : unit.upgrade.getUpgradesOfKind(/*isSpecial=*/false)) {
        // Upgrades we lack only the resources for are shown, but disabled
        if (!upgrade.isShownToPlayer()) {
            continue;
        }

        UnitActionData::ActionCallback callback;
        if (unit.upgrade.canPerformUpgrade(upgrade, /*isFree=*/false)) {
            MapUnit* unitPtr = &unit;
            callback = [unitPtr, upgrade]() {
                const auto keepAlive = unitPtr->weak_from_this().lock();
                unitPtr->upgrade.performUpgrade(upgrade, /*isFree=*/false);
            };
        }

        result.emplace_back(getUpgradeTitle(upgrade), upgrade, std::move(callback));
    }

    return result;
}

std::string UnitActionsUpgrade::getUpgradeTitle(const PossibleUpgrade& upgrade) {
    std::vector<std::string> formattedEntries;
    formattedEntries.reserve(upgrade.newResourceRequirements.size());
    for (const auto& [resourceName, amount] : upgrade.newResourceRequirements.entries()) {
        formattedEntries.push_back(
            models::translations::tr(std::to_string(amount) + " {" + resourceName + "}"));
    }
    const std::string newResourceRequirementsString = gdx::str::join(formattedEntries, ", ");
    const std::string& name = upgrade.getUpgradedUnit().name;
    const int gold = upgrade.goldCostOfUpgrade;

    if (newResourceRequirementsString.empty()) {
        return "Upgrade to [" + name + "] ([" + std::to_string(gold) + "] gold)";
    }
    return "Upgrade to [" + name + "]\n([" + std::to_string(gold) + "] gold, [" +
           newResourceRequirementsString + "])";
}

} // namespace unciv::logic::map::mapunit::actions
