#pragma once

#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `unit`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleUnitCommands` 1:1.
 */
class ConsoleUnitCommands : public ConsoleCommandNode {
public:
    ConsoleUnitCommands();
    ~ConsoleUnitCommands() override = default;
};

} // namespace unciv::ui::screens::devconsole
