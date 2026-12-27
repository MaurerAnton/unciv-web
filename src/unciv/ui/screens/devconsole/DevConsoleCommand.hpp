#pragma once

#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::screens::devconsole {

class DevConsolePopup;

/**
 * Abstract command interface for developer console nodes and leaf actions.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleCommand` 1:1.
 */
class ConsoleCommand {
public:
    virtual ~ConsoleCommand() = default;

    virtual DevConsoleResponse handle(DevConsolePopup& console,
                                      const std::vector<CliInput>& params) = 0;

    /**
     * Returns the string to replace the last parameter of the existing command with.
     * `std::nullopt` means no change due to no options.
     * Should add a trailing space if and only if the match is an unambiguous choice.
     */
    virtual std::optional<std::string> autocomplete(DevConsolePopup& console,
                                                    const std::vector<CliInput>& params);
};

/**
 * Leaf developer console command with format validation and default parameter autocomplete.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleAction` 1:1.
 */
class ConsoleAction : public ConsoleCommand {
public:
    using ActionCallback =
        std::function<DevConsoleResponse(DevConsolePopup&, const std::vector<CliInput>&)>;

    std::string format;
    ActionCallback action;

    ConsoleAction(std::string formatValue, ActionCallback actionValue);
    ~ConsoleAction() override = default;

    DevConsoleResponse handle(DevConsolePopup& console,
                              const std::vector<CliInput>& params) override;

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override;

private:
    void validateFormat(const std::string& formatText,
                        const std::vector<CliInput>& params) const;
};

/**
 * Intermediate developer console command routing subcommands by name.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleCommandNode` 1:1.
 */
class ConsoleCommandNode : public ConsoleCommand {
public:
    std::unordered_map<std::string, std::shared_ptr<ConsoleCommand>> subcommands;

    ConsoleCommandNode() = default;
    ~ConsoleCommandNode() override = default;

    DevConsoleResponse handle(DevConsolePopup& console,
                              const std::vector<CliInput>& params) override;

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override;

private:
    std::string availableCommands(bool invalid) const;
};

/**
 * Root command table aggregating all top-level console command namespaces.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleCommandRoot` 1:1.
 */
class ConsoleCommandRoot : public ConsoleCommandNode {
public:
    ConsoleCommandRoot();
    ~ConsoleCommandRoot() override = default;
};

} // namespace unciv::ui::screens::devconsole
