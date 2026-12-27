#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/civilization/managers/quests/IQuestImplementation.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/Quest.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::civilization::managers::quests {

/**
 * Container base class for [IQuestImplementation] implementations per [models::ruleset::QuestName].
 *
 * There is exactly one nested subclass per [models::ruleset::QuestName] enumerator, bridging
 * ruleset-layer [models::ruleset::QuestName] to quest-logic behavior via [forQuestName] and
 * [registerRuntimeHooks].
 *
 * Mirrors `sealed class QuestImplementation : IQuestImplementation` in
 * `com.unciv.logic.civilization.managers.quests.QuestImplementation` 1:1.
 */
class QuestImplementation : public IQuestImplementation {
public:
    // Forward declarations for all 18 sealed nested subclasses (defined after closing `};`).
    class None;
    class Route;
    class ClearBarbarianCamp;
    class ConstructWonder;
    class ConnectResource;
    class GreatPerson;
    class ConquerCityState;
    class FindPlayer;
    class FindNaturalWonder;
    class GiveGold;
    class PledgeToProtect;
    class ContestCulture;
    class ContestFaith;
    class ContestTech;
    class Invest;
    class BullyCityState;
    class DenounceCiv;
    class SpreadReligion;

    ~QuestImplementation() override = default;

    /** Returns the singleton [IQuestImplementation] corresponding to [questName]. */
    static const IQuestImplementation& forQuestName(models::ruleset::QuestName questName);

    /**
     * Registers all 18 [QuestImplementation] dispatch callbacks into
     * `models::ruleset::QuestNameUtil::RuntimeHooks`.
     */
    static void registerRuntimeHooks();

protected:
    QuestImplementation() = default;

    /** Mirrors `protected fun AssignedQuest.isData1CivDefeated(civ: Civilization)`. */
    static bool isData1CivDefeated(const AssignedQuest& assignedQuest, const Civilization& civ);

    /** Mirrors `protected fun AssignedQuest.getTile(civ: Civilization)`. */
    static const map::tile::Tile& getTile(const AssignedQuest& assignedQuest,
                                          const Civilization& civ);

    /** Mirrors `protected fun AssignedQuest.getPosition()`. */
    static map::HexCoord getPosition(const AssignedQuest& assignedQuest);
};

// ============================================================================
// Concrete QuestImplementation subclasses (defined after closing `};`)
// ============================================================================

class QuestImplementation::None final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::Route final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ClearBarbarianCamp final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    std::vector<std::shared_ptr<NotificationAction>> getNotificationActions(
        const Civilization& civ,
        const AssignedQuest& assignedQuest) const override;
    /** Completion happens when `MapUnit::clearEncampment` calls `QuestManager::barbarianCampCleared`. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ConstructWonder final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ConnectResource final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::GreatPerson final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ConquerCityState final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `CityStateFunctions::cityStateDestroyed` calling `QuestManager::cityStateConquered`. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::FindPlayer final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::FindNaturalWonder final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::GiveGold final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `CityStateFunctions::receiveGoldGift` calling `QuestManager::receivedGoldGift`. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::PledgeToProtect final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ContestCulture final : public QuestImplementation {
public:
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `QuestManager::handleGlobalQuest` after it expires via duration. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ContestFaith final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `QuestManager::handleGlobalQuest` after it expires via duration. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::ContestTech final : public QuestImplementation {
public:
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `QuestManager::handleGlobalQuest` after it expires via duration. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::Invest final : public QuestImplementation {
public:
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Never completed; modifies gold gift influence multiplier and expires on timeout. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::BullyCityState final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    /** Completed by `CityStateFunctions::cityStateBullied` calling `QuestManager::cityStateBullied`. */
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::DenounceCiv final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
    bool isObsolete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

class QuestImplementation::SpreadReligion final : public QuestImplementation {
public:
    bool isValid(const Civilization& civ, const Civilization& challenger) const override;
    std::pair<std::string, std::string> getAssignedQuestData(
        const Civilization& civ,
        const models::ruleset::Quest& quest,
        const Civilization& assignee) const override;
    bool isComplete(const Civilization& civ, const AssignedQuest& assignedQuest) const override;
};

} // namespace unciv::logic::civilization::managers::quests
