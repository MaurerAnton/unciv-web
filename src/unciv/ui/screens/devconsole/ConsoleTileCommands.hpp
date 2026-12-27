#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <string>
#include <vector>

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `tile`.
 *
 * Note: Intentionally does not call `TileNormalizer::normalizeToRuleset` so the console
 * allows testing invalid tile configurations.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleTileCommands` 1:1.
 */
class ConsoleTileCommands : public ConsoleCommandNode {
public:
    ConsoleTileCommands();
    ~ConsoleTileCommands() override = default;

private:
    class ConsoleRiverAction;

    static DevConsoleResponse setBaseTerrain(logic::map::tile::Tile& tile,
                                             const models::ruleset::tile::Terrain& terrain);
    static void setBaseTerrain(logic::map::tile::Tile& tile, const std::string& terrainName);
    static DevConsoleResponse setNaturalWonder(logic::map::tile::Tile& tile,
                                               const models::ruleset::tile::Terrain& wonder);
    static const models::ruleset::tile::Terrain& getTerrainFeature(DevConsolePopup& console,
                                                                   const CliInput& param);
    static logic::city::City* getOwnerCity(DevConsolePopup& console,
                                           const std::vector<CliInput>& params,
                                           logic::map::tile::Tile& selectedTile);
};

} // namespace unciv::ui::screens::devconsole
