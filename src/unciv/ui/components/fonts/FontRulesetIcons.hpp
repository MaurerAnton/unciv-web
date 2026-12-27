#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {
class Ruleset;
namespace nation {
class Nation;
} // namespace nation
namespace tile {
class Terrain;
} // namespace tile
} // namespace unciv::models::ruleset

namespace unciv::ui::components::tilegroups {
class TileSetStrings;
} // namespace unciv::ui::components::tilegroups

namespace unciv::ui::components::fonts {

/**
 * Maps all or most Ruleset icons as Scene2D Actors to unused Unicode Private Use Area codepoints.
 * NativeBitmapFontData::getGlyph can then rasterize them onto a Pixmap on demand via
 * getPixmapFromActor().
 *
 * Mirrors com.unciv.ui.components.fonts.FontRulesetIcons 1:1.
 */
class FontRulesetIcons {
public:
    /**
     * Runtime callbacks decoupling FontRulesetIcons from not-yet-translated UI modules
     * (ImageGetter, Portrait, TileSetStrings, CivilopediaImageGetters, UncivStage,
     * TextureArraySpriteBatch, and offscreen GL FrameBuffer readback).
     */
    struct RuntimeHooks {
        /** Mirrors ImageGetter.getResourcePortrait(resourceName, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& resourceName, float size)>
            getResourcePortrait;

        /** Mirrors ImageGetter.getConstructionPortrait(name, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& constructionName, float size)>
            getConstructionPortrait;

        /** Mirrors ImageGetter.getPromotionPortrait(promotionName, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& promotionName, float size)>
            getPromotionPortrait;

        /** Mirrors ImageGetter.getImprovementPortrait(improvementName, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& improvementName, float size)>
            getImprovementPortrait;

        /** Mirrors ImageGetter.getTechIconPortrait(techName, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& techName, float size)>
            getTechIconPortrait;

        /** Mirrors ImageGetter.getNationPortrait(nation, Fonts.ORIGINAL_FONT_SIZE). */
        std::function<std::shared_ptr<gdx::Actor>(const models::ruleset::nation::Nation& nation,
                                                  float size)>
            getNationPortrait;

        /** Mirrors ImageGetter.imageExists(fileLocation). */
        std::function<bool(const std::string& fileLocation)> imageExists;

        /** Mirrors ImageGetter.getImage(fileLocation). */
        std::function<std::shared_ptr<gdx::Image>(const std::string& fileLocation)> getImage;

        /**
         * Mirrors CivilopediaImageGetters.terrainImage(terrain, ruleset, size, tileSetStrings).
         * Returns a Group representing the terrain tile icon.
         */
        std::function<std::shared_ptr<gdx::Group>(
            const models::ruleset::tile::Terrain& terrain,
            const models::ruleset::Ruleset& ruleset,
            float size,
            const std::shared_ptr<tilegroups::TileSetStrings>& tileSetStrings)>
            getTerrainImage;

        /** Mirrors TileSetStrings(ruleset, UncivGame.Current.settings). */
        std::function<std::shared_ptr<tilegroups::TileSetStrings>(
            const models::ruleset::Ruleset& ruleset)>
            createTileSetStrings;

        /** Mirrors `(actor as? Portrait)?.borderSize ?: 0f`. */
        std::function<float(const gdx::Actor& actor)> getPortraitBorderSize;

        /** Mirrors UncivStage.getBatch(). */
        std::function<std::shared_ptr<gdx::SpriteBatch>()> createSpriteBatch;

        /** Mirrors TextureArraySpriteBatch.invalidateTextureBindings(). */
        std::function<void()> invalidateTextureBindings;

        /**
         * Optional GPU/offscreen framebuffer render hook mirroring FrameBuffer begin/clear/draw/
         * glReadPixels/end in getPixmapFromActorBase(). When unset, a CPU rasterization fallback
         * renders the actor into an RGBA8888 Pixmap.
         */
        std::function<gdx::Pixmap(gdx::Actor& actor,
                                  gdx::SpriteBatch& batch,
                                  int boxWidth,
                                  int boxHeight,
                                  bool flipY)>
            renderActorToPixmap;
    };

    // See https://en.wikipedia.org/wiki/Private_Use_Areas
    // Char encodings 57344 to 63743 (U+E000-U+F8FF) are not assigned.
    static constexpr int UNUSED_CHARACTER_CODES_START = 57344;
    static constexpr int UNUSED_CHARACTER_CODES_END = 63743;

    /** Maps ruleset object name -> assigned PUA char16_t codepoint. */
    static std::unordered_map<std::string, char16_t>& rulesetObjectNameToChar();

    /** Maps assigned PUA char16_t codepoint -> prebuilt Scene2D Actor. */
    static std::unordered_map<char16_t, std::shared_ptr<gdx::Actor>>& charToRulesetImageActor();

    /** Looks up a ruleset object's assigned PUA codepoint, or std::nullopt if absent. */
    static std::optional<char16_t> getCharForRulesetObject(const std::string& objectName);

    /** Looks up a ruleset object's assigned PUA icon as a UTF-8 string, or std::nullopt if absent. */
    static std::optional<std::string> getUtf8ForRulesetObject(const std::string& objectName);

    /** Populates PUA icon actors for all resources, buildings, units, promotions, improvements,
     *  technologies, nations, policies, and terrains in [ruleset]. */
    static void addRulesetImages(const models::ruleset::Ruleset& ruleset);

    /** (Re)creates offscreen rendering resources (FrameBuffer and SpriteBatch). */
    static void reset();

    /**
     * Gets a Pixmap for a "show ruleset icons as part of text" actor.
     * Scales and positions [actor] according to Fonts::fontImplementation().getMetrics()
     * and draws it onto the offscreen buffer.
     */
    static gdx::Pixmap getPixmapFromActor(gdx::Actor& actor);

    /** Also required for dynamically generating pixmaps for pixmappacker. */
    static gdx::Pixmap getPixmapFromActorBase(gdx::Actor& actor, int boxWidth, int boxHeight);

    /**
     * Installs FontRulesetIcons callbacks into TranslationExtensions::setRulesetIconLookup
     * and UncivGame::RuntimeHooks::resetFontRulesetIcons.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::pair<int, int> scaleAndPositionActor(gdx::Actor& actor, bool& outFlipY);
    static void centerChildInParent(gdx::Actor& child, const gdx::Actor& parent);
    static void addChar(const std::string& objectName, std::shared_ptr<gdx::Actor> objectActor);
};

} // namespace unciv::ui::components::fonts
