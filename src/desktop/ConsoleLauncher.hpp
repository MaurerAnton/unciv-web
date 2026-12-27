#pragma once

#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"

#include <string>
#include <vector>

namespace unciv::app::desktop {

/**
 * Headless console simulation launcher.
 *
 * Sets up `DesktopLogBackend`, console-mode `UncivGame`, ruleset/tileset/skin caches,
 * and launches an automated multi-threaded `Simulation` between `SimulationCiv1` and
 * `SimulationCiv2` observed by a `Spectator`.
 *
 * Invoked via `DesktopLauncher` when `--console` / `--simulation` is supplied (to avoid
 * duplicate global `main` definitions in the `unciv_desktop` executable target).
 *
 * Mirrors `com.unciv.app.desktop.ConsoleLauncher` 1:1.
 */
class ConsoleLauncher {
public:
    /** Entry point mirroring `ConsoleLauncher.main(arg: Array<String>)`. */
    static void run(const std::vector<std::string>& args = {});

    /** Alias matching the upstream Kotlin method name. */
    static void main(const std::vector<std::string>& args = {});

    /** Builds the mirrored Tiny map parameters used by headless simulations. */
    static logic::map::MapParameters getMapParameters();

    /** Builds King-difficulty, no-barbarian, no-city-state game parameters plus Spectator. */
    static models::metadata::GameParameters getGameParameters(
        const std::vector<models::ruleset::nation::Nation>& civilizations);

private:
    static void runSimulation();
};

} // namespace unciv::app::desktop
