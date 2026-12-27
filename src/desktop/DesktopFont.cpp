#include "desktop/DesktopFont.hpp"

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/utils/PlatformSpecific.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace unciv::app::desktop {

namespace {

namespace fs = std::filesystem;

std::mutex& desktopFontHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DesktopFont::RuntimeHooks& desktopFontHooksSlot() {
    static DesktopFont::RuntimeHooks hooks;
    return hooks;
}

// Decodes UTF-8 string into Unicode code points.
std::vector<char32_t> decodeUtf8CodePoints(const std::string& text) {
    std::vector<char32_t> cps;
    const std::size_t n = text.size();
    std::size_t i = 0;
    while (i < n) {
        const auto b0 = static_cast<unsigned char>(text[i]);
        if (b0 < 0x80U) {
            cps.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xE0U) == 0xC0U && i + 1 < n) {
            const auto b1 = static_cast<unsigned char>(text[i + 1]);
            cps.push_back(static_cast<char32_t>(((b0 & 0x1FU) << 6) | (b1 & 0x3FU)));
            i += 2;
        } else if ((b0 & 0xF0U) == 0xE0U && i + 2 < n) {
            const auto b1 = static_cast<unsigned char>(text[i + 1]);
            const auto b2 = static_cast<unsigned char>(text[i + 2]);
            cps.push_back(static_cast<char32_t>(
                ((b0 & 0x0FU) << 12) | ((b1 & 0x3FU) << 6) | (b2 & 0x3FU)));
            i += 3;
        } else if ((b0 & 0xF8U) == 0xF0U && i + 3 < n) {
            const auto b1 = static_cast<unsigned char>(text[i + 1]);
            const auto b2 = static_cast<unsigned char>(text[i + 2]);
            const auto b3 = static_cast<unsigned char>(text[i + 3]);
            cps.push_back(static_cast<char32_t>(
                ((b0 & 0x07U) << 18) | ((b1 & 0x3FU) << 12) |
                ((b2 & 0x3FU) << 6) | (b3 & 0x3FU)));
            i += 4;
        } else {
            cps.push_back(static_cast<char32_t>(0xFFFDU));
            ++i;
        }
    }
    return cps;
}

std::string utf16CharToUtf8(char16_t ch) {
    const std::uint32_t cp = static_cast<std::uint16_t>(ch);
    std::string out;
    if (cp < 0x80U) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800U) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
    return out;
}

bool isWideCodePoint(char32_t cp) noexcept {
    return (cp >= 0x1100U && cp <= 0x115FU) ||
           (cp >= 0x2E80U && cp <= 0xA4CFU) ||
           (cp >= 0xAC00U && cp <= 0xD7A3U) ||
           (cp >= 0xF900U && cp <= 0xFAFFU) ||
           (cp >= 0xFE10U && cp <= 0xFE6FU) ||
           (cp >= 0xFF00U && cp <= 0xFF60U) ||
           (cp >= 0x20000U && cp <= 0x2FFFDU);
}

bool isCombiningMark(char32_t cp) noexcept {
    return (cp >= 0x0300U && cp <= 0x036FU) ||
           (cp >= 0x1AB0U && cp <= 0x1AFFU) ||
           (cp >= 0x1DC0U && cp <= 0x1DFFU) ||
           (cp >= 0x20D0U && cp <= 0x20FFU) ||
           (cp >= 0xFE20U && cp <= 0xFE2FU);
}

int measureCodePointAdvance(char32_t cp, int fontSize) noexcept {
    if (fontSize <= 0) {
        return 0;
    }
    if (cp < 0x20U || cp == 0x7FU || isCombiningMark(cp)) {
        return 0;
    }
    if (cp == U' ') {
        return std::max(1, static_cast<int>(std::lround(fontSize * 0.28)));
    }
    if (cp == U'i' || cp == U'l' || cp == U'I' || cp == U'!' || cp == U'.' ||
        cp == U',' || cp == U':' || cp == U';' || cp == U'\'' || cp == U'|') {
        return std::max(1, static_cast<int>(std::lround(fontSize * 0.30)));
    }
    if (cp == U'm' || cp == U'M' || cp == U'w' || cp == U'W') {
        return std::max(1, static_cast<int>(std::lround(fontSize * 0.80)));
    }
    if (isWideCodePoint(cp)) {
        return std::max(1, fontSize);
    }
    return std::max(1, static_cast<int>(std::lround(fontSize * 0.56)));
}

std::uint16_t readBe16(const std::vector<std::uint8_t>& buf, std::size_t off) noexcept {
    if (off + 2 > buf.size()) {
        return 0;
    }
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(buf[off]) << 8) | buf[off + 1]);
}

std::uint32_t readBe32(const std::vector<std::uint8_t>& buf, std::size_t off) noexcept {
    if (off + 4 > buf.size()) {
        return 0;
    }
    return (static_cast<std::uint32_t>(buf[off]) << 24) |
           (static_cast<std::uint32_t>(buf[off + 1]) << 16) |
           (static_cast<std::uint32_t>(buf[off + 2]) << 8) |
           static_cast<std::uint32_t>(buf[off + 3]);
}

std::string decodeUtf16Be(const std::vector<std::uint8_t>& buf,
                          std::size_t off,
                          std::size_t byteLen) {
    std::string out;
    if (off + byteLen > buf.size()) {
        return out;
    }
    for (std::size_t i = 0; i + 1 < byteLen; i += 2) {
        const std::uint16_t unit = readBe16(buf, off + i);
        out += utf16CharToUtf8(static_cast<char16_t>(unit));
    }
    return out;
}

std::vector<std::pair<char32_t, char32_t>> mergeRanges(
    std::vector<std::pair<char32_t, char32_t>> ranges) {
    if (ranges.empty()) {
        return ranges;
    }
    std::sort(ranges.begin(), ranges.end());
    std::vector<std::pair<char32_t, char32_t>> merged;
    merged.push_back(ranges[0]);
    for (std::size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first <= merged.back().second + 1) {
            merged.back().second = std::max(merged.back().second, ranges[i].second);
        } else {
            merged.push_back(ranges[i]);
        }
    }
    return merged;
}

// Compact 5x7 uppercase/ASCII bitmap patterns for legible built-in headless rasterization.
// Each character is 7 rows of 5 bits (MSB on the left, bits 4..0).
std::array<std::uint8_t, 7> asciiGlyph5x7(char32_t cp) noexcept {
    switch (cp) {
        case U' ': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        case U'!': return {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04};
        case U'"': return {0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00};
        case U'#': return {0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00};
        case U'$': return {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04};
        case U'%': return {0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03};
        case U'&': return {0x08, 0x14, 0x14, 0x08, 0x15, 0x12, 0x0D};
        case U'\'': return {0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
        case U'(': return {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02};
        case U')': return {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08};
        case U'*': return {0x00, 0x0A, 0x04, 0x1F, 0x04, 0x0A, 0x00};
        case U'+': return {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00};
        case U',': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x08};
        case U'-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
        case U'.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04};
        case U'/': return {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10};
        case U'0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
        case U'1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
        case U'2': return {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F};
        case U'3': return {0x1F, 0x02, 0x04, 0x06, 0x01, 0x11, 0x0E};
        case U'4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
        case U'5': return {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E};
        case U'6': return {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E};
        case U'7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
        case U'8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
        case U'9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C};
        case U':': return {0x00, 0x00, 0x04, 0x00, 0x04, 0x00, 0x00};
        case U';': return {0x00, 0x00, 0x04, 0x00, 0x04, 0x04, 0x08};
        case U'<': return {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02};
        case U'=': return {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00};
        case U'>': return {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08};
        case U'?': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};
        case U'@': return {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E};
        case U'A': case U'a': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case U'B': case U'b': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
        case U'C': case U'c': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
        case U'D': case U'd': return {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C};
        case U'E': case U'e': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
        case U'F': case U'f': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
        case U'G': case U'g': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
        case U'H': case U'h': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case U'I': case U'i': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
        case U'J': case U'j': return {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C};
        case U'K': case U'k': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
        case U'L': case U'l': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
        case U'M': case U'm': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
        case U'N': case U'n': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
        case U'O': case U'o': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case U'P': case U'p': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
        case U'Q': case U'q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
        case U'R': case U'r': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
        case U'S': case U's': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
        case U'T': case U't': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
        case U'U': case U'u': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case U'V': case U'v': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
        case U'W': case U'w': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11};
        case U'X': case U'x': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
        case U'Y': case U'y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
        case U'Z': case U'z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
        case U'[': return {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E};
        case U'\\': return {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01};
        case U']': return {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E};
        case U'^': return {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00};
        case U'_': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F};
        case U'{': return {0x02, 0x04, 0x04, 0x08, 0x04, 0x04, 0x02};
        case U'|': return {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
        case U'}': return {0x08, 0x04, 0x04, 0x02, 0x04, 0x04, 0x08};
        case U'~': return {0x00, 0x00, 0x08, 0x15, 0x02, 0x00, 0x00};
        default:   return {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F};
    }
}

DesktopFontDescriptor makeBuiltinLogicalFont(const std::string& name, int size) {
    DesktopFontDescriptor desc;
    desc.fontName = name;
    desc.family = name;
    desc.invariantFamily = name;
    desc.size = size;
    desc.supportsAllUnicode = true;
    return desc;
}

} // namespace

// ============================================================================
// DesktopFontDescriptor & DesktopFontMetrics
// ============================================================================

DesktopFontDescriptor DesktopFontDescriptor::deriveFont(float newSize) const {
    DesktopFontDescriptor copy = *this;
    copy.size = std::max(1, static_cast<int>(std::lround(newSize)));
    return copy;
}

bool DesktopFontDescriptor::canDisplay(char32_t codePoint) const {
    if (supportsAllUnicode) {
        return true;
    }
    if (coverageRanges.empty()) {
        return codePoint >= 0x20U && codePoint <= 0xFFFFU;
    }
    auto it = std::upper_bound(
        coverageRanges.begin(),
        coverageRanges.end(),
        codePoint,
        [](char32_t cp, const std::pair<char32_t, char32_t>& range) {
            return cp < range.first;
        });
    if (it == coverageRanges.begin()) {
        return false;
    }
    --it;
    return codePoint >= it->first && codePoint <= it->second;
}

int DesktopFontDescriptor::canDisplayUpTo(const std::string& symbolString) const {
    const DesktopFont::RuntimeHooks hooks = DesktopFont::getRuntimeHooks();
    if (hooks.canDisplayUpTo) {
        if (const auto custom = hooks.canDisplayUpTo(*this, symbolString)) {
            return *custom;
        }
    }
    const std::vector<char32_t> cps = decodeUtf8CodePoints(symbolString);
    for (std::size_t i = 0; i < cps.size(); ++i) {
        if (cps[i] < 0x20U) {
            continue;
        }
        if (!canDisplay(cps[i])) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int DesktopFontMetrics::charWidth(char16_t ch) const {
    return measureCodePointAdvance(static_cast<char32_t>(static_cast<std::uint16_t>(ch)),
                                   fontSize);
}

int DesktopFontMetrics::stringWidth(const std::string& text) const {
    int total = 0;
    for (const char32_t cp : decodeUtf8CodePoints(text)) {
        total += measureCodePointAdvance(cp, fontSize);
    }
    return total;
}

// ============================================================================
// DesktopFont
// ============================================================================

void DesktopFont::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(desktopFontHooksMutex());
    desktopFontHooksSlot() = std::move(hooks);
}

DesktopFont::RuntimeHooks DesktopFont::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(desktopFontHooksMutex());
    return desktopFontHooksSlot();
}

void DesktopFont::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(desktopFontHooksMutex());
    desktopFontHooksSlot() = RuntimeHooks{};
}

DesktopFont::DesktopFont() {
    font_ = makeBuiltinLogicalFont(ui::components::fonts::Fonts::DEFAULT_FONT_FAMILY,
                                   static_cast<int>(ui::components::fonts::Fonts::ORIGINAL_FONT_SIZE));
    metric_ = getFontMetrics(font_);
}

void DesktopFont::setFontFamily(const ui::components::fonts::FontFamilyData& fontFamilyData,
                                int size) {
    std::lock_guard<std::mutex> lock(mutex_);
    const int effectiveSize = std::max(1, size);

    if (fontFamilyData.filePath.has_value() && !fontFamilyData.filePath->empty()) {
        // Mod font
        font_ = createFontFromFile(*fontFamilyData.filePath, effectiveSize);
    } else {
        // System font
        const std::vector<DesktopFontDescriptor>& fonts = allFontsCache();
        bool found = false;
        for (const DesktopFontDescriptor& candidate : fonts) {
            if (candidate.invariantFamily == fontFamilyData.invariantName ||
                candidate.family == fontFamilyData.invariantName ||
                candidate.fontName == fontFamilyData.invariantName) {
                font_ = candidate.deriveFont(static_cast<float>(effectiveSize));
                found = true;
                break;
            }
        }
        if (!found) {
            font_ = makeBuiltinLogicalFont(fontFamilyData.invariantName, effectiveSize);
            if (!fontFamilyData.localName.empty()) {
                font_.family = fontFamilyData.localName;
            }
        }
    }

    metric_ = getFontMetrics(font_);
    successfulFallbackFonts_.clear();
}

DesktopFontDescriptor DesktopFont::createFontFromFile(const std::string& path, int size) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createFontFromFile) {
        try {
            if (auto custom = hooks.createFontFromFile(path, size)) {
                return *custom;
            }
        } catch (...) {
            // Fall through to default font fallback below.
        }
    }

    try {
        gdx::FileHandle fontHandle;
        if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
            fontHandle = UncivGame::current().files->getLocalFile(path);
        } else {
            fontHandle = gdx::Gdx::files().local(path);
        }

        const std::string resolved = fontHandle.resolvedPath().string();
        if (auto parsed = parseFontFileMetadata(resolved)) {
            DesktopFontDescriptor sized = parsed->deriveFont(static_cast<float>(size));
            // Register font in the local font cache (mirrors GraphicsEnvironment.registerFont).
            if (allFontsCache_.has_value()) {
                allFontsCache_->push_back(*parsed);
            }
            return sized;
        }
    } catch (...) {
        // Fallback to default if loading/parsing fails.
    }

    return makeBuiltinLogicalFont(ui::components::fonts::Fonts::DEFAULT_FONT_FAMILY, size);
}

int DesktopFont::getFontSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return font_.size;
}

gdx::Pixmap DesktopFont::getCharPixmap(char16_t ch) {
    return getCharPixmapCommon(utf16CharToUtf8(ch),
                               [ch](const DesktopFontMetrics& m) { return m.charWidth(ch); });
}

gdx::Pixmap DesktopFont::getCharPixmap(const std::string& symbolString) {
    return getCharPixmapCommon(
        symbolString,
        [&symbolString](const DesktopFontMetrics& m) { return m.stringWidth(symbolString); });
}

gdx::Pixmap DesktopFont::getCharPixmapCommon(
    const std::string& symbolString,
    const std::function<int(const DesktopFontMetrics&)>& measureWidth) {
    std::lock_guard<std::mutex> lock(mutex_);

    DesktopFontDescriptor renderFont;
    DesktopFontMetrics renderMetric;
    if (font_.canDisplayUpTo(symbolString) == -1) {
        renderFont = font_;
        renderMetric = metric_;
    } else {
        auto fallback = findFallbackFont(symbolString);
        renderFont = std::move(fallback.first);
        renderMetric = fallback.second;
    }

    int width = measureWidth(renderMetric);
    int height = renderMetric.height;
    if (width <= 0) {
        // Happens e.g. for the Tab character.
        height = std::max(1, renderFont.size);
        width = height;
    }
    if (height <= 0) {
        height = std::max(1, renderFont.size);
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    std::vector<std::int32_t> argb;
    if (hooks.rasterizeToArgb) {
        argb = hooks.rasterizeToArgb(renderFont, renderMetric, symbolString, width, height);
    }
    if (argb.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        argb = rasterizeGlyphFallback(renderFont, renderMetric, symbolString, width, height);
    }

    return ui::components::fonts::Fonts::pixmapFromArgb(width, height, argb);
}

DesktopFontMetrics DesktopFont::getFontMetrics(const DesktopFontDescriptor& targetFont) const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.measureMetrics) {
        return hooks.measureMetrics(targetFont);
    }

    const int sz = std::max(1, targetFont.size);
    DesktopFontMetrics m;
    m.fontSize = sz;
    m.ascent = std::max(1, static_cast<int>(std::lround(sz * 0.80)));
    m.descent = std::max(1, static_cast<int>(std::lround(sz * 0.20)));
    m.leading = std::max(0, static_cast<int>(std::lround(sz * 0.05)));
    m.height = m.ascent + m.descent + m.leading;
    return m;
}

std::pair<DesktopFontDescriptor, DesktopFontMetrics> DesktopFont::findFallbackFont(
    const std::string& symbolString) {
    // Check already-successful fallback fonts first, preserving insertion order.
    for (const auto& [baseFont, cachedPair] : successfulFallbackFonts_) {
        if (baseFont.canDisplayUpTo(symbolString) == -1) {
            return cachedPair;
        }
    }

    // Search remaining system fonts in allFontsCache.
    const std::vector<DesktopFontDescriptor>& fonts = allFontsCache();
    for (const DesktopFontDescriptor& candidate : fonts) {
        if (successfulFallbackFonts_.contains(candidate)) {
            continue;
        }
        if (candidate.canDisplayUpTo(symbolString) != -1) {
            continue;
        }
        DesktopFontDescriptor sizedFont = candidate.deriveFont(static_cast<float>(font_.size));
        DesktopFontMetrics sizedMetrics = getFontMetrics(sizedFont);
        auto entry = std::make_pair(std::move(sizedFont), sizedMetrics);
        successfulFallbackFonts_.insertOrAssign(candidate, entry);
        return entry;
    }

    // No fallback found, use configured font anyway.
    return {font_, metric_};
}

const std::vector<DesktopFontDescriptor>& DesktopFont::allFontsCache() {
    if (!allFontsCache_.has_value()) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.enumerateSystemFonts) {
            allFontsCache_ = hooks.enumerateSystemFonts();
        } else {
            allFontsCache_ = discoverSystemFonts();
        }
    }
    return *allFontsCache_;
}

std::vector<ui::components::fonts::FontFamilyData> DesktopFont::getSystemFonts() {
    std::lock_guard<std::mutex> lock(mutex_);

    const RuntimeHooks hooks = getRuntimeHooks();
    std::string userLang = hooks.getUserLanguage
        ? hooks.getUserLanguage()
        : utils::PlatformLocale::getDefault().language;
    const std::string cjkLanguage = " CJK " + gdx::str::toUpper(userLang);

    std::vector<ui::components::fonts::FontFamilyData> result;
    std::unordered_set<std::string> seenInvariant;

    const std::vector<DesktopFontDescriptor>& fonts = allFontsCache();
    for (const DesktopFontDescriptor& f : fonts) {
        if (gdx::str::contains(f.fontName, " CJK ") &&
            !gdx::str::contains(f.fontName, cjkLanguage)) {
            continue;
        }
        const std::string& invariant = f.invariantFamily.empty() ? f.family : f.invariantFamily;
        if (seenInvariant.insert(invariant).second) {
            result.emplace_back(f.family, invariant);
        }
    }

    return result;
}

ui::components::fonts::FontMetricsCommon DesktopFont::getMetrics() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ui::components::fonts::FontMetricsCommon(
        static_cast<float>(metric_.ascent),
        static_cast<float>(metric_.descent),
        static_cast<float>(metric_.height),
        static_cast<float>(metric_.leading));
}

std::optional<DesktopFontDescriptor> DesktopFont::parseFontFileMetadata(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff fileSize = in.tellg();
    if (fileSize < 12) {
        return std::nullopt;
    }
    // Cap header/table scan at 8 MB to stay fast and memory-safe.
    const std::size_t readSize =
        static_cast<std::size_t>(std::min<std::streamoff>(fileSize, 8LL * 1024LL * 1024LL));
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> data(readSize);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(readSize))) {
        return std::nullopt;
    }

    std::size_t sfntOffset = 0;
    const std::uint32_t tag = readBe32(data, 0);
    if (tag == 0x74746366U) { // 'ttcf' TrueType collection -> inspect first face.
        if (data.size() < 16) {
            return std::nullopt;
        }
        sfntOffset = readBe32(data, 12);
    } else if (tag != 0x00010000U && tag != 0x4F54544FU && tag != 0x74727565U) {
        // Not TTF (0x00010000 / 'true') or OTF ('OTTO').
        return std::nullopt;
    }

    if (sfntOffset + 12 > data.size()) {
        return std::nullopt;
    }
    const std::uint16_t numTables = readBe16(data, sfntOffset + 4);
    std::size_t nameTableOff = 0;
    std::size_t nameTableLen = 0;
    std::size_t cmapTableOff = 0;
    std::size_t cmapTableLen = 0;

    for (std::uint16_t t = 0; t < numTables; ++t) {
        const std::size_t rec = sfntOffset + 12 + static_cast<std::size_t>(t) * 16;
        if (rec + 16 > data.size()) {
            break;
        }
        const std::uint32_t tableTag = readBe32(data, rec);
        const std::uint32_t off = readBe32(data, rec + 8);
        const std::uint32_t len = readBe32(data, rec + 12);
        if (tableTag == 0x6E616D65U) { // 'name'
            nameTableOff = off;
            nameTableLen = len;
        } else if (tableTag == 0x636D6170U) { // 'cmap'
            cmapTableOff = off;
            cmapTableLen = len;
        }
    }

    std::string familyName;
    std::string fullName;

    if (nameTableOff > 0 && nameTableOff + 6 <= data.size() &&
        nameTableOff + nameTableLen <= data.size()) {
        const std::uint16_t count = readBe16(data, nameTableOff + 2);
        const std::uint16_t stringOffset = readBe16(data, nameTableOff + 4);
        const std::size_t storageBase = nameTableOff + stringOffset;

        for (std::uint16_t i = 0; i < count; ++i) {
            const std::size_t rec = nameTableOff + 6 + static_cast<std::size_t>(i) * 12;
            if (rec + 12 > data.size()) {
                break;
            }
            const std::uint16_t platformId = readBe16(data, rec);
            const std::uint16_t encodingId = readBe16(data, rec + 2);
            const std::uint16_t nameId = readBe16(data, rec + 6);
            const std::uint16_t strLen = readBe16(data, rec + 8);
            const std::uint16_t strOff = readBe16(data, rec + 10);

            if (nameId != 1 && nameId != 4) {
                continue;
            }
            const std::size_t absOff = storageBase + strOff;
            if (absOff + strLen > data.size()) {
                continue;
            }

            std::string decoded;
            if (platformId == 3 || platformId == 0) {
                decoded = decodeUtf16Be(data, absOff, strLen);
            } else if (platformId == 1 && encodingId == 0) {
                decoded.assign(reinterpret_cast<const char*>(data.data() + absOff), strLen);
            }
            decoded = gdx::str::trim(decoded);
            if (decoded.empty()) {
                continue;
            }
            if (nameId == 1 && familyName.empty()) {
                familyName = decoded;
            } else if (nameId == 4 && fullName.empty()) {
                fullName = decoded;
            }
        }
    }

    if (familyName.empty()) {
        familyName = fs::path(path).stem().string();
    }
    if (fullName.empty()) {
        fullName = familyName;
    }

    std::vector<std::pair<char32_t, char32_t>> ranges;
    if (cmapTableOff > 0 && cmapTableOff + 4 <= data.size() &&
        cmapTableOff + cmapTableLen <= data.size()) {
        const std::uint16_t subtables = readBe16(data, cmapTableOff + 2);
        for (std::uint16_t i = 0; i < subtables; ++i) {
            const std::size_t rec = cmapTableOff + 4 + static_cast<std::size_t>(i) * 8;
            if (rec + 8 > data.size()) {
                break;
            }
            const std::uint32_t subOff = readBe32(data, rec + 4);
            const std::size_t absSub = cmapTableOff + subOff;
            if (absSub + 4 > data.size()) {
                continue;
            }
            const std::uint16_t format = readBe16(data, absSub);
            if (format == 4 && absSub + 14 <= data.size()) {
                const std::uint16_t segCountX2 = readBe16(data, absSub + 6);
                const std::size_t segCount = segCountX2 / 2;
                const std::size_t endCodesOff = absSub + 14;
                const std::size_t startCodesOff = endCodesOff + segCountX2 + 2;
                if (startCodesOff + segCountX2 <= data.size()) {
                    for (std::size_t s = 0; s < segCount; ++s) {
                        const char32_t startCp = readBe16(data, startCodesOff + s * 2);
                        const char32_t endCp = readBe16(data, endCodesOff + s * 2);
                        if (startCp == 0xFFFFU && endCp == 0xFFFFU) {
                            continue;
                        }
                        if (startCp <= endCp) {
                            ranges.emplace_back(startCp, endCp);
                        }
                    }
                }
            } else if (format == 12 && absSub + 16 <= data.size()) {
                const std::uint32_t numGroups = readBe32(data, absSub + 12);
                const std::size_t groupsOff = absSub + 16;
                for (std::uint32_t g = 0; g < numGroups; ++g) {
                    const std::size_t gOff = groupsOff + static_cast<std::size_t>(g) * 12;
                    if (gOff + 12 > data.size()) {
                        break;
                    }
                    const char32_t startCp = readBe32(data, gOff);
                    const char32_t endCp = readBe32(data, gOff + 4);
                    if (startCp <= endCp) {
                        ranges.emplace_back(startCp, endCp);
                    }
                }
            }
        }
    }

    DesktopFontDescriptor desc;
    desc.fontName = fullName;
    desc.family = familyName;
    desc.invariantFamily = familyName;
    desc.filePath = path;
    desc.size = 1;
    desc.coverageRanges = mergeRanges(std::move(ranges));
    desc.supportsAllUnicode = desc.coverageRanges.empty();
    return desc;
}

std::vector<DesktopFontDescriptor> DesktopFont::discoverSystemFonts() {
    std::vector<DesktopFontDescriptor> fonts;
    std::vector<fs::path> searchDirs;

#if defined(_WIN32)
    if (const char* winDir = std::getenv("WINDIR")) {
        searchDirs.emplace_back(fs::path(winDir) / "Fonts");
    } else {
        searchDirs.emplace_back("C:/Windows/Fonts");
    }
    if (const char* localAppData = std::getenv("LOCALAPPDATA")) {
        searchDirs.emplace_back(fs::path(localAppData) / "Microsoft" / "Windows" / "Fonts");
    }
#elif defined(__APPLE__)
    searchDirs.emplace_back("/System/Library/Fonts");
    searchDirs.emplace_back("/Library/Fonts");
    if (const char* home = std::getenv("HOME")) {
        searchDirs.emplace_back(fs::path(home) / "Library" / "Fonts");
    }
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
    searchDirs.emplace_back("/usr/share/fonts");
    searchDirs.emplace_back("/usr/local/share/fonts");
    if (const char* home = std::getenv("HOME")) {
        searchDirs.emplace_back(fs::path(home) / ".local" / "share" / "fonts");
        searchDirs.emplace_back(fs::path(home) / ".fonts");
    }
#endif

    std::error_code ec;
    for (const fs::path& dir : searchDirs) {
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
            continue;
        }
        fs::recursive_directory_iterator it(
            dir, fs::directory_options::skip_permission_denied, ec);
        fs::recursive_directory_iterator end;
        for (; it != end && !ec; it.increment(ec)) {
            if (!it->is_regular_file(ec)) {
                continue;
            }
            const std::string ext = gdx::str::toLower(it->path().extension().string());
            if (ext != ".ttf" && ext != ".otf" && ext != ".ttc") {
                continue;
            }
            if (auto parsed = parseFontFileMetadata(it->path().string())) {
                fonts.push_back(std::move(*parsed));
            }
        }
    }

    // Always include standard Java/desktop logical fallback families at size 1.
    const std::array<const char*, 4> logicalFamilies = {
        "SansSerif", "Serif", "Monospaced", "Dialog"};
    for (const char* fam : logicalFamilies) {
        fonts.push_back(makeBuiltinLogicalFont(fam, 1));
    }

    return fonts;
}

std::vector<std::int32_t> DesktopFont::rasterizeGlyphFallback(
    const DesktopFontDescriptor& renderFont,
    const DesktopFontMetrics& renderMetric,
    const std::string& symbolString,
    int width,
    int height) {
    (void)renderFont;
    std::vector<std::int32_t> argb(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);

    const std::vector<char32_t> cps = decodeUtf8CodePoints(symbolString);
    if (cps.empty()) {
        return argb;
    }

    const int baselineY = std::clamp(renderMetric.leading + renderMetric.ascent, 1, height);
    const int glyphTop = std::max(0, renderMetric.leading);
    const int glyphHeight = std::max(1, baselineY - glyphTop);

    int cursorX = 0;
    for (const char32_t cp : cps) {
        const int advance = measureCodePointAdvance(cp, renderMetric.fontSize);
        if (advance <= 0) {
            continue;
        }
        const std::array<std::uint8_t, 7> pattern = asciiGlyph5x7(cp);
        const int drawW = std::max(1, advance - 1);

        for (int py = 0; py < glyphHeight; ++py) {
            const int dstY = glyphTop + py;
            if (dstY < 0 || dstY >= height) {
                continue;
            }
            const int srcRow = std::clamp((py * 7) / glyphHeight, 0, 6);
            const std::uint8_t rowBits = pattern[static_cast<std::size_t>(srcRow)];

            for (int px = 0; px < drawW; ++px) {
                const int dstX = cursorX + px;
                if (dstX < 0 || dstX >= width) {
                    continue;
                }
                const int srcCol = std::clamp((px * 5) / drawW, 0, 4);
                const bool lit = ((rowBits >> (4 - srcCol)) & 1U) != 0U;
                if (lit) {
                    // White ARGB pixel (0xFFFFFFFF); converted to RGBA by Fonts::pixmapFromArgb.
                    argb[static_cast<std::size_t>(dstY) * static_cast<std::size_t>(width) +
                         static_cast<std::size_t>(dstX)] = static_cast<std::int32_t>(0xFFFFFFFFU);
                }
            }
        }
        cursorX += advance;
    }

    return argb;
}

} // namespace unciv::app::desktop
