#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/components/fonts/FontFamilyData.hpp"
#include "unciv/ui/components/fonts/FontImplementation.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::components::fonts {

/**
 * The global "Font manager".
 *
 * - Holds the active global BitmapFont (font()) and platform FontImplementation.
 * - Provides ARGB -> RGBA pixmap conversion preserving white RGB on transparent pixels for clean mipmaps.
 * - Extracts scaled glyph Pixmaps from TextureRegions for emoji/stat symbols.
 * - Declares all Unicode symbol constants and the complete allSymbols texture path map
 *   (including all 23 MayaCalendar symbols).
 *
 * Mirrors com.unciv.ui.components.fonts.Fonts 1:1.
 */
class Fonts {
public:
    /**
     * Runtime hooks decoupling Fonts::extractPixmapFromTextureRegion from texture-backed CPU
     * pixmap extraction (mirroring TextureData.getReadonlyPixmap()).
     */
    struct RuntimeHooks {
        /**
         * Returns a CPU-readable Pixmap for [texture] if available, mirroring
         * `textureRegion.texture.textureData.getReadonlyPixmap()`.
         */
        std::function<std::shared_ptr<const gdx::Pixmap>(const gdx::Texture& texture)>
            getReadonlyPixmap;
    };

    /**
     * All text is originally rendered in one size, and then scaled to fit the size needed.
     * That renders each character only once and lets custom emoji textures stay a single size.
     */
    static constexpr float ORIGINAL_FONT_SIZE = 100.0f;
    static constexpr const char* DEFAULT_FONT_FAMILY = "";

    //region Symbols added to font from atlas textures (char16_t codepoints + UTF-8 literals)
    static constexpr char16_t turn = static_cast<char16_t>(0x23F3U);            // U+23F3 'hourglass'
    static constexpr char16_t strength = static_cast<char16_t>(0x2020U);        // U+2020 'dagger'
    static constexpr char16_t rangedStrength = static_cast<char16_t>(0x2021U);  // U+2021 'double dagger'
    static constexpr char16_t movement = static_cast<char16_t>(0x27A1U);        // U+27A1 'black rightwards arrow'
    static constexpr char16_t range = static_cast<char16_t>(0x2026U);           // U+2026 'horizontal ellipsis'
    static constexpr char16_t health = static_cast<char16_t>(0x2661U);          // U+2661 'white heart suit'
    static constexpr char16_t production = static_cast<char16_t>(0x2699U);      // U+2699 'gear'
    static constexpr char16_t gold = static_cast<char16_t>(0x00A4U);            // U+00A4 'currency sign'
    static constexpr char16_t food = static_cast<char16_t>(0x2042U);            // U+2042 'asterism'
    static constexpr char16_t science = static_cast<char16_t>(0x237EU);         // U+237E 'bell symbol'
    static constexpr char16_t culture = static_cast<char16_t>(0x266AU);         // U+266A 'eighth note'
    static constexpr char16_t happiness = static_cast<char16_t>(0x2323U);       // U+2323 'smile'
    static constexpr char16_t faith = static_cast<char16_t>(0x262EU);           // U+262E 'peace symbol'
    static constexpr char16_t greatArtist = static_cast<char16_t>(0x266CU);     // U+266C 'sixteenth note'
    static constexpr char16_t greatEngineer = static_cast<char16_t>(0x2692U);   // U+2692 'hammer'
    static constexpr char16_t greatGeneral = static_cast<char16_t>(0x26E4U);    // U+26E4 'pentagram'
    static constexpr char16_t greatMerchant = static_cast<char16_t>(0x2696U);   // U+2696 'scale'
    static constexpr char16_t greatScientist = static_cast<char16_t>(0x269BU);  // U+269B 'atom'
    static constexpr char16_t death = static_cast<char16_t>(0x2620U);           // U+2620 'skull and crossbones'
    static constexpr char16_t automate = static_cast<char16_t>(0x26CFU);        // U+26CF 'pick'
    static constexpr char16_t pencil = static_cast<char16_t>(0x270FU);          // U+270F 'pencil'

    // Symbols that can be optionally added to the font from atlas textures
    // (a mod can override these, otherwise the font supplies the glyph)
    static constexpr char16_t infinity = static_cast<char16_t>(0x221EU);        // U+221E
    static constexpr char16_t clock = static_cast<char16_t>(0x231AU);           // U+231A 'watch'
    static constexpr char16_t star = static_cast<char16_t>(0x272FU);            // U+272F 'pinwheel star'
    static constexpr char16_t status = static_cast<char16_t>(0x25C9U);          // U+25C9 'fisheye'
    static constexpr char16_t sortUpArrow = static_cast<char16_t>(0x2191U);     // U+2191 'upwards arrow'
    static constexpr char16_t sortDownArrow = static_cast<char16_t>(0x2193U);   // U+2193 'downwards arrow'
    static constexpr char16_t rightArrow = static_cast<char16_t>(0x2192U);      // U+2192 'rightwards arrow'

    // UTF-8 encoded string constants for convenient concatenation into std::string UI labels.
    static constexpr const char* turnStr = "\xE2\x8F\xB3";
    static constexpr const char* strengthStr = "\xE2\x80\xA0";
    static constexpr const char* rangedStrengthStr = "\xE2\x80\xA1";
    static constexpr const char* movementStr = "\xE2\x9E\xA1";
    static constexpr const char* rangeStr = "\xE2\x80\xA6";
    static constexpr const char* healthStr = "\xE2\x99\xA1";
    static constexpr const char* productionStr = "\xE2\x9A\x99";
    static constexpr const char* goldStr = "\xC2\xA4";
    static constexpr const char* foodStr = "\xE2\x81\x82";
    static constexpr const char* scienceStr = "\xE2\x8D\xBE";
    static constexpr const char* cultureStr = "\xE2\x99\xAA";
    static constexpr const char* happinessStr = "\xE2\x8C\xA3";
    static constexpr const char* faithStr = "\xE2\x98\xAE";
    static constexpr const char* greatArtistStr = "\xE2\x99\xAC";
    static constexpr const char* greatEngineerStr = "\xE2\x9A\x92";
    static constexpr const char* greatGeneralStr = "\xE2\x9B\xA4";
    static constexpr const char* greatMerchantStr = "\xE2\x9A\x96";
    static constexpr const char* greatScientistStr = "\xE2\x9A\x9B";
    static constexpr const char* deathStr = "\xE2\x98\xA0";
    static constexpr const char* automateStr = "\xE2\x9B\x8F";
    static constexpr const char* pencilStr = "\xE2\x9C\x8F";
    static constexpr const char* infinityStr = "\xE2\x88\x9E";
    static constexpr const char* clockStr = "\xE2\x8C\x9A";
    static constexpr const char* starStr = "\xE2\x9C\xAF";
    static constexpr const char* statusStr = "\xE2\x97\x89";
    static constexpr const char* sortUpArrowStr = "\xE2\x86\x91";
    static constexpr const char* sortDownArrowStr = "\xE2\x86\x93";
    static constexpr const char* rightArrowStr = "\xE2\x86\x92";
    //endregion

    /** Global platform FontImplementation accessor (mirrors lateinit var fontImplementation). */
    static FontImplementation& fontImplementation();
    static std::shared_ptr<FontImplementation> fontImplementationPtr();
    static void setFontImplementation(std::shared_ptr<FontImplementation> impl);
    static bool isFontImplementationInitialized() noexcept;

    /** Global active BitmapFont accessor (mirrors lateinit var font). */
    static gdx::BitmapFont& font();
    static std::shared_ptr<gdx::BitmapFont> fontPtr();
    static void setFont(std::shared_ptr<gdx::BitmapFont> bitmapFont);
    static bool isFontInitialized() noexcept;

    /**
     * Resets all cached font data in Fonts.
     * Do not call from normal code - reset the Skin instead (`BaseScreen::setSkin()`).
     */
    static void resetFont();

    /**
     * Creates an RGBA font pixmap from row-major ARGB pixels, converting [argb] in place.
     * Transparent pixels keep white RGB (0xFFFFFF00) so mipmap filtering does not darken glyph edges.
     */
    static gdx::Pixmap pixmapFromArgb(int width, int height, std::vector<std::int32_t>& argb);
    static gdx::Pixmap pixmapFromArgb(int width, int height, std::int32_t* argb, std::size_t count);

    /**
     * Returns system font families sorted by localName using the active locale collator.
     */
    static std::vector<FontFamilyData> getSystemFonts();

    /**
     * Helper for v-centering the text of Icon - Label type components.
     * Estimates the vertical shift needed to align the baseline-to-ascent center.
     */
    static float getDescenderHeight(int fontSize);

    /**
     * Turns a TextureRegion into a scaled Pixmap sized to the active font metrics.
     * Uses bilinear scaling mirroring LibGDX Pixmap.drawPixmap(..., filter = BiLinear).
     */
    static gdx::Pixmap extractPixmapFromTextureRegion(const gdx::TextureRegion& textureRegion);

    /**
     * Map of Unicode BMP codepoints to atlas texture paths (including MayaCalendar symbols).
     * These will be injected into the font if the texture is available.
     */
    static const gdx::OrderedMap<char16_t, std::string>& allSymbols();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::components::fonts
