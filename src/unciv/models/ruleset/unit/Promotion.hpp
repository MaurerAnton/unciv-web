#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unit {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.byUnitTypes`.
 * Defaults to `(2000, "Other")` when `unitTypes` is empty.
 */
struct PromotionSubCategory {
    int sortGroup = 2000;
    std::string label = "Other";

    bool operator==(const PromotionSubCategory& other) const = default;
    bool operator!=(const PromotionSubCategory& other) const { return !(*this == other); }
};

/**
 * Unit promotion definition loaded from `UnitPromotions.json`.
 *
 * Mirrors `com.unciv.models.ruleset.unit.Promotion : RulesetObject()` 1:1.
 */
class Promotion : public RulesetObject {
public:
    /**
     * Companion result splitting a promotion name into base name and Roman numeral level (0..3).
     * Mirrors `Promotion.Companion.PromotionBaseNameAndLevel`.
     */
    struct PromotionBaseNameAndLevel {
        std::string nameWithoutBrackets;
        int level = 0;
        std::string basePromotionName;

        bool operator==(const PromotionBaseNameAndLevel& other) const = default;
        bool operator!=(const PromotionBaseNameAndLevel& other) const { return !(*this == other); }
    };

    /**
     * Optional runtime callbacks decoupling `Promotion` Civilopedia generation and
     * subcategory lookup from complete `Ruleset`, `Building`, `Terrain`, and `FormattedLine` types.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.unitPromotions[promotionName]`. */
        std::function<const Promotion*(const Ruleset& ruleset, const std::string& promotionName)>
            getRulesetPromotion;

        /** Mirrors `ruleset.unitPromotions.values` in insertion order. */
        std::function<std::vector<const Promotion*>(const Ruleset& ruleset)> getRulesetPromotions;

        /** Mirrors `ruleset.units[unitName]`. */
        std::function<const BaseUnit*(const Ruleset& ruleset, const std::string& unitName)>
            getRulesetUnit;

        /** Mirrors `ruleset.units.values` in insertion order. */
        std::function<std::vector<const BaseUnit*>(const Ruleset& ruleset)> getRulesetUnits;

        /** Mirrors `ruleset.unitTypes[unitTypeName]`. */
        std::function<const UnitType*(const Ruleset& ruleset, const std::string& unitTypeName)>
            getRulesetUnitType;

        /** Mirrors `ruleset.unitTypes.keys` in insertion order. */
        std::function<std::vector<std::string>(const Ruleset& ruleset)> getRulesetUnitTypeKeys;

        /** Mirrors `ruleset.buildings.values` as `IRulesetObject*` in insertion order. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset& ruleset)>
            getRulesetBuildings;

        /** Mirrors `ruleset.terrains.values` as `IRulesetObject*` in insertion order. */
        std::function<std::vector<const IRulesetObject*>(const Ruleset& ruleset)>
            getRulesetTerrains;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;
    };

    /** Names of prerequisite promotions (any one satisfies the requirement). */
    std::vector<std::string> prerequisites;

    /** Unit type or unit filter strings eligible for this promotion (`var unitTypes = listOf<String>()`). */
    std::vector<std::string> unitTypes;

    /** Optional RGB `[r, g, b]` inner badge color (`var innerColor: List<Int>? = null`). */
    std::optional<std::vector<int>> innerColor;

    /** Optional RGB `[r, g, b]` outer badge color (`var outerColor: List<Int>? = null`). */
    std::optional<std::vector<int>> outerColor;

    /**
     * Used as **column** hint in the current `PromotionPickerScreen`.
     * This is no longer a direct position; it is used to sort before automatic distribution.
     * -1 determines that the modder has not set a position (`var row = -1`).
     */
    int row = -1;

    /**
     * Used as **row** hint in the current `PromotionPickerScreen`.
     * This is no longer a direct position; it is used to sort before automatic distribution.
     * (`var column = 0`).
     */
    int column = 0;

    Promotion() = default;
    explicit Promotion(std::string nameValue);
    Promotion(const Promotion& other);
    Promotion& operator=(const Promotion& other);
    Promotion(Promotion&& other) noexcept;
    Promotion& operator=(Promotion&& other) noexcept;
    ~Promotion() override = default;

    /**
     * Lazily computed `gdx::Color` from `innerColor` via `colorFromRGB`, or `std::nullopt`.
     * Mirrors `val innerColorObject by lazy { if (innerColor == null) null else colorFromRGB(innerColor!!) }`.
     */
    const std::optional<gdx::Color>& innerColorObject() const;
    const std::optional<gdx::Color>& getInnerColorObject() const { return innerColorObject(); }

    /**
     * Lazily computed `gdx::Color` from `outerColor` via `colorFromRGB`, or `std::nullopt`.
     * Mirrors `val outerColorObject by lazy { if (outerColor == null) null else colorFromRGB(outerColor!!) }`.
     */
    const std::optional<gdx::Color>& outerColorObject() const;
    const std::optional<gdx::Color>& getOuterColorObject() const { return outerColorObject(); }

    /** Invalidates cached `innerColorObject` and `outerColorObject`. */
    void invalidateColorCaches() const noexcept;

    /** Converts 0..255 RGB integers to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(int r, int g, int b);

    /** Converts an RGB integer list (`[r, g, b]`) to a `gdx::Color` with alpha 1.0f. */
    static gdx::Color colorFromRGB(const std::vector<int>& rgb);

    /** Mirrors `fun clone(): Promotion`. */
    Promotion clone() const;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.Promotion`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /**
     * Used to describe a Promotion on the PromotionPickerScreen - fully translated.
     * Mirrors `fun getDescription(promotionsForUnitType: Collection<Promotion>): String`.
     */
    std::string getDescription(const std::vector<Promotion>& promotionsForUnitType) const;

    /** Pointer-collection overload mirroring `getDescription(promotionsForUnitType)`. */
    std::string getDescription(const std::vector<const Promotion*>& promotionsForUnitType) const;

    /** Mirrors `override fun makeLink() = "Promotion/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.byUnitTypes(ruleset, unitTypes)`. */
    PromotionSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /**
     * Splits a promotion name into base and level, e.g. `"Drill II"` -> `("Drill II", 2, "Drill")`.
     *
     * Used by Portrait (where it only has the string, the Promotion object is forgotten) and
     * PromotionPickerScreen.
     * Mirrors `Promotion.Companion.getBaseNameAndLevel(promotionName: String)`.
     */
    static PromotionBaseNameAndLevel getBaseNameAndLevel(std::string_view promotionName);

    bool equals(const Promotion& other) const;
    bool operator==(const Promotion& other) const { return equals(other); }
    bool operator!=(const Promotion& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static Promotion fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    mutable bool hasInnerColorCache_ = false;
    mutable std::optional<std::vector<int>> cachedInnerColorSource_;
    mutable std::optional<gdx::Color> innerColorObjectCache_;

    mutable bool hasOuterColorCache_ = false;
    mutable std::optional<std::vector<int>> cachedOuterColorSource_;
    mutable std::optional<gdx::Color> outerColorObjectCache_;
};

// nlohmann::json ADL serialization hooks for Promotion.
void to_json(nlohmann::json& j, const Promotion& promotion);
void from_json(const nlohmann::json& j, Promotion& promotion);

} // namespace unciv::models::ruleset::unit
