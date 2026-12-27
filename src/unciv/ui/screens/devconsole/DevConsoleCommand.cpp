#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/screens/devconsole/ConsoleCityCommands.hpp"
#include "unciv/ui/screens/devconsole/ConsoleCivCommands.hpp"
#include "unciv/ui/screens/devconsole/ConsoleDiplomacyCommands.hpp"
#include "unciv/ui/screens/devconsole/ConsoleGameCommands.hpp"
#include "unciv/ui/screens/devconsole/ConsoleParameterType.hpp"
#include "unciv/ui/screens/devconsole/ConsoleTileCommands.hpp"
#include "unciv/ui/screens/devconsole/ConsoleUnitCommands.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::devconsole {

namespace {

std::string removeSurrounding(std::string_view text,
                              std::string_view prefix,
                              std::string_view suffix) {
    if (text.size() >= prefix.size() + suffix.size() &&
        gdx::str::startsWith(text, prefix) &&
        gdx::str::endsWith(text, suffix)) {
        return std::string(text.substr(prefix.size(), text.size() - prefix.size() - suffix.size()));
    }
    return std::string(text);
}

std::string removeSurrounding(std::string_view text, std::string_view delimiter) {
    return removeSurrounding(text, delimiter, delimiter);
}

std::vector<CliInput> dropFirst(const std::vector<CliInput>& params) {
    if (params.size() <= 1) {
        return {};
    }
    return std::vector<CliInput>(params.begin() + 1, params.end());
}

} // namespace

// --- ConsoleCommand ---

std::optional<std::string> ConsoleCommand::autocomplete(DevConsolePopup& /*console*/,
                                                        const std::vector<CliInput>& /*params*/) {
    return std::nullopt;
}

// --- ConsoleAction ---

ConsoleAction::ConsoleAction(std::string formatValue, ActionCallback actionValue)
    : format(std::move(formatValue)), action(std::move(actionValue)) {}

DevConsoleResponse ConsoleAction::handle(DevConsolePopup& console,
                                         const std::vector<CliInput>& params) {
    try {
        validateFormat(format, params);
        return action(console, params);
    } catch (const ConsoleHintException& hintException) {
        return DevConsoleResponse::hint(hintException.hint);
    } catch (const ConsoleUniqueErrorException& errorException) {
        console.showUniqueBuilderButton();
        return DevConsoleResponse::error(errorException.error);
    } catch (const ConsoleErrorException& errorException) {
        return DevConsoleResponse::error(errorException.error);
    }
}

std::optional<std::string> ConsoleAction::autocomplete(DevConsolePopup& console,
                                                       const std::vector<CliInput>& params) {
    const std::vector<std::string> formatTokens = gdx::str::split(format, ' ');
    std::vector<std::string> formatParams;
    if (formatTokens.size() > 2) {
        formatParams.reserve(formatTokens.size() - 2);
        for (std::size_t i = 2; i < formatTokens.size(); ++i) {
            std::string cleaned = removeSurrounding(formatTokens[i], "<", ">");
            cleaned = removeSurrounding(cleaned, "[", "]");
            cleaned = removeSurrounding(cleaned, "\"");
            formatParams.push_back(std::move(cleaned));
        }
    }

    if (formatParams.empty()) {
        return std::nullopt; // nothing to autocomplete - for example "history " + tab
    }
    if (formatParams.size() < params.size()) {
        return std::nullopt; // format has no definition, so there are no options to choose from
    }

    // It is possible we're here with another format parameter but an empty params
    // (e.g. `tile addriver` and hit tab) -> see below.
    std::string formatParam;
    const CliInput* lastParam = nullptr;
    if (!params.empty() && (params.size() - 1) < formatParams.size()) {
        formatParam = formatParams[params.size() - 1];
        lastParam = &params.back();
    } else {
        formatParam = formatParams.front();
        lastParam = nullptr;
    }

    const std::vector<CliInput> options = ConsoleParameterTypeUtil::multiOptions(formatParam, console);
    const std::optional<std::string> result =
        CliInput::getAutocompleteString(CliInput::orEmpty(lastParam), options, console);
    if (lastParam != nullptr || !result.has_value()) {
        return result;
    }

    // Border case right after the second token: the caller will replace the second subcommand,
    // so add it back.
    return formatTokens[1] + " " + *result;
}

void ConsoleAction::validateFormat(const std::string& formatText,
                                   const std::vector<CliInput>& params) const {
    const std::vector<std::string> allParams = gdx::str::split(formatText, ' ');
    int requiredParamsAmount = 0;
    int optionalCount = 0;
    for (const std::string& token : allParams) {
        if (gdx::str::startsWith(token, "<")) {
            ++requiredParamsAmount;
        }
        if (gdx::str::startsWith(token, "[")) {
            ++optionalCount;
        }
    }
    const int optionalParamsAmount = gdx::str::endsWith(formatText, "]...") ? 999999 : optionalCount;

    // For this check, ignore an empty token caused by a trailing blank
    const int paramsSize = params.empty()
                               ? 0
                               : (params.back().isEmpty() ? static_cast<int>(params.size()) - 1
                                                          : static_cast<int>(params.size()));
    if (paramsSize < requiredParamsAmount ||
        paramsSize > requiredParamsAmount + optionalParamsAmount) {
        throw ConsoleHintException("Format: " + formatText);
    }
}

// --- ConsoleCommandNode ---

DevConsoleResponse ConsoleCommandNode::handle(DevConsolePopup& console,
                                              const std::vector<CliInput>& params) {
    if (params.empty()) {
        return DevConsoleResponse::hint(availableCommands(false));
    }
    const auto it = subcommands.find(params[0].toString());
    if (it == subcommands.end() || !it->second) {
        return DevConsoleResponse::error(availableCommands(true));
    }
    return it->second->handle(console, dropFirst(params));
}

std::optional<std::string> ConsoleCommandNode::autocomplete(DevConsolePopup& console,
                                                            const std::vector<CliInput>& params) {
    const CliInput firstParam = params.empty() ? CliInput::empty() : params.front();
    const auto it = subcommands.find(firstParam.toString());
    if (it == subcommands.end() || !it->second) {
        std::vector<std::string> keys;
        keys.reserve(subcommands.size());
        for (const auto& [name, cmd] : subcommands) {
            (void)cmd;
            keys.push_back(name);
        }
        return CliInput::getAutocompleteString(firstParam, keys, console);
    }
    return it->second->autocomplete(console, dropFirst(params));
}

std::string ConsoleCommandNode::availableCommands(bool invalid) const {
    const std::string separator = invalid ? "\n- " : ", ";
    const std::string available = "Available commands:";
    const std::string prefix = invalid ? ("Invalid command.\n" + available + "\n- ")
                                       : (available + " ");
    std::vector<std::string> sortedKeys;
    sortedKeys.reserve(subcommands.size());
    for (const auto& [name, cmd] : subcommands) {
        (void)cmd;
        sortedKeys.push_back(name);
    }
    std::sort(sortedKeys.begin(), sortedKeys.end());
    return gdx::str::join(sortedKeys, separator, prefix);
}

// --- ConsoleCommandRoot ---

ConsoleCommandRoot::ConsoleCommandRoot() {
    subcommands.emplace("unit", std::make_shared<ConsoleUnitCommands>());
    subcommands.emplace("city", std::make_shared<ConsoleCityCommands>());
    subcommands.emplace("tile", std::make_shared<ConsoleTileCommands>());
    subcommands.emplace("civ", std::make_shared<ConsoleCivCommands>());
    subcommands.emplace(
        "history",
        std::make_shared<ConsoleAction>(
            "history",
            [](DevConsolePopup& console, const std::vector<CliInput>& /*params*/) {
                console.showHistory();
                return DevConsoleResponse::hint(""); // Trick console into staying open
            }));
    subcommands.emplace("game", std::make_shared<ConsoleGameCommands>());
    subcommands.emplace("diplomacy", std::make_shared<ConsoleDiplomacyCommands>());
}

} // namespace unciv::ui::screens::devconsole
