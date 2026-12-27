#include "unciv/logic/civilization/managers/quests/IQuestImplementation.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <optional>
#include <utility>

namespace unciv::logic::civilization::managers::quests {

namespace {

std::optional<std::string> resolveCivIdOptional(const Civilization& civ) {
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivId) {
        return questHooks.getCivId(civ);
    }
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.getCivId) {
        return notifHooks.getCivId(civ);
    }
    if (const auto cityHooks = city::City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto tileHooks = map::tile::Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto religionHooks = models::Religion::getRuntimeHooks(); religionHooks.getCivId) {
        return religionHooks.getCivId(civ);
    }
    if (const auto victoryHooks = VictoryManager::getRuntimeHooks(); victoryHooks.getCivId) {
        return victoryHooks.getCivId(civ);
    }
    if (const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
        ctxHooks.getCivId) {
        return ctxHooks.getCivId(&civ);
    }
    return std::nullopt;
}

} // namespace

bool IQuestImplementation::isValid(const Civilization& /*civ*/,
                                   const Civilization& /*challenger*/) const {
    return true;
}

std::pair<std::string, std::string> IQuestImplementation::getAssignedQuestData(
    const Civilization& /*civ*/,
    const models::ruleset::Quest& /*quest*/,
    const Civilization& /*assignee*/) const {
    return {"", ""};
}

std::vector<std::shared_ptr<NotificationAction>> IQuestImplementation::getNotificationActions(
    const Civilization& civ,
    const AssignedQuest& /*assignedQuest*/) const {
    if (const auto civId = resolveCivIdOptional(civ); civId.has_value()) {
        return {std::make_shared<DiplomacyAction>(*civId)};
    }
    return {std::make_shared<DiplomacyAction>(civ)};
}

bool IQuestImplementation::isObsolete(const Civilization& /*civ*/,
                                      const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

} // namespace unciv::logic::civilization::managers::quests
