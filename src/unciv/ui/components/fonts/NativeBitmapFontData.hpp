#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "unciv/ui/components/fonts/FontImplementation.hpp"
#include "unciv/ui/components/fonts/MipmappedFontTexture.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::ui::components::fonts {

/**
 * Glyph metadata mirroring com.badlogic.gdx.graphics.g2d.BitmapFont.Glyph.
 */
struct BitmapGlyph {
    int id = 0;
    int srcX = 0;
    int srcY = 0;
    int width = 0;
    int height = 0;
    float u = 0.0f;
    float v = 0.0f;
    float u2 = 0.0f;
    float v2 = 0.0f;
    int xoffset = 0;
    int yoffset = 0;
    int xadvance = 0;
    int page = 0;
    bool fixedWidth = false;

    /** Sparse kerning table mapping follower char codepoint -> horizontal kerning delta (px). */
    std::unordered_map<int, int> kerning;

    int getKerning(int ch) const noexcept {
        const auto it = kerning.find(ch);
        return it != kerning.end() ? it->second : 0;
    }

    void setKerning(int ch, int value) {
        kerning[ch] = value;
    }
};

/**
 * Guillotine bin-packing atlas packer mirroring com.badlogic.gdx.graphics.g2d.PixmapPacker
 * with PixmapPacker.GuillotineStrategy for dynamic font glyph caching.
 */
class FontPixmapPacker {
public:
    struct Page {
        std::shared_ptr<gdx::Pixmap> pixmap;
        std::unordered_map<std::string, gdx::Rectangle> rects;

        struct Node {
            gdx::Rectangle rect;
            bool full = false;
            std::unique_ptr<Node> leftChild;
            std::unique_ptr<Node> rightChild;
        };

        std::unique_ptr<Node> root;
    };

    FontPixmapPacker(int pageWidth,
                     int pageHeight,
                     gdx::Pixmap::Format pageFormat,
                     int padding,
                     bool duplicateBorder);

    /** Packs [image] into an existing or newly created page and returns its placement rect. */
    gdx::Rectangle pack(const gdx::Pixmap& image);
    gdx::Rectangle pack(const std::string& name, const gdx::Pixmap& image);

    /** Disposes all page pixmaps owned by this packer. */
    void dispose();

    int getPageWidth() const noexcept { return pageWidth_; }
    int getPageHeight() const noexcept { return pageHeight_; }
    gdx::Pixmap::Format getPageFormat() const noexcept { return pageFormat_; }
    int getPadding() const noexcept { return padding_; }
    bool getDuplicateBorder() const noexcept { return duplicateBorder_; }

    bool getPackToTexture() const noexcept { return packToTexture_; }
    void setPackToTexture(bool value) noexcept { packToTexture_ = value; }

    gdx::Color& getTransparentColor() noexcept { return transparentColor_; }
    const gdx::Color& getTransparentColor() const noexcept { return transparentColor_; }
    void setTransparentColor(const gdx::Color& color) noexcept { transparentColor_ = color; }

    const std::vector<Page>& getPages() const noexcept { return pages_; }
    std::vector<Page>& getPages() noexcept { return pages_; }

private:
    Page& addNewPage();
    Page::Node* insertGuillotine(Page::Node* node, const gdx::Rectangle& rect);
    void blitToPage(gdx::Pixmap& pagePixmap, const gdx::Pixmap& image, int dstX, int dstY) const;

    int pageWidth_ = 1024;
    int pageHeight_ = 1024;
    gdx::Pixmap::Format pageFormat_ = gdx::Pixmap::Format::RGBA8888;
    int padding_ = 16;
    bool duplicateBorder_ = false;
    bool packToTexture_ = false;
    gdx::Color transparentColor_ = gdx::Color::CLEAR;
    std::vector<Page> pages_;
};

/**
 * Dynamic native BitmapFontData implementation loosely based on LibGDX FreeTypeBitmapFontData.
 *
 * Lazily rasterizes glyphs on demand from:
 *  1. Texture atlas symbols in Fonts::allSymbols() via ImageGetter
 *  2. Prebuilt Scene2D Actors in FontRulesetIcons::charToRulesetImageActor()
 *  3. Platform FontImplementation (with DiacriticSupport fake-alphabet expansion)
 *
 * Packs glyphs into 1024x1024 MipmappedFontTexture pages with 16px mipmap padding and
 * applies empirical ruleset-icon kerning for circular icons.
 *
 * Mirrors com.unciv.ui.components.fonts.NativeBitmapFontData 1:1.
 */
class NativeBitmapFontData : public gdx::BitmapFont::Data {
public:
    /**
     * Runtime callbacks decoupling NativeBitmapFontData from not-yet-translated ImageGetter.
     */
    struct RuntimeHooks {
        /** Mirrors ImageGetter.imageExists(textureName). */
        std::function<bool(const std::string& textureName)> imageExists;

        /** Mirrors ImageGetter.getDrawable(regionName).region. */
        std::function<std::optional<gdx::TextureRegion>(const std::string& regionName)>
            getDrawableRegion;
    };

    /** Additional BitmapFontData layout metrics mirrored from LibGDX BitmapFont.BitmapFontData. */
    bool flipped = false;
    float down = 0.0f;
    float spaceXadvance = 0.0f;

    /** Atlas page TextureRegions backed by MipmappedFontTexture instances. */
    std::vector<gdx::TextureRegion> regions;

    explicit NativeBitmapFontData(FontImplementation& fontImplementation);
    virtual ~NativeBitmapFontData();

    NativeBitmapFontData(const NativeBitmapFontData&) = delete;
    NativeBitmapFontData& operator=(const NativeBitmapFontData&) = delete;

    /**
     * Returns the cached glyph for [ch], creating, packing, uploading, and caching it on demand.
     * Mirrors `override fun getGlyph(ch: Char): BitmapFont.Glyph`.
     */
    BitmapGlyph* getGlyph(char16_t ch);

    /** Lookup without creation (mirrors super.getGlyph(ch) in LibGDX BitmapFontData). */
    BitmapGlyph* findCachedGlyph(char16_t ch) const;

    /**
     * Populates a vector of glyphs for a UTF-8 or UTF-16 string slice (mirroring
     * BitmapFontData.getGlyphs(...) usage in tests and GlyphLayout).
     */
    std::vector<BitmapGlyph*> getGlyphs(const std::string& text);

    /** Sets UV coordinates on [glyph] from atlas [region] (mirrors BitmapFontData.setGlyphRegion). */
    void setGlyphRegion(BitmapGlyph& glyph, const gdx::TextureRegion& region) const;

    /** Inserts [glyph] into the glyph cache table (mirrors BitmapFontData.setGlyph). */
    void setGlyph(int chCode, BitmapGlyph glyph);

    /** Disposes all MipmappedFontTexture pages (and their owned CPU pixmaps). */
    void dispose();

    /** Associates a NativeBitmapFontData instance with its owning BitmapFont. */
    static void attachFontData(const std::shared_ptr<gdx::BitmapFont>& font,
                               std::shared_ptr<NativeBitmapFontData> data);
    static std::shared_ptr<NativeBitmapFontData> getAttachedFontData(
        const gdx::BitmapFont* font);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** How to get the alpha channel in an RGBA8888 pixel integer - it is the LSB. */
    static constexpr std::uint32_t alphaChannelMask = 255U;
    /** Where to test circle for transparency: (1 - PI/4) / 2 ~= 0.1073. */
    static constexpr float nearCornerRelativeOffset = 0.1f;
    /** Where to test circle for opacity: arbitrary choice just off-center. */
    static constexpr float nearCenterRelativeOffset = 0.4f;
    /** Width multiplier to get extra advance after a ruleset icon, empiric. */
    static constexpr float relativeAdvanceExtra = 0.039f;
    /** Multiplier to get default kerning between a ruleset icon and 'open' characters. */
    static constexpr float relativeKerning = -0.055f;

    BitmapGlyph* createAndCacheGlyph(char16_t ch);
    static bool guessIsRoundSurroundedByTransparency(const gdx::Pixmap& pixmap);
    static void setRulesetIconGeometry(BitmapGlyph& glyph, bool assumeRoundIcon);
    gdx::Pixmap getPixmapForTextureName(const std::string& regionName);
    gdx::Pixmap getPixmapFromChar(char16_t ch);
    void updateTextureRegions();

    FontImplementation& fontImplementation_;
    FontPixmapPacker packer_;

    // Trilinear minification smooths both within and between mip levels. Magnification
    // must use a non-mipmap filter, since mip levels only help when shrinking text.
    gdx::Texture::TextureFilter minFilter_ = gdx::Texture::TextureFilter::MipMapLinearLinear;
    gdx::Texture::TextureFilter magFilter_ = gdx::Texture::TextureFilter::Linear;

    std::unordered_map<int, std::unique_ptr<BitmapGlyph>> glyphs_;
    bool disposed_ = false;
};

} // namespace unciv::ui::components::fonts
