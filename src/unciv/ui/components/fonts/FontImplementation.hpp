#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "unciv/ui/components/fonts/FontFamilyData.hpp"
#include "unciv/ui/components/fonts/FontMetricsCommon.hpp"
#include "unciv/ui/components/fonts/ModFonts.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::components::fonts {

/**
 * Platform-specific font rasterization and enumeration interface.
 *
 * Mirrors com.unciv.ui.components.fonts.FontImplementation 1:1.
 */
class FontImplementation {
public:
    virtual ~FontImplementation() = default;

    /**
     * Start font setup alongside atlas loading. Call the returned function before building the skin.
     * Launches setup on Concurrency::run and returns a waiter that joins the background job.
     */
    virtual std::function<void()> startFontSetup(std::function<void()> setup);

    virtual void setFontFamily(const FontFamilyData& fontFamilyData, int size) = 0;
    virtual int getFontSize() const = 0;

    /**
     * Two getCharPixmap overloads exist so platforms can keep exact char-width metrics for
     * single BMP code units while supporting multi-codepoint diacritic clusters via symbolString.
     */
    virtual gdx::Pixmap getCharPixmap(char16_t ch);
    virtual gdx::Pixmap getCharPixmap(const std::string& symbolString) = 0;

    /** Returns available system font families on this platform. */
    virtual std::vector<FontFamilyData> getSystemFonts() = 0;

    /** Default scanner delegating to ModFonts::scan(modsDir). */
    virtual void getModFonts(const gdx::FileHandle& modsDir, const ModFonts::Emitter& emit);
    virtual std::vector<FontFamilyData> getModFonts(const gdx::FileHandle& modsDir);

    /**
     * Builds a BitmapFont backed by NativeBitmapFontData(this).
     * Mirrors FontImplementation.getBitmapFont() default implementation.
     */
    virtual std::shared_ptr<gdx::BitmapFont> getBitmapFont();

    virtual FontMetricsCommon getMetrics() const = 0;
};

} // namespace unciv::ui::components::fonts
