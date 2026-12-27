#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

namespace unciv::ui::screens::devconsole {

/**
 * Developer console subcommands under `game`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleGameCommands` 1:1.
 */
class ConsoleGameCommands : public ConsoleCommandNode {
public:
    ConsoleGameCommands();
    ~ConsoleGameCommands() override = default;

private:
    /**
     * Similar to `GameInfo::getSpectator`, but for single player only (no player id check),
     * and won't automatically add one.
     */
    static logic::civilization::Civilization* getSpectatorOrNull(logic::GameInfo& gameInfo);

    static void doRemoveSpectator(logic::GameInfo* gameInfo,
                                  worldscreen::WorldScreen* screenPtr,
                                  logic::civilization::Civilization* existingSpectator);
};

} // namespace unciv::ui::screens::devconsole
