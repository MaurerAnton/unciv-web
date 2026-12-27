#include "unciv/ui/components/fonts/NativeBitmapFontData.hpp"

#include "unciv/Constants.hpp"
#include "unciv/ui/components/fonts/DiacriticSupport.hpp"
#include "unciv/ui/components/fonts/FontRulesetIcons.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::fonts {

namespace {

std::mutex& nativeFontHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NativeBitmapFontData::RuntimeHooks& nativeFontHooksSlot() {
    static NativeBitmapFontData::RuntimeHooks hooks;
    return hooks;
}

std::mutex& attachedFontDataMutex() {
    static std::mutex mtx;
    return mtx;
}

std::unordered_map<const gdx::BitmapFont*,
                   std::pair<std::weak_ptr<gdx::BitmapFont>, std::shared_ptr<NativeBitmapFontData>>>&
attachedFontDataRegistry() {
    static std::unordered_map<
        const gdx::BitmapFont*,
        std::pair<std::weak_ptr<gdx::BitmapFont>, std::shared_ptr<NativeBitmapFontData>>> reg;
    return reg;
}

void pruneExpiredFontDataLocked() {
    auto& reg = attachedFontDataRegistry();
    for (auto it = reg.begin(); it != reg.end();) {
        if (it->second.first.expired()) {
            it = reg.erase(it);
        } else {
            ++it;
        }
    }
}

// Which follower characters receive how much kerning relative to relativeKerning.
constexpr std::array<std::pair<char16_t, float>, 4> kKerningMap = {{
    {u'A', 1.0f},
    {u'T', 0.6f},
    {u'V', 1.0f},
    {u'Y', 1.2f}
}};

std::u16string decodeUtf8ToUtf16(const std::string& utf8) {
    std::u16string out;
    out.reserve(utf8.size());
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char b0 = static_cast<unsigned char>(utf8[i]);
        char32_t cp = 0;
        if (b0 < 0x80U) {
            cp = static_cast<char32_t>(b0);
            ++i;
        } else if ((b0 & 0xE0U) == 0xC0U && i + 1 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x1FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU);
            i += 2;
        } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 2]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x0FU) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 2]) & 0x3FU);
            i += 3;
        } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < utf8.size() &&
                   (static_cast<unsigned char>(utf8[i + 1]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 2]) & 0xC0U) == 0x80U &&
                   (static_cast<unsigned char>(utf8[i + 3]) & 0xC0U) == 0x80U) {
            cp = (static_cast<char32_t>(b0 & 0x07U) << 18) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 1]) & 0x3FU) << 12) |
                 (static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 2]) & 0x3FU) << 6) |
                 static_cast<char32_t>(static_cast<unsigned char>(utf8[i + 3]) & 0x3FU);
            i += 4;
        } else {
            cp = static_cast<char32_t>(b0);
            ++i;
        }

        if (cp <= 0xFFFFU) {
            out.push_back(static_cast<char16_t>(cp));
        } else if (cp <= 0x10FFFFU) {
            const char32_t v = cp - 0x10000U;
            out.push_back(static_cast<char16_t>(0xD800U + (v >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00U + (v & 0x3FFU)));
        }
    }
    return out;
}

} // namespace

// ============================================================================
// FontPixmapPacker (GuillotineStrategy)
// ============================================================================

FontPixmapPacker::FontPixmapPacker(int pageWidth,
                                   int pageHeight,
                                   gdx::Pixmap::Format pageFormat,
                                   int padding,
                                   bool duplicateBorder)
    : pageWidth_(std::max(1, pageWidth)),
      pageHeight_(std::max(1, pageHeight)),
      pageFormat_(pageFormat),
      padding_(std::max(0, padding)),
      duplicateBorder_(duplicateBorder) {}

FontPixmapPacker::Page& FontPixmapPacker::addNewPage() {
    Page page;
    page.pixmap = std::make_shared<gdx::Pixmap>(pageWidth_, pageHeight_, pageFormat_);
    page.pixmap->setColor(transparentColor_);
    page.pixmap->fill();

    page.root = std::make_unique<Page::Node>();
    page.root->rect = gdx::Rectangle(
        static_cast<float>(padding_),
        static_cast<float>(padding_),
        static_cast<float>(std::max(0, pageWidth_ - padding_ * 2)),
        static_cast<float>(std::max(0, pageHeight_ - padding_ * 2)));

    pages_.push_back(std::move(page));
    return pages_.back();
}

FontPixmapPacker::Page::Node* FontPixmapPacker::insertGuillotine(Page::Node* node,
                                                                 const gdx::Rectangle& rect) {
    if (!node) {
        return nullptr;
    }
    if (!node->full && node->leftChild && node->rightChild) {
        Page::Node* newNode = insertGuillotine(node->leftChild.get(), rect);
        if (newNode == nullptr) {
            newNode = insertGuillotine(node->rightChild.get(), rect);
        }
        return newNode;
    }

    if (node->full) {
        return nullptr;
    }
    if (node->rect.width == rect.width && node->rect.height == rect.height) {
        return node;
    }
    if (node->rect.width < rect.width || node->rect.height < rect.height) {
        return nullptr;
    }

    node->leftChild = std::make_unique<Page::Node>();
    node->rightChild = std::make_unique<Page::Node>();

    const int deltaWidth = static_cast<int>(node->rect.width) - static_cast<int>(rect.width);
    const int deltaHeight = static_cast<int>(node->rect.height) - static_cast<int>(rect.height);

    if (deltaWidth > deltaHeight) {
        node->leftChild->rect.x = node->rect.x;
        node->leftChild->rect.y = node->rect.y;
        node->leftChild->rect.width = rect.width;
        node->leftChild->rect.height = node->rect.height;

        node->rightChild->rect.x = node->rect.x + rect.width;
        node->rightChild->rect.y = node->rect.y;
        node->rightChild->rect.width = node->rect.width - rect.width;
        node->rightChild->rect.height = node->rect.height;
    } else {
        node->leftChild->rect.x = node->rect.x;
        node->leftChild->rect.y = node->rect.y;
        node->leftChild->rect.width = node->rect.width;
        node->leftChild->rect.height = rect.height;

        node->rightChild->rect.x = node->rect.x;
        node->rightChild->rect.y = node->rect.y + rect.height;
        node->rightChild->rect.width = node->rect.width;
        node->rightChild->rect.height = node->rect.height - rect.height;
    }

    return insertGuillotine(node->leftChild.get(), rect);
}

void FontPixmapPacker::blitToPage(gdx::Pixmap& pagePixmap,
                                  const gdx::Pixmap& image,
                                  int dstX,
                                  int dstY) const {
    const int w = image.getWidth();
    const int h = image.getHeight();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            pagePixmap.drawPixel(dstX + x, dstY + y, image.getPixel(x, y));
        }
    }
    if (duplicateBorder_ && w > 0 && h > 0) {
        for (int x = 0; x < w; ++x) {
            pagePixmap.drawPixel(dstX + x, dstY - 1, image.getPixel(x, 0));
            pagePixmap.drawPixel(dstX + x, dstY + h, image.getPixel(x, h - 1));
        }
        for (int y = 0; y < h; ++y) {
            pagePixmap.drawPixel(dstX - 1, dstY + y, image.getPixel(0, y));
            pagePixmap.drawPixel(dstX + w, dstY + y, image.getPixel(w - 1, y));
        }
    }
}

gdx::Rectangle FontPixmapPacker::pack(const gdx::Pixmap& image) {
    return pack("", image);
}

gdx::Rectangle FontPixmapPacker::pack(const std::string& name, const gdx::Pixmap& image) {
    const int borderPixels = padding_ + (duplicateBorder_ ? 1 : 0);
    const int imgW = image.getWidth();
    const int imgH = image.getHeight();

    // GuillotineStrategy packs with padded dimensions (width + padding, height + padding).
    gdx::Rectangle rect(0.0f, 0.0f,
                        static_cast<float>(imgW + padding_),
                        static_cast<float>(imgH + padding_));

    const int maxW = pageWidth_ - padding_ * 2;
    const int maxH = pageHeight_ - padding_ * 2;
    if (static_cast<int>(rect.width) > maxW || static_cast<int>(rect.height) > maxH) {
        if (imgW > pageWidth_ || imgH > pageHeight_) {
            throw std::runtime_error("Image does not fit within FontPixmapPacker page dimensions");
        }
    }

    if (pages_.empty()) {
        addNewPage();
    }

    // GuillotineStrategy matches LibGDX: always try the last page first, then allocate a new page.
    Page* targetPage = &pages_.back();
    Page::Node* node = insertGuillotine(targetPage->root.get(), rect);
    if (node == nullptr) {
        targetPage = &addNewPage();
        node = insertGuillotine(targetPage->root.get(), rect);
        if (node == nullptr) {
            throw std::runtime_error("Image does not fit within a fresh FontPixmapPacker page");
        }
    }

    node->full = true;
    gdx::Rectangle placed(node->rect.x,
                          node->rect.y,
                          static_cast<float>(imgW),
                          static_cast<float>(imgH));
    (void)borderPixels;

    const int dstX = static_cast<int>(placed.x);
    const int dstY = static_cast<int>(placed.y);
    if (targetPage->pixmap) {
        blitToPage(*targetPage->pixmap, image, dstX, dstY);
    }
    if (!name.empty()) {
        targetPage->rects[name] = placed;
    }
    return placed;
}

void FontPixmapPacker::dispose() {
    for (auto& page : pages_) {
        if (page.pixmap) {
            page.pixmap->dispose();
        }
    }
    pages_.clear();
}

// ============================================================================
// NativeBitmapFontData
// ============================================================================

NativeBitmapFontData::NativeBitmapFontData(FontImplementation& fontImplementation)
    : fontImplementation_(fontImplementation),
      packer_(1024, 1024, gdx::Pixmap::Format::RGBA8888, 16, false) {
    // Set general font data.
    flipped = false;
    lineHeight = static_cast<float>(fontImplementation_.getFontSize());
    capHeight = lineHeight;
    ascent = -lineHeight;
    down = -lineHeight;

    // Only use the packer for CPU images and glyph placement. Our textures handle
    // incremental uploads and defer mipmap regeneration until drawing.
    packer_.setPackToTexture(false);
    gdx::Color transparentWhite = gdx::Color::WHITE;
    transparentWhite.a = 0.0f;
    packer_.setTransparentColor(transparentWhite);

    // Generate initial texture regions (if any pages exist yet).
    updateTextureRegions();

    // Set space glyph.
    BitmapGlyph* spaceGlyph = getGlyph(u' ');
    spaceXadvance = spaceGlyph != nullptr ? static_cast<float>(spaceGlyph->xadvance) : 0.0f;

    setScale(static_cast<float>(Constants::defaultFontSize) / Fonts::ORIGINAL_FONT_SIZE);
}

NativeBitmapFontData::~NativeBitmapFontData() {
    dispose();
}

BitmapGlyph* NativeBitmapFontData::findCachedGlyph(char16_t ch) const {
    const auto it = glyphs_.find(static_cast<int>(static_cast<std::uint16_t>(ch)));
    return it != glyphs_.end() ? it->second.get() : nullptr;
}

BitmapGlyph* NativeBitmapFontData::getGlyph(char16_t ch) {
    if (BitmapGlyph* existing = findCachedGlyph(ch)) {
        return existing;
    }
    return createAndCacheGlyph(ch);
}

std::vector<BitmapGlyph*> NativeBitmapFontData::getGlyphs(const std::string& text) {
    const std::u16string units = decodeUtf8ToUtf16(text);
    std::vector<BitmapGlyph*> out;
    out.reserve(units.size());
    for (const char16_t ch : units) {
        out.push_back(getGlyph(ch));
    }
    return out;
}

BitmapGlyph* NativeBitmapFontData::createAndCacheGlyph(char16_t ch) {
    gdx::Pixmap charPixmap = getPixmapFromChar(ch);

    BitmapGlyph glyph;
    const int chCode = static_cast<int>(static_cast<std::uint16_t>(ch));
    glyph.id = chCode;
    glyph.width = charPixmap.getWidth();
    glyph.height = charPixmap.getHeight();
    glyph.xadvance = glyph.width;

    // Check alpha to guess whether this is a round icon.
    // Needs to be done before disposing charPixmap, and we want to do that soon.
    const bool isFontRulesetIcon =
        chCode >= FontRulesetIcons::UNUSED_CHARACTER_CODES_START &&
        ch <= DiacriticSupport::getCurrentFreeCode();
    const bool assumeRoundIcon =
        isFontRulesetIcon && guessIsRoundSurroundedByTransparency(charPixmap);

    const gdx::Rectangle rect = packer_.pack(charPixmap);
    glyph.page = static_cast<int>(packer_.getPages().size()) - 1; // Always packed into the last page.
    glyph.srcX = static_cast<int>(rect.x);
    glyph.srcY = static_cast<int>(rect.y);

    if (isFontRulesetIcon) {
        setRulesetIconGeometry(glyph, assumeRoundIcon);
    }

    // If a page was added, create a new texture region for the incrementally added glyph.
    if (static_cast<int>(regions.size()) <= glyph.page) {
        updateTextureRegions();
    } else {
        auto tex = regions[static_cast<std::size_t>(glyph.page)].getTexture();
        if (auto* mipTex = MipmappedFontTexture::findByTexture(tex.get())) {
            mipTex->uploadGlyph(charPixmap, glyph.srcX, glyph.srcY);
        }
    }
    charPixmap.dispose();

    setGlyphRegion(glyph, regions[static_cast<std::size_t>(glyph.page)]);
    setGlyph(chCode, std::move(glyph));

    return findCachedGlyph(ch);
}

bool NativeBitmapFontData::guessIsRoundSurroundedByTransparency(const gdx::Pixmap& pixmap) {
    const int width = pixmap.getWidth();
    const int height = pixmap.getHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }
    // If a pixel near the center is opaque...
    const int nearCenterOffset = static_cast<int>(static_cast<float>(width) * nearCenterRelativeOffset);
    if ((pixmap.getPixel(nearCenterOffset, nearCenterOffset).rgba8888() & alphaChannelMask) == 0U) {
        return false;
    }
    // ...and one near a corner is transparent...
    const int nearCornerOffset = static_cast<int>(static_cast<float>(width) * nearCornerRelativeOffset);
    return (pixmap.getPixel(nearCornerOffset, nearCornerOffset).rgba8888() & alphaChannelMask) == 0U;
    // ...then assume it is a circular icon surrounded by transparency - for kerning.
}

void NativeBitmapFontData::setRulesetIconGeometry(BitmapGlyph& glyph, bool assumeRoundIcon) {
    // This is a Ruleset object icon - first avoid "gluing" them to the next char.
    // Ends up 2px for default font scale, 1px for min, 3px for max.
    glyph.xadvance += static_cast<int>(std::lround(static_cast<float>(glyph.width) * relativeAdvanceExtra));

    if (!assumeRoundIcon) {
        return;
    }

    // If we guessed it is round, apply kerning for the most conspicuous combos.
    // Ends up -3px for default font scale, -2px for minimum, -4px for max.
    const float defaultKerning = static_cast<float>(glyph.width) * relativeKerning;
    for (const auto& [followerChar, factor] : kKerningMap) {
        glyph.setKerning(
            static_cast<int>(static_cast<std::uint16_t>(followerChar)),
            static_cast<int>(std::lround(defaultKerning * factor)));
    }
}

gdx::Pixmap NativeBitmapFontData::getPixmapForTextureName(const std::string& regionName) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getDrawableRegion) {
        if (const auto region = hooks.getDrawableRegion(regionName); region.has_value()) {
            return Fonts::extractPixmapFromTextureRegion(*region);
        }
    }
    return gdx::Pixmap(0, 0, gdx::Pixmap::Format::RGBA8888);
}

gdx::Pixmap NativeBitmapFontData::getPixmapFromChar(char16_t ch) {
    const auto& symbols = Fonts::allSymbols();
    if (const std::string* textureName = symbols.getPtr(ch)) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.imageExists && hooks.imageExists(*textureName)) {
            return getPixmapForTextureName(*textureName);
        }
    }

    const auto& actorMap = FontRulesetIcons::charToRulesetImageActor();
    if (const auto it = actorMap.find(ch); it != actorMap.end() && it->second != nullptr) {
        try {
            // This sometimes fails on GL ES with an incomplete framebuffer attachment; fall back to empty space.
            return FontRulesetIcons::getPixmapFromActor(*it->second);
        } catch (...) {
            return gdx::Pixmap(0, 0, gdx::Pixmap::Format::RGBA8888); // Empty space
        }
    }

    if (DiacriticSupport::isEmpty()) {
        return fontImplementation_.getCharPixmap(ch);
    }
    return fontImplementation_.getCharPixmap(DiacriticSupport::getStringFor(ch));
}

void NativeBitmapFontData::updateTextureRegions() {
    auto& pages = packer_.getPages();
    while (regions.size() < pages.size()) {
        auto texture = std::make_shared<MipmappedFontTexture>(pages[regions.size()].pixmap);
        texture->setFilter(minFilter_, magFilter_);
        regions.emplace_back(std::move(texture));
    }
}

void NativeBitmapFontData::setGlyphRegion(BitmapGlyph& glyph,
                                          const gdx::TextureRegion& region) const {
    auto tex = region.getTexture();
    const float invTexWidth = (tex && tex->getWidth() > 0)
        ? (1.0f / static_cast<float>(tex->getWidth()))
        : 0.0f;
    const float invTexHeight = (tex && tex->getHeight() > 0)
        ? (1.0f / static_cast<float>(tex->getHeight()))
        : 0.0f;

    const float u = static_cast<float>(region.getRegionX() + glyph.srcX) * invTexWidth;
    const float v = static_cast<float>(region.getRegionY() + glyph.srcY) * invTexHeight;
    const float u2 =
        static_cast<float>(region.getRegionX() + glyph.srcX + glyph.width) * invTexWidth;
    const float v2 =
        static_cast<float>(region.getRegionY() + glyph.srcY + glyph.height) * invTexHeight;

    glyph.u = u;
    glyph.u2 = u2;
    if (flipped) {
        glyph.v = v;
        glyph.v2 = v2;
    } else {
        glyph.v2 = v;
        glyph.v = v2;
    }
}

void NativeBitmapFontData::setGlyph(int chCode, BitmapGlyph glyph) {
    glyphs_[chCode] = std::make_unique<BitmapGlyph>(std::move(glyph));
}

void NativeBitmapFontData::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;

    // Mipmapped textures own their CPU pages, just like PixmapPacker's textures.
    // Calling packer_.dispose() for those pages would dispose their pixmaps twice,
    // since the packer itself has no reference to our custom textures.
    for (auto& region : regions) {
        if (auto tex = region.getTexture()) {
            if (auto* mipTex = MipmappedFontTexture::findByTexture(tex.get())) {
                mipTex->dispose();
            } else {
                tex->dispose();
            }
        }
    }
    regions.clear();
}

void NativeBitmapFontData::attachFontData(const std::shared_ptr<gdx::BitmapFont>& font,
                                          std::shared_ptr<NativeBitmapFontData> data) {
    if (!font) {
        return;
    }
    std::lock_guard<std::mutex> lock(attachedFontDataMutex());
    pruneExpiredFontDataLocked();
    if (!data) {
        attachedFontDataRegistry().erase(font.get());
        return;
    }
    attachedFontDataRegistry()[font.get()] = {std::weak_ptr<gdx::BitmapFont>(font), std::move(data)};
}

std::shared_ptr<NativeBitmapFontData> NativeBitmapFontData::getAttachedFontData(
    const gdx::BitmapFont* font) {
    if (!font) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(attachedFontDataMutex());
    auto& reg = attachedFontDataRegistry();
    const auto it = reg.find(font);
    if (it == reg.end()) {
        return nullptr;
    }
    if (it->second.first.expired()) {
        reg.erase(it);
        return nullptr;
    }
    return it->second.second;
}

void NativeBitmapFontData::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(nativeFontHooksMutex());
    nativeFontHooksSlot() = std::move(hooks);
}

NativeBitmapFontData::RuntimeHooks NativeBitmapFontData::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nativeFontHooksMutex());
    return nativeFontHooksSlot();
}

void NativeBitmapFontData::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nativeFontHooksMutex());
    nativeFontHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::components::fonts
