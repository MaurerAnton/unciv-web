#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::civilization::managers::quests {

class AssignedQuest;

/**
 * Behavioral contract implemented for each City-State quest type (`QuestName`).
 *
 * Mirrors `com.unciv.logic.civilization.managers.quests.IQuestImplementation` 1:1.
 */
class IQuestImplementation {
public:
    IQuestImplementation() = default;
    IQuestImplementation(const IQuestImplementation&) = default;
    IQuestImplementation& operator=(const IQuestImplementation&) = default;
    IQuestImplementation(IQuestImplementation&&) noexcept = default;
    IQuestImplementation& operator=(IQuestImplementation&&) noexcept = default;
    virtual ~IQuestImplementation() = default;

    /**
     * Checks whether this quest can currently be assigned by [civ] to [challenger].
     * Defaults to `true`.
     */
    virtual bool isValid(const Civilization& civ, const Civilization& challenger) const;

    /**
     * Computes `(data1, data2)` payload strings stored on a newly assigned quest for [assignee].
     * Defaults to `{"", ""}`.
     */
    virtual std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const;

    /**
     * Returns click actions attached to the quest-assignment notification for [assignedQuest].
     * Defaults to `{DiplomacyAction(civ)}`.
     */
    virtual std::vector<std::shared_ptr<NotificationAction>> getNotificationActions(
        const Civilization& civ,
        const AssignedQuest& assignedQuest) const;

    /** Checks whether [assignedQuest] has been completed. */
    virtual bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const = 0;

    /**
     * Checks whether [assignedQuest] can no longer be fulfilled and should expire early.
     * Defaults to `false`.
     */
    virtual bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const;
};

} // namespace unciv::logic::civilization::managers::quests
