#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Table widget with skinnable inner background and outer border drawables, configurable
 * colors, border width, and draw ordering (`borderOnTop`).
 *
 * Mirrors `com.unciv.ui.components.widgets.BorderedTable` 1:1.
 */
class BorderedTable : public gdx::Table {
public:
    /**
     * Runtime callback decoupling `BorderedTable` from `BaseScreen::skinStrings`.
     * When unset, falls back to a default `models::skins::SkinStrings` instance.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;
    };

    /** Mirrors `ImageGetter.CHARCOAL` (`Color(0x111111FF)`). */
    static const gdx::Color& charcoalColor();

    std::string path;

    gdx::Color bgColor = charcoalColor();
    gdx::Color bgBorderColor = gdx::Color::WHITE;

    float borderSize = 5.0f;
    bool borderOnTop = false;

    explicit BorderedTable(const std::string& path,
                           const std::string& defaultBgShape =
                               models::skins::SkinStrings::rectangleWithOutlineShape,
                           const std::string& defaultBgBorder =
                               models::skins::SkinStrings::rectangleWithOutlineShape);

    ~BorderedTable() override = default;

    /** Draws inner background and border drawables in the order determined by `borderOnTop`. */
    virtual void drawBackground(gdx::SpriteBatch& batch, float parentAlpha, float x, float y);

    /** Overrides `gdx::Table::draw` so our custom `drawBackground` executes before children. */
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    const std::shared_ptr<gdx::Drawable>& getBgInner() const noexcept { return bgInner_; }
    const std::shared_ptr<gdx::Drawable>& getBgBorder() const noexcept { return bgBorder_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static const models::skins::SkinStrings& resolveSkinStrings();

    std::shared_ptr<gdx::Drawable> bgInner_;
    std::shared_ptr<gdx::Drawable> bgBorder_;
};

} // namespace unciv::ui::components::widgets
