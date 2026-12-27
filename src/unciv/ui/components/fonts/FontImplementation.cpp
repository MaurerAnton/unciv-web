#include "unciv/ui/components/fonts/FontImplementation.hpp"

#include "unciv/ui/components/fonts/NativeBitmapFontData.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdint>
#include <utility>

namespace unciv::ui::components::fonts {

namespace {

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

} // namespace

std::function<void()> FontImplementation::startFontSetup(std::function<void()> setup) {
    const utils::Job job = utils::Concurrency::run([fn = std::move(setup)]() {
        if (fn) {
            fn();
        }
    });
    return [job]() {
        utils::Concurrency::runBlocking([job]() {
            job.join();
        });
    };
}

gdx::Pixmap FontImplementation::getCharPixmap(char16_t ch) {
    return getCharPixmap(utf16CharToUtf8(ch));
}

void FontImplementation::getModFonts(const gdx::FileHandle& modsDir,
                                     const ModFonts::Emitter& emit) {
    ModFonts::scan(modsDir, emit);
}

std::vector<FontFamilyData> FontImplementation::getModFonts(const gdx::FileHandle& modsDir) {
    return ModFonts::scan(modsDir);
}

std::shared_ptr<gdx::BitmapFont> FontImplementation::getBitmapFont() {
    auto fontData = std::make_shared<NativeBitmapFontData>(*this);
    auto font = std::make_shared<gdx::BitmapFont>(static_cast<float>(getFontSize()));
    auto& data = font->getData();
    data.lineHeight = fontData->lineHeight;
    data.capHeight = fontData->capHeight;
    data.ascent = fontData->ascent;
    data.descent = fontData->descent;
    data.scaleX = fontData->scaleX;
    data.scaleY = fontData->scaleY;
    data.markupEnabled = fontData->markupEnabled;
    NativeBitmapFontData::attachFontData(font, std::move(fontData));
    return font;
}

} // namespace unciv::ui::components::fonts
