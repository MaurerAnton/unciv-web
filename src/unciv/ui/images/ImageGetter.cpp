#include "unciv/ui/images/ImageGetter.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/models/skins/SkinCache.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/images/ImageWithCustomSize.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::ui::images {

namespace {

constexpr float kOriginalFontSize = 100.0f;

struct ImageGetterState {
    std::shared_ptr<gdx::TextureAtlas> atlas;
    std::unordered_map<std::string, std::shared_ptr<gdx::TextureAtlas>> atlases;
    models::ruleset::Ruleset ruleset;
    std::unordered_map<std::string, std::shared_ptr<gdx::TextureRegionDrawable>>
        textureRegionDrawables;
    std::unordered_map<std::string, std::shared_ptr<gdx::NinePatchDrawable>> ninePatchDrawables;
};

ImageGetterState& state() {
    static ImageGetterState instance;
    return instance;
}

std::mutex& imageGetterHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ImageGetter::RuntimeHooks& imageGetterHooksSlot() {
    static ImageGetter::RuntimeHooks hooks;
    return hooks;
}

ImageGetter::RuntimeHooks currentImageGetterHooks() {
    std::lock_guard<std::mutex> lock(imageGetterHooksMutex());
    return imageGetterHooksSlot();
}

void centerActorX(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setX(parent.getWidth() / 2.0f - actor.getWidth() / 2.0f);
}

void centerActorY(gdx::Actor& actor, const gdx::Actor& parent) {
    actor.setY(parent.getHeight() / 2.0f - actor.getHeight() / 2.0f);
}

void centerActor(gdx::Actor& actor, const gdx::Actor& parent) {
    centerActorX(actor, parent);
    centerActorY(actor, parent);
}

// Mirrors Scene2dExtensions `Image.toGroup(size)`.
std::shared_ptr<gdx::Group> imageToGroup(std::shared_ptr<gdx::Image> img, float groupSize) {
    auto group = std::make_shared<gdx::Group>();
    group->setSize(groupSize, groupSize);
    img->setSize(groupSize, groupSize);
    centerActor(*img, *group);
    img->setOrigin(gdx::Align::center);
    group->addActor(std::move(img));
    return group;
}

// Mirrors `IconCircleGroup` / `Actor.surroundWithCircle(size, resizeActor, color, circleImageLocation)`.
std::shared_ptr<gdx::Group> surroundActorWithCircle(
    std::shared_ptr<gdx::Actor> actor,
    float circleSize,
    bool resizeActor = true,
    const gdx::Color& color = gdx::Color::WHITE,
    const std::string& circleImageLocation = ImageGetter::circleLocation) {
    auto group = std::make_shared<gdx::Group>();
    group->setTransform(false);
    group->setSize(circleSize, circleSize);

    auto circle = ImageGetter::getImage(circleImageLocation);
    circle->setSize(circleSize, circleSize);
    circle->setColor(color);
    group->addActor(circle);

    if (resizeActor) {
        actor->setSize(circleSize * 0.75f, circleSize * 0.75f);
    }
    centerActor(*actor, *group);
    actor->setOrigin(gdx::Align::center);
    group->addActor(std::move(actor));
    return group;
}

std::shared_ptr<gdx::Group> surroundActorWithThinCircle(
    std::shared_ptr<gdx::Actor> actor,
    const gdx::Color& color = ImageGetter::charcoal()) {
    const float thinSize = actor->getWidth() + 2.0f;
    return surroundActorWithCircle(std::move(actor), thinSize, false, color);
}

// Reads basic width/height dimensions from PNG/JPEG/BMP headers when no external decoder hook is installed.
std::pair<int, int> probeImageDimensions(const gdx::FileHandle& file) {
    const std::vector<std::uint8_t> bytes = file.readBytes();
    if (bytes.size() >= 24 && bytes[0] == 0x89u && bytes[1] == 0x50u && bytes[2] == 0x4Eu &&
        bytes[3] == 0x47u) {
        const int width = static_cast<int>((static_cast<std::uint32_t>(bytes[16]) << 24) |
                                           (static_cast<std::uint32_t>(bytes[17]) << 16) |
                                           (static_cast<std::uint32_t>(bytes[18]) << 8) |
                                           static_cast<std::uint32_t>(bytes[19]));
        const int height = static_cast<int>((static_cast<std::uint32_t>(bytes[20]) << 24) |
                                            (static_cast<std::uint32_t>(bytes[21]) << 16) |
                                            (static_cast<std::uint32_t>(bytes[22]) << 8) |
                                            static_cast<std::uint32_t>(bytes[23]));
        if (width > 0 && height > 0) {
            return {width, height};
        }
    }
    if (bytes.size() >= 26 && bytes[0] == 0x42u && bytes[1] == 0x4Du) {
        const int width = static_cast<int>(static_cast<std::uint32_t>(bytes[18]) |
                                           (static_cast<std::uint32_t>(bytes[19]) << 8) |
                                           (static_cast<std::uint32_t>(bytes[20]) << 16) |
                                           (static_cast<std::uint32_t>(bytes[21]) << 24));
        const int rawHeight = static_cast<int>(static_cast<std::uint32_t>(bytes[22]) |
                                               (static_cast<std::uint32_t>(bytes[23]) << 8) |
                                               (static_cast<std::uint32_t>(bytes[24]) << 16) |
                                               (static_cast<std::uint32_t>(bytes[25]) << 24));
        const int height = rawHeight < 0 ? -rawHeight : rawHeight;
        if (width > 0 && height > 0) {
            return {width, height};
        }
    }
    return {1, 1};
}

// Mirrors `TextureAtlas.createPatch(regionName)` using AtlasRegion::splits (left, right, top, bottom).
gdx::NinePatch createNinePatchFromRegion(const gdx::TextureAtlas::AtlasRegion& region) {
    if (region.hasSplits) {
        return gdx::NinePatch(region, region.splits[0], region.splits[1], region.splits[2],
                              region.splits[3]);
    }
    return gdx::NinePatch(region, 0, 0, 0, 0);
}

std::shared_ptr<gdx::Label> createProgressBarLabel(const gdx::Color& color,
                                                   const std::string& text,
                                                   int fontSize) {
    const ImageGetter::RuntimeHooks hooks = currentImageGetterHooks();
    if (hooks.createLabel) {
        auto custom = hooks.createLabel(text, color, fontSize, gdx::Align::center);
        if (custom != nullptr) {
            return custom;
        }
    }
    gdx::Label::LabelStyle style;
    style.font = std::make_shared<gdx::BitmapFont>(kOriginalFontSize);
    style.fontColor = color;
    auto lbl = std::make_shared<gdx::Label>(models::translations::tr(text), std::move(style));
    lbl->setAlignment(gdx::Align::center);
    lbl->setFontScale(static_cast<float>(fontSize) / kOriginalFontSize);
    return lbl;
}

std::shared_ptr<gdx::TextureRegionDrawable> createFallbackWhiteDotDrawable() {
    auto tex = std::make_shared<gdx::Texture>(1, 1, ImageGetter::whiteDotLocation);
    return std::make_shared<gdx::TextureRegionDrawable>(gdx::TextureRegion(std::move(tex), 0, 0, 1, 1));
}

} // namespace

// ============================================================================
// Static constants & state accessors
// ============================================================================

const gdx::Color ImageGetter::CHARCOAL{0x111111FFu};

const gdx::Color& ImageGetter::charcoal() {
    static const gdx::Color kCharcoal(0x111111FFu);
    return kCharcoal;
}

std::shared_ptr<gdx::TextureAtlas>& ImageGetter::atlas() {
    return state().atlas;
}

models::ruleset::Ruleset& ImageGetter::ruleset() {
    return state().ruleset;
}

void ImageGetter::setRuleset(models::ruleset::Ruleset newRuleset) {
    state().ruleset = std::move(newRuleset);
}

std::shared_ptr<gdx::TextureAtlas> ImageGetter::getSpecificAtlas(const std::string& name) {
    const auto& atlasMap = state().atlases;
    const auto it = atlasMap.find(name);
    return it != atlasMap.end() ? it->second : nullptr;
}

void ImageGetter::resetAtlases() {
    auto& atlasMap = state().atlases;
    for (auto& [key, atlasPtr] : atlasMap) {
        (void)key;
        if (atlasPtr != nullptr) {
            atlasPtr->dispose();
        }
    }
    atlasMap.clear();
}

void ImageGetter::reloadImages() {
    const models::ruleset::Ruleset currentCopy = state().ruleset;
    setNewRuleset(currentCopy, false);
}

void ImageGetter::setNewRuleset(const models::ruleset::Ruleset& newRuleset,
                                bool ignoreIfModsAreEqual) {
    auto& s = state();
    if (ignoreIfModsAreEqual && newRuleset.mods == s.ruleset.mods) {
        return;
    }

    s.ruleset = newRuleset;
    s.textureRegionDrawables.clear();
    s.ninePatchDrawables.clear();

    const RuntimeHooks hooks = currentImageGetterHooks();

    std::function<void()> awaitFontSetup;
    auto fontSetupAction = [hooks]() {
        if (UncivGame::isCurrentInitialized() && hooks.setFontFamily) {
            const auto& settings = UncivGame::current().settings;
            hooks.setFontFamily(settings.fontFamilyData, settings.getFontSize());
        }
    };
    if (hooks.startFontSetup) {
        awaitFontSetup = hooks.startFontSetup(std::move(fontSetupAction));
    } else {
        fontSetupAction();
    }

    // Load base atlases.
    loadModAtlases("", gdx::Gdx::files().internal(""));

    // Load visual mods + ruleset mods.
    gdx::OrderedSet<std::string> visualMods;
    if (UncivGame::isCurrentInitialized()) {
        for (const std::string& mod : UncivGame::current().settings.visualMods) {
            visualMods.insert(mod);
        }
    }
    for (const std::string& mod : s.ruleset.mods) {
        visualMods.insert(mod);
    }

    for (const std::string& mod : visualMods) {
        gdx::FileHandle modFolder;
        if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
            modFolder = UncivGame::current().files->getModFolder(mod);
        } else {
            modFolder = gdx::Gdx::files().local("mods").child(mod);
        }
        loadModAtlases(mod, modFolder);
    }

    models::tilesets::TileSetCache::instance().assembleTileSetConfigs(s.ruleset.mods);
    models::skins::SkinCache::instance().assembleSkinConfigs(s.ruleset.mods);

    // Ensure font setup finishes before BaseScreen.setSkin().
    if (awaitFontSetup) {
        awaitFontSetup();
    }
    if (hooks.setBaseScreenSkin) {
        hooks.setBaseScreenSkin();
    }
    if (hooks.addFontRulesetImages) {
        hooks.addFontRulesetImages(s.ruleset);
    }
}

void ImageGetter::loadModAtlases(const std::string& mod, const gdx::FileHandle& folder) {
    // See #4993 - you cannot list() on a jar file, so ImagePacker leaves the list of actual atlases.
    const gdx::FileHandle controlFile = folder.child("Atlases.json");
    gdx::OrderedSet<std::string> fileNames;
    if (controlFile.exists()) {
        try {
            const std::string raw = controlFile.readString();
            if (!gdx::str::isBlank(raw)) {
                const nlohmann::json parsed = unciv::json::json().parse(raw);
                if (!parsed.is_null()) {
                    const auto parsedNames =
                        unciv::json::json().fromJson<std::vector<std::string>>(parsed);
                    for (const std::string& name : parsedNames) {
                        fileNames.insert(name);
                    }
                }
            }
        } catch (const std::exception& ex) {
            utils::debug("Could not parse Atlases.json at %s: %s", controlFile.path(), ex.what());
        }
    }
    if (!mod.empty()) {
        // Backwards compatibility - when packed by 4.9.15+ this is already in the control file.
        fileNames.insert("game");
    }

    auto& s = state();
    for (const std::string& fileName : fileNames) {
        const gdx::FileHandle file = folder.child(fileName + ".atlas");
        if (!file.exists()) {
            continue;
        }
        const std::string extraAtlas =
            mod.empty() ? fileName : (fileName == "game" ? mod : (mod + "/" + fileName));
        std::shared_ptr<gdx::TextureAtlas> tempAtlas;
        if (const auto it = s.atlases.find(extraAtlas); it != s.atlases.end()) {
            tempAtlas = it->second;
        }
        if (tempAtlas == nullptr) {
            try {
                utils::debug("Loading %s = %s", extraAtlas, file.path());
                auto loaded = std::make_shared<gdx::TextureAtlas>();
                if (!loaded->loadFromString(file.readString(),
                                            file.parent().resolvedPath().generic_string())) {
                    utils::debug("Could not load file %s", file.path());
                    continue;
                }
                if (gdx::Gdx::app().getType() == gdx::ApplicationType::WebGL) {
                    for (const auto& region : loaded->getRegions()) {
                        if (region != nullptr) {
                            if (auto tex = region->getTexture(); tex != nullptr) {
                                tex->setFilter(gdx::Texture::TextureFilter::Linear,
                                               gdx::Texture::TextureFilter::Linear);
                            }
                        }
                    }
                }
                tempAtlas = std::move(loaded);
                s.atlases[extraAtlas] = tempAtlas;
                if (extraAtlas == "game" || s.atlas == nullptr) {
                    s.atlas = tempAtlas;
                }
            } catch (const std::exception&) {
                utils::debug("Could not load file %s", file.path());
                continue;
            }
        }

        for (const auto& region : tempAtlas->getRegions()) {
            if (region == nullptr) {
                continue;
            }
            if (gdx::str::startsWith(region->name, "Skins")) {
                const gdx::NinePatch ninePatch = createNinePatchFromRegion(*region);
                s.ninePatchDrawables[region->name] =
                    std::make_shared<gdx::NinePatchDrawable>(ninePatch);
            } else {
                s.textureRegionDrawables[region->name] =
                    std::make_shared<gdx::TextureRegionDrawable>(*region);
            }
        }
    }
}

std::vector<std::shared_ptr<gdx::Image>> ImageGetter::getLayeredImageColored(
    const std::string& baseFileName,
    const std::vector<std::optional<gdx::Color>>& colors) {
    if (!imageExists(baseFileName)) {
        return {};
    }

    std::vector<std::string> layerNames;
    layerNames.push_back(baseFileName);

    int number = 1;
    while (imageExists(baseFileName + "-" + std::to_string(number))) {
        layerNames.push_back(baseFileName + "-" + std::to_string(number));
        ++number;
    }

    std::vector<std::shared_ptr<gdx::Image>> layerList;
    layerList.reserve(layerNames.size());
    for (std::size_t i = 0; i < layerNames.size(); ++i) {
        auto img = getImage(layerNames[i]);
        if (i < colors.size() && colors[i].has_value()) {
            img->setColor(*colors[i]);
        }
        layerList.push_back(std::move(img));
    }
    return layerList;
}

std::vector<std::shared_ptr<gdx::Image>> ImageGetter::getLayeredImageColored(
    const std::string& baseFileName,
    std::initializer_list<std::optional<gdx::Color>> colors) {
    return getLayeredImageColored(baseFileName,
                                  std::vector<std::optional<gdx::Color>>(colors.begin(),
                                                                         colors.end()));
}

std::shared_ptr<gdx::Image> ImageGetter::getWhiteDot() {
    auto img = getImage(std::string(whiteDotLocation));
    img->setSize(1.0f, 1.0f);
    return img;
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::requireWhiteDotDrawable() {
    auto& drawables = state().textureRegionDrawables;
    if (const auto it = drawables.find(whiteDotLocation);
        it != drawables.end() && it->second != nullptr) {
        return it->second;
    }
    // Keep a shared fallback 1x1 white dot drawable when atlases have not been loaded yet
    // (e.g. headless unit tests).
    static std::shared_ptr<gdx::TextureRegionDrawable> fallbackWhiteDot =
        createFallbackWhiteDotDrawable();
    return fallbackWhiteDot;
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getWhiteDotDrawable() {
    return requireWhiteDotDrawable();
}

std::shared_ptr<gdx::Image> ImageGetter::getDot(const gdx::Color& dotColor) {
    auto dot = getWhiteDot();
    dot->setColor(dotColor);
    return dot;
}

std::optional<gdx::FileHandle> ImageGetter::findExternalImage(const std::string& name) {
    std::vector<gdx::FileHandle> folders;
    try {
        // For CI mod checker, local files might not be available if Gdx/UncivGame is not set up.
        if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
            for (const std::string& mod : state().ruleset.mods) {
                folders.push_back(
                    UncivGame::current().files->getLocalFile("mods/" + mod + "/ExtraImages"));
            }
        }
        folders.push_back(gdx::Gdx::files().internal("ExtraImages"));
    } catch (const std::exception& ex) {
        utils::debug("Error loading mods: %s", ex.what());
        folders.clear();
    }

    static const std::array<std::string_view, 3> kExtensions = {"", ".png", ".jpg"};
    for (const gdx::FileHandle& folder : folders) {
        for (const std::string_view ext : kExtensions) {
            const gdx::FileHandle candidate = folder.child(name + std::string(ext));
            if (candidate.exists()) {
                return candidate;
            }
        }
    }
    return std::nullopt;
}

std::shared_ptr<gdx::Image> ImageGetter::getExternalImage(const gdx::FileHandle& file) {
    // Since these are not packed in an atlas, they have no scaling filter metadata and
    // default to Nearest filter. Use Linear instead.
    const RuntimeHooks hooks = currentImageGetterHooks();
    std::shared_ptr<gdx::Texture> texture;
    if (hooks.loadExternalTexture) {
        texture = hooks.loadExternalTexture(file);
    }
    if (texture == nullptr) {
        const auto [width, height] = probeImageDimensions(file);
        texture = std::make_shared<gdx::Texture>(width, height, file.path());
    }
    texture->setFilter(gdx::Texture::TextureFilter::Linear, gdx::Texture::TextureFilter::Linear);
    return std::make_shared<ImageWithCustomSize>(gdx::TextureRegion(std::move(texture)));
}

std::shared_ptr<gdx::Image> ImageGetter::getExternalImage(const std::string& fileName) {
    return getExternalImage(gdx::Gdx::files().internal("ExtraImages/" + fileName));
}

std::shared_ptr<gdx::Image> ImageGetter::getImage(
    const std::optional<std::string>& fileName,
    const std::optional<gdx::Color>& tintColor) {
    auto img = std::make_shared<ImageWithCustomSize>(getDrawable(fileName));
    img->setColor(tintColor.value_or(gdx::Color::WHITE));
    return img;
}

std::shared_ptr<gdx::Image> ImageGetter::getImage(
    const std::string& fileName,
    const std::optional<gdx::Color>& tintColor) {
    return getImage(std::make_optional(fileName), tintColor);
}

std::shared_ptr<gdx::Image> ImageGetter::getImage(
    const char* fileName,
    const std::optional<gdx::Color>& tintColor) {
    if (fileName == nullptr) {
        return getImage(std::optional<std::string>(std::nullopt), tintColor);
    }
    return getImage(std::make_optional(std::string(fileName)), tintColor);
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawable(
    const std::optional<std::string>& fileName) {
    if (fileName.has_value()) {
        const auto& drawables = state().textureRegionDrawables;
        if (const auto it = drawables.find(*fileName);
            it != drawables.end() && it->second != nullptr) {
            return it->second;
        }
    }
    return requireWhiteDotDrawable();
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawable(
    const std::string& fileName) {
    return getDrawable(std::make_optional(fileName));
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawable(const char* fileName) {
    if (fileName == nullptr) {
        return getDrawable(std::optional<std::string>(std::nullopt));
    }
    return getDrawable(std::make_optional(std::string(fileName)));
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawableOrNull(
    const std::optional<std::string>& fileName) {
    if (!fileName.has_value()) {
        return nullptr;
    }
    const auto& drawables = state().textureRegionDrawables;
    const auto it = drawables.find(*fileName);
    return it != drawables.end() ? it->second : nullptr;
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawableOrNull(
    const std::string& fileName) {
    return getDrawableOrNull(std::make_optional(fileName));
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getDrawableOrNull(const char* fileName) {
    if (fileName == nullptr) {
        return nullptr;
    }
    return getDrawableOrNull(std::make_optional(std::string(fileName)));
}

std::shared_ptr<gdx::NinePatchDrawable> ImageGetter::getNinePatch(
    const std::optional<std::string>& fileName,
    const std::optional<gdx::Color>& tintColor) {
    std::shared_ptr<gdx::NinePatchDrawable> drawable;
    bool found = false;
    if (fileName.has_value()) {
        const auto& ninePatches = state().ninePatchDrawables;
        if (const auto it = ninePatches.find(*fileName);
            it != ninePatches.end() && it->second != nullptr) {
            drawable = it->second;
            found = true;
        }
    }

    if (!found) {
        const auto whiteDot = requireWhiteDotDrawable();
        drawable = std::make_shared<gdx::NinePatchDrawable>(
            gdx::NinePatch(whiteDot->getRegion(), 0, 0, 0, 0));
        drawable->setMinHeight(0.0f);
        drawable->setMinWidth(0.0f);
    }

    if (!tintColor.has_value()) {
        return drawable;
    }
    return drawable->tint(*tintColor);
}

std::shared_ptr<gdx::NinePatchDrawable> ImageGetter::getNinePatch(
    const std::string& fileName,
    const std::optional<gdx::Color>& tintColor) {
    return getNinePatch(std::make_optional(fileName), tintColor);
}

std::shared_ptr<gdx::NinePatchDrawable> ImageGetter::getNinePatch(
    const char* fileName,
    const std::optional<gdx::Color>& tintColor) {
    if (fileName == nullptr) {
        return getNinePatch(std::optional<std::string>(std::nullopt), tintColor);
    }
    return getNinePatch(std::make_optional(std::string(fileName)), tintColor);
}

bool ImageGetter::imageExists(const std::string& fileName) {
    return state().textureRegionDrawables.contains(fileName);
}

bool ImageGetter::imageExists(std::string_view fileName) {
    return state().textureRegionDrawables.contains(std::string(fileName));
}

bool ImageGetter::ninePatchImageExists(const std::string& fileName) {
    return state().ninePatchDrawables.contains(fileName);
}

bool ImageGetter::ninePatchImageExists(std::string_view fileName) {
    return state().ninePatchDrawables.contains(std::string(fileName));
}

std::optional<std::string> ImageGetter::findTextureRegionName(
    const gdx::TextureRegionDrawable* drawable) {
    if (drawable == nullptr) {
        return std::nullopt;
    }
    for (const auto& [key, val] : state().textureRegionDrawables) {
        if (val.get() == drawable) {
            return key;
        }
    }
    return std::nullopt;
}

std::optional<std::string> ImageGetter::findTextureRegionName(
    const std::shared_ptr<gdx::TextureRegionDrawable>& drawable) {
    return findTextureRegionName(drawable.get());
}

std::optional<std::string> ImageGetter::findNinePatchName(
    const gdx::NinePatchDrawable* drawable) {
    if (drawable == nullptr) {
        return std::nullopt;
    }
    for (const auto& [key, val] : state().ninePatchDrawables) {
        if (val.get() == drawable) {
            return key;
        }
    }
    return std::nullopt;
}

std::optional<std::string> ImageGetter::findNinePatchName(
    const std::shared_ptr<gdx::NinePatchDrawable>& drawable) {
    return findNinePatchName(drawable.get());
}

std::shared_ptr<gdx::Image> ImageGetter::getStatIcon(const std::string& statName, float size) {
    auto img = getImage("StatIcons/" + statName);
    img->setSize(size, size);
    return img;
}

bool ImageGetter::wonderImageExists(const std::string& wonderName) {
    return imageExists("WonderImages/" + wonderName);
}

std::shared_ptr<gdx::Image> ImageGetter::getWonderImage(const std::string& wonderName) {
    return getImage("WonderImages/" + wonderName);
}

std::shared_ptr<gdx::Image> ImageGetter::getNationIcon(const std::string& nation) {
    return getImage("NationIcons/" + nation);
}

std::shared_ptr<Portrait> ImageGetter::getNationPortrait(
    const models::ruleset::nation::Nation& nation, float size) {
    return std::make_shared<PortraitNation>(nation.name, size);
}

std::shared_ptr<Portrait> ImageGetter::getRandomNationPortrait(float size) {
    return std::make_shared<PortraitNation>(std::string(Constants::random), size);
}

std::shared_ptr<gdx::Image> ImageGetter::getUnitIcon(
    const models::ruleset::unit::BaseUnit& unit,
    const gdx::Color& color) {
    const std::string unitPath = "UnitIcons/" + unit.name;
    const std::string& typeName = unit.hasRuleset() ? unit.type().name : unit.unitType;
    auto img = imageExists(unitPath) ? getImage(unitPath)
                                     : getImage("UnitTypeIcons/" + typeName);
    img->setColor(color);
    return img;
}

std::shared_ptr<gdx::Group> ImageGetter::getConstructionPortrait(
    const std::string& construction, float size) {
    const auto& currentRuleset = state().ruleset;
    if (currentRuleset.buildings.contains(construction)) {
        return std::make_shared<PortraitBuilding>(construction, size);
    }
    if (currentRuleset.units.contains(construction)) {
        return std::make_shared<PortraitUnit>(construction, size);
    }
    if (models::ruleset::PerpetualConstruction::perpetualConstructionsMap().contains(
            construction)) {
        return imageToGroup(getImage("OtherIcons/Convert" + construction), size);
    }
    auto statIcon = getStatIcon(construction);
    auto circled = surroundActorWithCircle(std::move(statIcon), size);
    return surroundActorWithThinCircle(std::move(circled));
}

std::shared_ptr<gdx::Group> ImageGetter::getUniquePortrait(
    const std::string& uniqueName, float size) {
    return std::make_shared<PortraitUnique>(uniqueName, size);
}

std::shared_ptr<gdx::Group> ImageGetter::getPromotionPortrait(
    const std::string& promotionName, float size) {
    return std::make_shared<PortraitPromotion>(promotionName, size);
}

std::shared_ptr<gdx::Group> ImageGetter::getResourcePortrait(
    const std::string& resourceName, float size, int amount) {
    return std::make_shared<PortraitResource>(resourceName, size, amount);
}

std::shared_ptr<gdx::Group> ImageGetter::getTechIconPortrait(
    const std::string& techName, float circleSize) {
    return std::make_shared<PortraitTech>(techName, circleSize);
}

std::shared_ptr<Portrait> ImageGetter::getImprovementPortrait(
    const std::string& improvementName, float size, bool isPillaged) {
    return std::make_shared<PortraitImprovement>(improvementName, size, false, isPillaged);
}

std::shared_ptr<Portrait> ImageGetter::getUnitActionPortrait(
    const std::string& actionName, float size) {
    return std::make_shared<PortraitUnitAction>(actionName, size);
}

std::shared_ptr<gdx::Image> ImageGetter::getReligionIcon(const std::string& iconName) {
    return getImage("ReligionIcons/" + iconName);
}

std::shared_ptr<Portrait> ImageGetter::getReligionPortrait(
    const std::string& iconName, float size) {
    if (religionIconExists(iconName)) {
        return std::make_shared<PortraitReligion>(iconName, size);
    }
    if (const models::ruleset::Belief* belief = state().ruleset.beliefs.getPtr(iconName);
        belief != nullptr) {
        const std::string& typeName = models::ruleset::BeliefTypeUtil::name(belief->type);
        if (religionIconExists(typeName)) {
            return std::make_shared<PortraitReligion>(typeName, size);
        }
    }
    return std::make_shared<PortraitReligion>(iconName, size);
}

bool ImageGetter::religionIconExists(const std::string& iconName) {
    return imageExists("ReligionIcons/" + iconName);
}

std::shared_ptr<gdx::Image> ImageGetter::getVictoryTypeIcon(
    const std::string& victoryType,
    float size,
    const gdx::Color& tint) {
    const std::string victoryPath = "VictoryTypeIcons/" + victoryType;
    if (imageExists(victoryPath)) {
        auto img = getImage(victoryPath);
        img->setSize(size, size);
        return img;
    }
    auto img = getImage(std::string("OtherIcons/Score"));
    img->setSize(size, size);
    img->setColor(tint);
    return img;
}

std::shared_ptr<gdx::TextureRegionDrawable> ImageGetter::getCircleDrawable() {
    return getDrawable(std::string(circleLocation));
}

std::shared_ptr<gdx::Image> ImageGetter::getCircle() {
    return getImage(std::string(circleLocation));
}

std::shared_ptr<gdx::Image> ImageGetter::getCircle(
    const gdx::Color& color, std::optional<float> size) {
    auto circle = getCircle();
    circle->setColor(color);
    if (size.has_value()) {
        circle->setSize(*size, *size);
    }
    return circle;
}

std::shared_ptr<gdx::Image> ImageGetter::getTriangle() {
    return getImage(std::string("OtherIcons/Triangle"));
}

std::shared_ptr<gdx::Actor> ImageGetter::getRedCross(float size, float alpha) {
    auto redCross = getImage(std::string("OtherIcons/Close"));
    redCross->setSize(size, size);
    gdx::Color tinted = gdx::Color::RED.cpy();
    tinted.a = alpha;
    redCross->setColor(tinted);
    return redCross;
}

std::shared_ptr<gdx::Group> ImageGetter::getCrossedImage(
    std::shared_ptr<gdx::Actor> image, float iconSize) {
    auto group = std::make_shared<gdx::Group>();
    group->setTransform(false);
    group->setSize(iconSize, iconSize);
    if (image != nullptr) {
        centerActor(*image, *group);
        group->addActor(std::move(image));
    }
    auto cross = getRedCross(iconSize * 0.7f, 0.7f);
    centerActor(*cross, *group);
    group->addActor(std::move(cross));
    return group;
}

std::shared_ptr<gdx::Image> ImageGetter::getArrowImage(int align) {
    auto image = getImage(std::string("OtherIcons/ArrowRight"));
    image->setOrigin(gdx::Align::center);
    if (align == gdx::Align::left) {
        image->setRotation(180.0f);
    }
    if (align == gdx::Align::bottom) {
        image->setRotation(-90.0f);
    }
    if (align == gdx::Align::top) {
        image->setRotation(90.0f);
    }
    return image;
}

std::shared_ptr<ImageGetter::ProgressBar> ImageGetter::getProgressBarVertical(
    float width,
    float height,
    float percentComplete,
    const gdx::Color& progressColor,
    const gdx::Color& backgroundColor,
    float progressPadding) {
    auto bar = std::make_shared<ProgressBar>(width, height, true);
    bar->setBackground(backgroundColor);
    bar->setProgress(progressColor, percentComplete, progressPadding);
    return bar;
}

// ============================================================================
// ImageGetter::ProgressBar
// ============================================================================

ImageGetter::ProgressBar::ProgressBar(float width, float height, bool isVertical)
    : vertical(isVertical) {
    setTransform(false);
    setSize(width, height);
}

void ImageGetter::ProgressBar::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Group::draw(batch, parentAlpha);
}

ImageGetter::ProgressBar& ImageGetter::ProgressBar::setLabel(
    const gdx::Color& color,
    const std::string& text,
    int fontSize) {
    label = createProgressBarLabel(color, text, fontSize);
    if (label != nullptr) {
        label->setAlignment(gdx::Align::center);
        label->getStyle().fontColor = color;
        label->setFontScale(static_cast<float>(fontSize) / kOriginalFontSize);
        addActor(label);
        label->toFront();
        centerActor(*label, *this);
    }
    return *this;
}

ImageGetter::ProgressBar& ImageGetter::ProgressBar::setBackground(const gdx::Color& color) {
    background = getWhiteDot();
    if (background != nullptr) {
        background->setColor(color.cpy());
        background->setSize(getWidth(), getHeight());
        addActor(background);
        background->toBack();
        centerActor(*background, *this);
    }
    return *this;
}

ImageGetter::ProgressBar& ImageGetter::ProgressBar::setSemiProgress(
    const gdx::Color& color,
    float percentage,
    float padding) {
    secondaryPercentage = percentage;
    secondaryProgress = getWhiteDot();
    if (secondaryProgress != nullptr) {
        secondaryProgress->setColor(color.cpy());
        const float clamped = std::max(std::min(percentage, 1.0f), 0.0f);
        if (vertical) {
            secondaryProgress->setSize(getWidth() - padding * 2.0f, getHeight() * clamped);
        } else {
            secondaryProgress->setSize(getWidth() * clamped, getHeight() - padding * 2.0f);
        }
        addActor(secondaryProgress);
        if (vertical) {
            centerActorX(*secondaryProgress, *this);
        } else {
            centerActorY(*secondaryProgress, *this);
        }
    }
    if (primaryProgress != nullptr) {
        primaryProgress->toFront();
    }
    return *this;
}

ImageGetter::ProgressBar& ImageGetter::ProgressBar::setProgress(
    const gdx::Color& color,
    float percentage,
    float padding) {
    primaryPercentage = percentage;
    primaryProgress = getWhiteDot();
    if (primaryProgress != nullptr) {
        primaryProgress->setColor(color.cpy());
        const float clamped = std::max(std::min(percentage, 1.0f), 0.0f);
        if (vertical) {
            primaryProgress->setSize(getWidth() - padding * 2.0f, getHeight() * clamped);
        } else {
            primaryProgress->setSize(getWidth() * clamped, getHeight() - padding * 2.0f);
        }
        addActor(primaryProgress);
        if (vertical) {
            centerActorX(*primaryProgress, *this);
        } else {
            centerActorY(*primaryProgress, *this);
        }
    }
    return *this;
}

// ============================================================================
// Remaining ImageGetter helpers
// ============================================================================

std::shared_ptr<gdx::Table> ImageGetter::getHealthBar(
    float currentHealth,
    float maxHealth,
    float healthBarSize,
    float height) {
    const float healthPercent = currentHealth / maxHealth;
    auto healthBar = std::make_shared<gdx::Table>();

    auto healthPartOfBar = getWhiteDot();
    if (healthPercent > 2.0f / 3.0f) {
        healthPartOfBar->setColor(gdx::Color::GREEN);
    } else if (healthPercent > 1.0f / 3.0f) {
        healthPartOfBar->setColor(gdx::Color::ORANGE);
    } else {
        healthPartOfBar->setColor(gdx::Color::RED);
    }
    healthBar->add(healthPartOfBar).size(healthBarSize * healthPercent, height);

    auto emptyPartOfBar = getDot(charcoal());
    healthBar->add(emptyPartOfBar).size(healthBarSize * (1.0f - healthPercent), height);

    healthBar->pad(1.0f);
    healthBar->pack();

    const RuntimeHooks hooks = currentImageGetterHooks();
    if (hooks.getUiBackground) {
        healthBar->setBackground(
            hooks.getUiBackground("General/HealthBar", std::nullopt, charcoal()));
    } else {
        models::skins::SkinStrings skinStrings;
        healthBar->setBackground(
            skinStrings.getUiBackground("General/HealthBar", std::nullopt, charcoal()));
    }
    return healthBar;
}

std::shared_ptr<gdx::Image> ImageGetter::getLine(
    float startX, float startY, float endX, float endY, float width) {
    // A. Get a pixel dot, set its width to the required length (hypotenuse)
    auto line = getWhiteDot();
    const double deltaX = static_cast<double>(startX - endX);
    const double deltaY = static_cast<double>(startY - endY);
    line->setWidth(static_cast<float>(std::sqrt(deltaX * deltaX + deltaY * deltaY)));
    line->setHeight(width);

    // B. Set its rotational center, and set its rotation
    line->setOrigin(gdx::Align::center);
    constexpr double radiansToDegrees = 180.0 / static_cast<double>(gdx::MathUtils::PI);
    line->setRotation(static_cast<float>(std::atan2(deltaY, deltaX) * radiansToDegrees));

    // C. Center it on the point where you want its center to be
    line->setX((startX + endX) / 2.0f - line->getWidth() / 2.0f);
    line->setY((startY + endY) / 2.0f - line->getHeight() / 2.0f);

    return line;
}

std::shared_ptr<gdx::Image> ImageGetter::getSpecialistIcon(const gdx::Color& color) {
    auto specialist = getImage(std::string("StatIcons/Specialist"));
    specialist->setColor(color);
    return specialist;
}

std::vector<std::string> ImageGetter::getAllImageNames() {
    std::vector<std::string> names;
    const auto& drawables = state().textureRegionDrawables;
    names.reserve(drawables.size());
    for (const auto& [key, val] : drawables) {
        (void)val;
        names.push_back(key);
    }
    return names;
}

std::vector<std::string> ImageGetter::getAvailableSkins() {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    for (const auto& [key, val] : state().ninePatchDrawables) {
        (void)val;
        const auto parts = gdx::str::split(key, '/');
        if (parts.size() > 1 && seen.insert(parts[1]).second) {
            result.push_back(parts[1]);
        }
    }
    return result;
}

std::vector<std::string> ImageGetter::getAvailableTilesets() {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    for (const auto& [key, val] : state().textureRegionDrawables) {
        (void)val;
        if (!gdx::str::startsWith(key, "TileSets") || gdx::str::contains(key, "/Units/")) {
            continue;
        }
        const auto parts = gdx::str::split(key, '/');
        if (parts.size() > 1 && seen.insert(parts[1]).second) {
            result.push_back(parts[1]);
        }
    }
    return result;
}

std::vector<std::string> ImageGetter::getAvailableUnitsets() {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    for (const auto& [key, val] : state().textureRegionDrawables) {
        (void)val;
        if (!gdx::str::startsWith(key, "TileSets") || !gdx::str::contains(key, "/Units/")) {
            continue;
        }
        const auto parts = gdx::str::split(key, '/');
        if (parts.size() > 1 && seen.insert(parts[1]).second) {
            result.push_back(parts[1]);
        }
    }
    return result;
}

void ImageGetter::registerRuntimeHooks() {
    // Wire UncivGame::RuntimeHooks ImageGetter callbacks.
    auto gameHooks = UncivGame::getRuntimeHooks();
    gameHooks.resetImageGetterAtlases = []() { ImageGetter::resetAtlases(); };
    gameHooks.reloadImageGetterImages = []() { ImageGetter::reloadImages(); };
    gameHooks.setImageGetterRuleset =
        [](const std::shared_ptr<models::ruleset::Ruleset>& rulesetPtr) {
            if (rulesetPtr != nullptr) {
                ImageGetter::setRuleset(*rulesetPtr);
            }
        };
    gameHooks.setImageGetterNewRuleset =
        [](const models::ruleset::Ruleset& newRuleset, bool ignoreIfModsAreEqual) {
            ImageGetter::setNewRuleset(newRuleset, ignoreIfModsAreEqual);
        };
    UncivGame::setRuntimeHooks(std::move(gameHooks));

    // Wire SkinStrings, SkinCache, and TileSetCache providers.
    models::skins::SkinStrings::setImageProviders(
        [](const std::string& location) -> bool {
            return ImageGetter::ninePatchImageExists(location);
        },
        [](const std::optional<std::string>& location,
           const std::optional<gdx::Color>& tint) -> std::shared_ptr<gdx::NinePatchDrawable> {
            return ImageGetter::getNinePatch(location, tint);
        });
    models::skins::SkinCache::instance().setAvailableSkinsProvider(
        []() { return ImageGetter::getAvailableSkins(); });
    models::tilesets::TileSetCache::instance().setAvailableTileSetsProvider(
        []() { return ImageGetter::getAvailableTilesets(); });

    // Wire RulesetValidator & BaseUnit image checks.
    auto validatorHooks = models::ruleset::validation::RulesetValidator::getRuntimeHooks();
    validatorHooks.imageExists = [](std::string_view imageName) -> bool {
        return ImageGetter::imageExists(imageName);
    };
    validatorHooks.findExternalImage = [](std::string_view imageName) -> bool {
        return ImageGetter::findExternalImage(std::string(imageName)).has_value();
    };
    models::ruleset::validation::RulesetValidator::setRuntimeHooks(std::move(validatorHooks));

    auto baseUnitHooks = models::ruleset::unit::BaseUnit::getRuntimeHooks();
    baseUnitHooks.imageExists = [](std::string_view imageName) -> bool {
        return ImageGetter::imageExists(imageName);
    };
    models::ruleset::unit::BaseUnit::setRuntimeHooks(std::move(baseUnitHooks));
}

void ImageGetter::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(imageGetterHooksMutex());
    imageGetterHooksSlot() = std::move(hooks);
}

ImageGetter::RuntimeHooks ImageGetter::getRuntimeHooks() {
    return currentImageGetterHooks();
}

void ImageGetter::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(imageGetterHooksMutex());
    imageGetterHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::images
