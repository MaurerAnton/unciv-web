#include "unciv/ui/components/fonts/Fonts.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/fonts/MipmappedFontTexture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::fonts {

namespace {

struct FontsGlobalState {
    std::mutex mutex;
    std::shared_ptr<FontImplementation> implementation;
    std::shared_ptr<gdx::BitmapFont> activeFont;
    Fonts::RuntimeHooks hooks;
};

FontsGlobalState& fontsState() {
    static FontsGlobalState state;
    return state;
}

// Bilinear scaling blit mirroring LibGDX Pixmap.drawPixmap(src, sx, sy, sw, sh, dx, dy, dw, dh).
void drawPixmapBilinear(gdx::Pixmap& dst,
                        const gdx::Pixmap& src,
                        int srcX,
                        int srcY,
                        int srcW,
                        int srcH,
                        int dstX,
                        int dstY,
                        int dstW,
                        int dstH) {
    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
        return;
    }
    const int srcMaxX = src.getWidth() - 1;
    const int srcMaxY = src.getHeight() - 1;
    if (srcMaxX < 0 || srcMaxY < 0) {
        return;
    }

    auto sampleClamped = [&](int x, int y) -> gdx::Color {
        const int cx = std::clamp(x, srcX, std::min(srcMaxX, srcX + srcW - 1));
        const int cy = std::clamp(y, srcY, std::min(srcMaxY, srcY + srcH - 1));
        return src.getPixel(cx, cy);
    };

    for (int row = 0; row < dstH; ++row) {
        const int outY = dstY + row;
        if (outY < 0 || outY >= dst.getHeight()) {
            continue;
        }
        const float v = (static_cast<float>(row) + 0.5f) *
                            (static_cast<float>(srcH) / static_cast<float>(dstH)) -
                        0.5f;
        const float syFloat = static_cast<float>(srcY) + v;
        const int y0 = static_cast<int>(std::floor(syFloat));
        const int y1 = y0 + 1;
        const float fy = syFloat - static_cast<float>(y0);

        for (int col = 0; col < dstW; ++col) {
            const int outX = dstX + col;
            if (outX < 0 || outX >= dst.getWidth()) {
                continue;
            }
            const float u = (static_cast<float>(col) + 0.5f) *
                                (static_cast<float>(srcW) / static_cast<float>(dstW)) -
                            0.5f;
            const float sxFloat = static_cast<float>(srcX) + u;
            const int x0 = static_cast<int>(std::floor(sxFloat));
            const int x1 = x0 + 1;
            const float fx = sxFloat - static_cast<float>(x0);

            const gdx::Color c00 = sampleClamped(x0, y0);
            const gdx::Color c10 = sampleClamped(x1, y0);
            const gdx::Color c01 = sampleClamped(x0, y1);
            const gdx::Color c11 = sampleClamped(x1, y1);

            const float w00 = (1.0f - fx) * (1.0f - fy);
            const float w10 = fx * (1.0f - fy);
            const float w01 = (1.0f - fx) * fy;
            const float w11 = fx * fy;

            const gdx::Color blended(
                c00.r * w00 + c10.r * w10 + c01.r * w01 + c11.r * w11,
                c00.g * w00 + c10.g * w10 + c01.g * w01 + c11.g * w11,
                c00.b * w00 + c10.b * w10 + c01.b * w01 + c11.b * w11,
                c00.a * w00 + c10.a * w10 + c01.a * w01 + c11.a * w11
            );
            dst.drawPixel(outX, outY, blended);
        }
    }
}

gdx::OrderedMap<char16_t, std::string> buildAllSymbolsMap() {
    gdx::OrderedMap<char16_t, std::string> map;
    map.insertOrAssign(Fonts::turn, "EmojiIcons/Turn");
    map.insertOrAssign(Fonts::strength, "StatIcons/Strength");
    map.insertOrAssign(Fonts::rangedStrength, "StatIcons/RangedStrength");
    map.insertOrAssign(Fonts::range, "StatIcons/Range");
    map.insertOrAssign(Fonts::movement, "StatIcons/Movement");
    map.insertOrAssign(Fonts::production, "EmojiIcons/Production");
    map.insertOrAssign(Fonts::gold, "EmojiIcons/Gold");
    map.insertOrAssign(Fonts::food, "EmojiIcons/Food");
    map.insertOrAssign(Fonts::science, "EmojiIcons/Science");
    map.insertOrAssign(Fonts::culture, "EmojiIcons/Culture");
    map.insertOrAssign(Fonts::happiness, "EmojiIcons/Happiness");
    map.insertOrAssign(Fonts::faith, "EmojiIcons/Faith");
    map.insertOrAssign(Fonts::greatArtist, "EmojiIcons/Great Artist");
    map.insertOrAssign(Fonts::greatEngineer, "EmojiIcons/Great Engineer");
    map.insertOrAssign(Fonts::greatGeneral, "EmojiIcons/Great General");
    map.insertOrAssign(Fonts::greatMerchant, "EmojiIcons/Great Merchant");
    map.insertOrAssign(Fonts::greatScientist, "EmojiIcons/Great Scientist");
    map.insertOrAssign(Fonts::death, "EmojiIcons/Death");
    map.insertOrAssign(Fonts::automate, "EmojiIcons/Automate");
    map.insertOrAssign(Fonts::infinity, "EmojiIcons/Infinity");
    map.insertOrAssign(Fonts::clock, "EmojiIcons/SortedByTime");
    map.insertOrAssign(Fonts::star, "EmojiIcons/Star");
    map.insertOrAssign(Fonts::status, "EmojiIcons/SortedByStatus");
    map.insertOrAssign(Fonts::sortUpArrow, "EmojiIcons/SortedAscending");
    map.insertOrAssign(Fonts::sortDownArrow, "EmojiIcons/SortedDescending");
    map.insertOrAssign(Fonts::rightArrow, "EmojiIcons/RightArrow");
    map.insertOrAssign(Fonts::pencil, "OtherIcons/Pencil");

    // MayaCalendar.allSymbols (23 entries: tun, katun, baktun, and digits 0..19 at U+2170..U+2183)
    map.insertOrAssign(static_cast<char16_t>(0x0DB8U), "MayaCalendar/Tun");
    map.insertOrAssign(static_cast<char16_t>(0x0DB9U), "MayaCalendar/Katun");
    map.insertOrAssign(static_cast<char16_t>(0x0DBAU), "MayaCalendar/Baktun");
    for (int digit = 0; digit < 20; ++digit) {
        const char16_t cp = static_cast<char16_t>(0x2170U + static_cast<unsigned>(digit));
        map.insertOrAssign(cp, "MayaCalendar/" + std::to_string(digit));
    }
    return map;
}

} // namespace

FontImplementation& Fonts::fontImplementation() {
    std::shared_ptr<FontImplementation> impl = fontImplementationPtr();
    if (!impl) {
        throw std::logic_error("Fonts::fontImplementation has not been initialized");
    }
    return *impl;
}

std::shared_ptr<FontImplementation> Fonts::fontImplementationPtr() {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.implementation;
}

void Fonts::setFontImplementation(std::shared_ptr<FontImplementation> impl) {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.implementation = std::move(impl);
}

bool Fonts::isFontImplementationInitialized() noexcept {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.implementation != nullptr;
}

gdx::BitmapFont& Fonts::font() {
    std::shared_ptr<gdx::BitmapFont> f = fontPtr();
    if (!f) {
        throw std::logic_error("Fonts::font has not been initialized");
    }
    return *f;
}

std::shared_ptr<gdx::BitmapFont> Fonts::fontPtr() {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.activeFont;
}

void Fonts::setFont(std::shared_ptr<gdx::BitmapFont> bitmapFont) {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.activeFont = std::move(bitmapFont);
}

bool Fonts::isFontInitialized() noexcept {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.activeFont != nullptr;
}

void Fonts::resetFont() {
    models::metadata::GameSettings& settings = GUI::getSettings();
    FontImplementation& impl = fontImplementation();
    impl.setFontFamily(FontFamilyData(settings.fontFamilyData), settings.getFontSize());
    std::shared_ptr<gdx::BitmapFont> newFont = impl.getBitmapFont();
    if (newFont) {
        newFont->getData().markupEnabled = true;
    }
    setFont(std::move(newFont));
}

gdx::Pixmap Fonts::pixmapFromArgb(int width, int height, std::vector<std::int32_t>& argb) {
    return pixmapFromArgb(width, height, argb.data(), argb.size());
}

gdx::Pixmap Fonts::pixmapFromArgb(int width,
                                  int height,
                                  std::int32_t* argb,
                                  std::size_t count) {
    if (width < 0 || height < 0 ||
        count != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        throw std::invalid_argument("argb pixel array size must equal width * height");
    }

    gdx::Pixmap pixmap(width, height, gdx::Pixmap::Format::RGBA8888);
    for (std::size_t i = 0; i < count; ++i) {
        const std::uint32_t raw = static_cast<std::uint32_t>(argb[i]);
        const std::uint32_t rgba = (raw << 8) | (raw >> 24);
        const std::uint32_t converted = ((rgba & 0xFFU) == 0U) ? 0xFFFFFF00U : rgba;
        argb[i] = static_cast<std::int32_t>(converted);

        const int x = static_cast<int>(i % static_cast<std::size_t>(width));
        const int y = static_cast<int>(i / static_cast<std::size_t>(width));
        pixmap.drawPixel(x, y, gdx::Color(converted));
    }
    return pixmap;
}

std::vector<FontFamilyData> Fonts::getSystemFonts() {
    std::vector<FontFamilyData> fonts = fontImplementation().getSystemFonts();
    models::metadata::LocaleCollator collator = UncivGame::isCurrentInitialized()
        ? UncivGame::current().settings.getCollatorFromLocale()
        : models::metadata::LocaleCollator();
    std::stable_sort(fonts.begin(), fonts.end(),
                     [&collator](const FontFamilyData& a, const FontFamilyData& b) {
                         return collator.compare(a.localName, b.localName) < 0;
                     });
    return fonts;
}

float Fonts::getDescenderHeight(int fontSize) {
    const FontMetricsCommon metrics = fontImplementation().getMetrics();
    const float ratio = metrics.height != 0.0f ? (metrics.descent / metrics.height) : 0.0f;
    // For whatever reason, undershooting the adjustment slightly causes rounding to work better.
    return ratio * static_cast<float>(fontSize) + 2.25f;
}

gdx::Pixmap Fonts::extractPixmapFromTextureRegion(const gdx::TextureRegion& textureRegion) {
    const FontMetricsCommon metrics = fontImplementation().getMetrics();
    const int regionW = textureRegion.getRegionWidth();
    const int regionH = textureRegion.getRegionHeight();
    const int boxHeight = static_cast<int>(std::ceil(metrics.height));
    const int boxWidth = regionH > 0
        ? static_cast<int>(std::ceil(metrics.ascent * static_cast<float>(regionW) /
                                     static_cast<float>(regionH)))
        : 0;

    // In case the region's aspect is not 1:1, scale the rounded-up width back to a height with
    // unrounded aspect ratio (using integer math equivalent to float rounded to closest integer).
    const int drawHeight = regionW > 0
        ? (2 * regionH * boxWidth + 1) / regionW / 2
        : 0;
    // Place region from top of bounding box down.
    // Adding half the descent is empiric - should theoretically be leading only.
    const int drawY = static_cast<int>(std::ceil(metrics.leading + metrics.descent * 0.5f));

    gdx::Pixmap pixmap(boxWidth, boxHeight, gdx::Pixmap::Format::RGBA8888);

    std::shared_ptr<gdx::Texture> tex = textureRegion.getTexture();
    if (!tex || boxWidth <= 0 || boxHeight <= 0 || regionW <= 0 || regionH <= 0) {
        return pixmap;
    }

    std::shared_ptr<const gdx::Pixmap> sourcePixmap;
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getReadonlyPixmap) {
        sourcePixmap = hooks.getReadonlyPixmap(*tex);
    }
    if (!sourcePixmap) {
        if (const auto mipTex = MipmappedFontTexture::findByTexture(tex.get())) {
            sourcePixmap = mipTex->getPagePixmap();
        }
    }

    if (sourcePixmap) {
        drawPixmapBilinear(pixmap,
                           *sourcePixmap,
                           textureRegion.getRegionX(),
                           textureRegion.getRegionY(),
                           regionW,
                           regionH,
                           0,
                           drawY,
                           boxWidth,
                           drawHeight);
    }

    return pixmap;
}

const gdx::OrderedMap<char16_t, std::string>& Fonts::allSymbols() {
    static const gdx::OrderedMap<char16_t, std::string> kAllSymbols = buildAllSymbolsMap();
    return kAllSymbols;
}

void Fonts::setRuntimeHooks(RuntimeHooks hooks) {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.hooks = std::move(hooks);
}

Fonts::RuntimeHooks Fonts::getRuntimeHooks() {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    return st.hooks;
}

void Fonts::resetRuntimeHooks() {
    auto& st = fontsState();
    std::lock_guard<std::mutex> lock(st.mutex);
    st.hooks = RuntimeHooks{};
}

} // namespace unciv::ui::components::fonts
