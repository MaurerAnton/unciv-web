#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/Quest.hpp"

#include <iosfwd>
#include <string>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers::quests {

/**
 * Active quest instance assigned by a City-State (`assigner`) to a major [Civilization] (`assignee`).
 *
 * Mirrors `com.unciv.logic.civilization.managers.quests.AssignedQuest : IsPartOfGameInfoSerialization` 1:1.
 */
class AssignedQuest {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** UTF-8 hourglass glyph matching `com.unciv.ui.components.fonts.Fonts.turn` (U+23F3). */
    static constexpr const char* TURN_GLYPH = "\xE2\x8F\xB3";

    // --- Serialized fields ---

    std::string questName;
    std::string assigner;
    std::string assignee;
    int assignedOnTurn = 0;
    std::string data1;
    std::string data2;

    // --- Lifecycle ---

    /** Default constructor used in deserialization. */
    AssignedQuest() = default;

    /** Primary field constructor mirroring Kotlin's primary constructor defaults. */
    explicit AssignedQuest(std::string questNameVal,
                           std::string assignerVal = "",
                           std::string assigneeVal = "",
                           int assignedOnTurnVal = 0,
                           std::string data1Val = "",
                           std::string data2Val = "");

    /** Full live-object constructor binding transients immediately. */
    AssignedQuest(GameInfo& gameInfoRef,
                  const models::ruleset::Quest& questRef,
                  Civilization& assignerRef,
                  Civilization& assigneeRef,
                  int assignedOnTurnVal = 0,
                  std::string data1Val = "",
                  std::string data2Val = "");

    AssignedQuest(const AssignedQuest&) = default;
    AssignedQuest& operator=(const AssignedQuest&) = default;
    AssignedQuest(AssignedQuest&&) noexcept = default;
    AssignedQuest& operator=(AssignedQuest&&) noexcept = default;
    ~AssignedQuest() = default;

    // --- Transient accessors (mirroring Kotlin `lateinit var ... private set`) ---

    bool isAssignerCivInitialized() const noexcept { return assignerCiv_ != nullptr; }
    Civilization& getAssignerCiv() const;
    Civilization& assignerCiv() const { return getAssignerCiv(); }
    Civilization* getAssignerCivPtr() const noexcept { return assignerCiv_; }

    bool isAssigneeCivInitialized() const noexcept { return assigneeCiv_ != nullptr; }
    Civilization& getAssigneeCiv() const;
    Civilization& assigneeCiv() const { return getAssigneeCiv(); }
    Civilization* getAssigneeCivPtr() const noexcept { return assigneeCiv_; }

    bool isGameInfoInitialized() const noexcept { return gameInfo_ != nullptr; }
    GameInfo* getGameInfoPtr() const noexcept { return gameInfo_; }

    bool isQuestInitialized() const noexcept { return quest_ != nullptr; }
    const models::ruleset::Quest& getQuest() const;
    const models::ruleset::Quest& quest() const { return getQuest(); }
    const models::ruleset::Quest* getQuestPtr() const noexcept { return quest_; }

    /** Mirrors `val questNameInstance get() = quest.questNameInstance`. */
    models::ruleset::QuestName questNameInstance() const;
    models::ruleset::QuestName getQuestNameInstance() const { return questNameInstance(); }

    // --- Cloning & transient initialization ---

    /** Clones all serialized fields without copying transient pointers. */
    AssignedQuest clone() const;

    /**
     * Resolves transient `gameInfo`, `quest`, `assignerCiv`, and `assigneeCiv` pointers.
     * Mirrors `internal fun setTransients(gameInfo: GameInfo, quest: Quest? = null)`.
     */
    void setTransients(GameInfo& gameInfoRef, const models::ruleset::Quest* questPtr = nullptr);

    // --- Pure / readonly queries ---

    bool isIndividual() const;
    bool isGlobal() const;
    bool doesExpire() const;
    bool isExpired() const;
    int getDuration() const;
    int getRemainingTurns() const;
    float getInfluence() const;
    std::string getDescription() const;

    /** Centers the world map on the relevant quest target when clicked in the UI. */
    void onClickAction() const;

    /** Debug visualization only. Mirrors `override fun toString()`. */
    std::string toString() const;

    // --- Equality & JSON serialization ---

    bool equals(const AssignedQuest& other) const;
    bool operator==(const AssignedQuest& other) const { return equals(other); }
    bool operator!=(const AssignedQuest& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static AssignedQuest fromJson(const nlohmann::json& j);

private:
    GameInfo& requireGameInfo() const;

    Civilization* assignerCiv_ = nullptr;
    Civilization* assigneeCiv_ = nullptr;
    GameInfo* gameInfo_ = nullptr;
    const models::ruleset::Quest* quest_ = nullptr;
};

std::ostream& operator<<(std::ostream& os, const AssignedQuest& assignedQuest);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const AssignedQuest& assignedQuest);
void from_json(const nlohmann::json& j, AssignedQuest& assignedQuest);

} // namespace unciv::logic::civilization::managers::quests
