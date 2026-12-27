#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ImmutableColor.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::nation {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byNationType`.
 * Major civilizations / spectators sort in `(0, "Civilizations")`, city-states in
 * `(1, "City-States")`, and barbarians in `(2000, "Other")`.
 */
struct NationSubCategory {
    int sortGroup = 0;
    std::string label = "Civilizations";

    bool operator==(const NationSubCategory& other) const = default;
    bool operator!=(const NationSubCategory& other) const { return !(*this == other); }
};

/**
 * Civilization, City-State, Barbarian, or Spectator definition loaded from `Nations.json`.
 *
 * Mirrors `com.unciv.models.ruleset.nation.Nation : RulesetObject()` 1:1.
 */
class Nation : public RulesetObject {
public:
    static constexpr const char* NEUTRAL_VICTORY_TYPE = "Neutral";
    static constexpr const char* BARBARIANS = "Barbarians";
    static constexpr const char* SPECTATOR = "Spectator";
    static constexpr const char* CITY_STATES = "City-States";
    static constexpr std::uint32_t CHARCOAL_RGBA = 0x111111FFu;

    /**
     * Optional runtime callbacks decoupling `Nation` from complete `Ruleset` and
     * `NationDescriptions` UI helpers while preserving full behavior when linked.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.cityStateTypes[cityStateTypeName]`. */
        std::function<const CityStateType*(const Ruleset& ruleset, const std::string& typeName)>
            getRulesetCityStateType;

        /** Mirrors `ruleset.personalities[personalityName]`. */
        std::function<const Personality*(const Ruleset& ruleset, const std::string& personalityName)>
            getRulesetPersonality;

        /**
         * Returns `(name, makeLink)` pairs for `ruleset.tileResources.values` matching
         * `UniqueType::CityStateOnlyResource`.
         */
        std::function<std::vector<std::pair<std::string, std::string>>(const Ruleset& ruleset)>
            getCityStateOnlyResources;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;

        /**
         * Optional full Civilopedia text override mirroring
         * `NationDescriptions.getNationCivilopediaTextLines(ruleset)`.
         */
        std::function<std::vector<nlohmann::json>(const Nation& nation, const Ruleset& ruleset)>
            getNationCivilopediaTextLines;

        /** Optional Civilopedia section providers for unique buildings, units, and improvements. */
        std::function<std::vector<nlohmann::json>(const Nation& nation, const Ruleset& ruleset)>
            getUniqueBuildingLines;
        std::function<std::vector<nlohmann::json>(const Nation& nation, const Ruleset& ruleset)>
            getUniqueUnitLines;
        std::function<std::vector<nlohmann::json>(const Nation& nation, const Ruleset& ruleset)>
            getUniqueImprovementLines;
    };

    // Serialized fields
    std::string leaderName;
    std::string style;
    std::optional<std::string> cityStateType;
    std::string preferredVictoryType = NEUTRAL_VICTORY_TYPE;

    // Leader diplomacy quotes (audio clips follow `<civName>.<fieldName>.ogg`).
    /** Shown for AlertType.WarDeclaration, when other Civs declare war on a player. */
    std::string declaringWar;
    /** Shown in DiplomacyScreen when a player declares war. */
    std::string attacked;
    /** Shown for AlertType.Defeated. */
    std::string defeated;
    /** Shown for MajorCivDiplomacyTable.getDenounceButton. */
    std::string denounced;

    /** Popup message from the leader that issued a denouncement. */
    std::string neutralDenouncing;
    /** Popup message from the leader that issued a denouncement, when the relationship is poor. */
    std::string hateDenouncing;
    /** Shown for Declaration of Friendship. */
    std::string declaringFriendship;
    /** Popup message from the leader that accepted or rejected a demand. */
    std::string acceptingDemand;
    std::string neutralRejectingDemand;
    std::string hateRejectingDemand;
    /** Shown for AlertType.FirstContact. */
    std::string introduction;
    /** Shown in TradePopup when other Civs initiate trade with a player. */
    std::string tradeRequest;
    /** Shown in DiplomacyScreen when a player contacts another major civ with RelationshipLevel.Afraid or better. */
    std::string neutralHello;
    /** Shown in DiplomacyScreen when a player contacts another major civ with RelationshipLevel.Enemy or worse. */
    std::string hateHello;

    std::vector<int> outerColor;
    std::string uniqueName;
    std::string uniqueText;
    std::optional<std::vector<int>> innerColor;
    std::vector<std::string> startBias;
    std::optional<std::string> personality;

    std::string startIntroPart1;
    std::string startIntroPart2;

    // Note: `adjective` is present in Nations.json but unused in upstream Unciv.

    std::vector<std::string> spyNames;
    std::optional<std::string> favoredReligion;
    std::vector<std::string> cities;

    // Transient cached movement flags (populated by `setTransients()`).
    /** Cached check for `UniqueType::ForestsAndJunglesAreRoads` used per tile-to-tile step. */
    bool forestsAndJunglesAreRoads = false;
    /** Cached check for `UniqueType::IgnoreHillMovementCost` (Inca unique). */
    bool ignoreHillMovementCost = false;

    Nation() = default;
    explicit Nation(std::string nameValue);
    Nation(const Nation&) = default;
    Nation& operator=(const Nation&) = default;
    Nation(Nation&&) noexcept = default;
    Nation& operator=(Nation&&) noexcept = default;
    ~Nation() override = default;

    // Classification helpers mirroring Kotlin lazy vals.
    bool isCityState() const noexcept;
    bool isMajorCiv() const noexcept;
    bool isBarbarian() const noexcept;
    bool isSpectator() const noexcept;

    // RulesetObject / ICivilopediaText overrides
    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Nation`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Nation/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byNationType(this)`. */
    NationSubCategory getSubCategory() const;
    NationSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup`. */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byNationType(nation)`. */
    static NationSubCategory byNationType(const Nation& nation);

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset) = getNationCivilopediaTextLines(ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    // API
    /**
     * Retrieves a display name for the nation's leader, considering the provided title (untranslated).
     *
     * @param title Optional title to apply to the leader. For example: `[leaderName] the Great`
     */
    std::string getLeaderDisplayName(std::string_view title = "") const;

    /** Mirrors `fun getStyleOrCivName() = style.ifEmpty { name }`. */
    const std::string& getStyleOrCivName() const noexcept;

    /** Mirrors `fun getOuterColor(): ImmutableColor = outerColorObject`. */
    const ImmutableColor& getOuterColor() const noexcept;

    /** Mirrors `fun getInnerColor(): ImmutableColor = innerColorObject`. */
    const ImmutableColor& getInnerColor() const noexcept;

    /**
     * Effective start biases: Nation `startBias` field, plus `UniqueType::StartBias` uniques on
     * the nation, plus (for city-states) `UniqueType::StartBias` on their `CityStateType`.
     *
     * Conditionals use [gameContext] - callers should pass GameInfo-only context (or
     * `GameContext::ignoreConditionalsContext()`), not a partially initialized `Civilization`.
     */
    gdx::OrderedSet<std::string> getStartBias(
        const Ruleset& ruleset,
        const unique::GameContext& gameContext =
            unique::GameContext::ignoreConditionalsContext()) const;

    /** Standalone overload accepting a resolved `CityStateType` directly (may be null). */
    gdx::OrderedSet<std::string> getStartBias(
        const CityStateType* resolvedCityStateType,
        const unique::GameContext& gameContext =
            unique::GameContext::ignoreConditionalsContext()) const;

    /** Complete-type template equivalent of `getStartBias(ruleset, gameContext)`. */
    template <typename RulesetT>
    gdx::OrderedSet<std::string> getStartBiasIn(
        const RulesetT& ruleset,
        const unique::GameContext& gameContext =
            unique::GameContext::ignoreConditionalsContext()) const {
        const CityStateType* resolvedType = nullptr;
        if (cityStateType.has_value()) {
            const auto it = ruleset.cityStateTypes.find(*cityStateType);
            if (it != ruleset.cityStateTypes.end()) {
                if constexpr (requires { it->second.get(); }) {
                    resolvedType = it->second.get();
                } else if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(it->second)>>) {
                    resolvedType = it->second;
                } else {
                    resolvedType = &it->second;
                }
            }
        }
        return getStartBias(resolvedType, gameContext);
    }

    /**
     * Initializes transient color objects and cached movement unique flags.
     * Mirrors `fun setTransients()`.
     */
    void setTransients();

    /**
     * Matches this nation against a filter string (optionally using MultiFilter `{a} {b}` / `non-[x]` syntax).
     * Mirrors `fun matchesFilter(filter: String, state: GameContext? = null, multiFilter: Boolean = true)`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr,
                       bool multiFilter = true) const;

    /** Convenience reference overload for `matchesFilter`. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state,
                       bool multiFilter = true) const;

    /** Converts 0..255 RGB integers to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(int r, int g, int b);

    /** Converts an RGB integer list (`[r, g, b]`) to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(const std::vector<int>& rgb);

    /** Returns `ImmutableColor(colorFromRGB(rgb))` if `rgb.size() >= 3`, else `ImmutableColor(Color::PURPLE)`. */
    static ImmutableColor safeColorFromRGB(const std::vector<int>& rgb);

    Nation clone() const;

    bool equals(const Nation& other) const;
    bool operator==(const Nation& other) const { return equals(other); }
    bool operator!=(const Nation& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Nation fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    bool matchesSingleFilter(std::string_view filter) const;
    bool matchesSingleOrTag(std::string_view filter, const unique::GameContext* state) const;

    // Defaults mirror Nation.kt: Color.WHITE and Color.BLACK for unit tests before setTransients().
    ImmutableColor outerColorObject_{1.0f, 1.0f, 1.0f, 1.0f};
    ImmutableColor innerColorObject_{0.0f, 0.0f, 0.0f, 1.0f};
};

// nlohmann::json ADL serialization hooks for Nation.
void to_json(nlohmann::json& j, const Nation& nation);
void from_json(const nlohmann::json& j, Nation& nation);

} // namespace unciv::models::ruleset::nation
