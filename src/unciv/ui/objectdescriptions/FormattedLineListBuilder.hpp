#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::civilopediascreen {
class FormattedLine;
class MarkupRenderer;
} // namespace unciv::ui::screens::civilopediascreen

namespace unciv::ui::objectdescriptions {

/**
 * Value representation of `com.unciv.ui.screens.civilopediascreen.FormattedLine` used across
 * `unciv::ui::objectdescriptions` and interoperable with the `nlohmann::json` Civilopedia line
 * payloads stored on `IRulesetObject` and its subclasses.
 *
 * All 14 fields and default values mirror `FormattedLine.kt` 1:1.
 */
struct FormattedLineData {
    static constexpr int kDefaultSize = (std::numeric_limits<int>::min)();

    /** Named-parameter initializer aggregate mirroring `FormattedLine(...)` constructor defaults. */
    struct Params {
        std::string text;
        std::string link;
        std::string icon;
        std::string extraImage;
        float imageSize = std::numeric_limits<float>::quiet_NaN();
        int size = kDefaultSize;
        int header = 0;
        int indent = 0;
        float padding = std::numeric_limits<float>::quiet_NaN();
        std::string color;
        bool separator = false;
        bool starred = false;
        bool centered = false;
        bool iconCrossed = false;
    };

    /** Optional-field overlay used by `copy(...)` and `FormattedLineListBuilder::add(...)`. */
    struct Overrides {
        std::optional<std::string> text;
        std::optional<std::string> link;
        std::optional<std::string> icon;
        std::optional<std::string> extraImage;
        std::optional<float> imageSize;
        std::optional<int> size;
        std::optional<int> header;
        std::optional<int> indent;
        std::optional<float> padding;
        std::optional<std::string> color;
        std::optional<bool> separator;
        std::optional<bool> starred;
        std::optional<bool> centered;
        std::optional<bool> iconCrossed;
    };

    /**
     * Optional runtime callbacks decoupling automatic `Unique` link resolution from
     * not-yet-translated Civilopedia screen state.
     */
    struct RuntimeHooks {
        /** Optional override mirroring `FormattedLine.getUniqueLink(unique)`. */
        std::function<std::string(const models::ruleset::unique::Unique& unique,
                                  const models::ruleset::Ruleset* ruleset)>
            resolveUniqueLink;

        /** Optional provider returning the currently viewed Civilopedia `Ruleset` if any. */
        std::function<const models::ruleset::Ruleset*()> getCurrentRuleset;
    };

    std::string text;
    std::string link;
    std::string icon;
    std::string extraImage;
    float imageSize = std::numeric_limits<float>::quiet_NaN();
    int size = kDefaultSize;
    int header = 0;
    int indent = 0;
    float padding = std::numeric_limits<float>::quiet_NaN();
    std::string color;
    bool separator = false;
    bool starred = false;
    bool centered = false;
    bool iconCrossed = false;

    FormattedLineData() = default;
    explicit FormattedLineData(const Params& params);
    FormattedLineData(std::string textVal,
                      std::string linkVal,
                      std::string iconVal,
                      std::string extraImageVal,
                      float imageSizeVal,
                      int sizeVal,
                      int headerVal,
                      int indentVal,
                      float paddingVal,
                      std::string colorVal,
                      bool separatorVal,
                      bool starredVal,
                      bool centeredVal,
                      bool iconCrossedVal);

    /**
     * Looks for linkable ruleset objects in [unique] parameters and constructs a linked
     * `FormattedLineData` if successful, or a plain one otherwise.
     * Mirrors `FormattedLine(unique: Unique, indent: Int = 0)`.
     */
    explicit FormattedLineData(const models::ruleset::unique::Unique& unique,
                               int indentVal = 0,
                               const models::ruleset::Ruleset* ruleset = nullptr);

    /** Convenience text/link constructor matching `FormattedLine(text, link)`. */
    explicit FormattedLineData(std::string textVal, std::string linkVal = "");

    /** Mirrors Kotlin data-class `FormattedLine.copy(...)`. */
    FormattedLineData copy(const Overrides& overrides) const;

    /** Returns true if this formatted line will not display anything (`FormattedLine.isEmpty`). */
    bool isEmpty() const;

    /** Serializes non-default attributes to JSON matching `IRulesetObject::civilopediaText`. */
    nlohmann::json toJson() const;

    /** Deserializes a `FormattedLineData` from a JSON object or plain string entry. */
    static FormattedLineData fromJson(const nlohmann::json& j);

    /** Converts a list of `FormattedLineData` values into JSON entries. */
    static std::vector<nlohmann::json> toJsonList(const std::vector<FormattedLineData>& lines);

    /** Converts a list of JSON entries into `FormattedLineData` values. */
    static std::vector<FormattedLineData> fromJsonList(const std::vector<nlohmann::json>& jsonLines);

    /**
     * Resolves an automatic Civilopedia link (`category/name`) for [unique] using either
     * `UniqueType::CivilopediaLink`, a registered hook, or the cached ruleset object map.
     * Mirrors `FormattedLine.Companion.getUniqueLink(unique)`.
     */
    static std::string getUniqueLink(const models::ruleset::unique::Unique& unique,
                                     const models::ruleset::Ruleset* ruleset = nullptr);

    /** Clears the cached ruleset object-name-to-category lookup table. */
    static void invalidateUniqueLinkCache();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

void to_json(nlohmann::json& j, const FormattedLineData& line);
void from_json(const nlohmann::json& j, FormattedLineData& line);

/**
 * A builder for use in `ICivilopediaText.getCivilopediaTextLines`.
 *
 * API: [buildCivilopediaText]. Within its block, use:
 * - [defaults] to change the default values set in the [buildCivilopediaText] call.
 * - [add] accepting combinations of [FormattedLineData] parameters, [FormattedLineData] itself,
 *   collections of [FormattedLineData], or any container with a transform producing [FormattedLineData].
 * - [space] or [separator] to produce a vertical spacer or a horizontal line (see [add]([SeparatorType])
 *   for a dynamic version).
 * - [addUniques] to add all uniques of an `IHasUniques` receiver or unique list.
 *
 * Mirrors `com.unciv.ui.objectdescriptions.FormattedLineListBuilder` 1:1.
 */
class FormattedLineListBuilder {
public:
    using LineOverrides = FormattedLineData::Overrides;

    /**
     * Allows dynamic vertical separators:
     * [None] maps to nothing, [Space] to [space], [Line] to [separator].
     */
    enum class SeparatorType {
        None,
        Space,
        Line
    };

    virtual ~FormattedLineListBuilder() = default;

    /**
     * Starts a builder resulting in a `std::vector<FormattedLineData>`.
     * Mirrors `FormattedLineListBuilder.Companion.buildCivilopediaText`.
     *
     * @param defaultLine An instance of [FormattedLineData] to copy default values from.
     * @param capacity Initial capacity.
     * @param block Builder callback operating on the `FormattedLineListBuilder`.
     * @param ruleset Optional ruleset context for automatic `Unique` link resolution.
     */
    static std::vector<FormattedLineData> buildCivilopediaText(
        const FormattedLineData& defaultLine,
        std::size_t capacity,
        const std::function<void(FormattedLineListBuilder&)>& block,
        const models::ruleset::Ruleset* ruleset = nullptr);

    /** Convenience overload using default [FormattedLineData] and capacity 16. */
    static std::vector<FormattedLineData> buildCivilopediaText(
        const std::function<void(FormattedLineListBuilder&)>& block,
        const models::ruleset::Ruleset* ruleset = nullptr);

    /** Convenience overload passing a `Ruleset` reference with default line and capacity 16. */
    static std::vector<FormattedLineData> buildCivilopediaText(
        const models::ruleset::Ruleset& ruleset,
        const std::function<void(FormattedLineListBuilder&)>& block);

    /** Applies [separatorType] to [to] with [size] and [color] (`SeparatorType.addTo`). */
    static void addSeparatorTo(SeparatorType separatorType,
                               FormattedLineListBuilder& to,
                               int size,
                               const std::string& color);

    /** Called automatically, not part of the client API. */
    virtual std::vector<FormattedLineData> build() = 0;

    /**
     * Flexible line addition, allowing any subset of `FormattedLineData` fields via [overrides]
     * and falling back to [defaults()] for every omitted field.
     */
    virtual void add(const LineOverrides& overrides) = 0;

    /** Full positional `add(...)` mirroring all 14 `FormattedLine` constructor parameters. */
    virtual void add(const std::string& text,
                     const std::string& link,
                     const std::string& icon,
                     const std::string& extraImage,
                     float imageSize,
                     int size,
                     int header,
                     int indent,
                     float padding,
                     const std::string& color,
                     bool separator,
                     bool starred,
                     bool centered,
                     bool iconCrossed) = 0;

    /** Convenience overload adding a text line with all other fields inherited from [defaults()]. */
    void addText(std::string text);

    /** Convenience overload adding a text+link line with all other fields inherited from [defaults()]. */
    void addText(std::string text, std::string link);

    /** Convenience overload adding a text line with optional overrides merged onto [defaults()]. */
    void addText(std::string text, LineOverrides overrides);

    /** Add a complete [FormattedLineData], ignoring [defaults]. */
    virtual void add(const FormattedLineData& line) = 0;

    /** Add a line for a [Unique] using `defaults().indent`, ignoring other [defaults]. */
    virtual void add(const models::ruleset::unique::Unique& unique) = 0;

    /** Add a line for a [Unique] with explicit [indent], ignoring other [defaults]. */
    virtual void add(const models::ruleset::unique::Unique& unique, int indent) = 0;

    /** Add an image, see `FormattedLineData::extraImage`. */
    virtual void add(const std::string& extraImage, float imageSize) = 0;

    /** Add several lines, ignoring [defaults]. */
    virtual void add(const std::vector<FormattedLineData>& newLines) = 0;

    /** Add several JSON-encoded formatted lines, ignoring [defaults]. */
    virtual void addJsonLines(const std::vector<nlohmann::json>& newJsonLines) = 0;

    /** Add several lines, ignoring [defaults]. Each is built from one input element via [transform]. */
    template <typename Container, typename Transform>
    void addTransformed(const Container& input, Transform&& transform) {
        for (const auto& item : input) {
            add(transform(item));
        }
    }

    /** Add several lines for ruleset objects, only simple name and link, ignoring [defaults]. */
    virtual void addObjects(const std::vector<const models::ruleset::IRulesetObject*>& input,
                            int indent = 1);

    /** Generic overload accepting any container of `IRulesetObject` values, pointers, or smart pointers. */
    template <typename Container>
    void addObjectsFrom(const Container& input, int indent = 1) {
        for (const auto& item : input) {
            using CleanT = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_pointer_v<CleanT>) {
                if (item != nullptr) {
                    FormattedLineData::Params p;
                    p.text = item->name;
                    p.link = item->makeLink();
                    p.indent = indent;
                    add(FormattedLineData(p));
                }
            } else if constexpr (requires { item.get(); }) {
                if (item != nullptr) {
                    FormattedLineData::Params p;
                    p.text = item->name;
                    p.link = item->makeLink();
                    p.indent = indent;
                    add(FormattedLineData(p));
                }
            } else {
                FormattedLineData::Params p;
                p.text = item.name;
                p.link = item.makeLink();
                p.indent = indent;
                add(FormattedLineData(p));
            }
        }
    }

    /** Add a vertical separator of type [separatorType] using `defaults().size` and `defaults().color`. */
    virtual void add(SeparatorType separatorType) = 0;

    /** Add a vertical separator of type [separatorType] with explicit [size] and [color]. */
    virtual void add(SeparatorType separatorType, int size, const std::string& color) = 0;

    /** Add a vertical space half the height of a normal line. */
    virtual void space() = 0;

    /** Add a horizontal line separator using `defaults().size` and `defaults().color`. */
    virtual void separator() = 0;

    /** Add a horizontal line separator with explicit [size] and [color]. */
    virtual void separator(int size, const std::string& color) = 0;

    /** Add a horizontal line separator with explicit [color] and `defaults().size`. */
    void separatorWithColor(const std::string& color);

    /**
     * Add lines for the Uniques of [source], ignoring [defaults].
     * Mirrors `context(source: IHasUniques) fun addUniques(...)`.
     */
    virtual void addUniques(
        const models::ruleset::unique::IHasUniques& source,
        SeparatorType leadingSeparator = SeparatorType::Space,
        bool colorConsumesResources = false,
        const std::function<void()>& extraSeparator = nullptr,
        const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr);

    /**
     * Add lines for [uniques], ignoring [defaults].
     * Mirrors `fun addUniques(uniques: Sequence<Unique>, ...)`.
     */
    virtual void addUniques(
        const std::vector<models::ruleset::unique::Unique>& uniques,
        SeparatorType leadingSeparator = SeparatorType::Space,
        bool colorConsumesResources = false,
        const std::function<void()>& extraSeparator = nullptr,
        const std::function<bool(const models::ruleset::unique::Unique&)>& exclude = nullptr) = 0;

    /**
     * Adds a see-also list including header and separator, doing nothing if [seeAlso] is empty.
     * Mirrors `fun addSeeAlso(seeAlso: Sequence<IRulesetObject>)`.
     */
    virtual void addSeeAlso(const std::vector<const models::ruleset::IRulesetObject*>& seeAlso) = 0;

    /** Change the template default values are drawn from. */
    virtual void defaults(const FormattedLineData& line) = 0;

    /** Retrieve the template default values are drawn from. */
    virtual const FormattedLineData& defaults() const = 0;

    /** Returns the optional `Ruleset` context used for automatic `Unique` link resolution. */
    virtual const models::ruleset::Ruleset* rulesetContext() const = 0;
};

} // namespace unciv::ui::objectdescriptions
