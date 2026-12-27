#include "unciv/ui/components/fonts/FontRulesetIcons.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/fonts/FontImplementation.hpp"
#include "unciv/ui/components/fonts/FontMetricsCommon.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::components::fonts {

namespace {

struct FontRulesetIconsState {
    std::mutex hooksMutex;
    FontRulesetIcons::RuntimeHooks hooks;

    std::unordered_map<std::string, char16_t> objectNameToChar;
    std::unordered_map<char16_t, std::shared_ptr<gdx::Actor>> charToActor;
    int nextUnusedCharacterNumber = FontRulesetIcons::UNUSED_CHARACTER_CODES_START;

    int frameBufferWidth = 0;
    int frameBufferHeight = 0;
    bool frameBufferInitialized = false;
    std::shared_ptr<gdx::SpriteBatch> spriteBatch;
    bool lastTransformFlippedY = false;
    std::array<float, 16> transformMatrix = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
};

FontRulesetIconsState& iconsState() {
    static FontRulesetIconsState state;
    return state;
}

std::string encodeUtf8Char16(char16_t ch) {
    const std::uint32_t cp = static_cast<std::uint16_t>(ch);
    std::string out;
    if (cp < 0x80U) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800U) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    }
    return out;
}

void setIdentityFlipYTranslateMatrix(std::array<float, 16>& m, float translateY) {
    // Mirrors Matrix4().idt().scl(1f, -1f, 1f).trn(0f, boxHeight.toFloat(), 0f) in column-major order.
    m = {
        1.0f,  0.0f, 0.0f, 0.0f,
        0.0f, -1.0f, 0.0f, 0.0f,
        0.0f,  0.0f, 1.0f, 0.0f,
        0.0f,  translateY, 0.0f, 1.0f
    };
}

void setIdentityMatrix(std::array<float, 16>& m) {
    m = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
}

std::shared_ptr<gdx::Actor> makePlaceholderIconActor(const std::string& label, float size) {
    auto group = std::make_shared<gdx::Group>();
    group->setName(label);
    group->setSize(size, size);
    return group;
}

} // namespace

std::unordered_map<std::string, char16_t>& FontRulesetIcons::rulesetObjectNameToChar() {
    return iconsState().objectNameToChar;
}

std::unordered_map<char16_t, std::shared_ptr<gdx::Actor>>&
FontRulesetIcons::charToRulesetImageActor() {
    return iconsState().charToActor;
}

std::optional<char16_t> FontRulesetIcons::getCharForRulesetObject(const std::string& objectName) {
    const auto& map = iconsState().objectNameToChar;
    const auto it = map.find(objectName);
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<std::string> FontRulesetIcons::getUtf8ForRulesetObject(
    const std::string& objectName) {
    const auto ch = getCharForRulesetObject(objectName);
    if (!ch.has_value()) {
        return std::nullopt;
    }
    return encodeUtf8Char16(*ch);
}

void FontRulesetIcons::addChar(const std::string& objectName,
                               std::shared_ptr<gdx::Actor> objectActor) {
    auto& st = iconsState();
    if (st.nextUnusedCharacterNumber > UNUSED_CHARACTER_CODES_END || objectName.empty() ||
        !objectActor) {
        return;
    }
    const char16_t ch = static_cast<char16_t>(st.nextUnusedCharacterNumber);
    ++st.nextUnusedCharacterNumber;
    st.objectNameToChar[objectName] = ch;
    st.charToActor[ch] = std::move(objectActor);
}

void FontRulesetIcons::centerChildInParent(gdx::Actor& child, const gdx::Actor& parent) {
    // Mirrors Scene2dExtensions Actor.center(parent):
    //   x = parent.width / 2 - width / 2
    //   y = parent.height / 2 - height / 2
    child.setPosition(parent.getWidth() * 0.5f - child.getWidth() * 0.5f,
                      parent.getHeight() * 0.5f - child.getHeight() * 0.5f);
}

void FontRulesetIcons::addRulesetImages(const models::ruleset::Ruleset& ruleset) {
    auto& st = iconsState();
    st.objectNameToChar.clear();
    st.charToActor.clear();
    st.nextUnusedCharacterNumber = UNUSED_CHARACTER_CODES_START;

    const RuntimeHooks hooks = getRuntimeHooks();
    const float iconSize = Fonts::ORIGINAL_FONT_SIZE;

    // Note: If an image is missing, these will insert a white square in the font - acceptable in
    // most cases as these white squares will be visible elsewhere anyway. "Policy branch Complete"
    // is an exception, and therefore gets an existence test.

    for (const auto& [resourceName, resource] : ruleset.tileResources) {
        (void)resource;
        auto actor = hooks.getResourcePortrait
            ? hooks.getResourcePortrait(resourceName, iconSize)
            : makePlaceholderIconActor("Resource/" + resourceName, iconSize);
        addChar(resourceName, std::move(actor));
    }

    for (const auto& [buildingName, building] : ruleset.buildings) {
        (void)building;
        auto actor = hooks.getConstructionPortrait
            ? hooks.getConstructionPortrait(buildingName, iconSize)
            : makePlaceholderIconActor("Building/" + buildingName, iconSize);
        addChar(buildingName, std::move(actor));
    }

    for (const auto& [unitName, unit] : ruleset.units) {
        (void)unit;
        auto actor = hooks.getConstructionPortrait
            ? hooks.getConstructionPortrait(unitName, iconSize)
            : makePlaceholderIconActor("Unit/" + unitName, iconSize);
        addChar(unitName, std::move(actor));
    }

    for (const auto& [promotionName, promotion] : ruleset.unitPromotions) {
        (void)promotion;
        auto actor = hooks.getPromotionPortrait
            ? hooks.getPromotionPortrait(promotionName, iconSize)
            : makePlaceholderIconActor("Promotion/" + promotionName, iconSize);
        addChar(promotionName, std::move(actor));
    }

    for (const auto& [improvementName, improvement] : ruleset.tileImprovements) {
        (void)improvement;
        auto actor = hooks.getImprovementPortrait
            ? hooks.getImprovementPortrait(improvementName, iconSize)
            : makePlaceholderIconActor("Improvement/" + improvementName, iconSize);
        addChar(improvementName, std::move(actor));
    }

    for (const auto& [techName, tech] : ruleset.technologies) {
        (void)tech;
        auto actor = hooks.getTechIconPortrait
            ? hooks.getTechIconPortrait(techName, iconSize)
            : makePlaceholderIconActor("Tech/" + techName, iconSize);
        addChar(techName, std::move(actor));
    }

    for (const auto& [nationKey, nation] : ruleset.nations) {
        (void)nationKey;
        auto actor = hooks.getNationPortrait
            ? hooks.getNationPortrait(nation, iconSize)
            : makePlaceholderIconActor("Nation/" + nation.name, iconSize);
        addChar(nation.name, std::move(actor));
    }

    for (const auto& [policyKey, policyPtr] : ruleset.policies) {
        (void)policyKey;
        if (!policyPtr) continue;
        const std::string& policyName = policyPtr->name;
        const std::string fileLocation = ruleset.policyBranches.contains(policyName)
            ? ("PolicyBranchIcons/" + policyName)
            : ("PolicyIcons/" + policyName);
        if (hooks.imageExists && !hooks.imageExists(fileLocation)) {
            continue;
        }
        std::shared_ptr<gdx::Actor> actor;
        if (hooks.getImage) {
            auto img = hooks.getImage(fileLocation);
            if (img) {
                img->setSize(iconSize, iconSize);
                actor = std::move(img);
            }
        } else if (!hooks.imageExists) {
            // Standalone fallback when ImageGetter hooks are not bound: skip branch finishers
            // (matching upstream where "Policy branch Complete" has no image file).
            if (models::ruleset::Policy::isBranchCompleteByName(policyName)) {
                continue;
            }
            auto img = std::make_shared<gdx::Image>();
            img->setName(fileLocation);
            img->setSize(iconSize, iconSize);
            actor = std::move(img);
        }
        addChar(policyName, std::move(actor));
    }

    // Upon game initialization we can get here without the tileset being loaded yet,
    // in which case we cannot add terrain icons.
    const std::string activeTileSet = UncivGame::isCurrentInitialized()
        ? UncivGame::current().settings.tileSet
        : models::tilesets::TileSetCache::instance().getCurrentTileSetName();
    if (models::tilesets::TileSetCache::instance().containsKey(activeTileSet)) {
        std::shared_ptr<tilegroups::TileSetStrings> tileSetStrings =
            hooks.createTileSetStrings ? hooks.createTileSetStrings(ruleset) : nullptr;
        for (const auto& [terrainKey, terrain] : ruleset.terrains) {
            (void)terrainKey;
            std::shared_ptr<gdx::Group> tileGroup;
            if (hooks.getTerrainImage) {
                tileGroup = hooks.getTerrainImage(terrain, ruleset, iconSize, tileSetStrings);
            } else {
                tileGroup = std::make_shared<gdx::Group>();
                tileGroup->setName("Terrain/" + terrain.name);
                tileGroup->setSize(iconSize * 36.0f / 54.0f, iconSize * 36.0f / 54.0f);
            }
            if (!tileGroup) continue;

            // Ensure font icons are correctly sized - tilegroup rendering works differently
            // than others to account for clickability vs rendered areas.
            tileGroup->setWidth(tileGroup->getWidth() * 1.5f);
            tileGroup->setHeight(tileGroup->getHeight() * 1.5f);
            for (const auto& layer : tileGroup->getChildren()) {
                if (layer) {
                    centerChildInParent(*layer, *tileGroup);
                }
            }
            addChar(terrain.name, std::move(tileGroup));
        }
    }
}

void FontRulesetIcons::reset() {
    auto& st = iconsState();
    // Old GL context may be gone, disposing can throw - we are discarding them anyway.
    if (st.frameBufferInitialized) {
        st.frameBufferWidth = 0;
        st.frameBufferHeight = 0;
        st.frameBufferInitialized = false;
    }
    if (st.spriteBatch) {
        try {
            st.spriteBatch->dispose();
        } catch (...) {
        }
        st.spriteBatch.reset();
    }

    // Size here is way too big, but it is hard to know in advance how big it needs to be.
    // Icons are measured in Gdx world coords, not pixels, while FrameBuffer is dimensioned in pixels.
    st.frameBufferWidth = std::max(1, gdx::Gdx::graphics().getWidth());
    st.frameBufferHeight = std::max(1, gdx::Gdx::graphics().getHeight());
    st.frameBufferInitialized = true;

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createSpriteBatch) {
        st.spriteBatch = hooks.createSpriteBatch();
    }
    if (!st.spriteBatch) {
        st.spriteBatch = std::make_shared<gdx::SpriteBatch>();
    }
}

gdx::Pixmap FontRulesetIcons::getPixmapFromActor(gdx::Actor& actor) {
    bool flipY = false;
    const auto [boxWidth, boxHeight] = scaleAndPositionActor(actor, flipY);
    iconsState().lastTransformFlippedY = flipY;
    return getPixmapFromActorBase(actor, boxWidth, boxHeight);
}

gdx::Pixmap FontRulesetIcons::getPixmapFromActorBase(gdx::Actor& actor,
                                                     int boxWidth,
                                                     int boxHeight) {
    auto& st = iconsState();
    if (!st.frameBufferInitialized || !st.spriteBatch) {
        reset();
    }

    const int safeWidth = std::max(0, boxWidth);
    const int safeHeight = std::max(0, boxHeight);
    const RuntimeHooks hooks = getRuntimeHooks();

    if (hooks.renderActorToPixmap && st.spriteBatch) {
        gdx::Pixmap pixmap = hooks.renderActorToPixmap(
            actor, *st.spriteBatch, safeWidth, safeHeight, st.lastTransformFlippedY);
        if (hooks.invalidateTextureBindings) {
            hooks.invalidateTextureBindings();
        }
        return pixmap;
    }

    gdx::Pixmap pixmap(safeWidth, safeHeight, gdx::Pixmap::Format::RGBA8888);
    if (st.spriteBatch) {
        st.spriteBatch->begin();
        actor.draw(*st.spriteBatch, 1.0f);
        st.spriteBatch->end();
    }

    // Also covers the plain SpriteBatch fallback and framebuffer texture allocation.
    if (hooks.invalidateTextureBindings) {
        hooks.invalidateTextureBindings();
    }

    return pixmap;
}

std::pair<int, int> FontRulesetIcons::scaleAndPositionActor(gdx::Actor& actor, bool& outFlipY) {
    // We want our - mostly circular - icon to match a typical large uppercase letter in height.
    // The drawing bounding box should have room, however, for the font's leading and descent.
    const FontMetricsCommon metrics = Fonts::fontImplementation().getMetrics();
    // Empiric slight size reduction - "correctly calculated" they just look a bit too big.
    const float scaledActorHeight = metrics.ascent * 0.93f;
    const float actorHeight = actor.getHeight() > 0.0f ? actor.getHeight() : Fonts::ORIGINAL_FONT_SIZE;
    const float actorWidth = actor.getWidth() > 0.0f ? actor.getWidth() : Fonts::ORIGINAL_FONT_SIZE;
    const float scaledActorWidth = actorWidth * (scaledActorHeight / actorHeight);
    const int boxHeight = static_cast<int>(std::ceil(metrics.height));
    const int boxWidth = static_cast<int>(std::ceil(scaledActorWidth));

    // Nudge down by the border size if it is a Portrait having one, so the "core" sits on the baseline.
    const RuntimeHooks hooks = getRuntimeHooks();
    const float border = hooks.getPortraitBorderSize ? hooks.getPortraitBorderSize(actor) : 0.0f;

    auto& st = iconsState();
    // Scale to desired font dimensions - modifying the actor this way is OK as the decisions are
    // the same each repetition, and size in the Group case or aspect ratio otherwise is preserved.
    if (auto* group = dynamic_cast<gdx::Group*>(&actor)) {
        // We cannot just actor.setSize - a Group will not scale its children that way.
        group->setTransform(true);
        const float scale = scaledActorWidth / actorWidth;
        group->setScale(scale, -scale);
        // Now the Actor is scaled, we need to position it at the baseline, Y from top of the box.
        // The +1f is empirical because the result still looked off.
        group->setPosition(0.0f, metrics.leading + metrics.ascent + border * scale + 1.0f);
        setIdentityMatrix(st.transformMatrix);
        outFlipY = false;
    } else {
        // Assume it is an Image obeying Actor size, but needing explicit Y flipping:
        // place actor from top of bounding box down.
        actor.setPosition(0.0f, metrics.leading + border);
        actor.setSize(scaledActorWidth, scaledActorHeight);
        setIdentityFlipYTranslateMatrix(st.transformMatrix, static_cast<float>(boxHeight));
        outFlipY = true;
    }

    return {boxWidth, boxHeight};
}

void FontRulesetIcons::registerRuntimeHooks() {
    models::translations::setRulesetIconLookup(
        [](std::string_view objectName) -> std::optional<std::string> {
            return FontRulesetIcons::getUtf8ForRulesetObject(std::string(objectName));
        });

    auto gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.resetFontRulesetIcons) {
        gameHooks.resetFontRulesetIcons = []() {
            FontRulesetIcons::reset();
        };
        UncivGame::setRuntimeHooks(std::move(gameHooks));
    }
}

void FontRulesetIcons::setRuntimeHooks(RuntimeHooks hooks) {
    auto& st = iconsState();
    std::lock_guard<std::mutex> lock(st.hooksMutex);
    st.hooks = std::move(hooks);
}

FontRulesetIcons::RuntimeHooks FontRulesetIcons::getRuntimeHooks() {
    auto& st = iconsState();
    std::lock_guard<std::mutex> lock(st.hooksMutex);
    return st.hooks;
}

void FontRulesetIcons::resetRuntimeHooks() {
    auto& st = iconsState();
    std::lock_guard<std::mutex> lock(st.hooksMutex);
    st.hooks = RuntimeHooks{};
}

} // namespace unciv::ui::components::fonts
