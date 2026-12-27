#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

class Milestone;

/**
 * Recognized victory milestone templates parsed from `Victory::milestones` strings.
 *
 * Mirrors `com.unciv.models.ruleset.MilestoneType` 1:1.
 * Declaration order matches `MilestoneType.entries` in upstream Kotlin.
 */
enum class MilestoneType {
    BuiltBuilding,
    BuildingBuiltGlobally,
    AddedSSPartsInCapital,
    DestroyAllPlayers,
    CaptureAllCapitals,
    CompletePolicyBranches,
    WorldReligion,
    WinDiplomaticVote,
    ScoreAfterTimeOut,
    MoreCountableThanEachPlayer,
    /** Reach an absolute amount of a countable - unlike `MoreCountableThanEachPlayer` this does not depend on other players. */
    HaveCountable
};

inline constexpr std::size_t MILESTONE_TYPE_COUNT = 11;

/** Static metadata describing a [MilestoneType] enumerator. */
struct MilestoneTypeMetadata {
    MilestoneType type;
    /** Canonical Kotlin enum constant name (e.g. `"BuiltBuilding"`). */
    std::string name;
    /** Milestone template string (`MilestoneType.text`, e.g. `"Build [building]"`). */
    std::string text;
    /** Normalized placeholder text (`translations::getPlaceholderText(text)`). */
    std::string placeholderText;
};

/** Companion utilities and lookup helpers for [MilestoneType]. */
class MilestoneTypeUtil {
public:
    static const std::array<MilestoneType, MILESTONE_TYPE_COUNT>& entries();
    static const std::array<MilestoneType, MILESTONE_TYPE_COUNT>& values();
    static const MilestoneTypeMetadata& metadata(MilestoneType type);

    static const std::string& name(MilestoneType type);
    static const std::string& text(MilestoneType type);
    static const std::string& placeholderText(MilestoneType type);

    /** Matches a raw milestone description against `MilestoneType` entries by placeholder text. */
    static std::optional<MilestoneType> findByUniqueDescription(std::string_view uniqueDescription);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static MilestoneType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<MilestoneType> safeValueOf(std::string_view typeName);

    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(MilestoneType type);
    static MilestoneType fromJson(const nlohmann::json& j);
};

const std::string& milestoneTypeName(MilestoneType type);
const std::string& milestoneTypeText(MilestoneType type);
MilestoneType milestoneTypeValueOf(std::string_view typeName);
std::optional<MilestoneType> milestoneTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, MilestoneType type);

void to_json(nlohmann::json& j, MilestoneType type);
void from_json(const nlohmann::json& j, MilestoneType& type);

/**
 * Victory condition definition loaded from `VictoryTypes.json` (e.g. Scientific,
 * Cultural, Domination, Diplomatic, Time), containing ordered milestones, optional
 * spaceship parts, victory/defeat flavor text, and availability uniques.
 *
 * Mirrors `com.unciv.models.ruleset.Victory : RulesetObject()` 1:1.
 */
class Victory : public RulesetObject {
public:
    /** Completion state of an individual [Milestone] on the Victory screen. */
    enum class CompletionStatus {
        Completed,
        Partially,
        Incomplete
    };

    static constexpr std::size_t COMPLETION_STATUS_COUNT = 3;

    /** Strategic AI focus category inferred for a [Milestone]. */
    enum class Focus {
        Production,
        Gold,
        Culture,
        Science,
        Faith,
        Military,
        CityStates,
        Score
    };

    static constexpr std::size_t FOCUS_COUNT = 8;

    /**
     * Optional runtime callbacks decoupling `Victory::getCivilopediaTextLines` from UI
     * `FormattedLine` automatic link resolution for victory uniques.
     */
    struct RuntimeHooks {
        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;
    };

    static constexpr const char* DEFAULT_VICTORY_SCREEN_HEADER = "Do things to win!";
    static constexpr const char* DEFAULT_VICTORY_STRING =
        "Your civilization stands above all others! The exploits of your people shall be "
        "remembered until the end of civilization itself!";
    static constexpr const char* DEFAULT_DEFEAT_STRING =
        "You have been defeated. Your civilization has been overwhelmed by its many foes. "
        "But your people do not despair, for they know that one day you shall return - "
        "and lead them forward to victory!";

    std::string victoryScreenHeader = DEFAULT_VICTORY_SCREEN_HEADER;
    bool hiddenInVictoryScreen = false;

    /**
     * Things to do to win.
     * Ordered, as milestones are intended to be obtained in a specific sequence.
     */
    std::vector<std::string> milestones;

    /** List of required spaceship part construction names (duplicates allowed). */
    std::vector<std::string> requiredSpaceshipParts;

    std::string victoryString = DEFAULT_VICTORY_STRING;
    std::string defeatString = DEFAULT_DEFEAT_STRING;

    Victory();
    explicit Victory(std::string nameValue);
    Victory(const Victory& other);
    Victory& operator=(const Victory& other);
    Victory(Victory&& other) noexcept;
    Victory& operator=(Victory&& other) noexcept;
    ~Victory() override;

    /**
     * Lazily parsed list of [Milestone] objects bound to `this`.
     * Automatically refreshes if `milestones` changes.
     * Mirrors `val milestoneObjects by lazy { milestones.map { Milestone(it, this) } }`.
     */
    const std::vector<Milestone>& milestoneObjects() const;
    const std::vector<Milestone>& getMilestoneObjects() const { return milestoneObjects(); }

    /**
     * Lazily aggregated `Counter<std::string>` of `requiredSpaceshipParts`.
     * Automatically refreshes if `requiredSpaceshipParts` changes.
     * Mirrors `val requiredSpaceshipPartsAsCounter by lazy`.
     */
    const Counter<std::string>& requiredSpaceshipPartsAsCounter() const;
    const Counter<std::string>& getRequiredSpaceshipPartsAsCounter() const {
        return requiredSpaceshipPartsAsCounter();
    }

    /** Clears lazy caches (`milestoneObjects` and `requiredSpaceshipPartsAsCounter`). */
    void invalidateCaches() const noexcept;

    /** Mirrors `@Readonly fun enablesMaxTurns(): Boolean`. */
    bool enablesMaxTurns() const;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Victory`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Victory/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset): List<FormattedLine>`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    // CompletionStatus enum utilities
    static const std::array<CompletionStatus, COMPLETION_STATUS_COUNT>& completionStatusEntries();
    static const std::string& completionStatusName(CompletionStatus status);
    static CompletionStatus completionStatusValueOf(std::string_view statusName);
    static std::optional<CompletionStatus> completionStatusSafeValueOf(std::string_view statusName);
    static bool isValidCompletionStatus(std::string_view statusName);
    static const gdx::OrderedSet<std::string>& completionStatusNames();

    // Focus enum utilities
    static const std::array<Focus, FOCUS_COUNT>& focusEntries();
    static const std::string& focusName(Focus focus);
    static Focus focusValueOf(std::string_view focusName);
    static std::optional<Focus> focusSafeValueOf(std::string_view focusName);
    static bool isValidFocus(std::string_view focusName);
    static const gdx::OrderedSet<std::string>& focusNames();

    Victory clone() const;

    bool equals(const Victory& other) const;
    bool operator==(const Victory& other) const { return equals(other); }
    bool operator!=(const Victory& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Victory fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    mutable std::unique_ptr<std::vector<Milestone>> milestoneObjectsCache_;
    mutable std::vector<std::string> cachedMilestonesSource_;

    mutable std::optional<Counter<std::string>> requiredSpaceshipPartsCounterCache_;
    mutable std::vector<std::string> cachedSpaceshipPartsSource_;
};

std::ostream& operator<<(std::ostream& os, Victory::CompletionStatus status);
void to_json(nlohmann::json& j, Victory::CompletionStatus status);
void from_json(const nlohmann::json& j, Victory::CompletionStatus& status);

std::ostream& operator<<(std::ostream& os, Victory::Focus focus);
void to_json(nlohmann::json& j, Victory::Focus focus);
void from_json(const nlohmann::json& j, Victory::Focus& focus);

void to_json(nlohmann::json& j, const Victory& victory);
void from_json(const nlohmann::json& j, Victory& victory);

/**
 * Individual victory milestone step parsed from a milestone description string
 * and evaluated against a civilization's game state.
 *
 * Mirrors `com.unciv.models.ruleset.Milestone` 1:1.
 */
class Milestone {
public:
    /**
     * Optional runtime callbacks decoupling `Milestone` from higher-layer logic types
     * (`GameInfo`, `Ruleset`, `Civilization`, `City`, `Tile`, `Religion`, `Building`,
     * `BaseUnit`, UI button styling) while avoiding circular header dependencies.
     *
     * Where a callback overlaps with `GameContext::RuntimeHooks` or
     * `CountablesUtil::RuntimeHooks`, unset fields automatically fall back to those hooks.
     */
    struct RuntimeHooks {
        // GameInfo & Ruleset traversal
        std::function<const logic::GameInfo*(const logic::civilization::Civilization&)>
            getCivGameInfo;
        std::function<const Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;
        std::function<std::vector<const logic::civilization::Civilization*>(const logic::GameInfo&)>
            getGameInfoCivilizations;
        std::function<std::vector<const logic::civilization::Civilization*>(const logic::GameInfo&)>
            getGameInfoAliveMajorCivs;
        std::function<std::vector<const logic::city::City*>(const logic::GameInfo&)>
            getGameInfoCities;
        std::function<int(const logic::GameInfo&)> getGameInfoTurns;
        std::function<int(const logic::GameInfo&)> getGameInfoMaxTurns;
        std::function<bool(const logic::GameInfo&)> isGameInfoReligionEnabled;

        // Civilization inspection
        std::function<std::string(const logic::civilization::Civilization&)> getCivName;
        std::function<bool(const logic::civilization::Civilization&)> isCivMajor;
        std::function<bool(const logic::civilization::Civilization&)> isCivAlive;
        std::function<bool(const logic::civilization::Civilization&)> isCivDefeated;
        std::function<bool(const logic::civilization::Civilization&)> shouldCivHideCivCount;
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::civilization::Civilization&)>
            civKnows;
        std::function<bool(const logic::civilization::Civilization&,
                           const logic::map::tile::Tile&)>
            civHasExploredTile;
        std::function<std::vector<const logic::city::City*>(
            const logic::civilization::Civilization&)>
            getCivCities;
        std::function<Counter<std::string>(const logic::civilization::Civilization&)>
            getCivCurrentSpaceshipParts;
        std::function<bool(const logic::civilization::Civilization&)>
            hasCivEverWonDiplomaticVote;
        std::function<int(const logic::civilization::Civilization&)>
            getCivCompletedPolicyBranchesCount;
        std::function<bool(const logic::civilization::Civilization&, const std::string& policyName)>
            isPolicyAdoptedByCiv;
        std::function<int(const logic::civilization::Civilization&)> calculateCivTotalScore;
        std::function<const Religion*(const logic::civilization::Civilization&)> getCivReligion;
        std::function<bool(const Religion&)> isReligionPantheon;
        std::function<bool(const logic::civilization::Civilization&, const Religion&)>
            isMajorityReligionForCiv;
        std::function<bool(const logic::civilization::Civilization&, const Building&)>
            isBuildingResearched;
        std::function<bool(const logic::civilization::Civilization&, const unit::BaseUnit&)>
            isUnitResearched;

        // City inspection
        std::function<std::string(const logic::city::City&)> getCityName;
        std::function<const logic::civilization::Civilization*(const logic::city::City&)>
            getCityCiv;
        std::function<const logic::map::tile::Tile*(const logic::city::City&)>
            getCityCenterTile;
        std::function<bool(const logic::city::City&)> isCityOriginalCapital;
        std::function<const logic::civilization::Civilization*(const logic::city::City&)>
            getCityFoundingCiv;
        std::function<bool(const logic::city::City&, const std::string& buildingName)>
            isBuildingBuiltInCity;

        // Ruleset inspection
        std::function<std::vector<std::string>(const Ruleset&)> getRulesetPolicyBranchFinishers;
        std::function<const Building*(const Ruleset&, const std::string& buildingName)>
            getRulesetBuilding;
        std::function<const unit::BaseUnit*(const Ruleset&, const std::string& unitName)>
            getRulesetUnit;

        // Optional UI text button factory mirroring `String.toTextButton(hideIcons = true)`
        std::function<std::shared_ptr<gdx::TextButton>(const std::string& text, bool hideIcons)>
            createTextButton;
    };

    std::string uniqueDescription;
    std::optional<MilestoneType> type;
    std::vector<std::string> params;

    Milestone(std::string uniqueDescriptionValue, const Victory* parentVictoryPtr);
    Milestone(std::string uniqueDescriptionValue, const Victory& parentVictoryRef);

    Milestone(const Milestone&) = default;
    Milestone& operator=(const Milestone&) = default;
    Milestone(Milestone&&) noexcept = default;
    Milestone& operator=(Milestone&&) noexcept = default;
    ~Milestone() = default;

    const Victory* getParentVictory() const noexcept { return parentVictory_; }

    /**
     * Gets the percentage progress of one civilization's countable against another's countable.
     *
     * @return The progress percentage (0-100+). When the result is > 100, it qualifies as "more than".
     * @see getMoreCountableThanOtherCivRelevant()
     */
    float getMoreCountableThanOtherCivPercent(
        const logic::civilization::Civilization& civ,
        const logic::civilization::Civilization& otherCiv) const;

    /**
     * Determines whether the given Civilization is relevant for the More Countable Victory Type.
     * @see getMoreCountableThanOtherCivPercent()
     */
    bool getMoreCountableThanOtherCivRelevant(
        const logic::civilization::Civilization& civ,
        const logic::civilization::Civilization& otherCiv) const;

    /** [MilestoneType::HaveCountable]: the amount the countable must reach. */
    int getCountableToDo() const;

    /** [MilestoneType::HaveCountable]: the amount the civilization has right now. */
    int getCountableDone(const logic::civilization::Civilization& civInfo) const;

    /** Evaluates whether [civInfo] has completed this milestone. */
    bool hasBeenCompletedBy(const logic::civilization::Civilization& civInfo) const;

    /** Builds the Victory screen header text showing current milestone progress for [civInfo]. */
    std::string getVictoryScreenButtonHeaderText(
        bool completed,
        const logic::civilization::Civilization& civInfo) const;

    /** Builds the Victory screen header and sub-step buttons for [completionStatus] and [civInfo]. */
    std::vector<std::shared_ptr<gdx::TextButton>> getVictoryScreenButtons(
        Victory::CompletionStatus completionStatus,
        const logic::civilization::Civilization& civInfo) const;

    /** Determines the strategic [Victory::Focus] recommended for completing this milestone. */
    Victory::Focus getFocus(const logic::civilization::Civilization& civInfo) const;

    /** Builds the Civilopedia `FormattedLine` JSON representation for this milestone. */
    nlohmann::json getFormattedLine() const;

    bool equals(const Milestone& other) const;
    bool operator==(const Milestone& other) const { return equals(other); }
    bool operator!=(const Milestone& other) const { return !equals(other); }

    nlohmann::json toJson() const;

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    Counter<std::string> getIncompleteSpaceshipParts(
        const logic::civilization::Civilization& civInfo) const;

    int originalMajorCapitalsOwned(const logic::civilization::Civilization& civInfo) const;

    gdx::OrderedSet<const logic::civilization::Civilization*> civsWithPotentialCapitalsToOwn(
        const logic::GameInfo& gameInfo) const;

    std::shared_ptr<gdx::TextButton> getMilestoneButton(const std::string& text,
                                                        bool achieved) const;

    /** Attempt to interpret the focus a countable-based milestone suggests, from the Countable type. */
    Victory::Focus getFocusFromCountable(const std::string& countableText,
                                         const Ruleset* ruleset) const;

    const Victory* parentVictory_ = nullptr;
};

void to_json(nlohmann::json& j, const Milestone& milestone);

} // namespace unciv::models::ruleset
