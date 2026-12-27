#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <nlohmann/json.hpp>

#include <optional>

namespace unciv::ui::screens::pickerscreens {

/**
 * Colours used on `PromotionPickerScreen`.
 *
 * These are backed by `Skin.json` when available, with built-in defaults matching upstream 1:1.
 * Note: `defaultColor` mirrors Kotlin `val default: Color` (renamed from the C++ keyword `default`;
 * serialized under JSON key `"default"`).
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PromotionScreenColors` 1:1.
 */
class PromotionScreenColors {
public:
    gdx::Color defaultColor = images::ImageGetter::charcoal();
    gdx::Color selected{0.2824f, 0.5765f, 0.6863f, 1.0f};         // colorFromRGB(72, 147, 175)
    gdx::Color pathToSelection{0.1882f, 0.3843f, 0.4575f, 1.0f};  // selected.darken(0.33f)
    gdx::Color promoted{0.8f, 0.6745f, 0.0f, 1.0f};               // colorFromRGB(255, 215, 0).darken(0.2f)
    gdx::Color promotedText{0.16f, 0.1349f, 0.0f, 1.0f};          // promoted.darken(0.8f)
    gdx::Color pickable{0.1098f, 0.3137f, 0.0f, 1.0f};            // colorFromRGB(28, 80, 0)
    gdx::Color prerequisite{0.4f, 0.5f, 0.8f, 1.0f};              // HSV(225,50,80): muted Royal
    gdx::Color groupLines = gdx::Color::WHITE;
    gdx::Color otherLines = gdx::Color::CLEAR;

    PromotionScreenColors() = default;
    PromotionScreenColors(const PromotionScreenColors&) = default;
    PromotionScreenColors& operator=(const PromotionScreenColors&) = default;
    PromotionScreenColors(PromotionScreenColors&&) noexcept = default;
    PromotionScreenColors& operator=(PromotionScreenColors&&) noexcept = default;
    ~PromotionScreenColors() = default;

    /** Resolves colors from `Skin.json` (mirroring `BaseScreen.skin[PromotionScreenColors::class.java]`). */
    static PromotionScreenColors fromSkin();

    /** Optional override for tests or custom UI skins. */
    static void setSkinOverride(std::optional<PromotionScreenColors> colors);
    static void resetSkinOverride();

    bool operator==(const PromotionScreenColors& other) const = default;
    bool operator!=(const PromotionScreenColors& other) const = default;

    nlohmann::json toJson() const;
    static PromotionScreenColors fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const PromotionScreenColors& colors);
void from_json(const nlohmann::json& j, PromotionScreenColors& colors);

} // namespace unciv::ui::screens::pickerscreens
