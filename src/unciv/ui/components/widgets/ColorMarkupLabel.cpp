#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <utility>

namespace unciv::ui::components::widgets {

namespace {

// UTF-8 sequences for left/right guillemets: U+00AB and U+00BB.
constexpr std::string_view kLeftGuillemet = "\xC2\xAB";
constexpr std::string_view kRightGuillemet = "\xC2\xBB";

std::mutex& colorMarkupLabelHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ColorMarkupLabel::RuntimeHooks& colorMarkupLabelHooksSlot() {
    static ColorMarkupLabel::RuntimeHooks hooks;
    return hooks;
}

ColorMarkupLabel::RuntimeHooks currentColorMarkupLabelHooks() {
    std::lock_guard<std::mutex> lock(colorMarkupLabelHooksMutex());
    return colorMarkupLabelHooksSlot();
}

// Decodes one UTF-8 codepoint starting at `pos` and advances `pos`.
// Returns the decoded codepoint and the byte slice length.
char32_t decodeUtf8(std::string_view text, std::size_t& pos, std::size_t& byteLen) {
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80U) {
        byteLen = 1;
        pos += 1;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            byteLen = 2;
            pos += 2;
            return (static_cast<char32_t>(b0 & 0x1FU) << 6) |
                   static_cast<char32_t>(b1 & 0x3FU);
        }
    }
    if ((b0 & 0xF0U) == 0xE0U && pos + 2 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            byteLen = 3;
            pos += 3;
            return (static_cast<char32_t>(b0 & 0x0FU) << 12) |
                   (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                   static_cast<char32_t>(b2 & 0x3FU);
        }
    }
    if ((b0 & 0xF8U) == 0xF0U && pos + 3 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            byteLen = 4;
            pos += 4;
            return (static_cast<char32_t>(b0 & 0x07U) << 18) |
                   (static_cast<char32_t>(b1 & 0x3FU) << 12) |
                   (static_cast<char32_t>(b2 & 0x3FU) << 6) |
                   static_cast<char32_t>(b3 & 0x3FU);
        }
    }
    // Invalid sequence: advance one byte safely.
    byteLen = 1;
    pos += 1;
    return static_cast<char32_t>(b0);
}

// Built-in Fonts.allSymbols codepoints (exact match to Fonts.kt + MayaCalendar.kt).
bool isBuiltinFontSymbol(char32_t cp) noexcept {
    switch (cp) {
        case 0x23F3U: // turn (hourglass)
        case 0x2020U: // strength (dagger)
        case 0x2021U: // rangedStrength (double dagger)
        case 0x27A1U: // movement (black rightwards arrow)
        case 0x2026U: // range (horizontal ellipsis)
        case 0x2699U: // production (gear)
        case 0x00A4U: // gold (currency sign)
        case 0x2042U: // food (asterism)
        case 0x237EU: // science (bell symbol)
        case 0x266AU: // culture (eighth note)
        case 0x2323U: // happiness (smile)
        case 0x262EU: // faith (peace symbol)
        case 0x266CU: // greatArtist (sixteenth note)
        case 0x2692U: // greatEngineer (hammer)
        case 0x26E4U: // greatGeneral (pentagram)
        case 0x2696U: // greatMerchant (scale)
        case 0x269BU: // greatScientist (atom)
        case 0x2620U: // death (skull and crossbones)
        case 0x26CFU: // automate (pick)
        case 0x221EU: // infinity
        case 0x231AU: // clock (watch)
        case 0x272FU: // star (pinwheel star)
        case 0x25C9U: // status (fisheye)
        case 0x2191U: // sortUpArrow
        case 0x2193U: // sortDownArrow
        case 0x2192U: // rightArrow
        case 0x270FU: // pencil
        case 0x0DB8U: // MayaCalendar.tun
        case 0x0DB9U: // MayaCalendar.katun
        case 0x0DBAU: // MayaCalendar.baktun
            return true;
        default:
            // MayaCalendar.digits: U+2170 .. U+2183
            return cp >= 0x2170U && cp <= 0x2183U;
    }
}

} // namespace

void ColorMarkupLabel::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(colorMarkupLabelHooksMutex());
    colorMarkupLabelHooksSlot() = std::move(hooks);
}

ColorMarkupLabel::RuntimeHooks ColorMarkupLabel::getRuntimeHooks() {
    return currentColorMarkupLabelHooks();
}

void ColorMarkupLabel::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(colorMarkupLabelHooksMutex());
    colorMarkupLabelHooksSlot() = RuntimeHooks{};
}

std::optional<std::string> ColorMarkupLabel::lookupStandardColorName(const gdx::Color& color) {
    // Mirrors LibGDX Colors.reset() standard color map (in insertion order so collisions match).
    struct NamedEntry {
        const char* name;
        const gdx::Color* color;
    };
    static const std::array<NamedEntry, 34> kStandardColors = {{
        {"CLEAR", &gdx::Color::CLEAR},
        {"BLACK", &gdx::Color::BLACK},
        {"WHITE", &gdx::Color::WHITE},
        {"LIGHT_GRAY", &gdx::Color::LIGHT_GRAY},
        {"GRAY", &gdx::Color::GRAY},
        {"DARK_GRAY", &gdx::Color::DARK_GRAY},
        {"BLUE", &gdx::Color::BLUE},
        {"NAVY", &gdx::Color::NAVY},
        {"ROYAL", &gdx::Color::ROYAL},
        {"SLATE", &gdx::Color::SLATE},
        {"SKY", &gdx::Color::SKY},
        {"CYAN", &gdx::Color::CYAN},
        {"TEAL", &gdx::Color::TEAL},
        {"GREEN", &gdx::Color::GREEN},
        {"CHARTREUSE", &gdx::Color::CHARTREUSE},
        {"LIME", &gdx::Color::LIME},
        {"FOREST", &gdx::Color::FOREST},
        {"OLIVE", &gdx::Color::OLIVE},
        {"YELLOW", &gdx::Color::YELLOW},
        {"GOLD", &gdx::Color::GOLD},
        {"GOLDENROD", &gdx::Color::GOLDENROD},
        {"ORANGE", &gdx::Color::ORANGE},
        {"BROWN", &gdx::Color::BROWN},
        {"TAN", &gdx::Color::TAN},
        {"FIREBRICK", &gdx::Color::FIREBRICK},
        {"RED", &gdx::Color::RED},
        {"SCARLET", &gdx::Color::SCARLET},
        {"CORAL", &gdx::Color::CORAL},
        {"SALMON", &gdx::Color::SALMON},
        {"PINK", &gdx::Color::PINK},
        {"MAGENTA", &gdx::Color::MAGENTA},
        {"PURPLE", &gdx::Color::PURPLE},
        {"VIOLET", &gdx::Color::VIOLET},
        {"MAROON", &gdx::Color::MAROON},
    }};

    const RuntimeHooks hooks = currentColorMarkupLabelHooks();
    if (hooks.findNamedColor) {
        if (auto found = hooks.findNamedColor(color); found.has_value()) {
            return found;
        }
    }

    for (const auto& entry : kStandardColors) {
        if (color == *entry.color) {
            return std::string(entry.name);
        }
    }
    return std::nullopt;
}

std::string ColorMarkupLabel::colorToMarkup(const gdx::Color& color) {
    if (auto named = lookupStandardColorName(color); named.has_value()) {
        return *named;
    }
    if (color.a < 1.0f) {
        return "#" + color.toHexString(true);
    }
    return "#" + color.toHexString(false);
}

bool ColorMarkupLabel::isSymbolCodepoint(char32_t codepoint) {
    const RuntimeHooks hooks = currentColorMarkupLabelHooks();
    if (hooks.isFontSymbol && hooks.isFontSymbol(codepoint)) {
        return true;
    }
    if (hooks.isRulesetIconChar && hooks.isRulesetIconChar(codepoint)) {
        return true;
    }
    return isBuiltinFontSymbol(codepoint);
}

std::string ColorMarkupLabel::mapMarkup(const std::string& text,
                                        const gdx::Color& defaultColor,
                                        bool hideIcons) {
    const std::string translatedBase = models::translations::tr(text, hideIcons);
    std::string translated = (defaultColor == gdx::Color::WHITE)
                                 ? translatedBase
                                 : ("[" + colorToMarkup(defaultColor) + "]" + translatedBase + "[]");
    if (translated.find(kLeftGuillemet) == std::string::npos) {
        return translated;
    }
    translated = gdx::str::replaceAll(translated, kLeftGuillemet, "[");
    translated = gdx::str::replaceAll(translated, kRightGuillemet, "]");
    return translated;
}

std::string ColorMarkupLabel::prepareText(const std::string& text,
                                          const gdx::Color& textColor,
                                          const gdx::Color& symbolColor) {
    const std::string translated = models::translations::tr(text);
    if ((textColor == gdx::Color::WHITE && symbolColor == gdx::Color::WHITE) ||
        gdx::str::isBlank(translated)) {
        return translated;
    }
    const std::string tc = colorToMarkup(textColor);
    if (textColor == symbolColor) {
        return "[" + tc + "]" + translated + "[]";
    }
    const std::string sc = colorToMarkup(symbolColor);

    std::string sb;
    sb.reserve(translated.size() + 42);
    char currentColor = ' ';
    std::size_t pos = 0;
    while (pos < translated.size()) {
        const std::size_t startPos = pos;
        std::size_t byteLen = 0;
        const char32_t cp = decodeUtf8(translated, pos, byteLen);
        const char newColor = isSymbolCodepoint(cp) ? 'S' : 'T';
        if (newColor != currentColor) {
            if (currentColor != ' ') {
                sb.append("[]");
            }
            sb.push_back('[');
            sb.append(newColor == 'S' ? sc : tc);
            sb.push_back(']');
            currentColor = newColor;
        }
        sb.append(translated, startPos, byteLen);
    }
    if (currentColor != ' ') {
        sb.append("[]");
    }
    return sb;
}

std::string ColorMarkupLabel::stripMarkup(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '[') {
            if (i + 1 < text.size() && text[i + 1] == '[') {
                out.push_back('[');
                i += 2;
                continue;
            }
            const std::size_t closePos = text.find(']', i + 1);
            if (closePos != std::string_view::npos) {
                i = closePos + 1;
                continue;
            }
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

gdx::Label::LabelStyle ColorMarkupLabel::buildInitialStyle(int fontSize) {
    const RuntimeHooks hooks = currentColorMarkupLabelHooks();
    gdx::Label::LabelStyle style;
    if (hooks.getDefaultLabelStyle) {
        style = hooks.getDefaultLabelStyle();
    }
    if (fontSize != Constants::defaultFontSize) {
        if (hooks.getDefaultFont) {
            if (auto font = hooks.getDefaultFont()) {
                style.font = std::move(font);
            }
        }
    }
    return style;
}

ColorMarkupLabel::ColorMarkupLabel(RawMarkupTag, int fontSize, const std::string& rawMarkupText)
    : gdx::Label(rawMarkupText, buildInitialStyle(fontSize)) {
    if (fontSize != Constants::defaultFontSize) {
        // Clone style so modifying font/scale does not affect default-styled Labels.
        gdx::Label::LabelStyle clonedStyle = getStyle();
        const RuntimeHooks hooks = currentColorMarkupLabelHooks();
        if (hooks.getDefaultFont) {
            if (auto font = hooks.getDefaultFont()) {
                clonedStyle.font = std::move(font);
            }
        }
        getStyle() = std::move(clonedStyle);
        fontScaleCache_ = static_cast<float>(fontSize) / kOriginalFontSize;
        setFontScale(fontScaleCache_);
    }
}

ColorMarkupLabel::ColorMarkupLabel(const std::string& text,
                                   int fontSize,
                                   const gdx::Color& defaultColor,
                                   bool hideIcons)
    : ColorMarkupLabel(RawMarkupTag{}, fontSize, mapMarkup(text, defaultColor, hideIcons)) {}

ColorMarkupLabel::ColorMarkupLabel(const std::string& text,
                                   const gdx::Color& textColor,
                                   const gdx::Color& symbolColor,
                                   int fontSize)
    : ColorMarkupLabel(RawMarkupTag{}, fontSize, prepareText(text, textColor, symbolColor)) {}

void ColorMarkupLabel::layout() {
    auto& style = getStyle();
    const bool hasFont = (style.font != nullptr);
    const bool originalMarkupEnabled = hasFont ? style.font->getData().markupEnabled : false;
    if (hasFont) {
        style.font->getData().markupEnabled = true;
    }
    gdx::Label::layout();
    cachedPrefWidth_ = measureMarkupAwareWidth();
    prefSizeComputed_ = true;
    if (hasFont) {
        style.font->getData().markupEnabled = originalMarkupEnabled;
    }
}

void ColorMarkupLabel::computePrefSize(gdx::GlyphLayout* layoutOut) {
    auto& style = getStyle();
    const bool hasFont = (style.font != nullptr);
    const bool originalMarkupEnabled = hasFont ? style.font->getData().markupEnabled : false;
    if (hasFont) {
        style.font->getData().markupEnabled = true;
    }
    const std::string visible = stripMarkup(getText());
    if (hasFont) {
        const float wrapWidth = wrapEnabled_ ? getWidth() : 0.0f;
        const float rawW = style.font->measureTextWidth(visible) * fontScaleCache_;
        cachedPrefWidth_ = (wrapWidth > 0.0f) ? std::min(rawW, wrapWidth) : rawW;
        if (layoutOut != nullptr) {
            layoutOut->setText(*style.font, visible, wrapWidth);
            layoutOut->width *= fontScaleCache_;
            layoutOut->height *= fontScaleCache_;
        }
    } else {
        cachedPrefWidth_ = static_cast<float>(visible.size()) * 8.0f * fontScaleCache_;
        if (layoutOut != nullptr) {
            layoutOut->text = visible;
            layoutOut->width = cachedPrefWidth_;
            layoutOut->height = 20.0f * fontScaleCache_;
        }
    }
    prefSizeComputed_ = true;
    if (hasFont) {
        style.font->getData().markupEnabled = originalMarkupEnabled;
    }
}

float ColorMarkupLabel::measureMarkupAwareWidth() const {
    const auto& style = const_cast<ColorMarkupLabel*>(this)->getStyle();
    const std::string visible = stripMarkup(getText());
    if (!style.font) {
        return static_cast<float>(visible.size()) * 8.0f * fontScaleCache_;
    }
    const float rawW = style.font->measureTextWidth(visible) * fontScaleCache_;
    if (wrapEnabled_ && getWidth() > 0.0f) {
        return std::min(rawW, getWidth());
    }
    return rawW;
}

float ColorMarkupLabel::getPrefWidth() const {
    if (!wrapEnabled_) {
        const float baseWidth = measureMarkupAwareWidth();
        const auto& style = const_cast<ColorMarkupLabel*>(this)->getStyle();
        if (!style.background) {
            return baseWidth;
        }
        return std::max(baseWidth + style.background->getLeftWidth() +
                            style.background->getRightWidth(),
                        style.background->getMinWidth());
    }

    // Ensure pref size calculation has run (mirrors `super.getPrefHeight()` in upstream).
    (void)gdx::Label::getPrefHeight();
    const float result = prefSizeComputed_ ? cachedPrefWidth_ : measureMarkupAwareWidth();
    const auto& style = const_cast<ColorMarkupLabel*>(this)->getStyle();
    if (!style.background) {
        return result;
    }
    return std::max(result + style.background->getLeftWidth() + style.background->getRightWidth(),
                    style.background->getMinWidth());
}

void ColorMarkupLabel::setWrap(bool wrap) {
    if (!wrapEnabled_) {
        unwrappedPrefWidth_ = getPrefWidth();
    }
    wrapEnabled_ = wrap;
    prefSizeComputed_ = false;
    gdx::Label::setWrap(wrap);
}

} // namespace unciv::ui::components::widgets
