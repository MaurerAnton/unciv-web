#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Event.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/RulesetName.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/Tutorial.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

class Ruleset;

/**
 * Specifies filenames to load for a [Ruleset], and how to extract shared views over their contents.
 *
 * `getRulesetObjects` and `getUniques` are used by ruleset-wide validation and unique parsing.
 * `getINamed` backs `getNames` for files whose entries have names without being `IRulesetObject`s.
 * Files such as `Nations`, `Religions`, and `UnitNameGroup` extract additional sub-field names
 * directly in `getNames`.
 *
 * Mirrors `com.unciv.models.ruleset.RulesetFile` 1:1.
 * Declaration order matches `RulesetFile.entries` in upstream Kotlin.
 */
enum class RulesetFile {
    Beliefs,
    Buildings,
    Eras,
    Religions,
    Nations,
    Policies,
    Techs,
    Terrains,
    Tutorials,
    TileImprovements,
    TileResources,
    Specialists,
    Units,
    UnitPromotions,
    UnitNameGroup,
    UnitTypes,
    VictoryTypes,
    CityStateTypes,
    Personalities,
    Events,
    GlobalUniques,
    ModOptions,
    Speeds,
    Difficulties,
    Quests,
    Ruins
};

inline constexpr std::size_t RULESET_FILE_COUNT = 26;

/** Static metadata describing a [RulesetFile] enumerator. */
struct RulesetFileMetadata {
    RulesetFile file;
    /** Canonical Kotlin enum constant name (e.g. `"TileImprovements"`). */
    std::string name;
    /** JSON filename relative to a ruleset's `jsons` folder (e.g. `"TileImprovements.json"`). */
    std::string filename;
};

/**
 * Companion utilities, metadata accessors, and ruleset view extractors for [RulesetFile].
 *
 * Mirrors `RulesetFile` properties (`filename`, `getRulesetObjects`, `getUniques`,
 * `getINamed`, `getNames`) and enum operations 1:1.
 */
class RulesetFileUtil {
public:
    static const std::array<RulesetFile, RULESET_FILE_COUNT>& entries();
    static const std::array<RulesetFile, RULESET_FILE_COUNT>& values();
    static const RulesetFileMetadata& metadata(RulesetFile file);

    static const std::string& name(RulesetFile file);
    static const std::string& filename(RulesetFile file);
    static int ordinal(RulesetFile file);

    /** Exact lookup by canonical enum constant name; throws `std::invalid_argument` if invalid. */
    static RulesetFile valueOf(std::string_view enumName);

    /** Safe lookup by canonical enum constant name, returning `std::nullopt` if absent. */
    static std::optional<RulesetFile> safeValueOf(std::string_view enumName);

    /** Lookup by JSON filename (e.g. `"Buildings.json"`), returning `std::nullopt` if absent. */
    static std::optional<RulesetFile> fromFilename(std::string_view jsonFilename);

    static bool isValid(std::string_view enumName);
    static const gdx::OrderedSet<std::string>& names();

    /** Mirrors `RulesetFile.getRulesetObjects(ruleset)`. */
    static std::vector<const IRulesetObject*> getRulesetObjects(RulesetFile file,
                                                                const Ruleset& ruleset);

    /** Mirrors `RulesetFile.getUniques(ruleset)`. */
    static std::vector<unique::Unique> getUniques(RulesetFile file, const Ruleset& ruleset);

    /** Mirrors `RulesetFile.getINamed(ruleset)`. */
    static std::vector<const stats::INamed*> getINamed(RulesetFile file, const Ruleset& ruleset);

    /** Mirrors `RulesetFile.getNames(ruleset)`. */
    static std::vector<RulesetName> getNames(RulesetFile file, const Ruleset& ruleset);

    static nlohmann::json toJson(RulesetFile file);
    static RulesetFile fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::models::ruleset` for ergonomic ADL access.
const RulesetFileMetadata& rulesetFileMetadata(RulesetFile file);
const std::string& rulesetFileName(RulesetFile file);
const std::string& rulesetFileFilename(RulesetFile file);
RulesetFile rulesetFileValueOf(std::string_view enumName);
std::optional<RulesetFile> rulesetFileSafeValueOf(std::string_view enumName);

std::ostream& operator<<(std::ostream& os, RulesetFile file);
void to_json(nlohmann::json& j, RulesetFile file);
void from_json(const nlohmann::json& j, RulesetFile& file);

/**
 * Container for all game ruleset definitions (beliefs, buildings, difficulties, eras, speeds,
 * global uniques, nations, policies, religions, ruin rewards, quests, specialists, technologies,
 * terrains, improvements, resources, tutorials, units, promotions, unit name groups, unit types,
 * victories, city-state types, personalities, events, and mod options).
 *
 * A [Ruleset] instance can represent a built-in ruleset, a mod, or a combined ruleset assembled
 * via [RulesetCache::getComplexRuleset].
 *
 * Mirrors `com.unciv.models.ruleset.Ruleset` 1:1.
 */
class Ruleset {
public:
    /**
     * Severity level for ruleset validation diagnostics, mirroring
     * `com.unciv.models.ruleset.validation.RulesetErrorSeverity`.
     */
    enum class ErrorSeverity {
        /** Only appears in mod checker - used for possible misspellings, etc. */
        OK = 0,
        /** Only appears in mod checker. */
        WarningOptionsOnly = 1,
        Warning = 2,
        /** Only appears in mod checker. */
        ErrorOptionsOnly = 3,
        Error = 4
    };

    /** Single diagnostic entry mirroring `validation.RulesetError`. */
    struct ValidationError {
        std::string text;
        ErrorSeverity errorSeverityToReport = ErrorSeverity::Error;

        ValidationError() = default;
        ValidationError(std::string textValue,
                        ErrorSeverity severity = ErrorSeverity::Error);

        bool operator==(const ValidationError& other) const = default;
        bool operator!=(const ValidationError& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static ValidationError fromJson(const nlohmann::json& j);
    };

    /**
     * Container collecting validation diagnostics for a [Ruleset], mirroring
     * `validation.RulesetErrorList` without creating an ODR collision with the
     * `validation` package.
     */
    class ErrorList {
    public:
        using iterator = std::vector<ValidationError>::iterator;
        using const_iterator = std::vector<ValidationError>::const_iterator;

        ErrorList() = default;

        static ErrorList of(std::string text,
                            ErrorSeverity severity = ErrorSeverity::Error);

        /**
         * Adds [element], deduplicating by `text` so the highest severity wins.
         * Returns `true` if inserted.
         */
        bool add(const ValidationError& element);
        bool add(std::string text, ErrorSeverity severity = ErrorSeverity::Error);
        bool addAll(const ErrorList& other);
        bool addAll(const std::vector<ValidationError>& elements);

        ErrorSeverity getFinalSeverity() const noexcept;
        bool isError() const noexcept { return getFinalSeverity() == ErrorSeverity::Error; }
        bool isNotOK() const noexcept { return getFinalSeverity() != ErrorSeverity::OK; }
        bool isWarnUser() const noexcept {
            return static_cast<int>(getFinalSeverity()) >= static_cast<int>(ErrorSeverity::Warning);
        }

        std::string getErrorText(bool unfiltered = false) const;
        std::string getErrorText(const std::function<bool(const ValidationError&)>& filter) const;

        bool empty() const noexcept { return errors_.empty(); }
        std::size_t size() const noexcept { return errors_.size(); }
        void clear() noexcept { errors_.clear(); }

        const ValidationError& operator[](std::size_t index) const { return errors_[index]; }
        ValidationError& operator[](std::size_t index) { return errors_[index]; }

        const std::vector<ValidationError>& entries() const noexcept { return errors_; }
        iterator begin() noexcept { return errors_.begin(); }
        iterator end() noexcept { return errors_.end(); }
        const_iterator begin() const noexcept { return errors_.begin(); }
        const_iterator end() const noexcept { return errors_.end(); }
        const_iterator cbegin() const noexcept { return errors_.cbegin(); }
        const_iterator cend() const noexcept { return errors_.cend(); }

        bool operator==(const ErrorList& other) const = default;
        bool operator!=(const ErrorList& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static ErrorList fromJson(const nlohmann::json& j);

    private:
        bool removeLowerSeverityDuplicate(const ValidationError& element);

        std::vector<ValidationError> errors_;
    };

    /**
     * Optional runtime callbacks allowing higher-layer validation (`RulesetValidator`,
     * `UniqueValidator`, `BackwardCompatibility`) to plug into [Ruleset] once linked,
     * while built-in compliance checks operate standalone beforehand.
     */
    struct RuntimeHooks {
        /** Mirrors `UniqueValidator(ruleset).checkUnique(unique, null).isEmpty()`. */
        std::function<bool(const Ruleset& ruleset, const unique::Unique& unique)> isUniqueValid;

        /** Mirrors `RulesetValidator.create(ruleset, tryFixUnknownUniques).getErrorList()`. */
        std::function<ErrorList(const Ruleset& ruleset, bool tryFixUnknownUniques)> validateRuleset;

        /** Mirrors `BackwardCompatibility.updateDeprecations(modOptions)`. */
        std::function<void(ModOptions& modOptions)> updateModOptionsDeprecations;
    };

    /**
     * If (and only if) this Ruleset is a mod, this will be the source folder.
     * In other words, this is `std::nullopt` for built-in and combined rulesets.
     */
    std::optional<gdx::FileHandle> folderLocation;

    /**
     * A Ruleset instance can represent a built-in ruleset, a mod, or a combined ruleset.
     * `name` is the built-in's `fullName`, the mod's folder name, or empty for combined rulesets.
     */
    std::string name;

    /** The list of mods that made up this Ruleset, including the base ruleset. */
    gdx::OrderedSet<std::string> mods;

    // Json fields mirroring Ruleset.kt 1:1
    gdx::OrderedMap<std::string, Belief> beliefs;
    gdx::OrderedMap<std::string, Building> buildings;
    gdx::OrderedMap<std::string, nation::Difficulty> difficulties;
    gdx::OrderedMap<std::string, tech::Era> eras;
    gdx::OrderedMap<std::string, Speed> speeds;
    /**
     * Only `Ruleset::load`, `GameInfo`, `BaseUnit`, and `RulesetValidator` should access this directly.
     * All other uses should call `GameInfo::getGlobalUniques` instead.
     */
    GlobalUniques globalUniques;
    gdx::OrderedMap<std::string, nation::Nation> nations;
    gdx::OrderedMap<std::string, std::shared_ptr<Policy>> policies;
    gdx::OrderedMap<std::string, std::shared_ptr<PolicyBranch>> policyBranches;
    std::vector<std::string> religions;
    gdx::OrderedMap<std::string, RuinReward> ruinRewards;
    gdx::OrderedMap<std::string, Quest> quests;
    gdx::OrderedMap<std::string, Specialist> specialists;
    gdx::OrderedMap<std::string, std::shared_ptr<tech::Technology>> technologies;
    std::vector<std::shared_ptr<tech::TechColumn>> techColumns;
    gdx::OrderedMap<std::string, tile::Terrain> terrains;
    gdx::OrderedMap<std::string, tile::TileImprovement> tileImprovements;
    gdx::OrderedMap<std::string, tile::TileResource> tileResources;
    gdx::OrderedMap<std::string, Tutorial> tutorials;
    gdx::OrderedMap<std::string, unit::BaseUnit> units;
    gdx::OrderedMap<std::string, unit::Promotion> unitPromotions;
    gdx::OrderedMap<std::string, unit::UnitNameGroup> unitNameGroups;
    gdx::OrderedMap<std::string, unit::UnitType> unitTypes;
    gdx::OrderedMap<std::string, Victory> victories;
    gdx::OrderedMap<std::string, nation::CityStateType> cityStateTypes;
    gdx::OrderedMap<std::string, nation::Personality> personalities;
    gdx::OrderedMap<std::string, Event> events;
    ModOptions modOptions;

    Ruleset();
    Ruleset(const Ruleset& other);
    Ruleset& operator=(const Ruleset& other);
    Ruleset(Ruleset&& other) noexcept;
    Ruleset& operator=(Ruleset&& other) noexcept;
    ~Ruleset() = default;

    // Lazily cached views mirroring `by lazy` properties in Ruleset.kt
    const std::vector<const unit::BaseUnit*>& greatGeneralUnits() const;
    const std::vector<const unit::BaseUnit*>& getGreatGeneralUnits() const {
        return greatGeneralUnits();
    }

    const std::vector<const tile::TileImprovement*>& tileRemovals() const;
    const std::vector<const tile::TileImprovement*>& getTileRemovals() const {
        return tileRemovals();
    }

    const std::vector<const tile::TileImprovement*>& nonRoadTileRemovals() const;
    const std::vector<const tile::TileImprovement*>& getNonRoadTileRemovals() const {
        return nonRoadTileRemovals();
    }

    /** Contains all happiness levels that moving from them to one below can change active uniques. */
    const gdx::OrderedSet<int>& allHappinessLevelsThatAffectUniques() const;
    const gdx::OrderedSet<int>& getAllHappinessLevelsThatAffectUniques() const {
        return allHappinessLevelsThatAffectUniques();
    }

    const tile::TileImprovement* roadImprovement() const;
    const tile::TileImprovement* getRoadImprovement() const { return roadImprovement(); }

    const tile::TileImprovement* railroadImprovement() const;
    const tile::TileImprovement* getRailroadImprovement() const { return railroadImprovement(); }

    /** Unique types that appear with local effect on at least one [tile::TileResource] in this ruleset. */
    const gdx::OrderedSet<unique::UniqueType>& resourceLocalUniqueTypes() const;
    const gdx::OrderedSet<unique::UniqueType>& getResourceLocalUniqueTypes() const {
        return resourceLocalUniqueTypes();
    }

    /** Clears all lazily computed views and aggregated unique caches. */
    void invalidateCaches() const noexcept;

    /** Mirrors `fun clone(): Ruleset`. */
    Ruleset clone() const;

    /** Mirrors `fun getGameResource(resourceName: String): GameResource?`. */
    const stats::GameResource* getGameResource(std::string_view resourceName) const;

    /** The victories offered as checkboxes in new game options and enabled by default. */
    std::vector<const Victory*> selectableVictories() const;

    /**
     * Merges [ruleset] on top of `*this`, applying all `ToRemove` lists from
     * `ruleset.modOptions` and preserving source ruleset immutability for shared
     * tech columns and policy branches.
     * Mirrors `fun add(ruleset: Ruleset)`.
     */
    void add(const Ruleset& ruleset);

    /** Clears all loaded ruleset entries and resets `globalUniques`. Mirrors `fun clear()`. */
    void clear();

    /** Mirrors `@Readonly fun allRulesetObjects(): Sequence<IRulesetObject>`. */
    std::vector<const IRulesetObject*> allRulesetObjects() const;

    /** Mirrors `@Readonly fun allUniques(): Sequence<Unique>`. */
    std::vector<unique::Unique> allUniques() const;

    /** Returns all non-empty ruleset names that can act as translation keys, with source metadata. */
    std::vector<RulesetName> allNames() const;

    /** Mirrors `@Readonly fun allICivilopediaText(): Sequence<ICivilopediaText> = allRulesetObjects()`. */
    std::vector<const IRulesetObject*> allICivilopediaText() const;

    /**
     * Queries all uniques across the ruleset matching [uniqueType] and [state],
     * backed by a lazily built [unique::UniqueMap] over [allUniques].
     */
    std::vector<const unique::Unique*> getMatchingUniques(
        unique::UniqueType uniqueType,
        const unique::GameContext& state = unique::GameContext::emptyState()) const;

    /** Queries all uniques across the ruleset matching [uniqueTag] and [state]. */
    std::vector<const unique::Unique*> getMatchingTagUniques(
        std::string_view uniqueTag,
        const unique::GameContext& state = unique::GameContext::emptyState()) const;

    /** Returns true iff any unique across the ruleset matches [uniqueType] in [state]. */
    bool hasUnique(unique::UniqueType uniqueType,
                   const unique::GameContext& state = unique::GameContext::emptyState()) const;

    /**
     * Loads all present ruleset JSON files from [folderHandle] using `gdx::JsonParser::parseFile`,
     * wiring tech columns, policy branches, era numbers, terrain/nation/resource transients,
     * and base-ruleset fallbacks from Vanilla.
     * Mirrors `fun load(folderHandle: FileHandle)` (with optional diagnostic logging via [printOutput]).
     */
    void load(const gdx::FileHandle& folderHandle, bool printOutput = false);

    /**
     * Populates unspecified building costs (`cost == -1`) from the building's required tech column.
     * Mirrors `internal fun updateBuildingCosts()`.
     */
    void updateBuildingCosts();

    /**
     * Resets cached resource improvements and binds each [tile::TileResource] to `*this`.
     * Mirrors `internal fun updateResourceTransients()`.
     */
    void updateResourceTransients();

    /**
     * Testing helper appending global unique strings before triggering `uniqueObjects` lazy init.
     * Mirrors `fun addGlobalUniques(vararg uniques: String)`.
     */
    void addGlobalUniques(std::initializer_list<std::string> newUniques);
    void addGlobalUniques(const std::vector<std::string>& newUniques);

    template <typename... Args>
        requires (sizeof...(Args) > 0 && (std::convertible_to<Args, std::string> && ...))
    void addGlobalUniques(Args&&... newUniques) {
        std::vector<std::string> items;
        items.reserve(sizeof...(Args));
        (items.emplace_back(std::forward<Args>(newUniques)), ...);
        addGlobalUniques(items);
    }

    /** Used for displaying a RuleSet's name. Mirrors `override fun toString()`. */
    std::string toString() const;

    /** Mirrors `@Readonly fun getSummary(): String`. */
    std::string getSummary() const;

    /**
     * Validates this ruleset, delegating to `RuntimeHooks::validateRuleset` when registered,
     * or running built-in parameter compliance and structural checks standalone.
     * Mirrors `fun getErrorList(tryFixUnknownUniques: Boolean = false)`.
     */
    ErrorList getErrorList(bool tryFixUnknownUniques = false) const;

    /**
     * Validates a single [unique] against this ruleset (used for fallback CityStateType filtering
     * and standalone validation).
     */
    bool checkUniqueValid(const unique::Unique& unique) const;

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static Ruleset fromJson(const nlohmann::json& j);

    /**
     * Registers all Stage 1 ruleset-model runtime hooks (`TechColumn`, `CityStateType`,
     * `RulesetName`, `IRulesetObject`, `IHasUniques`, `TileResource`, `BaseUnit`, `Building`,
     * `Belief`, `Policy`, `Era`, `Technology`, `Terrain`, `TileImprovement`, `Difficulty`,
     * `Nation`, `Personality`, `Promotion`, `UnitNameGroup`, `UnitType`, `Milestone`,
     * `UniqueParameterTypeUtil`) while preserving any higher-layer callbacks already installed.
     * Invoked automatically once on first `Ruleset` initialization.
     */
    static void registerRuntimeHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static const std::string& errorSeverityName(ErrorSeverity severity);

private:
    struct LazyCache {
        mutable std::optional<std::vector<const unit::BaseUnit*>> greatGeneralUnits;
        mutable std::optional<std::vector<const tile::TileImprovement*>> tileRemovals;
        mutable std::optional<std::vector<const tile::TileImprovement*>> nonRoadTileRemovals;
        mutable std::optional<gdx::OrderedSet<int>> allHappinessLevelsThatAffectUniques;
        mutable bool hasRoadImprovement = false;
        mutable const tile::TileImprovement* roadImprovement = nullptr;
        mutable bool hasRailroadImprovement = false;
        mutable const tile::TileImprovement* railroadImprovement = nullptr;
        mutable std::optional<gdx::OrderedSet<unique::UniqueType>> resourceLocalUniqueTypes;
        mutable std::optional<unique::UniqueMap> allUniquesMap;

        LazyCache() = default;
        LazyCache(const LazyCache&) noexcept {}
        LazyCache& operator=(const LazyCache&) noexcept {
            clear();
            return *this;
        }
        LazyCache(LazyCache&& other) noexcept { other.clear(); }
        LazyCache& operator=(LazyCache&& other) noexcept {
            clear();
            other.clear();
            return *this;
        }

        void clear() const noexcept {
            greatGeneralUnits.reset();
            tileRemovals.reset();
            nonRoadTileRemovals.reset();
            allHappinessLevelsThatAffectUniques.reset();
            hasRoadImprovement = false;
            roadImprovement = nullptr;
            hasRailroadImprovement = false;
            railroadImprovement = nullptr;
            resourceLocalUniqueTypes.reset();
            allUniquesMap.reset();
        }
    };

    void mergePolicies(const Ruleset& ruleset);
    void mergeTechnologies(const Ruleset& ruleset);
    void rebindInternalPointers();
    const unique::UniqueMap& allUniquesMap() const;

    LazyCache cache_;
};

std::ostream& operator<<(std::ostream& os, const Ruleset& ruleset);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const Ruleset::ValidationError& err);
void from_json(const nlohmann::json& j, Ruleset::ValidationError& err);
void to_json(nlohmann::json& j, const Ruleset::ErrorList& list);
void from_json(const nlohmann::json& j, Ruleset::ErrorList& list);
void to_json(nlohmann::json& j, const Ruleset& ruleset);
void from_json(const nlohmann::json& j, Ruleset& ruleset);

} // namespace unciv::models::ruleset
