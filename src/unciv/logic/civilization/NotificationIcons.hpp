#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::logic::civilization {

/**
 * For use in the `notificationIcons` parameter of `Civilization::addNotification`,
 * which accepts texture paths or some ruleset object names (nation, tech, unit,
 * promotion, resource) translated through [getImage].
 *
 * Mirrors `com.unciv.logic.civilization.NotificationIcon` 1:1.
 */
class NotificationIcon {
public:
    // Remember: The typical white-on-transparency icon will not be visible on Notifications.

    static constexpr const char* Barbarians = "ImprovementIcons/Barbarian encampment";
    static constexpr const char* City = "ImprovementIcons/City center";
    static constexpr const char* CityState = "OtherIcons/CityState";
    static constexpr const char* Crosshair = "OtherIcons/CrosshairB";
    static constexpr const char* Culture = "StatIcons/Culture";
    static constexpr const char* Construction = "StatIcons/Production";
    static constexpr const char* Death = "OtherIcons/DisbandUnit";
    static constexpr const char* Diplomacy = "OtherIcons/Diplomacy";
    static constexpr const char* Faith = "StatIcons/Faith";
    static constexpr const char* Food = "StatIcons/Food";
    static constexpr const char* Gold = "StatIcons/Gold";
    static constexpr const char* Growth = "StatIcons/Population";
    static constexpr const char* Happiness = "StatIcons/Happiness";
    static constexpr const char* Population = "StatIcons/Population";
    static constexpr const char* Production = "StatIcons/Production";
    static constexpr const char* Question = "OtherIcons/Question";
    static constexpr const char* Ruins = "ImprovementIcons/Ancient ruins";
    static constexpr const char* Science = "StatIcons/Science";
    static constexpr const char* Scout = "UnitIcons/Scout";
    static constexpr const char* Spy = "OtherIcons/Spy";
    static constexpr const char* Trade = "StatIcons/Acquire";
    static constexpr const char* War = "OtherIcons/Pillage";
    static constexpr const char* Quest = "OtherIcons/Quest";

    /** Classification returned by [resolveIconKind] mirroring the `when` branch order in [getImage]. */
    enum class IconKind {
        Technology,
        Nation,
        Unit,
        Promotion,
        Resource,
        DirectTexture
    };

    /**
     * Runtime callbacks bridging `NotificationIcon::getImage` to `ui::images::ImageGetter`
     * without introducing a logic -> UI header cycle.
     */
    struct RuntimeHooks {
        /** Mirrors `ImageGetter.getTechIconPortrait(icon, iconSize)`. */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& techName, float circleSize)>
            getTechIconPortrait;

        /** Mirrors `ImageGetter.getNationPortrait(ruleset.nations[icon]!!, iconSize)`. */
        std::function<std::shared_ptr<gdx::Actor>(const models::ruleset::nation::Nation& nation,
                                                  float size)>
            getNationPortrait;

        /** Mirrors `ImageGetter.getUnitIcon(ruleset.units[icon]!!)`. */
        std::function<std::shared_ptr<gdx::Actor>(const models::ruleset::unit::BaseUnit& unit)>
            getUnitIcon;

        /** Mirrors `ImageGetter.getPromotionPortrait(icon, iconSize)`. */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& promotionName, float size)>
            getPromotionPortrait;

        /** Mirrors `ImageGetter.getResourcePortrait(icon, iconSize)`. */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& resourceName, float size)>
            getResourcePortrait;

        /** Mirrors `ImageGetter.getImage(icon)`. */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& fileName)> getImage;
    };

    /**
     * Classifies [icon] against [ruleset] in the exact priority order of [getImage]:
     * Technology -> Nation -> Unit -> Promotion -> Resource -> DirectTexture.
     */
    static IconKind resolveIconKind(const std::string& icon,
                                    const models::ruleset::Ruleset& ruleset);

    /**
     * Gets the image actor for a [Notification] icon, translating:
     * - A [models::ruleset::tech::Technology] name to `ImageGetter.getTechIconPortrait`
     * - A [models::ruleset::nation::Nation] name to `ImageGetter.getNationPortrait`
     * - A [models::ruleset::unit::BaseUnit] name to `ImageGetter.getUnitIcon`
     * - A [models::ruleset::unit::Promotion] name to `ImageGetter.getPromotionPortrait`
     * - A [models::ruleset::tile::TileResource] name to `ImageGetter.getResourcePortrait`
     * - Otherwise, the string must be a direct texture path resolvable by `ImageGetter.getImage`
     *
     * When UI `RuntimeHooks` are not registered (e.g. headless execution), returns a named
     * fallback `gdx::Image` sized to `(iconSize, iconSize)`.
     */
    static std::shared_ptr<gdx::Actor> getImage(const std::string& icon,
                                                const models::ruleset::Ruleset& ruleset,
                                                float iconSize);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::logic::civilization
