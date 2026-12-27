#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ui/components/fonts/FontFamilyData.hpp"
#include "unciv/ui/components/fonts/FontImplementation.hpp"
#include "unciv/ui/components/fonts/FontMetricsCommon.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::app::desktop {

/**
 * Font face descriptor mirroring `java.awt.Font` usage in `DesktopFont`.
 */
struct DesktopFontDescriptor {
    std::string fontName;
    std::string family;
    std::string invariantFamily;
    std::string filePath;
    int size = 1;
    bool supportsAllUnicode = false;
    std::vector<std::pair<char32_t, char32_t>> coverageRanges;

    DesktopFontDescriptor deriveFont(float newSize) const;
    int canDisplayUpTo(const std::string& symbolString) const;
    bool canDisplay(char32_t codePoint) const;

    bool operator==(const DesktopFontDescriptor& other) const noexcept {
        return fontName == other.fontName &&
               invariantFamily == other.invariantFamily &&
               filePath == other.filePath &&
               size == other.size;
    }
    bool operator!=(const DesktopFontDescriptor& other) const noexcept {
        return !(*this == other);
    }
};

/**
 * Integer font metrics mirroring `java.awt.FontMetrics` usage in `DesktopFont`.
 */
struct DesktopFontMetrics {
    int ascent = 0;
    int descent = 0;
    int leading = 0;
    int height = 0;
    int fontSize = 0;

    int charWidth(char16_t ch) const;
    int stringWidth(const std::string& text) const;
};

} // namespace unciv::app::desktop

namespace std {
template <>
struct hash<unciv::app::desktop::DesktopFontDescriptor> {
    std::size_t operator()(
        const unciv::app::desktop::DesktopFontDescriptor& font) const noexcept {
        std::size_t h1 = std::hash<std::string>{}(font.fontName);
        std::size_t h2 = std::hash<std::string>{}(font.invariantFamily);
        std::size_t h3 = std::hash<std::string>{}(font.filePath);
        std::size_t h4 = std::hash<int>{}(font.size);
        std::size_t seed = h1;
        seed ^= h2 + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        seed ^= h3 + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        seed ^= h4 + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
        return seed;
    }
};
} // namespace std

namespace unciv::app::desktop {

/**
 * Desktop font discovery, fallback resolution, and glyph rasterization implementation.
 *
 * Scans system font directories (and parses TrueType/OpenType `name` and `cmap` tables),
 * loads mod font files from `UncivGame::current().files->getLocalFile(path)`, caches
 * successful fallback faces, filters CJK locale families, and produces RGBA glyph
 * `gdx::Pixmap` objects through `Fonts::pixmapFromArgb`.
 *
 * Mirrors `com.unciv.app.desktop.DesktopFont` 1:1.
 */
class DesktopFont : public ui::components::fonts::FontImplementation {
public:
    /** Optional hooks for plugging in a native rasterizer (FreeType/CoreText/DirectWrite) or test mocks. */
    struct RuntimeHooks {
        std::function<std::vector<DesktopFontDescriptor>()> enumerateSystemFonts;
        std::function<std::optional<DesktopFontDescriptor>(const std::string& path, int size)>
            createFontFromFile;
        std::function<DesktopFontMetrics(const DesktopFontDescriptor& font)> measureMetrics;
        std::function<std::optional<int>(const DesktopFontDescriptor& font,
                                         const std::string& symbolString)>
            canDisplayUpTo;
        std::function<std::vector<std::int32_t>(const DesktopFontDescriptor& font,
                                                const DesktopFontMetrics& metrics,
                                                const std::string& symbolString,
                                                int width,
                                                int height)>
            rasterizeToArgb;
        std::function<std::string()> getUserLanguage;
    };

    DesktopFont();
    ~DesktopFont() override = default;

    void setFontFamily(const ui::components::fonts::FontFamilyData& fontFamilyData,
                       int size) override;
    int getFontSize() const override;

    gdx::Pixmap getCharPixmap(char16_t ch) override;
    gdx::Pixmap getCharPixmap(const std::string& symbolString) override;

    std::vector<ui::components::fonts::FontFamilyData> getSystemFonts() override;
    ui::components::fonts::FontMetricsCommon getMetrics() const override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    DesktopFontDescriptor createFontFromFile(const std::string& path, int size);
    gdx::Pixmap getCharPixmapCommon(
        const std::string& symbolString,
        const std::function<int(const DesktopFontMetrics&)>& measureWidth);

    DesktopFontMetrics getFontMetrics(const DesktopFontDescriptor& targetFont) const;
    std::pair<DesktopFontDescriptor, DesktopFontMetrics> findFallbackFont(
        const std::string& symbolString);
    const std::vector<DesktopFontDescriptor>& allFontsCache();

    static std::vector<DesktopFontDescriptor> discoverSystemFonts();
    static std::optional<DesktopFontDescriptor> parseFontFileMetadata(const std::string& path);
    static std::vector<std::int32_t> rasterizeGlyphFallback(
        const DesktopFontDescriptor& renderFont,
        const DesktopFontMetrics& renderMetric,
        const std::string& symbolString,
        int width,
        int height);

    DesktopFontDescriptor font_;
    DesktopFontMetrics metric_;

    std::optional<std::vector<DesktopFontDescriptor>> allFontsCache_;
    gdx::OrderedMap<DesktopFontDescriptor,
                    std::pair<DesktopFontDescriptor, DesktopFontMetrics>>
        successfulFallbackFonts_;
    mutable std::mutex mutex_;
};

} // namespace unciv::app::desktop
