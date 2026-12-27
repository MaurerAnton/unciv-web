#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinCache.hpp"
#include "unciv/models/skins/SkinConfig.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::models::skins {

/**
 * Resolves UI background drawables, colors, font colors, and icon colors for the active UI skin
 * and its fallback skin, mirroring com.unciv.models.skins.SkinStrings.
 */
class SkinStrings {
public:
    using DefaultSkinProvider = std::function<std::string()>;
    using NinePatchExistsFn = std::function<bool(const std::string&)>;
    using GetNinePatchFn = std::function<std::shared_ptr<gdx::NinePatchDrawable>(
        const std::optional<std::string>&, const std::optional<gdx::Color>&)>;

    // Default shapes must always end with "Shape" so documentation writers can identify them.
    static constexpr const char* roundedEdgeRectangleSmallShape = "roundedEdgeRectangle-small";
    static constexpr const char* roundedTopEdgeRectangleSmallShape = "roundedTopEdgeRectangle-small";
    static constexpr const char* roundedTopEdgeRectangleSmallBorderShape =
        "roundedTopEdgeRectangle-small-border";
    static constexpr const char* roundedEdgeRectangleMidShape = "roundedEdgeRectangle-mid";
    static constexpr const char* roundedEdgeRectangleMidBorderShape =
        "roundedEdgeRectangle-mid-border";
    static constexpr const char* roundedEdgeRectangleShape = "roundedEdgeRectangle";
    static constexpr const char* rectangleWithOutlineShape = "rectangleWithOutline";
    static constexpr const char* selectBoxShape = "select-box";
    static constexpr const char* selectBoxPressedShape = "select-box-pressed";
    static constexpr const char* checkboxShape = "checkbox";
    static constexpr const char* checkboxPressedShape = "checkbox-pressed";

    SkinConfig skinConfig;

    SkinStrings();
    explicit SkinStrings(const std::string& skin);
    SkinStrings(const std::string& skin, const SkinCache& cache);

    static void setDefaultSkinProvider(DefaultSkinProvider provider);
    static void setImageProviders(NinePatchExistsFn existsFn, GetNinePatchFn getFn);

    /**
     * Gets either a drawable defined inside `skinConfig` for the given path, or the drawable
     * found at `path` itself, or the `defaultShape` drawable to be applied as the background
     * for a UI element, falling back to the fallback skin if not found in the primary skin.
     *
     * @param path         The path of the UI background in UpperCamelCase (e.g. "WorldScreen/TopBar/StatsTable").
     * @param defaultShape The path to the default shape background if `path` is not available,
     *                     or std::nullopt to get a solid background.
     * @param tintColor    Default tint color if the UI skin doesn't specify one. If the UI skin
     *                     specifies a separate alpha value, it is applied to a copy of the color.
     */
    std::shared_ptr<gdx::NinePatchDrawable> getUiBackground(
        const std::string& path,
        const std::optional<std::string>& defaultShape = std::nullopt,
        const std::optional<gdx::Color>& tintColor = std::nullopt) const;

    gdx::Color getUIColor(const std::string& path,
                          const std::optional<gdx::Color>& defaultColor = std::nullopt) const;

    std::optional<gdx::Color> getUIFontColor(const std::string& path) const;

    std::optional<gdx::Color> getUIIconColor(const std::string& path) const;

    const std::string& getSkinLocation() const { return skinLocation_; }
    const std::optional<std::string>& getFallbackSkinLocation() const {
        return fallbackSkinLocation_;
    }
    const std::optional<SkinConfig>& getFallbackSkinConfig() const { return fallbackSkinConfig_; }

private:
    static std::string resolveDefaultSkinName();
    static bool ninePatchImageExists(const std::string& location);
    static std::shared_ptr<gdx::NinePatchDrawable> fetchNinePatch(
        const std::optional<std::string>& location,
        const std::optional<gdx::Color>& tint);

    std::string skinLocation_;
    std::optional<std::string> fallbackSkinLocation_;
    std::optional<SkinConfig> fallbackSkinConfig_;
};

} // namespace unciv::models::skins
