#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <any>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::images {
class Portrait;
} // namespace unciv::ui::images

namespace unciv::ui::components::widgets {
class IconCircleButton;
} // namespace unciv::ui::components::widgets

namespace unciv::ui::components::extensions {

/**
 * Runtime hooks decoupling `Scene2dExtensions` from higher-layer UI singletons and widgets
 * (`BaseScreen`, `ImageGetter`, `Fonts`, `IconCircleGroup`, `IconCircleButton`,
 * `VirtualMouseButtonKeys`) that live in other translation batches.
 */
struct Scene2dExtensionsHooks {
    /** Mirrors `BaseScreen.skin`. */
    std::function<gdx::Skin*()> getSkin;

    /** Mirrors `BaseScreen.skinStrings`. */
    std::function<models::skins::SkinStrings*()> getSkinStrings;

    /** Mirrors `BaseScreen.clearColor`. */
    std::function<gdx::Color()> getClearColor;

    /** Mirrors `BaseScreen.skin.get("disabled", TextButtonStyle::class.java)`. */
    std::function<gdx::TextButton::TextButtonStyle()> getDisabledTextButtonStyle;

    /** Mirrors `BaseScreen.skin.get(Label.LabelStyle::class.java)`. */
    std::function<gdx::Label::LabelStyle()> getDefaultLabelStyle;

    /** Mirrors `BaseScreen.skin.get(TextButtonStyle::class.java)`. */
    std::function<gdx::TextButton::TextButtonStyle()> getDefaultTextButtonStyle;

    /** Mirrors `Fonts.font`. */
    std::function<std::shared_ptr<gdx::BitmapFont>()> getFontsBitmapFont;

    /** Mirrors `Fonts.ORIGINAL_FONT_SIZE` (default 100.0f). */
    std::function<float()> getOriginalFontSize;

    /** Mirrors `ImageGetter.getImage(fileName)`. */
    std::function<std::shared_ptr<gdx::Image>(const std::string& fileName)> getImage;

    /** Mirrors `ImageGetter.getDot(color)`. */
    std::function<std::shared_ptr<gdx::Image>(const gdx::Color& color)> getDot;

    /** Mirrors `ImageGetter.getWhiteDotDrawable()`. */
    std::function<std::shared_ptr<gdx::TextureRegionDrawable>()> getWhiteDotDrawable;

    /** Mirrors `IconCircleGroup(size, actor, resizeActor, color, circleImageLocation)`. */
    std::function<std::shared_ptr<gdx::Group>(float size,
                                              std::shared_ptr<gdx::Actor> actor,
                                              bool resizeActor,
                                              const gdx::Color& color,
                                              const std::string& circleImageLocation)>
        createIconCircleGroup;

    /** Mirrors `IconCircleButton(imageName, iconSize, circleSize, circleColor, overColor)`. */
    std::function<std::shared_ptr<gdx::Group>(const std::string& imageName,
                                              float iconSize,
                                              float circleSize,
                                              const gdx::Color& circleColor,
                                              const gdx::Color& overColor)>
        createIconCircleButton;

    /** Mirrors `IconCircleButton.getCloseButton(size, iconSize, circleColor, overColor, action)`. */
    std::function<std::shared_ptr<gdx::Group>(float size,
                                              float iconSize,
                                              const gdx::Color& circleColor,
                                              const gdx::Color& overColor,
                                              std::function<void()> action)>
        createCloseButton;

    /** Mirrors `VirtualMouseButtonKeys.fromKey(keyCode)?.label`. */
    std::function<std::optional<std::string>(int keyCode)> virtualMouseButtonLabelFromKey;

    /** Mirrors `VirtualMouseButtonKeys.fromLabel(name)?.keyCode`. */
    std::function<std::optional<int>(const std::string& label)> virtualMouseButtonKeyFromLabel;
};

void setScene2dExtensionsHooks(Scene2dExtensionsHooks hooks);
Scene2dExtensionsHooks getScene2dExtensionsHooks();
void resetScene2dExtensionsHooks();

/** Charcoal color constant mirroring `ImageGetter.CHARCOAL = Color(0x111111FF)`. */
inline constexpr std::uint32_t kCharcoalRgba = 0x111111FFu;
gdx::Color charcoalColor();

/** Circle texture path constant mirroring `ImageGetter.circleLocation`. */
inline constexpr const char* kCircleImageLocation = "OtherIcons/Circle";

/**
 * Texture data abstraction mirroring libGDX `TextureData` / `PixmapTextureData` /
 * `FileTextureData` for `getReadonlyPixmap`.
 */
class TextureData {
public:
    virtual ~TextureData() = default;
    virtual bool isPrepared() const = 0;
    virtual void prepare() = 0;
    virtual gdx::Pixmap consumePixmap() = 0;
    virtual const gdx::Pixmap* borrowPixmap() const { return nullptr; }
};

class PixmapTextureData : public TextureData {
public:
    explicit PixmapTextureData(gdx::Pixmap pixmap);
    bool isPrepared() const override { return prepared_; }
    void prepare() override { prepared_ = true; }
    gdx::Pixmap consumePixmap() override { return pixmap_; }
    const gdx::Pixmap* borrowPixmap() const override { return &pixmap_; }

private:
    gdx::Pixmap pixmap_;
    bool prepared_ = true;
};

class FileTextureData : public TextureData {
public:
    explicit FileTextureData(gdx::Pixmap pixmap, bool initiallyPrepared = false);
    bool isPrepared() const override { return prepared_; }
    void prepare() override { prepared_ = true; }
    gdx::Pixmap consumePixmap() override { return pixmap_; }
    const gdx::Pixmap* borrowPixmap() const override { return &pixmap_; }

private:
    gdx::Pixmap pixmap_;
    bool prepared_ = false;
};

// --- Button disable / enable ---

/** Disable a [Button] by setting its touchable, disabled flag, and restoring style snapshot. */
void disable(gdx::Button& button);

/** Enable a [Button] by restoring its touchable, disabled flag, and pre-disable style. */
void enable(gdx::Button& button);

/** Returns `button.getTouchable() == gdx::Touchable::enabled`. */
bool isEnabled(const gdx::Button& button);

/** Enables or disables [button] via `enable()` / `disable()`. */
void setEnabled(gdx::Button& button, bool enabled);

// --- Color helpers ---

/** Create a [Color] from a 24-bit integer RGB hex value (e.g. `0x334d80`). */
gdx::Color colorFromHex(int hexColor);

/** Create a new [Color] instance from r/g/b integers in 0..255. */
gdx::Color colorFromRGB(int r, int g, int b);

/** Create a new [Color] instance from a 3-element integer list [r, g, b] in 0..255. */
gdx::Color colorFromRGB(const std::vector<int>& rgb);

/** Linearly interpolates between [color] and BLACK by [t] in [0, 1]. Returns a new Color. */
gdx::Color darken(const gdx::Color& color, float t);

/** Linearly interpolates between [color] and WHITE by [t] in [0, 1], preserving RGB ratio. */
gdx::Color brighten(const gdx::Color& color, float t);

/** Ensures lightness (`max(r, g, b)`) is at least [minLightness]. Returns a new Color if raised. */
gdx::Color coerceLightnessAtLeast(const gdx::Color& color, float minLightness);

/** WCAG 2.0 relative luminance: https://www.w3.org/TR/WCAG20/#relativeluminancedef */
double getRelativeLuminance(const gdx::Color& color);

/** WCAG 2.0 contrast ratio (ranges from 1 to 21): https://www.w3.org/TR/WCAG20/#contrast-ratiodef */
double getContrastRatio(const gdx::Color& color1, const gdx::Color& color2);

// --- Actor centering & hierarchy helpers ---

void centerX(gdx::Actor& actor, const gdx::Actor& parent);
void centerY(gdx::Actor& actor, const gdx::Actor& parent);
void center(gdx::Actor& actor, const gdx::Actor& parent);

void centerX(gdx::Actor& actor, const gdx::Stage& parent);
void centerY(gdx::Actor& actor, const gdx::Stage& parent);
void center(gdx::Actor& actor, const gdx::Stage& parent);

/** Wraps [actor] in a circular background group (via `IconCircleGroup` hook or fallback group). */
std::shared_ptr<gdx::Group> surroundWithCircle(
    std::shared_ptr<gdx::Actor> actor,
    float size,
    bool resizeActor = true,
    const gdx::Color& color = gdx::Color::WHITE,
    const std::string& circleImageLocation = kCircleImageLocation);

/** Wraps [actor] with a thin circle of `actor->getWidth() + 2.0f`. */
std::shared_ptr<gdx::Group> surroundWithThinCircle(
    std::shared_ptr<gdx::Actor> actor,
    const gdx::Color& color = charcoalColor());

/** Wraps [actor] in a bordered [gdx::Table] with padding [size] and tinted border background. */
std::shared_ptr<gdx::Table> addBorder(std::shared_ptr<gdx::Actor> actor,
                                      float size,
                                      const gdx::Color& color,
                                      bool expandCell = false);

/** Gets the nearest parent of [actor] matching [predicate], or `nullptr`. */
gdx::Actor* getAscendant(const gdx::Actor& actor,
                         const std::function<bool(const gdx::Actor&)>& predicate);

/** Gets the nearest parent of [actor] whose dynamic type is `T`, or `nullptr`. */
template <typename T>
T* getAscendant(const gdx::Actor& actor) {
    gdx::Group* curParent = actor.getParent();
    while (curParent != nullptr) {
        if (auto* matched = dynamic_cast<T*>(curParent)) {
            return matched;
        }
        curParent = curParent->getParent();
    }
    return nullptr;
}

/** Alias mirroring `firstAscendant(Popup::class.java)` used across Unciv UI components. */
template <typename T>
T* firstAscendant(const gdx::Actor& actor) {
    return getAscendant<T>(actor);
}

/** The actor's bounding box in stage coordinates. */
gdx::Rectangle stageBoundingBox(const gdx::Actor& actor);

/** Returns the overlap area between [rect] and [other], or `std::nullopt` if disjoint. */
std::optional<gdx::Rectangle> getOverlap(const gdx::Rectangle& rect, const gdx::Rectangle& other);

/** Mirrors `Rectangle.top` (`y + height`). */
inline float rectTop(const gdx::Rectangle& rect) { return rect.y + rect.height; }

/** Mirrors `Rectangle.right` (`x + width`). */
inline float rectRight(const gdx::Rectangle& rect) { return rect.x + rect.width; }

/** Adds 4 dot-image borders of thickness [size] and [color] to [group] allowing opacity. */
gdx::Group& addBorderAllowOpacity(gdx::Group& group, float size, const gdx::Color& color);

// --- Table / Cell / SelectBox / Image / ScrollPane helpers ---

/** Create a horizontal separator row inside [table]. */
gdx::Cell& addSeparator(gdx::Table& table,
                        std::optional<gdx::Color> color = std::nullopt,
                        int colSpan = 0,
                        float height = 1.0f);

/** Create a vertical separator cell inside [table]. */
gdx::Cell& addSeparatorVertical(gdx::Table& table,
                                const gdx::Color& color = gdx::Color::WHITE,
                                float width = 2.0f);

/** Renders a [Table] disabled (faded alpha 0.5 and untouchable) or enabled (alpha 1, touchable). */
void setEnabled(gdx::Table& table, bool enabled);

/** Alternative to `Table::add` that returns the [Table] for chaining. */
gdx::Table& addCell(gdx::Table& table, std::shared_ptr<gdx::Actor> actor);

/** Shortcut for `Cell::pad` with `top = bottom = vertical` and `left = right = horizontal`. */
gdx::Cell& pad(gdx::Cell& cell, float vertical, float horizontal);

/** Replaces items in a `SelectBox<T>` from any iterable range. */
template <typename T, typename Iterable>
void setItems(gdx::SelectBox<T>& selectBox, const Iterable& newItems) {
    std::vector<T> items;
    for (const auto& item : newItems) {
        items.push_back(item);
    }
    selectBox.setItems(std::move(items));
}

/** Sets both width and height of [image] to [size]. */
void setSize(gdx::Image& image, float size);

/** Proxy for `ScrollPane::scrollTo` using the bounds of [actor]. */
void scrollTo(gdx::ScrollPane& scrollPane, const gdx::Actor& actor, bool center = false);

// --- String -> Widget factories ---

/** Translate [text] and create a [gdx::TextButton]. */
std::shared_ptr<gdx::TextButton> toTextButton(
    std::string_view text,
    const std::optional<gdx::TextButton::TextButtonStyle>& style = std::nullopt,
    bool hideIcons = false);

/** Convert a texture path into an IconCircleButton with hover tint [overColor]. */
std::shared_ptr<gdx::Group> toImageButton(const std::string& imagePath,
                                          float iconSize,
                                          float circleSize,
                                          const gdx::Color& circleColor,
                                          const gdx::Color& overColor);

/** Return a circular close ("x") button that goes [overColor] on mouse-over. */
std::shared_ptr<gdx::Group> getCloseButton(
    float size = 50.0f,
    std::optional<float> iconSize = std::nullopt,
    std::optional<gdx::Color> circleColor = std::nullopt,
    const gdx::Color& overColor = gdx::Color::RED,
    std::function<void()> action = nullptr);

/** Adds a white-circled (x) close button to [parent] at top-right, slightly shifted outwards. */
std::shared_ptr<gdx::Group> addRoundCloseButton(gdx::Group& parent, std::function<void()> action);

/** Translate [text] and make a [gdx::Label] widget from it using the default skin style. */
std::shared_ptr<gdx::Label> toLabel(std::string_view text);

/** Make a [gdx::Label] widget containing localized [value] as text. */
std::shared_ptr<gdx::Label> toLabel(int value);

/** Translate [text] and make a [gdx::Label] with specified color, font size, alignment, icon hiding. */
std::shared_ptr<gdx::Label> toLabel(std::string_view text,
                                    const gdx::Color& fontColor,
                                    int fontSize = Constants::defaultFontSize,
                                    int alignment = gdx::Align::left,
                                    bool hideIcons = false);

/** Translate [text] and make a [gdx::CheckBox] widget with optional change callback. */
std::shared_ptr<gdx::CheckBox> toCheckBox(
    std::string_view text,
    bool startsOutChecked = false,
    std::function<void(bool)> changeAction = nullptr);

// --- Label helpers ---

/** Sets the font color on [label] and returns [label] for chaining. */
gdx::Label& setFontColor(gdx::Label& label, const gdx::Color& color);

/** Sets the font size on [label] and returns [label] for chaining. */
gdx::Label& setFontSize(gdx::Label& label, int size);

/**
 * Only if [label] contains `Stat::fontChars`, wraps non-stat text segments in LibGDX color
 * markup so stat symbols render normally rather than tinted dark.
 * Must be called AFTER translation.
 */
void removeFontColorFromStatIcons(gdx::Label& label);

// --- Layout / Stage / Group helpers ---

/** Packs [group] if layout is needed, returning [group] for chaining. */
gdx::WidgetGroup& packIfNeeded(gdx::WidgetGroup& group);

/** Returns `true` if the stage viewport is narrower than 4:3 landscape. */
bool isNarrowerThan4to3(const gdx::Stage& stage);

/** Wraps and returns [image] centered inside a square [gdx::Group] of [size]. */
std::shared_ptr<gdx::Group> toGroup(std::shared_ptr<gdx::Image> image, float size);

/** Adds [actor] to [group] and centers it within [group]. */
void addToCenter(gdx::Group& group, std::shared_ptr<gdx::Actor> actor);

/**
 * Proxy fixing LibGDX `Input::Keys` DEL/BACKSPACE naming discrepancies.
 * Mirrors `com.unciv.ui.components.extensions.GdxKeyCodeFixes`.
 */
class GdxKeyCodeFixes {
public:
    GdxKeyCodeFixes() = delete;

    static constexpr int KEY_DEL = gdx::Input::Keys::FORWARD_DEL;
    static constexpr int KEY_BACKSPACE = gdx::Input::Keys::BACKSPACE;
    static constexpr int KEY_UNKNOWN = gdx::Input::Keys::UNKNOWN;

    /** Returns "" for unknown/unmapped keycodes, "Del" for FORWARD_DEL, "Backspace" for BACKSPACE. */
    static std::string toString(int keyCode);

    /** Returns `KEY_UNKNOWN` for "" or unmapped names, `KEY_DEL` for "Del", `KEY_BACKSPACE` for "Backspace". */
    static int valueOf(const std::string& name);
};

// --- Input modifier checks ---

bool isShiftKeyPressed(const gdx::Input& input);
bool isControlKeyPressed(const gdx::Input& input);
bool isAltKeyPressed(const gdx::Input& input);
bool areSecretKeysPressed(const gdx::Input& input);

// --- Column equalization & misc ---

/**
 * Ensures consistent horizontal layout across [tables] by setting `minWidth` of each
 * column's topmost non-colspanned cell to the maximum width of that column across all tables.
 */
void equalizeColumns(const std::vector<gdx::Table*>& tables);

/** Retrieve a texture [gdx::Pixmap] without reloading or transferring ownership. */
gdx::Pixmap getReadonlyPixmap(TextureData& textureData);

/** Adds a new [gdx::Table] into [stack] and adds [actor] to that table with `grow()`. */
gdx::Cell& addInTable(gdx::Stack& stack, std::shared_ptr<gdx::Actor> actor);

/** Recursively collects all children of [group], depth-first (children before parent). */
std::vector<gdx::Actor*> allChildren(const gdx::Group& group);

/**
 * Adds a capital indicator icon with drop shadow on top of a [gdx::Group] (such as a `Portrait`).
 * Defaults are tuned for 30f-sized portraits.
 */
void addCapitalIndicator(gdx::Group& portrait,
                         float relativeSize = 0.546f,
                         float shiftXSize = 0.848f,
                         std::optional<float> shiftYSize = std::nullopt,
                         const std::string& indicatorName = "OtherIcons/Capital");

} // namespace unciv::ui::components::extensions
