#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"

#include <array>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::validation {
class RulesetValidator;
} // namespace unciv::models::ruleset::validation

namespace unciv::ui::screens::civilopediascreen {

/**
 * Represents a decorated text line with optional linking capability.
 *
 * A line can have `text` with optional `size`, `color`, `indent` or as `header`;
 * and up to three icons: `link`, `icon`, `star` in that order.
 * Special cases:
 * - Standalone `extraImage` from atlas or from ExtraImages
 * - A separator line (`separator`)
 * - Automatic external links (`link` begins with a URL protocol)
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.FormattedLine` 1:1.
 */
class FormattedLine {
public:
    /** Link types that can be used for `link`. Mirrors `FormattedLine.LinkType`. */
    enum class LinkType {
        None,
        /** Link points to a Civilopedia entry in the form `category/item`. */
        Internal,
        /** Link opens as URL in external App - begins with `https://`, `http://` or `mailto:`. */
        External
    };

    /** Used only as parameter to `render`. Mirrors `FormattedLine.IconDisplay`. */
    enum class IconDisplay { All, NoLink, None };

    /**
     * Named-parameter aggregate mirroring the 14 primary-constructor parameters of the
     * Kotlin data class (Kotlin callers use named arguments for almost every instance).
     */
    struct Params {
        /** Text to display. */
        std::string text;
        /** Create link: Line gets a 'Link' icon and is linked to an Unciv object or external URL. */
        std::string link;
        /** Display an Unciv object's icon inline but do not link (format `category/entryname`). */
        std::string icon;
        /** Display an Image instead of text, sized by `imageSize`. */
        std::string extraImage;
        /** Width of the `extraImage`, height is calculated preserving aspect ratio. */
        float imageSize = std::numeric_limits<float>::quiet_NaN();
        /** Text size, defaults to `Constants::defaultFontSize`. */
        int size = (std::numeric_limits<int>::min)();
        /** Header level. 1 means double text size and decreases from there. */
        int header = 0;
        /** Indentation level. */
        int indent = 0;
        /** Defines vertical padding between rows, defaults to 5f. */
        float padding = std::numeric_limits<float>::quiet_NaN();
        /** Sets text color, accepts 6/3-digit web colors or Gdx `Colors` names. */
        std::string color;
        /** Renders a separator line instead of text. */
        bool separator = false;
        /** Decorates text with a star icon - if set, it receives the `color` instead of the text. */
        bool starred = false;
        /** Centers the line (independent of icons and indent). */
        bool centered = false;
        /** Paint a red X over the `icon` or `link` image. */
        bool iconCrossed = false;
    };

    /**
     * Optional runtime callbacks decoupling `FormattedLine` image cropping from the
     * LibGDX `TextureData` bridge, which lives in `ui::components::extensions`.
     */
    struct RuntimeHooks {
        /** Mirrors `region.texture.textureData.getReadonlyPixmap()`. */
        std::function<std::shared_ptr<gdx::Pixmap>(const gdx::Texture& texture)> getReadonlyPixmap;
    };

    // --- Companion constants mirroring `FormattedLine.Companion` ---

    /** Array of text sizes to translate the `header` attribute. */
    static const std::array<int, 9>& headerSizes();
    /** Default color for `text` _and_ icons. */
    static const gdx::Color& defaultColor();
    /** Internal path to the `link` image. */
    static constexpr const char* linkImage = "OtherIcons/Link";
    /** Internal path to the `star` image. */
    static constexpr const char* starImage = "OtherIcons/Star";
    /** Default inline icon size. */
    static constexpr float minIconSize = 30.0f;
    /** Padding added to the right of each icon. */
    static constexpr float iconPad = 5.0f;
    /** Padding distance per `indent` level. */
    static constexpr float indentPad = 30.0f;
    /** Where `indent == 1` will be, measured as icon count. */
    static constexpr int indentOneAtNumIcons = 2;

    // --- Primary-constructor fields (directly deserialized by Json) ---

    std::string text;
    std::string link;
    std::string icon;
    std::string extraImage;
    float imageSize = std::numeric_limits<float>::quiet_NaN();
    int size = (std::numeric_limits<int>::min)();
    int header = 0;
    int indent = 0;
    float padding = std::numeric_limits<float>::quiet_NaN();
    std::string color;
    bool separator = false;
    bool starred = false;
    bool centered = false;
    bool iconCrossed = false;

    FormattedLine() = default;
    explicit FormattedLine(const Params& params);

    /** Convenience text-only constructor mirroring `FormattedLine(text)`. */
    explicit FormattedLine(std::string textValue);

    /** Convenience text+link constructor mirroring `FormattedLine(text, link)`. */
    FormattedLine(std::string textValue, std::string linkValue);

    /**
     * Looks for linkable ruleset objects in `unique` parameters and constructs a linked
     * line if successful, a plain one otherwise.
     * Mirrors `FormattedLine(unique: Unique, indent: Int = 0)`.
     */
    explicit FormattedLine(const models::ruleset::unique::Unique& unique, int indentValue = 0);

    FormattedLine(const FormattedLine&) = default;
    FormattedLine& operator=(const FormattedLine&) = default;
    FormattedLine(FormattedLine&&) noexcept = default;
    FormattedLine& operator=(FormattedLine&&) noexcept = default;
    ~FormattedLine() = default;

    /** Deserializes a `FormattedLine` from a JSON object or a plain string entry. */
    static FormattedLine fromJson(const nlohmann::json& j);

    /** Serializes non-default attributes to JSON matching the `"civilopediaText"` format. */
    nlohmann::json toJson() const;

    /** The type of the `link`'s destination (`val linkType by lazy`). */
    LinkType linkType() const;
    LinkType getLinkType() const { return linkType(); }

    /** Translates `centered` into a LibGDX `Align` value (`val align by lazy`). */
    int align() const;
    int getAlign() const { return align(); }

    /** Retrieves the parsed `gdx::Color` corresponding to `color` (`val displayColor by lazy`). */
    const gdx::Color& displayColor() const;
    const gdx::Color& getDisplayColor() const { return displayColor(); }

    /** Returns true if this formatted line will not display anything. */
    bool isEmpty() const;

    /**
     * Self-check to support the RulesetValidator.
     * @return 0 or more Strings naming problems.
     */
    std::vector<std::string> unsupportedReasons(
        const models::ruleset::validation::RulesetValidator& validator) const;

    /**
     * Renders the formatted line as a Scene2D `Actor` (currently always a `gdx::Table`).
     * @param labelWidth Total width to render into, needed to support wrap on Labels.
     * @param iconDisplay Flag to omit link or all images.
     */
    std::shared_ptr<gdx::Actor> render(float labelWidth,
                                       IconDisplay iconDisplay = IconDisplay::All) const;

    /** Debug visualization only. Mirrors `override fun toString()`. */
    std::string toString() const;

    /** Mirrors `override fun hashCode()` - always throws `std::logic_error`. */
    int hashCode() const;

    /** Mirrors `override fun equals(other)` - always throws `std::logic_error`. */
    bool equals(const FormattedLine& other) const;

    /**
     * Resolves an automatic Civilopedia link for `unique` using the cached ruleset
     * object-name map. Mirrors `FormattedLine.Companion.getUniqueLink(unique)`.
     */
    static std::string getUniqueLink(const models::ruleset::unique::Unique& unique);

    /** Clears the cached ruleset and object-name map used by `getUniqueLink`. */
    static void invalidateUniqueLinkCache();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Partial rewrite of java.awt.Rectangle (not available on all targets). */
    struct IntRectangle {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;

        /** Grow both left and right edges by `h` and correspondingly top, bottom by `v`. */
        void grow(int h, int v);
        /** Returns the intersection of the two rectangles (possibly empty). */
        IntRectangle intersection(const IntRectangle& r) const;
    };

    /** `iconToDisplay` computed lazily, mirroring the private `by lazy` property. */
    const std::string& iconToDisplay() const;
    /** `textToDisplay` computed lazily, mirroring the private `by lazy` property. */
    const std::string& textToDisplay() const;

    /** Parse a json-supplied color string to `gdx::Color`. */
    std::optional<gdx::Color> parseColor() const;

    /** Not one of the exceptions - empty, separator or extraImage. */
    bool hasNormalContent() const;
    static bool isValidInternalLink(const std::string& linkValue);
    void checkExtraImage(const models::ruleset::validation::RulesetValidator& validator,
                         std::vector<std::string>& out) const;

    std::shared_ptr<gdx::Table> renderExtraImage(float labelWidth) const;

    /** Place a Ruleset object icon. @return 1 if successful for easy counting. */
    int renderIcon(const std::shared_ptr<gdx::Table>& table,
                   const std::string& iconToDisplayValue,
                   float iconSize) const;

    /** Crops a `TextureRegionDrawable` to its content and returns it as an `Image`. */
    std::shared_ptr<gdx::Image> cropToContent(const gdx::TextureRegionDrawable& drawable) const;
    IntRectangle getContentSize(const gdx::TextureRegionDrawable& drawable) const;

    static bool isRowEmpty(const gdx::Pixmap& pixmap, const IntRectangle& bounds, int relativeY);
    static bool isColumnEmpty(const gdx::Pixmap& pixmap,
                              const IntRectangle& bounds,
                              int relativeX);

    /** Named-color lookup mirroring `Colors.get(name.uppercase())`. */
    static std::optional<gdx::Color> namedColor(const std::string& upperName);

    mutable std::optional<std::string> iconToDisplayCache_;
    mutable std::optional<std::string> textToDisplayCache_;
    mutable std::optional<gdx::Color> displayColorCache_;
};

} // namespace unciv::ui::screens::civilopediascreen
