#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::components {

/**
 * Compact `TextButtonStyle` using a vertically reduced `roundedEdgeRectangle-mid` nine-patch
 * (38f tall instead of 48f) unless overridden by an active UI skin.
 *
 * Mirrors `com.unciv.ui.components.SmallButtonStyle` 1:1.
 */
class SmallButtonStyle : public gdx::TextButton::TextButtonStyle {
public:
    /**
     * Runtime callbacks decoupling `SmallButtonStyle` from `BaseScreen::skin` and
     * `BaseScreen::skinStrings` until `ui::screens::basescreen` is linked.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin[TextButton.TextButtonStyle::class.java]`. */
        std::function<gdx::TextButton::TextButtonStyle()> getDefaultTextButtonStyle;

        /** Mirrors `BaseScreen.skin`. */
        std::function<const gdx::Skin*()> getBaseSkin;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getBaseSkinStrings;

        /** Optional override mirroring `ImageGetter.getNinePatch(shape)`. */
        std::function<std::shared_ptr<gdx::NinePatchDrawable>(const std::string& shape)>
            getDefaultNinePatch;
    };

    /** Constructs a `SmallButtonStyle` using `BaseScreen` runtime hooks or standalone defaults. */
    SmallButtonStyle();

    /** Constructs a `SmallButtonStyle` directly from explicit `skin` and `skinStrings` instances. */
    SmallButtonStyle(const gdx::Skin& skin, const models::skins::SkinStrings& skinStrings);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /**
     * Modifies NinePatchDrawable vertical padding/height geometry so the
     * `roundedEdgeRectangleMidShape` button is 38f high instead of 48f.
     */
    static std::shared_ptr<gdx::NinePatchDrawable> reduce(
        const std::shared_ptr<gdx::NinePatchDrawable>& drawable);

    static gdx::TextButton::TextButtonStyle resolveBaseStyle(const RuntimeHooks& hooks);
    void initializeFrom(const gdx::Skin* skin,
                        const models::skins::SkinStrings& skinStrings,
                        const RuntimeHooks& hooks);
};

} // namespace unciv::ui::components
