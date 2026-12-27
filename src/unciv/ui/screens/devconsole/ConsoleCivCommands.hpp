#pragma once

#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `civ`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleCivCommands` 1:1.
 */
class ConsoleCivCommands : public ConsoleCommandNode {
public:
    ConsoleCivCommands();
    ~ConsoleCivCommands() override = default;
};

} // namespace unciv::ui::screens::devconsole
