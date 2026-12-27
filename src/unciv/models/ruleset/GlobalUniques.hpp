#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <concepts>
#include <functional>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset {

/**
 * Ruleset-wide modifiers applying to all civilizations and (via `unitUniques`) to all units,
 * loaded from `GlobalUniques.json`.
 *
 * Mirrors `com.unciv.models.ruleset.GlobalUniques : RulesetObject()` 1:1.
 */
class GlobalUniques : public RulesetObject {
public:
    /**
     * Optional runtime callbacks decoupling `GlobalUniques` Civilopedia formatting
     * from UI `FormattedLine` automatic link resolution.
     */
    struct RuntimeHooks {
        /** Mirrors `FormattedLine.getUniqueLink(unique)` for a given ruleset. */
        std::function<std::string(const Ruleset&, const unique::Unique&)> resolveUniqueLink;
    };

    /** Raw unique strings applied to all units (`var unitUniques: ArrayList<String>`). */
    std::vector<std::string> unitUniques;

    GlobalUniques();
    GlobalUniques(const GlobalUniques&) = default;
    GlobalUniques& operator=(const GlobalUniques&) = default;
    GlobalUniques(GlobalUniques&&) noexcept = default;
    GlobalUniques& operator=(GlobalUniques&&) noexcept = default;
    ~GlobalUniques() override = default;

    /** Mirrors `@Readonly override fun makeLink() = "Tutorial/Global Uniques"`. */
    std::string makeLink() const override;

    /** Mirrors `override fun getUniqueTarget() = UniqueTarget.GlobalUniques`. */
    unique::UniqueTarget getUniqueTarget() const override;

    /**
     * Returns whether there are global uniques that should be displayed to the user.
     * Mirrors `@Readonly fun hasUniques(): Boolean`.
     */
    bool hasUniques() const;

    /**
     * Generates Civilopedia lines for global uniques and unit uniques with section headers.
     * Mirrors `override fun getCivilopediaTextLines(ruleset: Ruleset)`.
     */
    std::vector<nlohmann::json> getCivilopediaTextLines(const Ruleset& ruleset) const override;

    /**
     * Returns the user-facing category name for a global unique based on its first modifier.
     * Mirrors `GlobalUniques.Companion.getUniqueSourceDescription(unique: Unique): String`.
     */
    static std::string getUniqueSourceDescription(const unique::Unique& unique);

    /**
     * Combines [globalUniques] with any additional `IHasUniques` sources (such as mod
     * `GlobalUniques`, `Speed`, or `Difficulty`) into a fresh `GlobalUniques` instance
     * before triggering `uniqueMap` or `uniqueObjects`.
     * Mirrors `GlobalUniques.Companion.combine(globalUniques, vararg otherSources)`.
     */
    static GlobalUniques combine(const GlobalUniques& globalUniques,
                                 const std::vector<const unique::IHasUniques*>& otherSources);

    static GlobalUniques combine(const GlobalUniques& globalUniques,
                                 std::initializer_list<const unique::IHasUniques*> otherSources);

    /** Variadic overload accepting references or pointers to `IHasUniques` subclasses. */
    template <typename... Sources>
        requires (sizeof...(Sources) > 0 &&
                  ((std::derived_from<std::remove_cvref_t<Sources>, unique::IHasUniques> ||
                    (std::is_pointer_v<std::remove_cvref_t<Sources>> &&
                     std::derived_from<
                         std::remove_cv_t<std::remove_pointer_t<std::remove_cvref_t<Sources>>>,
                         unique::IHasUniques>)) && ...))
    static GlobalUniques combine(const GlobalUniques& globalUniques, const Sources&... otherSources) {
        std::vector<const unique::IHasUniques*> list;
        list.reserve(sizeof...(Sources));
        auto pushSource = [&](const auto& src) {
            using CleanT = std::remove_cvref_t<decltype(src)>;
            if constexpr (std::is_pointer_v<CleanT>) {
                list.push_back(src);
            } else {
                list.push_back(&src);
            }
        };
        (pushSource(otherSources), ...);
        return combine(globalUniques, list);
    }

    GlobalUniques clone() const;

    bool equals(const GlobalUniques& other) const;
    bool operator==(const GlobalUniques& other) const { return equals(other); }
    bool operator!=(const GlobalUniques& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static GlobalUniques fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

// nlohmann::json ADL serialization hooks for GlobalUniques.
void to_json(nlohmann::json& j, const GlobalUniques& globalUniques);
void from_json(const nlohmann::json& j, GlobalUniques& globalUniques);

} // namespace unciv::models::ruleset
