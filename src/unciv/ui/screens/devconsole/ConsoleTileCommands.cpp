#include "unciv/ui/screens/devconsole/ConsoleTileCommands.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/civilization/BarbarianManager.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::devconsole {

// --- Nested ConsoleRiverAction ---

class ConsoleTileCommands::ConsoleRiverAction : public ConsoleAction {
public:
    ConsoleRiverAction(std::string formatValue, bool newValue)
        : ConsoleAction(
              std::move(formatValue),
              [newValue](DevConsolePopup& console, const std::vector<CliInput>& params) {
                  return executeRiverAction(console, params, newValue);
              }) {}

    ~ConsoleRiverAction() override = default;

private:
    static DevConsoleResponse executeRiverAction(DevConsolePopup& console,
                                                 const std::vector<CliInput>& params,
                                                 bool newValue) {
        logic::map::tile::Tile& selectedTile = console.getSelectedTile();
        const auto direction =
            params[0].enumValue<logic::map::mapgenerator::RiverGenerator::RiverDirections>();
        const std::string& dirName =
            logic::map::mapgenerator::RiverGenerator::riverDirectionName(direction);
        logic::map::tile::Tile* otherTile =
            logic::map::mapgenerator::RiverGenerator::getNeighborTile(direction, selectedTile);
        if (otherTile == nullptr) {
            throw ConsoleErrorException("tile has no neighbor to the " + dirName);
        }
        if (!otherTile->isLand) {
            throw ConsoleErrorException("there's no land to the " + dirName);
        }
        selectedTile.setConnectedByRiver(*otherTile, newValue);
        return DevConsoleResponse::OK;
    }
};

// --- ConsoleTileCommands ---

ConsoleTileCommands::ConsoleTileCommands() {
    subcommands.emplace(
        "checkfilter",
        std::make_shared<ConsoleAction>(
            "tile checkfilter <tileFilter>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const bool matched = selectedTile.matchesFilter(
                    params[0].originalUnquoted(), console.getViewingCiv());
                return DevConsoleResponse::hint(matched ? "true" : "false");
            }));

    subcommands.emplace(
        "setimprovement",
        std::make_shared<ConsoleAction>(
            "tile setimprovement <improvementName> [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const models::ruleset::tile::TileImprovement& improvement =
                    params[0].find(console.gameInfo->ruleset.tileImprovements);
                logic::civilization::Civilization* civ =
                    params.size() > 1 ? &console.getCivByName(params[1]) : nullptr;
                selectedTile.setImprovement(&improvement, civ);
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removeimprovement",
        std::make_shared<ConsoleAction>(
            "tile removeimprovement",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                selectedTile.setImprovement(static_cast<std::nullptr_t>(nullptr));
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setpillaged",
        std::make_shared<ConsoleAction>(
            "tile setpillaged <boolean>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const bool setPillaged = params[0].toBoolean();
                if (setPillaged) {
                    selectedTile.setPillaged();
                } else {
                    selectedTile.setRepaired();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removeroad",
        std::make_shared<ConsoleAction>(
            "tile removeroad",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                selectedTile.removeRoad();
                if (logic::civilization::Civilization* owner = selectedTile.getOwner()) {
                    owner->cache.updateCitiesConnectedToCapital();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addfeature",
        std::make_shared<ConsoleAction>(
            "tile addfeature <featureName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const models::ruleset::tile::Terrain& feature =
                    getTerrainFeature(console, params[0]);
                if (feature.name == Constants::river) {
                    logic::map::mapgenerator::RiverGenerator::continueRiverOn(selectedTile);
                } else {
                    selectedTile.addTerrainFeature(feature.name);
                }
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removefeature",
        std::make_shared<ConsoleAction>(
            "tile removefeature <featureName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const models::ruleset::tile::Terrain& feature =
                    getTerrainFeature(console, params[0]);
                if (feature.name == Constants::river) {
                    throw ConsoleHintException(
                        "Rivers cannot be removed like a terrain feature - use tile removeriver <direction>");
                }
                selectedTile.removeTerrainFeature(feature.name);
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setterrain",
        std::make_shared<ConsoleAction>(
            "tile setterrain <terrainName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const models::ruleset::tile::Terrain& terrain =
                    params[0].find(console.gameInfo->ruleset.terrains);
                if (terrain.type == models::ruleset::tile::TerrainType::NaturalWonder) {
                    return setNaturalWonder(selectedTile, terrain);
                }
                return setBaseTerrain(selectedTile, terrain);
            }));

    subcommands.emplace(
        "setresource",
        std::make_shared<ConsoleAction>(
            "tile setresource <resourceName> [amount]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                const models::ruleset::tile::TileResource& resource =
                    params[0].find(console.gameInfo->ruleset.tileResources);
                std::optional<int> amount;
                if (params.size() > 1 && !params[1].isEmpty()) {
                    amount = params[1].toInt();
                }
                if (amount.has_value() &&
                    resource.resourceType != models::ruleset::tile::ResourceType::Strategic) {
                    return DevConsoleResponse::error(
                        "Can't set resource amount for " +
                        models::ruleset::tile::ResourceTypeUtil::name(resource.resourceType) +
                        " resource");
                }
                if (amount.has_value() && *amount <= 0) {
                    return DevConsoleResponse::error("Invalid resource amount");
                }
                selectedTile.setTileResource(resource);
                if (amount.has_value()) {
                    selectedTile.resourceAmount = *amount;
                }
                selectedTile.setTerrainTransients();
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removeresource",
        std::make_shared<ConsoleAction>(
            "tile removeresource",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                selectedTile.clearTileResource();
                selectedTile.setTerrainTransients();
                if (logic::city::City* city = selectedTile.getCity()) {
                    city->reassignPopulation();
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addriver", std::make_shared<ConsoleRiverAction>("tile addriver <direction>", true));
    subcommands.emplace(
        "removeriver", std::make_shared<ConsoleRiverAction>("tile removeriver <direction>", false));

    subcommands.emplace(
        "setowner",
        std::make_shared<ConsoleAction>(
            "tile setowner [civName|cityName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                logic::city::City* oldOwner = selectedTile.getCity();
                logic::city::City* newOwner = getOwnerCity(console, params, selectedTile);
                // For simplicity, treat assign to civ without cities same as un-assign
                if (oldOwner != nullptr) {
                    // Redundant if newOwner != nullptr, but simpler for un-assign
                    oldOwner->expansion.relinquishOwnership(selectedTile);
                }
                if (newOwner != nullptr) {
                    newOwner->expansion.takeOwnership(selectedTile);
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "find",
        std::make_shared<ConsoleAction>(
            "tile find <tileFilter>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const CliInput& filter = params[0];
                const std::string rawFilter = filter.originalUnquoted();
                const logic::civilization::Civilization* viewingCiv = console.getViewingCiv();

                std::vector<logic::map::HexCoord> locations;
                for (const auto& tile : console.gameInfo->tileMap.tileList) {
                    // Filters are case sensitive
                    if (tile && tile->matchesFilter(rawFilter, viewingCiv)) {
                        locations.push_back(tile->position);
                    }
                }

                if (locations.empty()) {
                    return DevConsoleResponse::hint("None found");
                }

                logic::civilization::Notification notification(
                    "tile find " + filter.toStringAsPlaceholder() + ": " +
                        std::to_string(locations.size()) + " matches",
                    std::vector<std::string>{logic::civilization::NotificationIcon::Spy},
                    logic::civilization::LocationAction::toActions(locations),
                    logic::civilization::NotificationCategory::General);
                console.setOneTimeNotification(notification);
                if (console.screen != nullptr) {
                    notification.execute(*console.screen);
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "spawn-barbarian-encampment",
        std::make_shared<ConsoleAction>(
            "tile spawn-barbarian-encampment",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();
                auto* barbarians =
                    logic::automation::civilization::BarbarianManager::fromGameInfo(
                        *console.gameInfo);
                if (barbarians == nullptr) {
                    throw ConsoleErrorException("BarbarianManager is not initialized");
                }
                barbarians->createNewCamp(selectedTile);
                return DevConsoleResponse::OK;
            }));
}

DevConsoleResponse ConsoleTileCommands::setBaseTerrain(
    logic::map::tile::Tile& tile,
    const models::ruleset::tile::Terrain& terrain) {
    if (terrain.type != tile.getBaseTerrain().type) {
        throw ConsoleErrorException("Changing terrain type is not allowed");
    }
    setBaseTerrain(tile, terrain.name);
    return DevConsoleResponse::OK;
}

void ConsoleTileCommands::setBaseTerrain(logic::map::tile::Tile& tile,
                                         const std::string& terrainName) {
    tile.baseTerrain = terrainName;
    tile.setTerrainTransients();
    if (logic::city::City* city = tile.getCity()) {
        city->reassignPopulation();
    }
}

DevConsoleResponse ConsoleTileCommands::setNaturalWonder(
    logic::map::tile::Tile& tile,
    const models::ruleset::tile::Terrain& wonder) {
    tile.removeTerrainFeatures();
    tile.naturalWonder = wonder.name;
    setBaseTerrain(tile, wonder.turnsInto.value_or(tile.baseTerrain));

    if (tile.tileMap != nullptr && tile.tileMap->gameInfo != nullptr) {
        for (const auto& civ : tile.tileMap->gameInfo->civilizations) {
            if (!civ) {
                continue;
            }
            if (gdx::contains(civ->naturalWonders, wonder.name)) {
                continue;
            }
            if (civ->isDefeated() || civ->isBarbarian || civ->isSpectator) {
                continue;
            }
            if (!civ->hasExplored(tile)) {
                continue;
            }
            civ->cache.discoverNaturalWonders();
            civ->updateStatsForNextTurn();
        }
    }

    return DevConsoleResponse::OK;
}

const models::ruleset::tile::Terrain& ConsoleTileCommands::getTerrainFeature(
    DevConsolePopup& console,
    const CliInput& param) {
    std::vector<const models::ruleset::tile::Terrain*> features;
    for (const auto& [key, terrain] : console.gameInfo->ruleset.terrains) {
        (void)key;
        if (terrain.type == models::ruleset::tile::TerrainType::TerrainFeature) {
            features.push_back(&terrain);
        }
    }
    return param.find(features);
}

logic::city::City* ConsoleTileCommands::getOwnerCity(DevConsolePopup& console,
                                                     const std::vector<CliInput>& params,
                                                     logic::map::tile::Tile& selectedTile) {
    if (params.empty() || params[0].isEmpty()) {
        return nullptr;
    }
    const CliInput& param = params[0];

    // Look for a city by name to assign the Tile to
    for (const auto& civ : console.gameInfo->civilizations) {
        if (!civ) {
            continue;
        }
        for (const auto& city : civ->cities) {
            if (city && param.equals(city->name)) {
                return city.get();
            }
        }
    }

    // If the user didn't specify a City, they must have given us a Civilization instead
    logic::civilization::Civilization* namedCiv = console.getCivByNameOrNull(param);
    if (namedCiv == nullptr) {
        throw ConsoleErrorException(
            param.toString() + " is neither a city nor a civilization");
    }

    logic::city::City* closestCity = nullptr;
    int bestScore = std::numeric_limits<int>::max();
    for (const auto& city : namedCiv->cities) {
        if (!city) {
            continue;
        }
        const int score = city->getCenterTile().aerialDistanceTo(selectedTile) +
                          (city->isBeingRazed ? 5 : 0);
        if (closestCity == nullptr || score < bestScore) {
            bestScore = score;
            closestCity = city.get();
        }
    }
    return closestCity;
}

} // namespace unciv::ui::screens::devconsole
