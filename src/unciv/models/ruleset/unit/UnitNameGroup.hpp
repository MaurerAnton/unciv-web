#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::unit {

/**
 * Civilopedia subcategory sort descriptor matching `CivilopediaSubCategory.forUnitNameGroup`.
 * Defaults to `(2000, "Other")` when no unit matches this name group.
 */
struct UnitNameGroupSubCategory {
    int sortGroup = 2000;
    std::string label = "Other";

    bool operator==(const UnitNameGroupSubCategory& other) const = default;
    bool operator!=(const UnitNameGroupSubCategory& other) const { return !(*this == other); }
};

/**
 * Named pool of historical figure / unit names loaded from `UnitNameGroups.json`
 * (e.g. General, Admiral, Artist, Merchant, Engineer, Scientist, Khan).
 *
 * Mirrors `com.unciv.models.ruleset.unit.UnitNameGroup : RulesetObject()` 1:1.
 */
class UnitNameGroup : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `UnitNameGroup` from higher-layer
     * `Ruleset`, `UncivGame.Current.settings`, and UI `FormattedLine` link lookup.
     */
    struct RuntimeHooks {
        /** Returns all `BaseUnit*` entries in `ruleset.units.values` in insertion order. */
        std::function<std::vector<const BaseUnit*>(const Ruleset& ruleset)> getRulesetUnits;

        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset& ruleset, const unique::Unique& unique)>
            resolveUniqueLink;

        /** Mirrors `UncivGame.Current.settings` access for locale collator and Wikipedia language. */
        std::function<metadata::GameSettings*()> getGameSettings;

        /**
         * Optional direct override returning `(collator, isoLanguageCode)` mirroring
         * `UncivGame.Current.settings.run { getCollatorFromLocale() to locale!!.language }`.
         */
        std::function<std::pair<metadata::LocaleCollator, std::string>()> getCollatorAndLanguage;

        /** Optional override mirroring `CivilopediaSubCategory.forUnitNameGroup(ruleset, this)`. */
        std::function<UnitNameGroupSubCategory(const Ruleset& ruleset, const UnitNameGroup& group)>
            getSubCategory;
    };

    /** A list of names available for this historical figure group (`var unitNames = ArrayList<String>()`). */
    std::vector<std::string> unitNames;

    UnitNameGroup() = default;
    explicit UnitNameGroup(std::string nameValue);
    UnitNameGroup(const UnitNameGroup&) = default;
    UnitNameGroup& operator=(const UnitNameGroup&) = default;
    UnitNameGroup(UnitNameGroup&&) noexcept = default;
    UnitNameGroup& operator=(UnitNameGroup&&) noexcept = default;
    ~UnitNameGroup() override = default;

    /** Mirrors `fun clone(): UnitNameGroup`. */
    UnitNameGroup clone() const;

    /**
     * Retrieve a list of units that match this unit group name instance.
     * Mirrors `@Readonly fun getUnits(ruleset: Ruleset, gameContext: GameContext = GameContext.IgnoreConditionals)`.
     */
    std::vector<const BaseUnit*> getUnits(
        const Ruleset& ruleset,
        const unique::GameContext& gameContext = unique::GameContext::ignoreConditionalsContext())
        const;

    /** Standalone overload filtering an explicit list of units against this name group. */
    std::vector<const BaseUnit*> getUnits(
        const std::vector<const BaseUnit*>& allUnits,
        const unique::GameContext& gameContext = unique::GameContext::ignoreConditionalsContext())
        const;

    /** Complete-type template overload directly inspecting `ruleset.units`. */
    template <typename RulesetT>
    std::vector<const BaseUnit*> getUnitsIn(
        const RulesetT& ruleset,
        const unique::GameContext& gameContext = unique::GameContext::ignoreConditionalsContext())
        const {
        std::vector<const BaseUnit*> allUnits;
        allUnits.reserve(ruleset.units.size());
        for (const auto& [unitKey, unitEntry] : ruleset.units) {
            (void)unitKey;
            if constexpr (requires { unitEntry.get(); }) {
                if (unitEntry != nullptr) {
                    allUnits.push_back(unitEntry.get());
                }
            } else if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(unitEntry)>>) {
                if (unitEntry != nullptr) {
                    allUnits.push_back(unitEntry);
                }
            } else {
                allUnits.push_back(&unitEntry);
            }
        }
        return getUnits(allUnits, gameContext);
    }

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.EventChoice`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /** Mirrors `override fun makeLink() = "Unit Names/$name"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset): List<FormattedLine>`. */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /** Mirrors `override fun getSubCategory(ruleset: Ruleset) = CivilopediaSubCategory.forUnitNameGroup(ruleset, this)`. */
    UnitNameGroupSubCategory getSubCategory(const Ruleset& ruleset) const;

    /** Returns `getSubCategory(ruleset).sortGroup` (`ICivilopediaText.getSortGroup`). */
    int getSortGroup(const Ruleset& ruleset) const override;

    /**
     * UTF-8 URL-encoding helper matching `java.net.URLEncoder.encode(str, "UTF-8")`
     * (unreserved `[A-Za-z0-9._*-]`, space -> `+`, all other bytes -> `%XX` uppercase).
     */
    static std::string urlEncodeUtf8(std::string_view input);

    bool equals(const UnitNameGroup& other) const;
    bool operator==(const UnitNameGroup& other) const { return equals(other); }
    bool operator!=(const UnitNameGroup& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static UnitNameGroup fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for UnitNameGroup.
void to_json(nlohmann::json& j, const UnitNameGroup& group);
void from_json(const nlohmann::json& j, UnitNameGroup& group);

} // namespace unciv::models::ruleset::unit
