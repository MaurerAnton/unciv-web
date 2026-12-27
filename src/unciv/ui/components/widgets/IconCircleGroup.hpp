#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"

#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace unciv::ui::components::widgets {

/**
 * Runtime hooks decoupling `IconCircleGroup` from `ImageGetter::getImage` when the images
 * module is translated in a separate batch.
 */
struct IconCircleGroupHooks {
    /** Mirrors `ImageGetter.getImage(fileName)`. */
    std::function<std::shared_ptr<gdx::Image>(const std::string& fileName)> getImage;
};

void setIconCircleGroupHooks(IconCircleGroupHooks hooks);
IconCircleGroupHooks getIconCircleGroupHooks();
void resetIconCircleGroupHooks();

namespace detail {
std::shared_ptr<gdx::Image> resolveIconCircleImage(const std::string& circleImage);
} // namespace detail

/**
 * Non-templated marker base for all `IconCircleGroup<T>` specializations so runtime type
 * checks (such as `is IconCircleGroup<*>` in `SortableGrid`) work for every `T`.
 */
class IconCircleGroupBase : public gdx::Group {
public:
    ~IconCircleGroupBase() override = default;
};

/**
 * Non-transforming `gdx::Group` placing an arbitrary `Actor` centered on top of a colored
 * circular background image, scaling the inner actor to 75% of the circle size by default.
 *
 * Mirrors `com.unciv.ui.components.widgets.IconCircleGroup` 1:1.
 *
 * Note: Extends `gdx::Group` with `setTransform(false)` (mirroring `NonTransformGroup`, which
 * is translated in another batch) and multiplies `parentAlpha` by `getColor().a` on `draw`.
 */
template <typename T = gdx::Actor>
    requires std::is_base_of_v<gdx::Actor, T>
class IconCircleGroup : public IconCircleGroupBase {
public:
    std::shared_ptr<T> actor;
    std::shared_ptr<gdx::Image> circle;

    IconCircleGroup(float size,
                    std::shared_ptr<T> actorPtr,
                    bool resizeActor = true,
                    const gdx::Color& color = gdx::Color::WHITE,
                    const std::string& circleImage = "OtherIcons/Circle")
        : actor(std::move(actorPtr)),
          circle(detail::resolveIconCircleImage(circleImage)) {
        setTransform(false);
        if (circle) {
            circle->setSize(size, size);
            circle->setColor(color);
        }

        setSize(size, size);
        if (circle) {
            addActor(circle);
        }
        if (actor) {
            if (resizeActor) {
                actor->setSize(size * 0.75f, size * 0.75f);
            }
            // Mirrors `actor.center(this)`
            actor->setPosition((getWidth() - actor->getWidth()) * 0.5f,
                               (getHeight() - actor->getHeight()) * 0.5f);
            actor->setOrigin(gdx::Align::center);
            addActor(actor);
        }
    }

    ~IconCircleGroup() override = default;

    /** Mirrors `override fun draw(batch: Batch?, parentAlpha: Float) = super.draw(batch, parentAlpha * color.a)`. */
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        if (!isVisible()) {
            return;
        }
        // `NonTransformGroup::draw` skips applying `color.a` itself (calls `drawChildren(batch, parentAlpha)`),
        // so `IconCircleGroup` explicitly passes `parentAlpha * color.a` once to children.
        const float effectiveAlpha = parentAlpha * getColor().a;
        for (const auto& child : getChildren()) {
            if (child && child->isVisible()) {
                child->draw(batch, effectiveAlpha);
            }
        }
    }
};

} // namespace unciv::ui::components::widgets
