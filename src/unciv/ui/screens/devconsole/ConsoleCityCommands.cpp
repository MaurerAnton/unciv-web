#include "unciv/ui/screens/devconsole/ConsoleCityCommands.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::devconsole {

ConsoleCityCommands::ConsoleCityCommands() {
    subcommands.emplace(
        "checkfilter",
        std::make_shared<ConsoleAction>(
            "city checkfilter <cityFilter>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const bool matched = city.matchesFilter(params[0].originalUnquoted());
                return DevConsoleResponse::hint(matched ? "true" : "false");
            }));

    subcommands.emplace(
        "add",
        std::make_shared<ConsoleAction>(
            "city add <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                if (!civ.isMajorCiv && !civ.isCityState) {
                    throw ConsoleErrorException(
                        "Can only add cities to major civs or city states");
                }
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                if (selectedTile.isCityCenter()) {
                    throw ConsoleErrorException("Tile already contains a city center");
                }
                civ.addCity(selectedTile.position);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "remove",
        std::make_shared<ConsoleAction>(
            "city remove",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::city::City& city = console.getSelectedCity();
                city.destroyCity(true);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setpop",
        std::make_shared<ConsoleAction>(
            "city setpop <amount>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const int newPop = params[0].toInt();
                if (newPop < 1) {
                    throw ConsoleErrorException("Population must be at least 1");
                }
                city.population.setPopulation(newPop);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setname",
        std::make_shared<ConsoleAction>(
            "city setname <\"name\">",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                city.name = params[0].originalUnquoted();
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addtile",
        std::make_shared<ConsoleAction>(
            "city addtile <cityName> [radius]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                logic::city::City& city = console.getCity(params[0]);
                bool adjacent = false;
                for (const logic::map::tile::Tile* neighbor : selectedTile.neighbors()) {
                    if (neighbor != nullptr && neighbor->getCity() == &city) {
                        adjacent = true;
                        break;
                    }
                }
                if (!adjacent) {
                    throw ConsoleErrorException(
                        "Tile is not adjacent to any tile already owned by the city");
                }
                if (selectedTile.isCityCenter()) {
                    throw ConsoleErrorException("Cannot transfer city center");
                }
                const int radius = params.size() > 1 ? params[1].toInt() : 0;
                selectedTile.forEachTileInDistance(radius, [&city](logic::map::tile::Tile& tile) {
                    if (tile.getCity() != &city && !tile.isCityCenter()) {
                        city.expansion.takeOwnership(tile);
                    }
                });
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removetile",
        std::make_shared<ConsoleAction>(
            "city removetile",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                logic::city::City& city = console.getSelectedCity();
                city.expansion.relinquishOwnership(selectedTile);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "religion",
        std::make_shared<ConsoleAction>(
            "city religion <religionName> <\xC2\xB1" "pressure>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const std::optional<std::string> religion =
                    params[0].findOrNull(console.gameInfo->religions.keys());
                if (!religion.has_value()) {
                    throw ConsoleErrorException(
                        "'" + params[0].toString() + "' is not a known religion");
                }
                const int pressure = params[1].toInt();
                const models::Counter<std::string> pressures = city.religion.getPressures();
                const int currentPressure = pressures.get(*religion);
                const int clampedPressure = std::max(pressure, -currentPressure);
                city.religion.addPressure(*religion, clampedPressure);
                city.religion.updatePressureOnPopulationChange(0);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "sethealth",
        std::make_shared<ConsoleAction>(
            "city sethealth [amount]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const int maxHealth = city.getMaxHealth();
                const int health = !params.empty() ? params[0].toInt() : maxHealth;
                if (health < 1 || health > maxHealth) {
                    throw ConsoleErrorException("Number out of range");
                }
                city.health = health;
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addbuilding",
        std::make_shared<ConsoleAction>(
            "city addbuilding <buildingName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const models::ruleset::Building* building =
                    CliInput::findCliInput<models::ruleset::Building>(console, params[0]);
                if (building == nullptr) {
                    throw ConsoleErrorException("Unknown building");
                }
                city.cityConstructions.addBuilding(*building);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removebuilding",
        std::make_shared<ConsoleAction>(
            "city removebuilding <buildingName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                const models::ruleset::Building* building =
                    CliInput::findCliInput<models::ruleset::Building>(console, params[0]);
                if (building == nullptr) {
                    throw ConsoleErrorException("Unknown building");
                }
                city.cityConstructions.removeBuilding(*building);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setpuppet",
        std::make_shared<ConsoleAction>(
            "city setpuppet <boolean>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::city::City& city = console.getSelectedCity();
                city.isPuppet = !params.empty() ? params[0].toBoolean() : true;
                return DevConsoleResponse::OK;
            }));
}

} // namespace unciv::ui::screens::devconsole
