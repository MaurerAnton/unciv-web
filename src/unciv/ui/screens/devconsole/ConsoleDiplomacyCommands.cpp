#include "unciv/ui/screens/devconsole/ConsoleDiplomacyCommands.hpp"

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DeclareWar.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <cmath>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace unciv::ui::screens::devconsole {

namespace {

std::string formatKotlinFloat(float value) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value < 0.0f ? "-Infinity" : "Infinity";
    }
    std::ostringstream oss;
    oss << value;
    std::string str = oss.str();
    if (str.find('.') == std::string::npos && str.find('e') == std::string::npos &&
        str.find('E') == std::string::npos) {
        str += ".0";
    }
    return str;
}

} // namespace

ConsoleDiplomacyCommands::ConsoleDiplomacyCommands() {
    subcommands.emplace(
        "list",
        std::make_shared<ConsoleAction>(
            "diplomacy list <civName> <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params, true);
                if (diplo == nullptr) {
                    return DevConsoleResponse::hint("not met");
                }
                std::ostringstream out;
                out << "Relation: "
                    << logic::civilization::diplomacy::RelationshipLevelUtil::name(
                           diplo->relationshipLevel())
                    << '\n';
                if (diplo->civInfo != nullptr && diplo->civInfo->isCityState) {
                    out << "Influence: " << formatKotlinFloat(diplo->rawInfluence()) << '\n';
                }
                for (const auto& [modifier, value] : diplo->diplomaticModifiers) {
                    out << modifier << " = " << formatKotlinFloat(value) << '\n';
                }
                for (const auto& [flag, count] : diplo->flagsCountdown) {
                    out << flag << ": " << count << " turns\n";
                }
                return DevConsoleResponse::hint(out.str());
            }));

    subcommands.emplace(
        "meet",
        std::make_shared<ConsoleAction>(
            "diplomacy meet <civName> <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                (void)getDiplomacy(console, params);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "declare-war",
        std::make_shared<ConsoleAction>(
            "diplomacy declare-war <civName> <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                diplo->declareWar(logic::civilization::diplomacy::DeclareWarReason(
                    logic::civilization::diplomacy::WarType::DirectWar));
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "make-peace",
        std::make_shared<ConsoleAction>(
            "diplomacy make-peace <civName> <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                diplo->makePeace();
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setflag",
        std::make_shared<ConsoleAction>(
            "diplomacy setflag <civName> <civName> <diplomacyFlag> <amount>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                const auto flag =
                    params[2].enumValue<logic::civilization::diplomacy::DiplomacyFlags>();
                const int amount = params[3].toInt();
                diplo->setFlag(flag, amount);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removeflag",
        std::make_shared<ConsoleAction>(
            "diplomacy removeflag <civName> <civName> <diplomacyFlag>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                const auto flag =
                    params[2].enumValue<logic::civilization::diplomacy::DiplomacyFlags>();
                diplo->removeFlag(flag);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addmodifier",
        std::make_shared<ConsoleAction>(
            "diplomacy addmodifier <civName> <civName> <diplomaticModifier> <amount>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                const auto modifier =
                    params[2].enumValue<logic::civilization::diplomacy::DiplomaticModifiers>();
                const float amount = params[3].toFloat();
                diplo->addModifier(modifier, amount);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removemodifier",
        std::make_shared<ConsoleAction>(
            "diplomacy removemodifier <civName> <civName> <diplomaticModifier>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                const auto modifier =
                    params[2].enumValue<logic::civilization::diplomacy::DiplomaticModifiers>();
                diplo->removeModifier(modifier);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setinfluence",
        std::make_shared<ConsoleAction>(
            "diplomacy setinfluence <civName> <civName> <amount>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                if (diplo->civInfo == nullptr || !diplo->civInfo->isCityState ||
                    !diplo->otherCiv().isMajorCiv) {
                    throw ConsoleErrorException(
                        "first civ must be the city-state, second a major civ");
                }
                const float amount = params[2].toFloat();
                diplo->setInfluence(amount);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "denounce",
        std::make_shared<ConsoleAction>(
            "diplomacy denounce <civName> <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::diplomacy::DiplomacyManager* diplo =
                    getDiplomacy(console, params);
                diplo->denounce();
                return DevConsoleResponse::OK;
            }));
}

logic::civilization::diplomacy::DiplomacyManager* ConsoleDiplomacyCommands::getDiplomacy(
    DevConsolePopup& console,
    const std::vector<CliInput>& params,
    bool noMeet) {
    if (params.size() < 2) {
        throw ConsoleErrorException("command needs two civ names");
    }
    logic::civilization::Civilization& civ1 = console.getCivByName(params[0]);
    logic::civilization::Civilization& civ2 = console.getCivByName(params[1]);
    if (civ1.isDefeated() || civ2.isDefeated()) {
        throw ConsoleErrorException("both civs must be alive");
    }
    if (noMeet) {
        return civ1.getDiplomacyManager(civ2);
    }
    return &civ1.getDiplomacyManagerOrMeet(civ2);
}

} // namespace unciv::ui::screens::devconsole
