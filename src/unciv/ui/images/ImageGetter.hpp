#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace unciv::ui::images {

class Portrait;

/**
 * Central atlas, drawable, icon, portrait, and UI widget helper facade.
 *
 * Mirrors `com.unciv.ui.images.ImageGetter` 1:1.
 */
class ImageGetter {
public:
    /**
     * Runtime callbacks decoupling `ImageGetter` from higher-layer UI subsystems
     * (`Fonts`, `FontRulesetIcons`, `BaseScreen`, `Scene2dExtensions`, `IconCircleGroup`,
     * and native image decoding for external images).
     *
     * All hooks have sensible standalone defaults so `ImageGetter` operates even before
     * higher UI layers are attached.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `Fonts.fontImplementation.startFontSetup { ... }`.
         * Runs the setup action (potentially asynchronously) and returns an await callback
         * that blocks until font setup completes.
         */
        std::function<std::function<void()>(std::function<void()> setupAction)> startFontSetup;

        /** Mirrors `Fonts.fontImplementation.setFontFamily(fontFamilyData, fontSize)`. */
        std::function<void(const models::metadata::FontFamilyData& fontFamilyData, int fontSize)>
            setFontFamily;

        /** Mirrors `BaseScreen.setSkin()`. */
        std::function<void()> setBaseScreenSkin;

        /** Mirrors `FontRulesetIcons.addRulesetImages(ruleset)`. */
        std::function<void(const models::ruleset::Ruleset& ruleset)> addFontRulesetImages;

        /**
         * Mirrors `BaseScreen.skinStrings.getUiBackground(path, defaultShape, tintColor)`.
         * Used by `getHealthBar`.
         */
        std::function<std::shared_ptr<gdx::NinePatchDrawable>(
            const std::string& path,
            const std::optional<std::string>& defaultShape,
            const std::optional<gdx::Color>& tintColor)>
            getUiBackground;

        /** Mirrors `text.toLabel()` / `Label` creation used by `ProgressBar::setLabel`. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text,
                                                  const gdx::Color& fontColor,
                                                  int fontSize,
                                                  int alignment)>
            createLabel;

        /**
         * Optional image decoder for `getExternalImage(FileHandle)`, turning raw file bytes
         * into a `gdx::Texture` with exact pixel dimensions and native handle.
         */
        std::function<std::shared_ptr<gdx::Texture>(const gdx::FileHandle& file)> loadExternalTexture;
    };

    /**
     * Vertical or horizontal progress bar widget with optional background, secondary (semi)
     * progress bar, primary progress bar, and centered label.
     *
     * Mirrors `ImageGetter.ProgressBar : NonTransformGroup()` 1:1.
     */
    class ProgressBar : public gdx::Group {
    public:
        const bool vertical;

        float primaryPercentage = 0.0f;
        float secondaryPercentage = 0.0f;

        std::shared_ptr<gdx::Label> label;
        std::shared_ptr<gdx::Image> background;
        std::shared_ptr<gdx::Image> secondaryProgress;
        std::shared_ptr<gdx::Image> primaryProgress;

        ProgressBar(float width, float height, bool isVertical = true);
        ~ProgressBar() override = default;

        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

        ProgressBar& setLabel(const gdx::Color& color,
                              const std::string& text,
                              int fontSize = Constants::defaultFontSize);

        ProgressBar& setBackground(const gdx::Color& color);

        ProgressBar& setSemiProgress(const gdx::Color& color,
                                     float percentage,
                                     float padding = 0.0f);

        ProgressBar& setProgress(const gdx::Color& color,
                                 float percentage,
                                 float padding = 0.0f);
    };

    static constexpr const char* whiteDotLocation = "OtherIcons/whiteDot";
    static constexpr const char* circleLocation = "OtherIcons/Circle";

    /** Charcoal color `Color(0x111111FF)` (`#111111` opaque). */
    static const gdx::Color CHARCOAL;

    /** SIOF-safe accessor for `CHARCOAL`. */
    static const gdx::Color& charcoal();

    /** Mirrors `lateinit var atlas: TextureAtlas`. */
    static std::shared_ptr<gdx::TextureAtlas>& atlas();

    /** Mirrors `var ruleset = Ruleset()`. */
    static models::ruleset::Ruleset& ruleset();
    static void setRuleset(models::ruleset::Ruleset newRuleset);

    /** Returns cached atlas by key, or `nullptr` if absent. */
    static std::shared_ptr<gdx::TextureAtlas> getSpecificAtlas(const std::string& name);

    /** Disposes and clears all cached atlases (mirrors `resetAtlases`). */
    static void resetAtlases();

    /** Reloads images for the currently active `ruleset` (mirrors `reloadImages`). */
    static void reloadImages();

    /** Required every time the ruleset changes, in order to load mod-specific images. */
    static void setNewRuleset(const models::ruleset::Ruleset& newRuleset,
                              bool ignoreIfModsAreEqual = false);

    /**
     * Colors a multilayer image and returns it as a list of layers (`Image`).
     *
     * Retrieves `"<baseFileName>"`, `"<baseFileName>-1"`, `"<baseFileName>-2"`, ...
     * stopping at the first missing layer number, and applies each non-null color in order.
     */
    static std::vector<std::shared_ptr<gdx::Image>> getLayeredImageColored(
        const std::string& baseFileName,
        const std::vector<std::optional<gdx::Color>>& colors = {});

    static std::vector<std::shared_ptr<gdx::Image>> getLayeredImageColored(
        const std::string& baseFileName,
        std::initializer_list<std::optional<gdx::Color>> colors);

    static std::shared_ptr<gdx::Image> getWhiteDot();
    static std::shared_ptr<gdx::TextureRegionDrawable> getWhiteDotDrawable();
    static std::shared_ptr<gdx::Image> getDot(const gdx::Color& dotColor);

    /**
     * Finds an image file under `/ExtraImages/`, including Mods (which can override builtin).
     * Extension can be included or is guessed as `.png` / `.jpg`.
     * @return `std::nullopt` if no match found.
     */
    static std::optional<gdx::FileHandle> findExternalImage(const std::string& name);

    /** Loads an image on the fly - uncached Texture, not too fast. */
    static std::shared_ptr<gdx::Image> getExternalImage(const gdx::FileHandle& file);

    /**
     * Loads an image from `(assets)/ExtraImages`, from packaged assets.
     * Cannot load ExtraImages from a Mod - use `findExternalImage` and `getExternalImage(FileHandle)`.
     */
    static std::shared_ptr<gdx::Image> getExternalImage(const std::string& fileName);

    static std::shared_ptr<gdx::Image> getImage(
        const std::optional<std::string>& fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static std::shared_ptr<gdx::Image> getImage(
        const std::string& fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static std::shared_ptr<gdx::Image> getImage(
        const char* fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawable(
        const std::optional<std::string>& fileName);

    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawable(const std::string& fileName);
    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawable(const char* fileName);

    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawableOrNull(
        const std::optional<std::string>& fileName);

    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawableOrNull(
        const std::string& fileName);

    static std::shared_ptr<gdx::TextureRegionDrawable> getDrawableOrNull(const char* fileName);

    static std::shared_ptr<gdx::NinePatchDrawable> getNinePatch(
        const std::optional<std::string>& fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static std::shared_ptr<gdx::NinePatchDrawable> getNinePatch(
        const std::string& fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static std::shared_ptr<gdx::NinePatchDrawable> getNinePatch(
        const char* fileName,
        const std::optional<gdx::Color>& tintColor = std::nullopt);

    static bool imageExists(const std::string& fileName);
    static bool imageExists(std::string_view fileName);
    static bool ninePatchImageExists(const std::string& fileName);
    static bool ninePatchImageExists(std::string_view fileName);

    /** Debug-only: finds the filename for a given `TextureRegionDrawable` by reference. */
    static std::optional<std::string> findTextureRegionName(
        const gdx::TextureRegionDrawable* drawable);
    static std::optional<std::string> findTextureRegionName(
        const std::shared_ptr<gdx::TextureRegionDrawable>& drawable);

    /** Debug-only: finds the filename for a given `NinePatchDrawable` by reference. */
    static std::optional<std::string> findNinePatchName(const gdx::NinePatchDrawable* drawable);
    static std::optional<std::string> findNinePatchName(
        const std::shared_ptr<gdx::NinePatchDrawable>& drawable);

    static std::shared_ptr<gdx::Image> getStatIcon(const std::string& statName, float size = 20.0f);

    static bool wonderImageExists(const std::string& wonderName);
    static std::shared_ptr<gdx::Image> getWonderImage(const std::string& wonderName);

    static std::shared_ptr<gdx::Image> getNationIcon(const std::string& nation);
    static std::shared_ptr<Portrait> getNationPortrait(
        const models::ruleset::nation::Nation& nation, float size);
    static std::shared_ptr<Portrait> getRandomNationPortrait(float size);

    static std::shared_ptr<gdx::Image> getUnitIcon(
        const models::ruleset::unit::BaseUnit& unit,
        const gdx::Color& color = charcoal());

    static std::shared_ptr<gdx::Group> getConstructionPortrait(
        const std::string& construction, float size);

    static std::shared_ptr<gdx::Group> getUniquePortrait(
        const std::string& uniqueName, float size);

    static std::shared_ptr<gdx::Group> getPromotionPortrait(
        const std::string& promotionName, float size = 30.0f);

    static std::shared_ptr<gdx::Group> getResourcePortrait(
        const std::string& resourceName, float size, int amount = 0);

    static std::shared_ptr<gdx::Group> getTechIconPortrait(
        const std::string& techName, float circleSize);

    static std::shared_ptr<Portrait> getImprovementPortrait(
        const std::string& improvementName, float size = 20.0f, bool isPillaged = false);

    static std::shared_ptr<Portrait> getUnitActionPortrait(
        const std::string& actionName, float size = 20.0f);

    static std::shared_ptr<gdx::Image> getReligionIcon(const std::string& iconName);
    static std::shared_ptr<Portrait> getReligionPortrait(
        const std::string& iconName, float size);

    static bool religionIconExists(const std::string& iconName);

    /**
     * Gets the icon associated with the given Victory Type, or the Score icon as a fallback.
     */
    static std::shared_ptr<gdx::Image> getVictoryTypeIcon(
        const std::string& victoryType,
        float size,
        const gdx::Color& tint = charcoal());

    static std::shared_ptr<gdx::TextureRegionDrawable> getCircleDrawable();
    static std::shared_ptr<gdx::Image> getCircle();
    static std::shared_ptr<gdx::Image> getCircle(
        const gdx::Color& color, std::optional<float> size = std::nullopt);

    static std::shared_ptr<gdx::Image> getTriangle();

    static std::shared_ptr<gdx::Actor> getRedCross(float size, float alpha);

    static std::shared_ptr<gdx::Group> getCrossedImage(
        std::shared_ptr<gdx::Actor> image, float iconSize);

    static std::shared_ptr<gdx::Image> getArrowImage(int align = gdx::Align::right);

    static std::shared_ptr<ProgressBar> getProgressBarVertical(
        float width,
        float height,
        float percentComplete,
        const gdx::Color& progressColor,
        const gdx::Color& backgroundColor,
        float progressPadding = 0.0f);

    static std::shared_ptr<gdx::Table> getHealthBar(
        float currentHealth,
        float maxHealth,
        float healthBarSize,
        float height = 5.0f);

    static std::shared_ptr<gdx::Image> getLine(
        float startX, float startY, float endX, float endY, float width);

    static std::shared_ptr<gdx::Image> getSpecialistIcon(const gdx::Color& color);

    static std::vector<std::string> getAllImageNames();

    static std::vector<std::string> getAvailableSkins();

    /**
     * Determines available TileSets from the currently loaded Texture paths.
     * Intersect with `TileSetCache` for a more reliable answer.
     */
    static std::vector<std::string> getAvailableTilesets();

    static std::vector<std::string> getAvailableUnitsets();

    /**
     * Wires `ImageGetter` callbacks into `UncivGame::RuntimeHooks`, `SkinStrings`,
     * `SkinCache`, `TileSetCache`, `RulesetValidator`, and `BaseUnit`.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void loadModAtlases(const std::string& mod, const gdx::FileHandle& folder);
    static std::shared_ptr<gdx::TextureRegionDrawable> requireWhiteDotDrawable();
};

} // namespace unciv::ui::images
