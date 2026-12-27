#include "unciv/ui/screens/devconsole/ConsoleUnitCommands.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/ConsoleTriggerAction.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::devconsole {

namespace {

class AddPromotionAction final : public ConsoleAction {
public:
    AddPromotionAction()
        : ConsoleAction(
              "unit addpromotion <promotionName>",
              [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                  logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                  const models::ruleset::unit::Promotion& promotion =
                      params[0].find(console.gameInfo->ruleset.unitPromotions);
                  unit.promotions.addPromotion(promotion.name, true);
                  return DevConsoleResponse::OK;
              }) {}

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override {
        // Note: filtering by unit.type.name in promotion.unitTypes would also prevent
        // promotions that can be legally obtained like Morale and Rejuvenation.
        const gdx::OrderedSet<std::string>& promotions =
            console.getSelectedUnit().promotions.promotions;
        std::vector<std::string> options;
        for (const auto& [key, promo] : console.gameInfo->ruleset.unitPromotions) {
            (void)promo;
            if (!promotions.contains(key)) {
                std::string cleaned = gdx::str::replaceAll(key, "[", "");
                cleaned = gdx::str::replaceAll(cleaned, "]", "");
                options.push_back(std::move(cleaned));
            }
        }
        const CliInput* last = params.empty() ? nullptr : &params.back();
        return CliInput::getAutocompleteString(CliInput::orEmpty(last), options, console);
    }
};

class RemovePromotionAction final : public ConsoleAction {
public:
    RemovePromotionAction()
        : ConsoleAction(
              "unit removepromotion <promotionName>",
              [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                  logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                  const std::vector<const models::ruleset::unit::Promotion*> unitPromotions =
                      unit.promotions.getPromotions();
                  const models::ruleset::unit::Promotion* promotion =
                      params[0].findOrNull(unitPromotions);
                  if (promotion == nullptr) {
                      throw ConsoleErrorException("Promotion not found on unit");
                  }
                  // No such action in-game so we need to manually update
                  unit.promotions.promotions.erase(promotion->name);
                  unit.updateUniques();
                  unit.updateVisibleTiles();
                  return DevConsoleResponse::OK;
              }) {}

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override {
        const CliInput* last = params.empty() ? nullptr : &params.back();
        return CliInput::getAutocompleteString(
            CliInput::orEmpty(last),
            console.getSelectedUnit().promotions.promotions,
            console);
    }
};

class UnitActionCommand final : public ConsoleAction {
public:
    UnitActionCommand()
        : ConsoleAction(
              "unit action <unitAction>",
              [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                  const auto actionType =
                      params[0].enumValue<logic::map::mapunit::actions::UnitActionType>();
                  logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                  if (logic::map::mapunit::actions::UnitActions::invokeUnitAction(
                          unit, actionType)) {
                      return DevConsoleResponse::OK;
                  }
                  return DevConsoleResponse::error(
                      unit.toString() + " did not perform " +
                      logic::map::mapunit::actions::UnitActionTypeUtil::name(actionType) +
                      " successfully");
              }) {}

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override {
        logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
        const std::vector<logic::map::mapunit::actions::UnitActionData> actions =
            logic::map::mapunit::actions::UnitActions::getUnitActions(unit);
        std::vector<std::string> options;
        options.reserve(actions.size());
        for (const auto& actionData : actions) {
            if (actionData.type != logic::map::mapunit::actions::UnitActionType::TriggerUnique) {
                options.push_back(
                    logic::map::mapunit::actions::UnitActionTypeUtil::name(actionData.type));
            }
        }
        const CliInput* last = params.empty() ? nullptr : &params.back();
        return CliInput::getAutocompleteString(CliInput::orEmpty(last), options, console);
    }
};

} // namespace

ConsoleUnitCommands::ConsoleUnitCommands() {
    subcommands.emplace(
        "checkfilter",
        std::make_shared<ConsoleAction>(
            "unit checkfilter <unitFilter>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                const bool matched = unit.matchesFilter(params[0].originalUnquoted());
                return DevConsoleResponse::hint(matched ? "true" : "false");
            }));

    subcommands.emplace(
        "add",
        std::make_shared<ConsoleAction>(
            "unit add <civName> <unitName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                const models::ruleset::unit::BaseUnit& baseUnit =
                    params[1].find(console.gameInfo->ruleset.units);
                civ.units.placeUnitNearTile(selectedTile.position, baseUnit);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "remove",
        std::make_shared<ConsoleAction>(
            "unit remove [all]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                if (!params.empty() && params[0].equals("all")) {
                    for (const auto& civ : console.gameInfo->civilizations) {
                        if (!civ) {
                            continue;
                        }
                        for (logic::map::mapunit::MapUnit* unit : civ->units.getCivUnits()) {
                            if (unit != nullptr) {
                                unit->destroy();
                            }
                        }
                    }
                } else {
                    logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                    unit.destroy();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace("addpromotion", std::make_shared<AddPromotionAction>());
    subcommands.emplace("removepromotion", std::make_shared<RemovePromotionAction>());

    subcommands.emplace(
        "setmovement",
        std::make_shared<ConsoleAction>(
            "unit setmovement [amount]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                // Note: amount defaults to maxMovement, but is not limited by it.
                logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                const float movement =
                    (!params.empty() && !params[0].isEmpty())
                        ? params[0].toFloat()
                        : static_cast<float>(unit.getMaxMovement());
                if (movement < 0.0f) {
                    throw ConsoleErrorException("Number out of range");
                }
                unit.currentMovement = movement;
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "sethealth",
        std::make_shared<ConsoleAction>(
            "unit sethealth [amount]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const int health =
                    (!params.empty() && !params[0].isEmpty()) ? params[0].toInt() : 100;
                if (health < 1 || health > 100) {
                    throw ConsoleErrorException("Number out of range");
                }
                logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                unit.health = health;
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setxp",
        std::make_shared<ConsoleAction>(
            "unit setxp [amount]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                if (params.empty()) {
                    throw ConsoleErrorException("No XP provided");
                }
                const int xp = params[0].toInt();
                if (xp < 0) {
                    throw ConsoleErrorException("Number out of range");
                }
                logic::map::mapunit::MapUnit& unit = console.getSelectedUnit();
                unit.promotions.XP = xp;
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace("activatetrigger", std::make_shared<ConsoleTriggerAction>("unit"));
    subcommands.emplace("action", std::make_shared<UnitActionCommand>());
}

} // namespace unciv::ui::screens::devconsole
