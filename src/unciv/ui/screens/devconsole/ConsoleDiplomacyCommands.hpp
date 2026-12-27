#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

#include <vector>

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `diplomacy`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleDiplomacyCommands` 1:1.
 */
class ConsoleDiplomacyCommands : public ConsoleCommandNode {
public:
    ConsoleDiplomacyCommands();
    ~ConsoleDiplomacyCommands() override = default;

private:
    static logic::civilization::diplomacy::DiplomacyManager* getDiplomacy(
        DevConsolePopup& console,
        const std::vector<CliInput>& params,
        bool noMeet = false);
};

} // namespace unciv::ui::screens::devconsole
