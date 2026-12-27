#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Subtypes of Beliefs - directly deserialized from `Beliefs.json`.
 *
 * - `isFollower`: Behaves as "follower" belief; Uniques processed per city.
 * - `isFounder`: Behaves as "founder" belief; Uniques processed globally for founding civ only.
 *
 * Mirrors `com.unciv.models.ruleset.BeliefType` 1:1.
 * Declaration order matches `BeliefType.entries` in upstream Kotlin.
 */
enum class BeliefType {
    None,
    Pantheon,
    Founder,
    Follower,
    Enhancer,
    Any
};

inline constexpr std::size_t BELIEF_TYPE_COUNT = 6;

/** Static metadata describing a [BeliefType] enumerator. */
struct BeliefTypeMetadata {
    BeliefType type;
    std::string name;
    std::string color;
    bool isFollower;
    bool isFounder;
};

/** Utility and lookup helpers mirroring `BeliefType` properties and enum operations. */
class BeliefTypeUtil {
public:
    static const std::array<BeliefType, BELIEF_TYPE_COUNT>& entries();
    static const std::array<BeliefType, BELIEF_TYPE_COUNT>& values();
    static const BeliefTypeMetadata& metadata(BeliefType type);

    static const std::string& name(BeliefType type);
    static const std::string& color(BeliefType type);
    static bool isFollower(BeliefType type);
    static bool isFounder(BeliefType type);
    static int ordinal(BeliefType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static BeliefType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<BeliefType> safeValueOf(std::string_view typeName);

    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(BeliefType type);
    static BeliefType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset` for ergonomic ADL access.
const BeliefTypeMetadata& beliefTypeMetadata(BeliefType type);
const std::string& beliefTypeName(BeliefType type);
const std::string& beliefTypeColor(BeliefType type);
bool isBeliefTypeFollower(BeliefType type);
bool isBeliefTypeFounder(BeliefType type);
BeliefType beliefTypeValueOf(std::string_view typeName);
std::optional<BeliefType> beliefTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, BeliefType type);

void to_json(nlohmann::json& j, BeliefType type);
void from_json(const nlohmann::json& j, BeliefType& type);

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byBeliefType`.
 * Sorts by `BeliefType.ordinal`; `label` is unset for `None` and `Any`.
 */
struct BeliefSubCategory {
    int sortGroup = 0;
    std::optional<std::string> label;

    bool operator==(const BeliefSubCategory& other) const = default;
    bool operator!=(const BeliefSubCategory& other) const { return !(*this == other); }
};

/**
 * Religious belief entry loaded from `Beliefs.json` (Pantheon, Founder, Follower, Enhancer).
 *
 * Mirrors `com.unciv.models.ruleset.Belief : RulesetObject()` 1:1.
 */
class Belief : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `Belief` from higher-layer `Ruleset`,
     * `UncivGame` settings locale collation, and UI `FormattedLine` unique link resolution.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.beliefs.values` in insertion order. */
        std::function<std::vector<const Belief*>(const Ruleset& ruleset)> getRulesetBeliefs;

        /** Mirrors `ruleset.religions` in list order. */
        std::function<std::vector<std::string>(const Ruleset& ruleset)> getRulesetReligions;

        /** Mirrors `UncivGame.Current.settings` for locale collation in `getCivilopediaReligionEntry`. */
        std::function<metadata::GameSettings*()> getGameSettings;

        /** Optional comparator mirroring `collator.compare(lhs, rhs) < 0`. */
        std::function<bool(std::string_view lhs, std::string_view rhs)> compareLocaleStrings;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` (optional `ruleset` may be nullptr). */
        std::function<std::string(const Ruleset* ruleset, const unique::Unique& unique)>
            resolveUniqueLink;
    };

    /** Belief subtype (`var type: BeliefType = BeliefType.None`). */
    BeliefType type = BeliefType::None;

    Belief() = default;
    explicit Belief(BeliefType beliefType);
    Belief(std::string nameValue, BeliefType beliefType);
    Belief(const Belief&) = default;
    Belief& operator=(const Belief&) = default;
    Belief(Belief&&) noexcept = default;
    Belief& operator=(Belief&&) noexcept = default;
    ~Belief() override = default;

    /**
     * Mirrors `override fun getUniqueTarget()`:
     * returns `UniqueTarget::FounderBelief` if `type.isFounder`, else `UniqueTarget::FollowerBelief`.
     */
    unique::UniqueTarget getUniqueTarget() const override;

    /**
     * Mirrors `@Readonly fun matchesFilter(filter: String, state: GameContext? = null, multiFilter: Boolean = true): Boolean`.
     */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext* state = nullptr,
                       bool multiFilter = true) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesFilter(std::string_view filter,
                       const unique::GameContext& state,
                       bool multiFilter = true) const;

    /**
     * Mirrors `@Readonly fun matchesSingleFilter(filter: String, state: GameContext? = null): Boolean`.
     */
    bool matchesSingleFilter(std::string_view filter,
                             const unique::GameContext* state = nullptr) const;

    /** Reference convenience overload forwarding to pointer overload. */
    bool matchesSingleFilter(std::string_view filter,
                             const unique::GameContext& state) const;

    /** Mirrors `override fun makeLink() = "Belief/$name"`. */
    std::string makeLink() const override;

    /**
     * Mirrors `override fun getCivilopediaTextHeader()`:
     * `FormattedLine(name, icon = makeLink(), header = 2, color = if (type == BeliefType.None) "#e34a2b" else "")`.
     */
    std::optional<nlohmann::json> getCivilopediaTextHeader() const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byBeliefType(type)`. */
    BeliefSubCategory getSubCategory() const;
    BeliefSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /** Mirrors `CivilopediaSubCategory.byBeliefType(type)`. */
    static BeliefSubCategory byBeliefType(BeliefType type);

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /**
     * Special overload called from Religion overview and Religion picker.
     * Mirrors `fun getCivilopediaTextLines(withHeader: Boolean): List<FormattedLine>`.
     */
    std::vector<nlohmann::json> getCivilopediaTextLines(bool withHeader) const;

    // Companion helpers mirroring `Belief.Companion`
    /**
     * Mirrors `@Readonly fun getBeliefsMatching(name: String, ruleset: Ruleset)`.
     */
    static std::vector<const Belief*> getBeliefsMatching(std::string_view targetName,
                                                         const Ruleset& ruleset);

    /** Standalone overload filtering an explicit list of beliefs. */
    static std::vector<const Belief*> getBeliefsMatching(
        std::string_view targetName,
        const std::vector<const Belief*>& beliefs,
        const Ruleset* ruleset = nullptr);

    /**
     * Gets CivilopediaText lines for all Beliefs referencing a given name in a unique parameter,
     * with optional spacing and `"{See also}:"` header.
     * Mirrors `Belief.Companion.getCivilopediaTextMatching(name, ruleset, withSeeAlso = true)`.
     */
    static std::vector<nlohmann::json> getCivilopediaTextMatching(std::string_view targetName,
                                                                  const Ruleset& ruleset,
                                                                  bool withSeeAlso = true);

    /** Standalone overload building matching lines from an explicit list of beliefs. */
    static std::vector<nlohmann::json> getCivilopediaTextMatching(
        std::string_view targetName,
        const std::vector<const Belief*>& beliefs,
        const Ruleset* ruleset = nullptr,
        bool withSeeAlso = true);

    /** Mirrors `Belief.Companion.getCivilopediaBeliefsEntry(ruleset: Ruleset)`. */
    static Belief getCivilopediaBeliefsEntry(const Ruleset& ruleset);
    static Belief getCivilopediaBeliefsEntry();

    /** Mirrors `Belief.Companion.getCivilopediaReligionEntry(ruleset: Ruleset)`. */
    static Belief getCivilopediaReligionEntry(const Ruleset& ruleset);

    /** Standalone overload sorting an explicit list of religion names. */
    static Belief getCivilopediaReligionEntry(const std::vector<std::string>& religions);

    Belief clone() const;

    bool equals(const Belief& other) const;
    bool operator==(const Belief& other) const { return equals(other); }
    bool operator!=(const Belief& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Belief fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::vector<nlohmann::json> buildCivilopediaLinesInternal(bool withHeader,
                                                              const Ruleset* ruleset) const;
};

// nlohmann::json ADL serialization hooks for Belief.
void to_json(nlohmann::json& j, const Belief& belief);
void from_json(const nlohmann::json& j, Belief& belief);

} // namespace unciv::models::ruleset
