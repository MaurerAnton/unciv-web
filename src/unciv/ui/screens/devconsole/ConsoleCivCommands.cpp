#include "unciv/ui/screens/devconsole/ConsoleCivCommands.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/ConsoleTriggerAction.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace unciv::ui::screens::devconsole {

ConsoleCivCommands::ConsoleCivCommands() {
    subcommands.emplace(
        "addstat",
        std::make_shared<ConsoleAction>(
            "civ addstat <stat> <amount> [civ]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const models::stats::Stat stat = params[0].toStat();
                if (!models::stats::StatUtil::statsWithCivWideField().contains(stat)) {
                    throw ConsoleErrorException(
                        models::stats::StatUtil::name(stat) + " is not civ-wide");
                }
                const int amount = params[1].toInt();
                const CliInput* civParam = params.size() > 2 ? &params[2] : nullptr;
                logic::civilization::Civilization& civ = console.getCivByNameOrSelected(civParam);
                civ.addStat(stat, amount);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "setplayertype",
        std::make_shared<ConsoleAction>(
            "civ setplayertype <civName> <ai/human>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                if (!civ.isMajorCiv) {
                    throw ConsoleErrorException("Can only change player type for major civs");
                }
                civ.playerType = params[1].enumValue<logic::civilization::PlayerType>();
                if (civ.playerType == logic::civilization::PlayerType::Human) {
                    // Current one is empty (AI's don't update it) or stale (earlier civ setplayertype)
                    civ.exploredRegion.rebuildFor(console.gameInfo->tileMap, civ);
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "revealmap",
        std::make_shared<ConsoleAction>(
            "civ revealmap [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const CliInput* civParam = !params.empty() ? &params[0] : nullptr;
                logic::civilization::Civilization& civ = console.getCivByNameOrSelected(civParam);
                for (const auto& tile : civ.gameInfo->tileMap.values()) {
                    if (tile) {
                        tile->setExplored(civ, true);
                    }
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace("activatetrigger", std::make_shared<ConsoleTriggerAction>("civ"));

    subcommands.emplace(
        "addpolicy",
        std::make_shared<ConsoleAction>(
            "civ addpolicy <civName> <policyName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                // Note: this also finds PolicyBranch instances
                const models::ruleset::Policy* policy =
                    CliInput::findCliInput<models::ruleset::Policy>(console, params[1]);
                if (policy == nullptr) {
                    throw ConsoleErrorException("Unrecognized policy");
                }
                if (civ.policies.isAdopted(policy->name)) {
                    return DevConsoleResponse::hint(
                        civ.civID + " already has adopted " + policy->name);
                }
                civ.policies.freePolicies++;
                civ.policies.adopt(*policy);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removepolicy",
        std::make_shared<ConsoleAction>(
            "civ removepolicy <civName> <policyName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                const models::ruleset::Policy* policy =
                    CliInput::findCliInput<models::ruleset::Policy>(console, params[1]);
                if (policy == nullptr) {
                    throw ConsoleErrorException("Unrecognized policy");
                }
                if (!civ.policies.isAdopted(policy->name)) {
                    return DevConsoleResponse::hint(civ.civID + " does not have " + policy->name);
                }
                // See UniqueType::OneTimeRemovePolicy
                civ.policies.removePolicy(*policy, false, true);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addtechnology",
        std::make_shared<ConsoleAction>(
            "civ addtechnology <civName> <techName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                const models::ruleset::tech::Technology* tech =
                    CliInput::findCliInput<models::ruleset::tech::Technology>(console, params[1]);
                if (tech == nullptr) {
                    throw ConsoleErrorException("Unrecognized technology");
                }
                if (civ.tech.isResearched(tech->name)) {
                    return DevConsoleResponse::hint(
                        civ.civID + " already has researched " + tech->name);
                }
                civ.tech.addTechnology(tech->name, false);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removetechnology",
        std::make_shared<ConsoleAction>(
            "civ removetechnology <civName> <techName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                const models::ruleset::tech::Technology* tech =
                    CliInput::findCliInput<models::ruleset::tech::Technology>(console, params[1]);
                if (tech == nullptr) {
                    throw ConsoleErrorException("Unrecognized technology");
                }
                if (!civ.tech.isResearched(tech->name)) {
                    return DevConsoleResponse::hint(civ.civID + " does not have " + tech->name);
                }
                // Can have multiple for researchable techs
                civ.tech.techsResearched.erase(tech->name);
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "checkcountable",
        std::make_shared<ConsoleAction>(
            "civ checkcountable <countable> [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const CliInput* civParam = params.size() > 1 ? &params[1] : nullptr;
                logic::civilization::Civilization& civ = console.getCivByNameOrSelected(civParam);
                const std::optional<int> amount =
                    models::ruleset::unique::CountablesUtil::getCountableAmount(
                        params[0].originalUnquoted(),
                        models::ruleset::unique::GameContext(civ));
                return DevConsoleResponse::hint(
                    amount.has_value() ? std::to_string(*amount) : "Invalid countable");
            }));

    // This is meant for Scenario building. It adds any Civ in form of one Settler which isn't
    // already in the game.
    subcommands.emplace(
        "add",
        std::make_shared<ConsoleAction>(
            "civ add <newCivName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::GameInfo* gameInfo = console.gameInfo;
                const models::ruleset::Ruleset& ruleset = gameInfo->ruleset;
                auto& civilizations = gameInfo->civilizations;

                std::vector<const models::ruleset::nation::Nation*> unusedNations;
                for (const auto& [nameKey, candidateNation] : ruleset.nations) {
                    (void)nameKey;
                    bool alreadyUsed = false;
                    for (const auto& existingCiv : civilizations) {
                        if (existingCiv && existingCiv->nation() == candidateNation) {
                            alreadyUsed = true;
                            break;
                        }
                    }
                    if (!alreadyUsed) {
                        unusedNations.push_back(&candidateNation);
                    }
                }

                const models::ruleset::nation::Nation& nation = params[0].find(unusedNations);
                logic::map::tile::Tile& selectedTile = console.getSelectedTile();

                const models::ruleset::unit::BaseUnit* baseUnit = nullptr;
                // Not random - getting a Conquistador might be unfair
                for (const auto& [unitKey, unit] : ruleset.units) {
                    (void)unitKey;
                    if ((!unit.uniqueTo.has_value() || *unit.uniqueTo == nation.name) &&
                        unit.isCityFounder()) {
                        baseUnit = &unit;
                        break;
                    }
                }
                if (baseUnit == nullptr) {
                    throw ConsoleErrorException("No allowed Settler units in the ruleset");
                }

                auto civ = std::make_shared<logic::civilization::Civilization>(nation);
                if (nation.isCityState()) {
                    std::vector<const models::ruleset::nation::Nation*> usedMajorCivs;
                    for (const auto& existingCiv : civilizations) {
                        if (existingCiv && existingCiv->isMajorCiv) {
                            usedMajorCivs.push_back(&existingCiv->nation());
                        }
                    }
                    models::ruleset::unique::GameContext::Params ctxParams;
                    ctxParams.gameInfo = gameInfo;
                    gdx::Random rng = models::ruleset::unique::GameContext(ctxParams)
                                          .stateBasedRandom("DevConsole civ add");
                    if (!civ->cityStateFunctions.initCityState(
                            ruleset, gameInfo->gameParameters.startingEra, usedMajorCivs, rng)) {
                        throw ConsoleErrorException("City-state not allowed in this game");
                    }
                }

                civ->gameInfo = gameInfo;
                civ->cache.updateState();
                civ->setTransients();
                civilizations.push_back(civ);
                gameInfo->updateCivMap();

                logic::map::mapunit::MapUnit* placedUnit =
                    civ->units.placeUnitNearTile(selectedTile.position, *baseUnit);
                civ->cache.updateViewableTiles();
                if (placedUnit == nullptr) {
                    civilizations.erase(
                        std::remove(civilizations.begin(), civilizations.end(), civ),
                        civilizations.end());
                    gameInfo->updateCivMap();
                    return DevConsoleResponse::error("No place for new Settler found");
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "remove",
        std::make_shared<ConsoleAction>(
            "civ remove <civName>",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& civ = console.getCivByName(params[0]);
                if (civ.civID == console.gameInfo->currentPlayer) {
                    throw ConsoleErrorException("Suicide is not yet supported");
                }
                const std::string msg =
                    civ.civName + " has " + std::to_string(civ.cities.size()) + " cities and " +
                    std::to_string(civ.units.getCivUnitsSize()) +
                    " units.\n\nDo you really want to annihilate the poor buggers?";

                logic::GameInfo* gameInfoPtr = console.gameInfo;
                logic::civilization::Civilization* civPtr = &civ;
                worldscreen::WorldScreen* screenPtr = console.screen;

                auto annihilate = [gameInfoPtr, civPtr, screenPtr]() {
                    if (gameInfoPtr == nullptr || civPtr == nullptr) {
                        return;
                    }
                    // Keep the Civilization alive for the duration of cleanup
                    std::shared_ptr<logic::civilization::Civilization> civGuard;
                    for (const auto& entry : gameInfoPtr->civilizations) {
                        if (entry.get() == civPtr) {
                            civGuard = entry;
                            break;
                        }
                    }
                    if (!civGuard) {
                        return;
                    }

                    // Kill units. Using destroy() would be slower and might have unwelcome side effects.
                    for (logic::map::mapunit::MapUnit* unit : civPtr->units.getCivUnits()) {
                        if (unit != nullptr) {
                            civPtr->units.removeUnit(*unit);
                            unit->removeFromTile();
                        }
                    }

                    // Relinquish territory
                    for (const auto& city : civPtr->cities) {
                        if (!city) {
                            continue;
                        }
                        for (logic::map::tile::Tile* tile : city->getTiles()) {
                            if (tile != nullptr) {
                                tile->setOwningCity(nullptr);
                            }
                        }
                        city->getCenterTile().removeImprovement();
                    }

                    // Remove tile references outside territory
                    for (const auto& tile : gameInfoPtr->tileMap.tileList) {
                        if (tile && tile->getRoadOwner() == civPtr) {
                            tile->removeRoadOwner();
                        }
                    }

                    // Remove the civ
                    auto& civilizations = gameInfoPtr->civilizations;
                    civilizations.erase(
                        std::remove_if(civilizations.begin(),
                                       civilizations.end(),
                                       [civPtr](const std::shared_ptr<logic::civilization::Civilization>& c) {
                                           return c.get() == civPtr;
                                       }),
                        civilizations.end());
                    gameInfoPtr->updateCivMap();

                    // Make other civs forget the victim and recall spies
                    for (const auto& otherCiv : civilizations) {
                        if (!otherCiv) {
                            continue;
                        }
                        otherCiv->diplomacy.erase(civPtr->civID);
                        if (otherCiv->isCityState) {
                            otherCiv->questManager.removeQuestsFor(*civPtr);
                        }
                        otherCiv->espionageManager.recallAllSpiesFrom(*civPtr);
                    }

                    DevConsolePopup::setWorldScreenShouldUpdate(screenPtr, true);
                };

                if (civ.isDefeated()) {
                    annihilate();
                } else {
                    auto confirmPopup = std::make_shared<popups::ConfirmPopup>(
                        console.stageToShowOn, msg, "Yes", std::move(annihilate));
                    confirmPopup->open(true);
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addgpp",
        std::make_shared<ConsoleAction>(
            "civ addgpp <gpName> <amount> [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                const CliInput* civParam = params.size() > 2 ? &params[2] : nullptr;
                logic::civilization::Civilization& civ = console.getCivByNameOrSelected(civParam);
                const gdx::OrderedSet<const models::ruleset::unit::BaseUnit*> greatPeople =
                    civ.greatPeople.getGreatPeople();
                const models::ruleset::unit::BaseUnit& greatPerson = params[0].find(greatPeople);
                const int amount = params[1].toInt();
                if (greatPerson.isGreatPersonOfType("War")) {
                    civ.greatPeople.greatGeneralPointsCounter[greatPerson.name] += amount;
                } else {
                    civ.greatPeople.addGreatPersonPoints(greatPerson.name, amount);
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "addquest",
        std::make_shared<ConsoleAction>(
            "civ addquest <cityState> <quest> [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& cityState = console.getCivByName(params[0]);
                if (!cityState.isCityState) {
                    throw std::invalid_argument("Failed requirement.");
                }
                logic::civilization::managers::quests::QuestManager& manager =
                    cityState.questManager;
                const models::ruleset::Quest& quest =
                    params[1].find(console.gameInfo->ruleset.quests);
                if (quest.isGlobal()) {
                    std::vector<logic::civilization::Civilization*> assignees;
                    for (const auto& civ : console.gameInfo->civilizations) {
                        if (civ && manager.canAssignAQuestTo(*civ)) {
                            assignees.push_back(civ.get());
                        }
                    }
                    manager.assignNewQuest(quest, assignees);
                } else {
                    const CliInput* assigneeParam = params.size() > 2 ? &params[2] : nullptr;
                    logic::civilization::Civilization& assignee =
                        console.getCivByNameOrSelected(assigneeParam);
                    if (!manager.canAssignAQuestTo(assignee)) {
                        return DevConsoleResponse::error(
                            "Cannot assign quest to " + assignee.civName);
                    }
                    manager.assignNewQuest(quest, {&assignee});
                }
                return DevConsoleResponse::OK;
            }));

    subcommands.emplace(
        "removequests",
        std::make_shared<ConsoleAction>(
            "civ removequests <cityState> [civName]",
            [](DevConsolePopup& console, const std::vector<CliInput>& params) {
                logic::civilization::Civilization& cityState = console.getCivByName(params[0]);
                if (!cityState.isCityState) {
                    throw std::invalid_argument("Failed requirement.");
                }
                const CliInput* assigneeParam = params.size() > 1 ? &params[1] : nullptr;
                logic::civilization::Civilization& assignee =
                    console.getCivByNameOrSelected(assigneeParam);
                cityState.questManager.removeQuestsFor(assignee);
                return DevConsoleResponse::OK;
            }));
}

} // namespace unciv::ui::screens::devconsole
