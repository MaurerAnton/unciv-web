#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

// Additional forward declarations for quest logic types not yet in ForwardDecls.hpp.
namespace unciv::logic::civilization {
class NotificationAction;
namespace managers::quests {
class AssignedQuest;
class IQuestImplementation;
} // namespace managers::quests
} // namespace unciv::logic::civilization

namespace unciv::models::ruleset {

class Quest;

/**
 * Enumeration of all City-State quest identifiers in Unciv.
 * Each entry binds a canonical JSON display value (`value`) and delegates quest
 * lifecycle behavior (`isValid`, `getAssignedQuestData`, `getNotificationActions`,
 * `isComplete`, `isObsolete`) to `IQuestImplementation` via `QuestNameUtil`.
 *
 * Mirrors `com.unciv.models.ruleset.QuestName` 1:1.
 * Declaration order matches `QuestName.entries` in upstream Kotlin.
 */
enum class QuestName {
    None,
    Route,
    ClearBarbarianCamp,
    ConstructWonder,
    ConnectResource,
    GreatPerson,
    ConquerCityState,
    FindPlayer,
    FindNaturalWonder,
    GiveGold,
    PledgeToProtect,
    ContestCulture,
    ContestFaith,
    ContestTech,
    Invest,
    BullyCityState,
    DenounceCiv,
    SpreadReligion
};

inline constexpr std::size_t QUEST_NAME_COUNT = 18;

/** Static metadata describing a [QuestName] enumerator. */
struct QuestNameMetadata {
    QuestName questName;
    /** Canonical Kotlin enum constant name (e.g. `"GreatPerson"`). */
    std::string enumName;
    /** Ruleset/JSON quest display name (`QuestName.value`, e.g. `"Acquire Great Person"`). */
    std::string value;
};

/**
 * Companion utilities, lookup helpers, and delegated `IQuestImplementation`
 * dispatch for [QuestName].
 *
 * Mirrors `QuestName` instance members (`value`, delegated `IQuestImplementation`
 * methods) and `QuestName.Companion` (`find`) 1:1.
 */
class QuestNameUtil {
public:
    /**
     * Optional runtime callbacks decoupling `QuestName` from the higher-layer
     * `logic::civilization::managers::quests::QuestImplementation` implementations
     * while avoiding circular header dependencies.
     */
    struct RuntimeHooks {
        /** Mirrors `QuestName.isValid(civ, challenger)`. */
        std::function<bool(QuestName questName,
                           const logic::civilization::Civilization& civ,
                           const logic::civilization::Civilization& challenger)>
            isValid;

        /** Mirrors `QuestName.getAssignedQuestData(civ, quest, assignee)`. */
        std::function<std::pair<std::string, std::string>(
            QuestName questName,
            const logic::civilization::Civilization& civ,
            const Quest& quest,
            const logic::civilization::Civilization& assignee)>
            getAssignedQuestData;

        /** Mirrors `QuestName.getNotificationActions(civ, assignedQuest)`. */
        std::function<std::vector<std::shared_ptr<logic::civilization::NotificationAction>>(
            QuestName questName,
            const logic::civilization::Civilization& civ,
            const logic::civilization::managers::quests::AssignedQuest& assignedQuest)>
            getNotificationActions;

        /** Mirrors `QuestName.isComplete(civ, assignedQuest)`. */
        std::function<bool(QuestName questName,
                           const logic::civilization::Civilization& civ,
                           const logic::civilization::managers::quests::AssignedQuest& assignedQuest)>
            isComplete;

        /** Mirrors `QuestName.isObsolete(civ, assignedQuest)`. */
        std::function<bool(QuestName questName,
                           const logic::civilization::Civilization& civ,
                           const logic::civilization::managers::quests::AssignedQuest& assignedQuest)>
            isObsolete;
    };

    /** All 18 [QuestName] entries in canonical declaration order (`QuestName.entries`). */
    static const std::array<QuestName, QUEST_NAME_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<QuestName, QUEST_NAME_COUNT>& values();

    /** Returns full static metadata for [questName]. */
    static const QuestNameMetadata& metadata(QuestName questName);

    /** Canonical Kotlin enum constant name (e.g. `"GreatPerson"`). */
    static const std::string& name(QuestName questName);

    /** Ruleset/JSON quest name string (`QuestName.value`, e.g. `"Acquire Great Person"`). */
    static const std::string& value(QuestName questName);

    /**
     * Finds the [QuestName] whose `value` equals [questValue], returning
     * `QuestName::None` if no entry matches.
     * Mirrors `QuestName.Companion.find(value: String)`.
     */
    static QuestName find(std::string_view questValue);

    /** Exact lookup by canonical Kotlin enum constant name; throws `std::invalid_argument` if invalid. */
    static QuestName valueOf(std::string_view enumName);

    /** Safe lookup by canonical Kotlin enum constant name, returning `std::nullopt` if absent. */
    static std::optional<QuestName> safeValueOf(std::string_view enumName);

    /** Returns true iff [enumName] matches a canonical [QuestName] constant name. */
    static bool isValidEnumName(std::string_view enumName);

    /** Set of all canonical Kotlin enum constant names in declaration order. */
    static const gdx::OrderedSet<std::string>& names();

    /** Set of all `QuestName.value` strings in declaration order. */
    static const gdx::OrderedSet<std::string>& displayValues();

    // Delegated IQuestImplementation interface methods
    /** Mirrors `QuestName.isValid(civ, challenger)`. Defaults to `questName != QuestName::None`. */
    static bool isValid(QuestName questName,
                        const logic::civilization::Civilization& civ,
                        const logic::civilization::Civilization& challenger);

    /** Mirrors `QuestName.getAssignedQuestData(civ, quest, assignee)`. Defaults to `{"", ""}`. */
    static std::pair<std::string, std::string> getAssignedQuestData(
        QuestName questName,
        const logic::civilization::Civilization& civ,
        const Quest& quest,
        const logic::civilization::Civilization& assignee);

    /** Mirrors `QuestName.getNotificationActions(civ, assignedQuest)`. Defaults to empty list when hooks unset. */
    static std::vector<std::shared_ptr<logic::civilization::NotificationAction>>
    getNotificationActions(
        QuestName questName,
        const logic::civilization::Civilization& civ,
        const logic::civilization::managers::quests::AssignedQuest& assignedQuest);

    /** Mirrors `QuestName.isComplete(civ, assignedQuest)`. Defaults to `false`. */
    static bool isComplete(
        QuestName questName,
        const logic::civilization::Civilization& civ,
        const logic::civilization::managers::quests::AssignedQuest& assignedQuest);

    /** Mirrors `QuestName.isObsolete(civ, assignedQuest)`. Defaults to `false`. */
    static bool isObsolete(
        QuestName questName,
        const logic::civilization::Civilization& civ,
        const logic::civilization::managers::quests::AssignedQuest& assignedQuest);

    static nlohmann::json toJson(QuestName questName);
    static QuestName fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

const std::string& questNameEnumName(QuestName questName);
const std::string& questNameValue(QuestName questName);
QuestName questNameFind(std::string_view questValue);
QuestName questNameValueOf(std::string_view enumName);
std::optional<QuestName> questNameSafeValueOf(std::string_view enumName);

std::ostream& operator<<(std::ostream& os, QuestName questName);

void to_json(nlohmann::json& j, QuestName questName);
void from_json(const nlohmann::json& j, QuestName& questName);

/**
 * Scope classification for a City-State quest: either assigned to an individual
 * civilization or launched globally across all qualifying civilizations.
 *
 * Mirrors `com.unciv.models.ruleset.QuestType`.
 */
enum class QuestType {
    Individual,
    Global
};

inline constexpr std::size_t QUEST_TYPE_COUNT = 2;

/** Companion utilities and lookup helpers for [QuestType]. */
class QuestTypeUtil {
public:
    static const std::array<QuestType, QUEST_TYPE_COUNT>& entries();
    static const std::array<QuestType, QUEST_TYPE_COUNT>& values();
    static const std::string& name(QuestType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static QuestType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<QuestType> safeValueOf(std::string_view typeName);

    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(QuestType type);
    static QuestType fromJson(const nlohmann::json& j);
};

const std::string& questTypeName(QuestType type);
QuestType questTypeValueOf(std::string_view typeName);
std::optional<QuestType> questTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, QuestType type);

void to_json(nlohmann::json& j, QuestType type);
void from_json(const nlohmann::json& j, QuestType& type);

/**
 * Ruleset definition for a City-State quest loaded from `Quests.json`.
 *
 * Notes: This is not `IsPartOfGameInfoSerialization`, only Ruleset.
 * Saves contain `QuestManager`s instead, which hold lists of `AssignedQuest`
 * instances matched to this `Quest` by name.
 *
 * Mirrors `com.unciv.models.ruleset.Quest : INamed` 1:1.
 */
class Quest : public virtual stats::INamed {
public:
    static constexpr float DEFAULT_INFLUENCE = 40.0f;
    static constexpr int DEFAULT_DURATION = 0;
    static constexpr int DEFAULT_MINIMUM_CIVS = 1;

    /** Description of the quest shown to players (`var description: String = ""`). */
    std::string description;

    /** [QuestType]: either Individual or Global (`var type: QuestType = QuestType.Individual`). */
    QuestType type = QuestType::Individual;

    /** Influence reward gained on quest completion (`var influence: Float = 40f`). */
    float influence = DEFAULT_INFLUENCE;

    /** Maximum number of turns to complete the quest, 0 if there is no turn limit (`var duration: Int = 0`). */
    int duration = DEFAULT_DURATION;

    /**
     * Minimum number of [Civilization]s needed to start the quest.
     * Meaningful only for [QuestType::Global] quests (`var minimumCivs: Int = 1`).
     */
    int minimumCivs = DEFAULT_MINIMUM_CIVS;

    /**
     * Certain city-states are more likely to give certain quests based on both
     * personality and city-state type. Both are mapped here as the multiplier applied
     * to the selection weight of this quest for that kind of city-state.
     *
     * Mirrors `var weightForCityStateType = HashMap<String, Float>()`.
     */
    gdx::OrderedMap<std::string, float> weightForCityStateType;

    Quest() = default;
    explicit Quest(std::string nameValue);
    Quest(const Quest& other);
    Quest& operator=(const Quest& other);
    Quest(Quest&& other) noexcept;
    Quest& operator=(Quest&& other) noexcept;
    ~Quest() override = default;

    /**
     * Lazily resolved [QuestName] matching `name` via `QuestNameUtil::find(name)`.
     * Automatically refreshes if `name` changes after construction or deserialization.
     * Mirrors `val questNameInstance by lazy { QuestName.find(name) }`.
     */
    QuestName questNameInstance() const;

    /** Alias for `questNameInstance()`. */
    QuestName getQuestNameInstance() const { return questNameInstance(); }

    /** Clears the lazily cached `questNameInstance`. */
    void invalidateQuestNameCache() const noexcept;

    /** Checks if `this` is a Global quest (`fun isGlobal(): Boolean = type == QuestType.Global`). */
    bool isGlobal() const noexcept;

    /** Checks if `this` is an Individual quest (`fun isIndividual(): Boolean = !isGlobal()`). */
    bool isIndividual() const noexcept;

    /** Returns `name`. */
    std::string toString() const { return name; }

    Quest clone() const;

    bool equals(const Quest& other) const;
    bool operator==(const Quest& other) const { return equals(other); }
    bool operator!=(const Quest& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void writeToJson(nlohmann::json& j) const;
    void loadFromJson(const nlohmann::json& j);
    static Quest fromJson(const nlohmann::json& j);

private:
    mutable std::optional<QuestName> questNameInstanceCache_;
    mutable std::string cachedNameSource_;
};

// nlohmann::json ADL serialization hooks for Quest.
void to_json(nlohmann::json& j, const Quest& quest);
void from_json(const nlohmann::json& j, Quest& quest);

} // namespace unciv::models::ruleset
