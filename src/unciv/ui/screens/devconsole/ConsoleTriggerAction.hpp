#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

#include <deque>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::devconsole {

/**
 * Container for console access to `UniqueTriggerActivation::triggerUnique`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.ConsoleTriggerAction` 1:1.
 */
class ConsoleTriggerAction : public ConsoleAction {
public:
    explicit ConsoleTriggerAction(const std::string& topLevelCommand);
    ~ConsoleTriggerAction() override = default;

    std::optional<std::string> autocomplete(DevConsolePopup& console,
                                            const std::vector<CliInput>& params) override;

private:
    class ConsoleRulesetObject;

    static std::string getFormat(const std::string& topLevelCommand);
    static ActionCallback getAction(const std::string& topLevelCommand);

    static logic::civilization::Civilization* getCiv(DevConsolePopup& console,
                                                     const std::string& topLevelCommand,
                                                     std::deque<CliInput>& paramStack);

    static std::pair<models::ruleset::unique::Unique, std::string> getUnique(
        DevConsolePopup& console,
        const std::string& topLevelCommand,
        std::deque<CliInput>& paramStack,
        models::ruleset::unique::UniqueTarget targetType);

    static models::ruleset::unique::UniqueType getUniqueType(
        const CliInput& param,
        models::ruleset::unique::UniqueTarget targetType);
};

} // namespace unciv::ui::screens::devconsole
