#pragma once

#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `city`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleCityCommands` 1:1.
 */
class ConsoleCityCommands : public ConsoleCommandNode {
public:
    ConsoleCityCommands();
    ~ConsoleCityCommands() override = default;
};

} // namespace unciv::ui::screens::devconsole
