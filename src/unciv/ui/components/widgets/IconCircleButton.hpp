#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::components::widgets {

/**
 * Lightweight Scene2D `ImageButton` mirroring `com.badlogic.gdx.scenes.scene2d.ui.ImageButton`,
 * which is not separately defined in `src/gdx/Scene2D.hpp`.
 */
class ImageButton : public gdx::Button {
public:
    struct ImageButtonStyle : public gdx::Button::ButtonStyle {
        std::shared_ptr<gdx::Drawable> imageUp;
        std::shared_ptr<gdx::Drawable> imageDown;
        std::shared_ptr<gdx::Drawable> imageOver;
        std::shared_ptr<gdx::Drawable> imageChecked;
        std::shared_ptr<gdx::Drawable> imageDisabled;
    };

    explicit ImageButton(ImageButtonStyle style = ImageButtonStyle{});
    ~ImageButton() override = default;

    ImageButtonStyle& getImageButtonStyle() noexcept { return imageStyle_; }
    const ImageButtonStyle& getImageButtonStyle() const noexcept { return imageStyle_; }
    void setImageButtonStyle(ImageButtonStyle style);

    std::shared_ptr<gdx::Image> getImage() const noexcept { return image_; }
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

protected:
    std::shared_ptr<gdx::Drawable> getImageDrawable() const;

private:
    ImageButtonStyle imageStyle_;
    std::shared_ptr<gdx::Image> image_;
    std::shared_ptr<gdx::ClickListener> hoverTracker_;
};

/**
 * Circular icon button wrapping an `ImageButton` inside an `IconCircleGroup`.
 * Supports disabling (fading circle alpha to 0.5 and saving/restoring attached tooltip listeners)
 * and provides the static `getCloseButton(...)` factory.
 *
 * Mirrors `com.unciv.ui.components.widgets.IconCircleButton` 1:1.
 */
class IconCircleButton : public IconCircleGroup<ImageButton> {
public:
    /**
     * Runtime callbacks decoupling `IconCircleButton` from `ImageGetter`, `BaseScreen`,
     * `UncivTooltip`, and `ui::components::input` helpers.
     */
    struct RuntimeHooks {
        /** Mirrors `ImageGetter.getDrawable(texturePath)`. */
        std::function<std::shared_ptr<gdx::TextureRegionDrawable>(const std::string& texturePath)>
            getDrawable;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `listener is UncivTooltip<*>`. */
        std::function<bool(const gdx::EventListener* listener)> isTooltipListener;

        /** Mirrors `button.onActivation(action)`. */
        std::function<void(gdx::Actor& actor, std::function<void()> action)> bindOnActivation;

        /** Mirrors `button.keyShortcuts.add(KeyCharAndCode.BACK)`. */
        std::function<void(gdx::Actor& actor)> bindBackKeyShortcut;
    };

    IconCircleButton(const std::string& texturePath,
                     float iconSize,
                     float circleSize,
                     const gdx::Color& circleColor,
                     const gdx::Color& overColor,
                     const gdx::Color& disabledColor = gdx::Color::GRAY);

    ~IconCircleButton() override = default;

    bool isDisabled() const;
    void setDisabled(bool value);

    /**
     * Return a "close" button: visually a circle with an "x" icon that goes red on mouse-over.
     * Automatically binds the BACK key to `action`.
     */
    static std::shared_ptr<IconCircleButton> getCloseButton(
        std::function<void()> action,
        float size = 50.0f,
        std::optional<float> iconSize = std::nullopt,
        std::optional<gdx::Color> circleColor = std::nullopt,
        const gdx::Color& overColor = gdx::Color::RED);

    static std::shared_ptr<IconCircleButton> getCloseButton(
        float size,
        float iconSize,
        const gdx::Color& circleColor,
        const gdx::Color& overColor,
        std::function<void()> action);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::shared_ptr<ImageButton> getButton(const std::string& texturePath,
                                                  float iconSize,
                                                  const gdx::Color& overColor,
                                                  const gdx::Color& disabledColor);

    void saveOrRestoreTooltipListener(bool disable);

    std::shared_ptr<gdx::EventListener> savedTooltip_;
};

} // namespace unciv::ui::components::widgets
