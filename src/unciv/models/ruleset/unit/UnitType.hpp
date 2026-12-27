#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/INamed.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unit {

/**
 * The types of tiles a unit can enter by default.
 *
 * Mirrors `com.unciv.models.ruleset.unit.UnitMovementType`.
 */
enum class UnitMovementType {
    Land,   // Only land tiles except when certain techs are researched
    Water,  // Only water tiles
    Air     // Only city tiles and carrying units
};

inline constexpr std::size_t UNIT_MOVEMENT_TYPE_COUNT = 3;

/** Utility and lookup helpers for `UnitMovementType`. */
class UnitMovementTypeUtil {
public:
    static const std::array<UnitMovementType, UNIT_MOVEMENT_TYPE_COUNT>& entries();
    static const std::array<UnitMovementType, UNIT_MOVEMENT_TYPE_COUNT>& values();
    static const std::string& name(UnitMovementType type);
    static int ordinal(UnitMovementType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static UnitMovementType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<UnitMovementType> safeValueOf(std::string_view typeName);

    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(UnitMovementType type);
    static UnitMovementType fromJson(const nlohmann::json& j);
};

const std::string& unitMovementTypeName(UnitMovementType type);
UnitMovementType unitMovementTypeValueOf(std::string_view typeName);
std::optional<UnitMovementType> unitMovementTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, UnitMovementType type);

void to_json(nlohmann::json& j, UnitMovementType type);
void from_json(const nlohmann::json& j, UnitMovementType& type);

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byUnitMovementType`.
 * Sorts by `UnitMovementType.ordinal * 2 + (isDomain ? 0 : 1)`, or `(2000, "Other")` when unset.
 */
struct UnitTypeSubCategory {
    int sortGroup = 2000;
    std::string label = "Other";

    bool operator==(const UnitTypeSubCategory& other) const = default;
    bool operator!=(const UnitTypeSubCategory& other) const { return !(*this == other); }
};

/**
 * Unit type classification loaded from `UnitTypes.json` (e.g. Sword, Archery, Fighter, Submarine).
 *
 * Mirrors `com.unciv.models.ruleset.unit.UnitType : RulesetObject()`.
 */
class UnitType : public virtual stats::INamed {
public:
    static constexpr const char* UNIQUE_TARGET_NAME = "UnitType";
    static constexpr const char* DOMAIN_NAME_PREFIX = "Domain: ";

    /**
     * Optional runtime integration hooks decoupling `UnitType` from higher-layer
     * `Ruleset` and `BaseUnitDescriptions` definitions.
     */
    struct Hooks {
        /** Mirrors `ruleset.units.values.any { it.unitType == unitTypeName }`. */
        std::function<bool(const Ruleset&, const std::string& unitTypeName)> isUsed;
        /** Returns all `UnitType` entries in `ruleset.unitTypes.values` in insertion order. */
        std::function<std::vector<UnitType>(const Ruleset&)> getRulesetUnitTypes;
        /** Mirrors `BaseUnitDescriptions.getUnitTypeCivilopediaTextLines(ruleset)`. */
        std::function<std::vector<nlohmann::json>(const UnitType&, const Ruleset&)>
            getCivilopediaTextLines;
    };

    /** Originating ruleset/mod name (mirrors `RulesetObject.originRuleset`). */
    std::string originRuleset;

    /** Raw unique strings (cannot be a set since duplicates are meaningful). */
    std::vector<std::string> uniques;

    /** Raw Civilopedia formatted line entries loaded from JSON (`"civilopediaText"`). */
    std::vector<nlohmann::json> civilopediaText;

    /** Movement domain string (`"Land"`, `"Water"`, `"Air"`), or `std::nullopt` if unset. */
    std::optional<std::string> movementType;

    UnitType() = default;
    explicit UnitType(std::string nameValue,
                      std::optional<std::string> domain = std::nullopt);
    UnitType(std::string nameValue, std::nullptr_t);

    UnitType(const UnitType&) = default;
    UnitType& operator=(const UnitType&) = default;
    UnitType(UnitType&&) noexcept = default;
    UnitType& operator=(UnitType&&) noexcept = default;
    ~UnitType() override = default;

    /** Canonical `UniqueTarget` name (`"UnitType"`), mirroring `getUniqueTarget() = UniqueTarget.UnitType`. */
    std::string getUniqueTargetName() const { return UNIQUE_TARGET_NAME; }

    /** Mirrors `override fun makeLink() = "UnitType/$name"`. */
    std::string makeLink() const;

    /** Mirrors `override fun toString() = name`. */
    std::string toString() const { return name; }

    /**
     * Lazily parses `movementType` into `UnitMovementType`.
     * Returns `std::nullopt` when `movementType` is unset; throws `std::invalid_argument`
     * if `movementType` contains an unrecognized domain name.
     *
     * Mirrors `fun getMovementType() = unitMovementType`.
     */
    std::optional<UnitMovementType> getMovementType() const;

    /** Clears the cached parsed `UnitMovementType`. */
    void invalidateMovementTypeCache() const;

    bool isLandUnit() const;
    bool isWaterUnit() const;
    bool isAirUnit() const;

    /** True for synthetic Civilopedia domain entries (`name.startsWith("Domain: ")`). */
    bool isDomain() const;

    /**
     * Checks whether any entry in `uniques` has placeholder text equal to `tag`
     * (after stripping `<...>` conditionals), mirroring `IHasUniques.hasTagUnique(filter)`.
     */
    bool hasTagUnique(std::string_view tag) const;

    /**
     * Implements `UniqueParameterType.UnitTypeFilter`:
     * matches `"Land"`, `"Water"`, `"Air"`, exact `name`, or a tag unique.
     */
    bool matchesFilter(std::string_view filter) const;

    /**
     * Returns Civilopedia text lines for this unit type, delegating to the registered
     * `BaseUnitDescriptions` hook when available, or falling back to `civilopediaText`.
     */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const;

    /**
     * Sort by movement domain, keeping the Domain entry at the top of its subcategory.
     * Mirrors `CivilopediaSubCategory.byUnitMovementType(unitMovementType, isDomain = name.startsWith("Domain: "))`.
     */
    UnitTypeSubCategory getSubCategory() const;
    UnitTypeSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory().sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup() const;
    int getSortGroup(const Ruleset& ruleset) const;

    /**
     * Returns true iff at least one unit in `ruleset` uses this unit type (`unit.unitType == name`).
     * Uses registered `Hooks::isUsed` when `Ruleset` is forward-declared only.
     */
    bool isUsed(const Ruleset& ruleset) const;

    /** Standalone overload checking whether `name` appears in `unitTypeNames`. */
    bool isUsedByUnitTypes(const std::vector<std::string>& unitTypeNames) const;

    /**
     * Complete-type template equivalent of `isUsed(ruleset)` directly inspecting `ruleset.units`.
     */
    template <typename RulesetT>
    bool isUsedIn(const RulesetT& ruleset) const {
        for (const auto& [unitName, unitEntry] : ruleset.units) {
            (void)unitName;
            if constexpr (requires { unitEntry->unitType; }) {
                if (unitEntry && unitEntry->unitType == name) {
                    return true;
                }
            } else {
                if (unitEntry.unitType == name) {
                    return true;
                }
            }
        }
        return false;
    }

    /** Companion constant `UnitType.City = UnitType("City", "Land")`. */
    static const UnitType City;

    /** SIOF-safe accessor for `UnitType::City`. */
    static const UnitType& city();

    /**
     * Creates the virtual movement-domain `UnitType` entries (`"Domain: [Land]"`,
     * `"Domain: [Water]"`, `"Domain: [Air]"`) used by Civilopedia.
     */
    static std::vector<UnitType> getDomainEntries();

    /**
     * Returns the virtual domain `UnitType` entries followed by all used `UnitType`s in `ruleset`.
     * Mirrors `UnitType.Companion.getCivilopediaIterator(ruleset)`.
     */
    static std::vector<UnitType> getCivilopediaIterator(const Ruleset& ruleset);

    /** Standalone overload accepting an explicit list of unit types and usage predicate. */
    static std::vector<UnitType> getCivilopediaIterator(
        const std::vector<UnitType>& allUnitTypes,
        const std::function<bool(const UnitType&)>& isUsedPredicate);

    /** Complete-type template equivalent of `getCivilopediaIterator(ruleset)`. */
    template <typename RulesetT>
    static std::vector<UnitType> getCivilopediaIteratorFor(const RulesetT& ruleset) {
        std::vector<UnitType> result = getDomainEntries();
        for (const auto& [typeName, unitTypeEntry] : ruleset.unitTypes) {
            (void)typeName;
            if constexpr (requires { unitTypeEntry->isUsedIn(ruleset); }) {
                if (unitTypeEntry && unitTypeEntry->isUsedIn(ruleset)) {
                    result.push_back(*unitTypeEntry);
                }
            } else {
                if (unitTypeEntry.isUsedIn(ruleset)) {
                    result.push_back(unitTypeEntry);
                }
            }
        }
        return result;
    }

    static void setHooks(Hooks hooks);
    static void clearHooks();

    UnitType clone() const;

    bool equals(const UnitType& other) const;
    bool operator==(const UnitType& other) const { return equals(other); }
    bool operator!=(const UnitType& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void writeToJson(nlohmann::json& j) const;
    void loadFromJson(const nlohmann::json& j);
    static UnitType fromJson(const nlohmann::json& j);

private:
    mutable bool hasCachedMovementType_ = false;
    mutable std::optional<std::string> cachedMovementTypeRaw_;
    mutable std::optional<UnitMovementType> cachedMovementType_;
};

// nlohmann::json ADL serialization hooks for UnitType.
void to_json(nlohmann::json& j, const UnitType& unitType);
void from_json(const nlohmann::json& j, UnitType& unitType);

} // namespace unciv::models::ruleset::unit
