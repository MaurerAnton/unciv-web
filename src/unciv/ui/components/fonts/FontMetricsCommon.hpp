#pragma once

#include <string>

namespace unciv::ui::components::fonts {

/**
 * Implementations of FontImplementation use different platform font metrics (AWT or Android.Paint
 * upstream; FreeType/CoreText/DirectWrite/Canvas on native and web targets).
 *
 * This abstraction provides vertical positioning metrics used by FontRulesetIcons::getPixmapFromActor,
 * Fonts::getDescenderHeight, and Fonts::extractPixmapFromTextureRegion.
 *
 * Mirrors com.unciv.ui.components.fonts.FontMetricsCommon 1:1.
 */
class FontMetricsCommon {
public:
    /** (positive) distance from the baseline up to the recommended top of normal text. */
    float ascent = 0.0f;

    /** (positive) distance from the baseline down to the recommended bottom of normal text. */
    float descent = 0.0f;

    /** (positive) maximum distance from top to bottom of any text,
     *  including potentially empty space above ascent or below descent. */
    float height = 0.0f;

    // Note: This is NOT what typographical leading actually is, but redefined as extra empty space
    // on top, to make it easier to sync desktop and android. AWT has some leading but no measures
    // outside ascent+descent+leading, while Android has its leading always 0 but typically top
    // above ascent and bottom below descent.
    /** Space from the bounding box top to the top of the ascenders - includes line spacing and
     *  room for unusually high ascenders, as ascent is only a recommendation. */
    float leading = 0.0f;

    constexpr FontMetricsCommon() noexcept = default;
    constexpr FontMetricsCommon(float ascentValue,
                                float descentValue,
                                float heightValue,
                                float leadingValue) noexcept
        : ascent(ascentValue),
          descent(descentValue),
          height(heightValue),
          leading(leadingValue) {}

    bool operator==(const FontMetricsCommon& other) const noexcept;
    bool operator!=(const FontMetricsCommon& other) const noexcept;

    std::string toString() const;
};

} // namespace unciv::ui::components::fonts
