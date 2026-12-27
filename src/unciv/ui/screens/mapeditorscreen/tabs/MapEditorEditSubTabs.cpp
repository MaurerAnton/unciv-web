#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorEditSubTabs.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorEditTab.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <mutex>
#include <optional>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& markupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorMarkupRuntimeHooks& markupHooksSlot() {
    static MapEditorMarkupRuntimeHooks hooks;
    return hooks;
}

MapEditorMarkupRuntimeHooks currentMarkupHooks() {
    std::lock_guard<std::mutex> lock(markupHooksMutex());
    return markupHooksSlot();
}

bool hasProtocol(std::string_view link) {
    return gdx::str::startsWith(link, "http://") || gdx::str::startsWith(link, "https://") ||
           gdx::str::startsWith(link, "mailto:");
}

bool isHexSlice(std::string_view s, std::size_t start, std::size_t length) {
    if (length == 0 || start + length > s.size()) return false;
    for (std::size_t i = start; i < start + length; ++i) {
        const char c = s[i];
        const bool isDigit = (c >= '0' && c <= '9');
        const bool isLowerHex = (c >= 'a' && c <= 'f');
        const bool isUpperHex = (c >= 'A' && c <= 'F');
        if (!isDigit && !isLowerHex && !isUpperHex) return false;
    }
    return true;
}

gdx::Color parseFormattedLineColor(const std::string& colorStr) {
    if (colorStr.empty()) return gdx::Color::WHITE;
    if (colorStr[0] == '#' && isHexSlice(colorStr, 1, 3)) {
        if (isHexSlice(colorStr, 1, 6)) {
            return gdx::Color::valueOf(colorStr);
        }
        std::string hex6;
        hex6.reserve(6);
        hex6.push_back(colorStr[1]);
        hex6.push_back(colorStr[1]);
        hex6.push_back(colorStr[2]);
        hex6.push_back(colorStr[2]);
        hex6.push_back(colorStr[3]);
        hex6.push_back(colorStr[3]);
        return gdx::Color::valueOf(hex6);
    }
    const std::string upper = gdx::str::toUpper(colorStr);
    if (upper == "WHITE") return gdx::Color::WHITE;
    if (upper == "BLACK") return gdx::Color::BLACK;
    if (upper == "GRAY" || upper == "GREY") return gdx::Color::GRAY;
    if (upper == "LIGHT_GRAY") return gdx::Color::LIGHT_GRAY;
    if (upper == "DARK_GRAY") return gdx::Color::DARK_GRAY;
    if (upper == "RED") return gdx::Color::RED;
    if (upper == "GREEN") return gdx::Color::GREEN;
    if (upper == "BLUE") return gdx::Color::BLUE;
    if (upper == "GOLD") return gdx::Color::GOLD;
    if (upper == "YELLOW") return gdx::Color::YELLOW;
    if (upper == "ORANGE") return gdx::Color::ORANGE;
    if (upper == "BROWN") return gdx::Color::BROWN;
    if (upper == "FIREBRICK") return gdx::Color::FIREBRICK;
    if (upper == "SCARLET") return gdx::Color::SCARLET;
    if (upper == "CORAL") return gdx::Color::CORAL;
    if (upper == "SKY") return gdx::Color::SKY;
    if (upper == "CYAN") return gdx::Color::CYAN;
    if (upper == "LIME") return gdx::Color::LIME;
    if (upper == "FOREST") return gdx::Color::FOREST;
    if (upper == "PURPLE") return gdx::Color::PURPLE;
    return gdx::Color::WHITE;
}

std::shared_ptr<gdx::Actor> resolveCategoryIcon(const std::string& iconPath, float iconSize) {
    if (iconPath.empty()) return nullptr;
    const std::size_t slash = iconPath.find('/');
    if (slash == std::string::npos || slash + 1 >= iconPath.size()) return nullptr;
    const std::string category = iconPath.substr(0, slash);
    const std::string entryName = iconPath.substr(slash + 1);

    if (category == "Resource") {
        return images::ImageGetter::getResourcePortrait(entryName, iconSize);
    }
    if (category == "Improvement") {
        return images::ImageGetter::getImprovementPortrait(entryName, iconSize);
    }
    if (category == "Nation") {
        if (const auto* nation = images::ImageGetter::ruleset().nations.getPtr(entryName)) {
            return images::ImageGetter::getNationPortrait(*nation, iconSize);
        }
        return images::ImageGetter::getNationIcon(entryName);
    }
    if (category == "Terrain") {
        auto img = images::ImageGetter::getImage(std::string("TileSets/") +
                                                 Constants::defaultTileset + "/Tiles/" +
                                                 entryName);
        if (img) img->setSize(iconSize, iconSize);
        return img;
    }
    if (category == "Technology") {
        return images::ImageGetter::getTechIconPortrait(entryName, iconSize);
    }
    if (category == "Promotion") {
        return images::ImageGetter::getPromotionPortrait(entryName, iconSize);
    }
    if (category == "Building" || category == "Wonder" || category == "Unit") {
        return images::ImageGetter::getConstructionPortrait(entryName, iconSize);
    }
    auto img = images::ImageGetter::getImage(iconPath);
    if (img) img->setSize(iconSize, iconSize);
    return img;
}

std::shared_ptr<gdx::Actor> renderSingleLine(const objectdescriptions::FormattedLineData& line,
                                             float labelWidth,
                                             MarkupIconDisplay iconDisplay) {
    const MapEditorMarkupRuntimeHooks hooks = currentMarkupHooks();
    if (hooks.renderFormattedLine) {
        if (auto actor = hooks.renderFormattedLine(line, labelWidth, iconDisplay)) {
            return actor;
        }
    }
    return renderFormattedLineFallback(line, labelWidth, iconDisplay);
}

std::shared_ptr<gdx::Table> renderLineList(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth,
    float padding,
    MarkupIconDisplay iconDisplay,
    std::function<void(const std::string&)> linkAction) {
    const MapEditorMarkupRuntimeHooks hooks = currentMarkupHooks();
    if (hooks.renderMarkup) {
        if (auto table = hooks.renderMarkup(lines, labelWidth, padding, iconDisplay, linkAction)) {
            return table;
        }
    }
    return renderMarkupFallback(lines, labelWidth, padding, iconDisplay, std::move(linkAction));
}

models::metadata::LocaleCollator resolveCollator() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.getCollatorFromLocale();
    }
    return models::metadata::LocaleCollator();
}

} // namespace

void setMapEditorMarkupRuntimeHooks(MapEditorMarkupRuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(markupHooksMutex());
    markupHooksSlot() = std::move(hooks);
}

MapEditorMarkupRuntimeHooks getMapEditorMarkupRuntimeHooks() {
    return currentMarkupHooks();
}

void resetMapEditorMarkupRuntimeHooks() {
    std::lock_guard<std::mutex> lock(markupHooksMutex());
    markupHooksSlot() = MapEditorMarkupRuntimeHooks{};
}

std::shared_ptr<gdx::Actor> renderFormattedLineFallback(
    const objectdescriptions::FormattedLineData& line,
    float labelWidth,
    MarkupIconDisplay iconDisplay) {
    constexpr std::array<int, 9> kHeaderSizes = {
        Constants::defaultFontSize, 36, 32, 27, 24, 21, 15, 12, 9
    };
    constexpr float kMinIconSize = 30.0f;
    constexpr float kIconPad = 5.0f;
    constexpr float kIndentPad = 30.0f;
    constexpr int kIndentOneAtNumIcons = 2;

    if (!line.extraImage.empty()) {
        auto table = std::make_shared<gdx::Table>();
        std::shared_ptr<gdx::Image> image;
        if (images::ImageGetter::imageExists(line.extraImage)) {
            image = images::ImageGetter::getImage(line.extraImage);
        } else if (auto externalFile = images::ImageGetter::findExternalImage(line.extraImage)) {
            image = images::ImageGetter::getExternalImage(*externalFile);
        }
        if (image) {
            const float maxSize = std::isnan(line.imageSize) ? labelWidth : line.imageSize;
            const float imgW = image->getWidth() > 0.0f ? image->getWidth() : maxSize;
            const float imgH = image->getHeight() > 0.0f ? image->getHeight() : maxSize;
            float w = maxSize;
            float h = maxSize;
            if (imgW > imgH && imgW > 0.0f) {
                h = maxSize * imgH / imgW;
            } else if (imgH > 0.0f) {
                w = maxSize * imgW / imgH;
            }
            table->add(image).size(w, h);
        }
        return table;
    }

    int fontSize = Constants::defaultFontSize;
    if (line.header >= 1 && line.header < static_cast<int>(kHeaderSizes.size())) {
        fontSize = kHeaderSizes[static_cast<std::size_t>(line.header)];
    } else if (line.size != objectdescriptions::FormattedLineData::kDefaultSize) {
        fontSize = line.size;
    }

    const gdx::Color displayColor = parseFormattedLineColor(line.color);
    const gdx::Color labelColor = line.starred ? gdx::Color::WHITE : displayColor;
    const bool isExternal = hasProtocol(line.link);
    const bool isInternal = !isExternal && !line.link.empty();
    const bool hasLink = isExternal || isInternal;
    const std::string iconToDisplay =
        !line.icon.empty() ? line.icon : (isInternal ? line.link : std::string());
    const std::string textToDisplay =
        (line.text.empty() && isExternal) ? line.link : line.text;
    const int align = line.centered ? gdx::Align::center : gdx::Align::left;

    auto table = std::make_shared<gdx::Table>();
    int iconCount = 0;
    const float iconSize = (std::max)(kMinIconSize, static_cast<float>(fontSize) * 1.5f);

    if (hasLink && iconDisplay == MarkupIconDisplay::All) {
        table->add(images::ImageGetter::getImage("OtherIcons/Link"))
            .size(iconSize)
            .padRight(kIconPad);
        ++iconCount;
    }
    if (iconDisplay != MarkupIconDisplay::None && !iconToDisplay.empty()) {
        if (auto iconActor = resolveCategoryIcon(iconToDisplay, iconSize)) {
            if (line.iconCrossed) {
                table->add(images::ImageGetter::getCrossedImage(std::move(iconActor), iconSize))
                    .size(iconSize)
                    .padRight(kIconPad);
            } else {
                table->add(std::move(iconActor)).size(iconSize).padRight(kIconPad);
            }
            ++iconCount;
        }
    }
    if (line.starred) {
        auto star = images::ImageGetter::getImage("OtherIcons/Star");
        star->setColor(displayColor);
        table->add(std::move(star)).size(iconSize).padRight(kIconPad);
        ++iconCount;
    }

    if (!textToDisplay.empty()) {
        const float usedWidth = static_cast<float>(iconCount) * (iconSize + kIconPad);
        float extraIndentWidth = 0.0f;
        if (!line.centered) {
            if (line.indent == 0 && iconCount == 0) {
                extraIndentWidth = 0.0f;
            } else if (line.indent == 0) {
                extraIndentWidth = kIconPad;
            } else if (iconCount == 0) {
                extraIndentWidth = static_cast<float>(line.indent) * kIndentPad - usedWidth;
            } else {
                extraIndentWidth = static_cast<float>(line.indent - 1) * kIndentPad +
                                   static_cast<float>(kIndentOneAtNumIcons) *
                                       (kMinIconSize + kIconPad) +
                                   kIconPad - usedWidth;
            }
            if (extraIndentWidth < 0.0f) extraIndentWidth = 0.0f;
        }

        const bool hideIcons = (iconCount != 0);
        std::shared_ptr<gdx::Label> label;
        // UTF-8 encoding of U+00AB LEFT-POINTING DOUBLE ANGLE QUOTATION MARK
        if (textToDisplay.find("\xC2\xAB") != std::string::npos) {
            auto cml = std::make_shared<components::widgets::ColorMarkupLabel>(
                textToDisplay, fontSize, gdx::Color::WHITE, hideIcons);
            cml->setWrap(labelWidth > 0.0f);
            label = std::move(cml);
        } else {
            label = components::extensions::toLabel(
                textToDisplay, labelColor, fontSize, align, hideIcons);
            label->setWrap(labelWidth > 0.0f);
        }
        label->setAlignment(align);

        const float padRight = line.centered ? (usedWidth + extraIndentWidth) : 0.0f;
        if (labelWidth == 0.0f) {
            table->add(std::move(label))
                .padLeft(extraIndentWidth)
                .padRight(padRight)
                .align(align);
        } else {
            const float targetW = (std::max)(
                labelWidth - usedWidth - extraIndentWidth - padRight, labelWidth * 0.5f);
            table->add(std::move(label)).width(targetW).padRight(padRight).align(align);
        }
    }

    return table;
}

std::shared_ptr<gdx::Table> renderMarkupFallback(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth,
    float padding,
    MarkupIconDisplay iconDisplay,
    std::function<void(const std::string&)> linkAction) {
    constexpr float kEmptyLineHeight = 10.0f;
    constexpr float kSeparatorTopPadding = 10.0f;
    constexpr float kSeparatorBottomPadding = 10.0f;

    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(padding).align(gdx::Align::left);

    for (const auto& line : lines) {
        if (line.isEmpty()) {
            table->add().padTop(kEmptyLineHeight).row();
            continue;
        }
        if (line.separator) {
            const float sepHeight =
                (line.size == objectdescriptions::FormattedLineData::kDefaultSize)
                    ? 2.0f
                    : static_cast<float>(line.size);
            components::extensions::addSeparator(
                *table, parseFormattedLineColor(line.color), 1, sepHeight)
                .pad(kSeparatorTopPadding, 0.0f, kSeparatorBottomPadding, 0.0f);
            continue;
        }

        auto actor = renderSingleLine(line, labelWidth, iconDisplay);
        const bool isExternal = hasProtocol(line.link);
        const bool isInternal = !isExternal && !line.link.empty();
        if (isInternal && linkAction) {
            const std::string linkValue = line.link;
            components::input::onClick(*actor, [linkAction, linkValue]() { linkAction(linkValue); });
        } else if (isExternal) {
            const std::string linkValue = line.link;
            components::input::onClick(
                *actor, [linkValue]() { gdx::Gdx::net().openURI(linkValue); });
            components::input::onRightClick(
                *actor, [linkValue]() { gdx::Gdx::app().getClipboard().setContents(linkValue); });
        }

        const int align = line.centered ? gdx::Align::center : gdx::Align::left;
        if (labelWidth == 0.0f) {
            table->add(std::move(actor)).align(align).row();
        } else {
            table->add(std::move(actor)).width(labelWidth).align(align).row();
        }
    }

    table->pack();
    return table;
}

// ============================================================================
// MapEditorEditTerrainTab
// ============================================================================

MapEditorEditTerrainTab::MapEditorEditTerrainTab(MapEditorEditTab& editTab,
                                                 const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    top();
    defaults().pad(10.0f).fillX().left();
    add(renderLineList(
            getTerrains(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& terrainName) {
                editTab_.setBrush(
                    terrainName,
                    "Terrain/" + terrainName,
                    [terrainName](logic::map::tile::Tile& tile) {
                        tile.baseTerrain = terrainName;
                        tile.naturalWonder = std::nullopt;
                    });
            }))
        .row();
}

std::vector<const models::ruleset::tile::Terrain*> MapEditorEditTerrainTab::allTerrains() const {
    std::vector<const models::ruleset::tile::Terrain*> result;
    const auto& ignoreCond = models::ruleset::unique::GameContext::ignoreConditionalsContext();
    for (const auto& [key, terrain] : ruleset_.terrains) {
        (void)key;
        if (!models::ruleset::tile::TerrainTypeUtil::isBaseTerrain(terrain.type)) continue;
        if (terrain.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor,
                              ignoreCond)) {
            continue;
        }
        result.push_back(&terrain);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData> MapEditorEditTerrainTab::getTerrains() const {
    std::vector<objectdescriptions::FormattedLineData> lines;
    for (const auto* terrain : allTerrains()) {
        objectdescriptions::FormattedLineData::Params params;
        params.text = terrain->name;
        params.link = terrain->name;
        params.icon = "Terrain/" + terrain->name;
        params.size = 32;
        lines.emplace_back(params);
    }
    return lines;
}

bool MapEditorEditTerrainTab::isDisabled() const {
    return false;
}

// ============================================================================
// MapEditorEditFeaturesTab
// ============================================================================

MapEditorEditFeaturesTab::MapEditorEditFeaturesTab(MapEditorEditTab& editTab,
                                                   const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    top();
    defaults().pad(10.0f).fillX().left();
    const auto features = allowedFeatures();
    if (!features.empty()) {
        addFeatures(*features.front());
    }
}

void MapEditorEditFeaturesTab::addFeatures(const models::ruleset::tile::Terrain& firstFeature) {
    const std::string eraserIcon = "Terrain/" + firstFeature.name;
    objectdescriptions::FormattedLineData::Params eraserParams;
    eraserParams.text = "Remove features";
    eraserParams.icon = eraserIcon;
    eraserParams.size = 32;
    eraserParams.iconCrossed = true;
    auto eraserActor = renderSingleLine(
        objectdescriptions::FormattedLineData(eraserParams), 0.0f, MarkupIconDisplay::All);
    components::input::onClick(*eraserActor, [this, eraserIcon]() {
        editTab_.setBrush(
            "Remove features",
            eraserIcon,
            MapEditorEditTab::BrushHandlerType::Tile,
            /*pediaLink=*/"",
            /*isRemove=*/true,
            [](logic::map::tile::Tile& tile) { tile.removeTerrainFeatures(); });
    });
    add(std::move(eraserActor)).padBottom(0.0f).row();

    add(renderLineList(
            getFeatures(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& featureName) {
                editTab_.setBrush(
                    featureName,
                    "Terrain/" + featureName,
                    [featureName](logic::map::tile::Tile& tile) {
                        if (!gdx::contains(tile.terrainFeatures, featureName)) {
                            tile.addTerrainFeature(featureName);
                        }
                    });
            }))
        .padTop(0.0f)
        .row();
}

std::vector<const models::ruleset::tile::Terrain*> MapEditorEditFeaturesTab::allowedFeatures()
    const {
    std::vector<const models::ruleset::tile::Terrain*> result;
    const auto& ignoreCond = models::ruleset::unique::GameContext::ignoreConditionalsContext();
    for (const auto& [key, terrain] : ruleset_.terrains) {
        (void)key;
        if (terrain.type != models::ruleset::tile::TerrainType::TerrainFeature) continue;
        if (terrain.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor,
                              ignoreCond)) {
            continue;
        }
        result.push_back(&terrain);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData> MapEditorEditFeaturesTab::getFeatures() const {
    std::vector<objectdescriptions::FormattedLineData> lines;
    for (const auto* terrain : allowedFeatures()) {
        objectdescriptions::FormattedLineData::Params params;
        params.text = terrain->name;
        params.link = terrain->name;
        params.icon = "Terrain/" + terrain->name;
        params.size = 32;
        lines.emplace_back(params);
    }
    return lines;
}

bool MapEditorEditFeaturesTab::isDisabled() const {
    return allowedFeatures().empty();
}

// ============================================================================
// MapEditorEditWondersTab
// ============================================================================

MapEditorEditWondersTab::MapEditorEditWondersTab(MapEditorEditTab& editTab,
                                                 const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    top();
    defaults().pad(10.0f).fillX().left();
    add(renderLineList(
            getWonders(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& wonderName) {
                editTab_.setBrush(
                    wonderName,
                    "Terrain/" + wonderName,
                    [this, wonderName](logic::map::tile::Tile& tile) {
                        // Normally the caller would ensure compliance, but here we place it unconditionally.
                        const auto* wonder = ruleset_.terrains.getPtr(wonderName);
                        if (wonder != nullptr && wonder->turnsInto.has_value()) {
                            tile.baseTerrain = *wonder->turnsInto;
                        }
                        tile.removeTerrainFeatures();
                        tile.naturalWonder = wonderName;
                    });
            }))
        .row();
}

std::vector<const models::ruleset::tile::Terrain*> MapEditorEditWondersTab::allowedWonders() const {
    std::vector<const models::ruleset::tile::Terrain*> result;
    const auto& ignoreCond = models::ruleset::unique::GameContext::ignoreConditionalsContext();
    for (const auto& [key, terrain] : ruleset_.terrains) {
        (void)key;
        if (terrain.type != models::ruleset::tile::TerrainType::NaturalWonder) continue;
        if (terrain.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor,
                              ignoreCond)) {
            continue;
        }
        result.push_back(&terrain);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData> MapEditorEditWondersTab::getWonders() const {
    std::vector<objectdescriptions::FormattedLineData> lines;
    for (const auto* terrain : allowedWonders()) {
        objectdescriptions::FormattedLineData::Params params;
        params.text = terrain->name;
        params.link = terrain->name;
        params.icon = "Terrain/" + terrain->name;
        params.size = 32;
        lines.emplace_back(params);
    }
    return lines;
}

bool MapEditorEditWondersTab::isDisabled() const {
    return allowedWonders().empty();
}

// ============================================================================
// MapEditorEditResourcesTab
// ============================================================================

MapEditorEditResourcesTab::MapEditorEditResourcesTab(MapEditorEditTab& editTab,
                                                     const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    top();
    defaults().pad(10.0f).fillX().left();
    const auto resources = allowedResources();
    if (!resources.empty()) {
        addResources(*resources.front());
    }
}

void MapEditorEditResourcesTab::addResources(
    const models::ruleset::tile::TileResource& firstResource) {
    const std::string eraserIcon = "Resource/" + firstResource.name;
    objectdescriptions::FormattedLineData::Params eraserParams;
    eraserParams.text = "Remove resource";
    eraserParams.icon = eraserIcon;
    eraserParams.size = 32;
    eraserParams.iconCrossed = true;
    auto eraserActor = renderSingleLine(
        objectdescriptions::FormattedLineData(eraserParams), 0.0f, MarkupIconDisplay::All);
    components::input::onClick(*eraserActor, [this, eraserIcon]() {
        editTab_.setBrush(
            "Remove resource",
            eraserIcon,
            MapEditorEditTab::BrushHandlerType::Tile,
            /*pediaLink=*/"",
            /*isRemove=*/true,
            [](logic::map::tile::Tile& tile) {
                tile.clearTileResource();
                tile.resourceAmount = 0;
            });
    });
    add(std::move(eraserActor)).padBottom(0.0f).row();

    add(renderLineList(
            getResources(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& resourceName) {
                const auto* resource = ruleset_.tileResources.getPtr(resourceName);
                if (resource == nullptr) return;
                editTab_.setBrush(
                    resourceName,
                    resource->makeLink(),
                    [this, resource](logic::map::tile::Tile& tile) {
                        const auto* currentRes = tile.getTileResource();
                        if (currentRes != nullptr && *currentRes == *resource &&
                            resource->resourceType ==
                                models::ruleset::tile::ResourceType::Strategic) {
                            tile.resourceAmount = (std::min)(tile.resourceAmount + 1, 42);
                        } else {
                            tile.setTileResource(*resource, std::nullopt, editTab_.randomness.RNG);
                        }
                    });
            }))
        .padTop(0.0f)
        .row();
}

std::vector<const models::ruleset::tile::TileResource*>
MapEditorEditResourcesTab::allowedResources() const {
    std::vector<const models::ruleset::tile::TileResource*> result;
    const auto& ignoreCond = models::ruleset::unique::GameContext::ignoreConditionalsContext();
    for (const auto& [key, resource] : ruleset_.tileResources) {
        (void)key;
        if (resource.hasUnique(models::ruleset::unique::UniqueType::CityStateOnlyResource)) {
            continue;
        }
        if (resource.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor,
                               ignoreCond)) {
            continue;
        }
        result.push_back(&resource);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData> MapEditorEditResourcesTab::getResources() const {
    std::vector<objectdescriptions::FormattedLineData> lines;
    auto lastGroup = models::ruleset::tile::ResourceType::Bonus;
    for (const auto* resource : allowedResources()) {
        const std::string& name = resource->name;
        if (resource->resourceType != lastGroup) {
            lastGroup = resource->resourceType;
            objectdescriptions::FormattedLineData::Params sepParams;
            sepParams.separator = true;
            sepParams.color = "#888";
            lines.emplace_back(sepParams);
        }
        objectdescriptions::FormattedLineData::Params params;
        params.text = name;
        params.link = name;
        params.icon = "Resource/" + name;
        params.size = 32;
        lines.emplace_back(params);
    }
    return lines;
}

bool MapEditorEditResourcesTab::isDisabled() const {
    return allowedResources().empty();
}

// ============================================================================
// MapEditorEditImprovementsTab
// ============================================================================

MapEditorEditImprovementsTab::MapEditorEditImprovementsTab(
    MapEditorEditTab& editTab,
    const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    top();
    defaults().pad(10.0f).fillX().left();
    const auto improvements = allowedImprovements();
    if (!improvements.empty()) {
        addImprovements(*improvements.front());
    }
}

void MapEditorEditImprovementsTab::addImprovements(
    const models::ruleset::tile::TileImprovement& firstImprovement) {
    const std::string eraserIcon = "Improvement/" + firstImprovement.name;
    objectdescriptions::FormattedLineData::Params eraserParams;
    eraserParams.text = "Remove improvement";
    eraserParams.icon = eraserIcon;
    eraserParams.size = 32;
    eraserParams.iconCrossed = true;
    auto eraserActor = renderSingleLine(
        objectdescriptions::FormattedLineData(eraserParams), 0.0f, MarkupIconDisplay::All);
    components::input::onClick(*eraserActor, [this, eraserIcon]() {
        editTab_.setBrush(
            "Remove improvement",
            eraserIcon,
            MapEditorEditTab::BrushHandlerType::Tile,
            /*pediaLink=*/"",
            /*isRemove=*/true,
            [](logic::map::tile::Tile& tile) {
                tile.removeImprovement();
                tile.removeRoad();
            });
    });
    add(std::move(eraserActor)).padBottom(0.0f).row();

    add(renderLineList(
            getImprovements(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& improvementName) {
                const auto road = logic::map::tile::RoadStatusUtil::safeValueOf(improvementName);
                if (road.has_value()) {
                    const auto roadVal = *road;
                    editTab_.setBrush(
                        improvementName,
                        "Improvement/" + improvementName,
                        MapEditorEditTab::BrushHandlerType::Road,
                        [roadVal](logic::map::tile::Tile& tile) {
                            tile.setRoadStatus(
                                tile.roadStatus == roadVal ? logic::map::tile::RoadStatus::None
                                                           : roadVal,
                                nullptr);
                        });
                } else {
                    editTab_.setBrush(
                        improvementName,
                        "Improvement/" + improvementName,
                        [improvementName](logic::map::tile::Tile& tile) {
                            tile.setImprovement(improvementName);
                        });
                }
            }))
        .padTop(0.0f)
        .row();
}

std::vector<const models::ruleset::tile::TileImprovement*>
MapEditorEditImprovementsTab::allowedImprovements() const {
    std::vector<const models::ruleset::tile::TileImprovement*> result;
    const auto& ignoreCond = models::ruleset::unique::GameContext::ignoreConditionalsContext();
    for (const auto& [key, improvement] : ruleset_.tileImprovements) {
        (void)key;
        if (improvement.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor,
                                  ignoreCond)) {
            continue;
        }
        result.push_back(&improvement);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData>
MapEditorEditImprovementsTab::getImprovements() const {
    std::vector<objectdescriptions::FormattedLineData> lines;
    int lastGroup = 0;
    for (const auto* improvement : allowedImprovements()) {
        const std::string& name = improvement->name;
        const int group = improvementGroup(*improvement);
        if (group != lastGroup) {
            lastGroup = group;
            objectdescriptions::FormattedLineData::Params sepParams;
            sepParams.separator = true;
            sepParams.color = "#888";
            lines.emplace_back(sepParams);
        }
        objectdescriptions::FormattedLineData::Params params;
        params.text = name;
        params.link = name;
        params.icon = "Improvement/" + name;
        params.size = 32;
        lines.emplace_back(params);
    }
    return lines;
}

bool MapEditorEditImprovementsTab::isDisabled() const {
    return allowedImprovements().empty();
}

int MapEditorEditImprovementsTab::improvementGroup(
    const models::ruleset::tile::TileImprovement& improvement) {
    if (logic::map::tile::RoadStatusUtil::safeValueOf(improvement.name).has_value()) {
        return 2;
    }
    if (gdx::contains(improvement.uniques, std::string("Great Improvement"))) {
        return 3;
    }
    if (improvement.uniqueTo.has_value()) {
        return 4;
    }
    if (gdx::contains(improvement.uniques, std::string("Unpillagable"))) {
        return 5;
    }
    return 0;
}

// ============================================================================
// MapEditorEditStartsTab
// ============================================================================

MapEditorEditStartsTab::MapEditorEditStartsTab(MapEditorEditTab& editTab,
                                               const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset), collator_(resolveCollator()) {
    top();
    defaults().pad(10.0f).fillX().left();
    const auto nations = allowedNations();
    if (!nations.empty()) {
        addNations(*nations.front());
    }
}

std::string MapEditorEditStartsTab::spectatorToAnyCiv(const std::string& nationName) {
    return (nationName == Constants::spectator) ? std::string("Any Civ") : nationName;
}

void MapEditorEditStartsTab::addNations(const models::ruleset::nation::Nation& firstNation) {
    const std::string eraserIcon = "Nation/" + firstNation.name;
    objectdescriptions::FormattedLineData::Params eraserParams;
    eraserParams.text = "Remove starting locations";
    eraserParams.icon = eraserIcon;
    eraserParams.size = 24;
    eraserParams.iconCrossed = true;
    auto eraserActor = renderSingleLine(
        objectdescriptions::FormattedLineData(eraserParams), 0.0f, MarkupIconDisplay::All);
    components::input::onClick(*eraserActor, [this, eraserIcon]() {
        editTab_.setBrush(
            "Remove",
            eraserIcon,
            MapEditorEditTab::BrushHandlerType::Direct,
            /*pediaLink=*/"",
            /*isRemove=*/true,
            [](logic::map::tile::Tile& tile) {
                if (tile.tileMap != nullptr) {
                    tile.tileMap->removeStartingLocations(tile.position);
                }
            });
    });
    add(std::move(eraserActor)).padBottom(0.0f).row();

    addUsage();

    // Create the nation list with the spectator nation included and shown/interpreted as "Any Civ".
    // We use Nation/Spectator because it has not been used yet and we need an icon within Nation.
    add(renderLineList(
            getNations(),
            0.0f,
            2.5f,
            MarkupIconDisplay::NoLink,
            [this](const std::string& nationName) {
                if (UncivGame::isCurrentInitialized() &&
                    UncivGame::current().musicController != nullptr) {
                    UncivGame::current().musicController->chooseTrack(
                        nationName,
                        audio::MusicMood::Theme,
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
                }
                const std::string icon = "Nation/" + nationName;
                const std::string pediaLink =
                    (nationName == Constants::spectator) ? std::string() : icon;
                const auto* nation = ruleset_.nations.getPtr(nationName);
                const bool isMajorCiv = (nation != nullptr) ? nation->isMajorCiv() : false;

                using Usage = logic::map::TileMap::StartingLocation::Usage;
                constexpr std::array<Usage, 3> kUsageEntries = {
                    Usage::Normal, Usage::Player, Usage::Human
                };
                const int checkedIdx = usageOptionGroup_.getCheckedIndex();
                const Usage selectedUsage =
                    (isMajorCiv && checkedIdx >= 0 &&
                     checkedIdx < static_cast<int>(kUsageEntries.size()))
                        ? kUsageEntries[static_cast<std::size_t>(checkedIdx)]
                        : Usage::Normal;

                editTab_.setBrush(
                    spectatorToAnyCiv(nationName),
                    icon,
                    MapEditorEditTab::BrushHandlerType::Direct,
                    pediaLink,
                    [nationName, selectedUsage](logic::map::tile::Tile& tile) {
                        if (tile.tileMap == nullptr) return;
                        // Toggle starting location here, allowing both multiple locations per
                        // nation and multiple nations per tile.
                        if (!tile.tileMap->addStartingLocation(nationName, tile, selectedUsage)) {
                            tile.tileMap->removeStartingLocation(nationName, tile);
                        }
                    });
            }))
        .padTop(0.0f)
        .row();
}

std::vector<const models::ruleset::nation::Nation*> MapEditorEditStartsTab::allowedNations() const {
    std::vector<const models::ruleset::nation::Nation*> result;
    for (const auto& [key, nation] : ruleset_.nations) {
        (void)key;
        if (nation.hasUnique(models::ruleset::unique::UniqueType::ExcludedFromMapEditor)) {
            continue;
        }
        result.push_back(&nation);
    }
    return result;
}

std::vector<objectdescriptions::FormattedLineData> MapEditorEditStartsTab::getNations() const {
    auto nations = allowedNations();
    std::stable_sort(
        nations.begin(),
        nations.end(),
        [this](const models::ruleset::nation::Nation* a,
               const models::ruleset::nation::Nation* b) {
            const bool aNonSpec = !a->isSpectator();
            const bool bNonSpec = !b->isSpectator();
            if (aNonSpec != bNonSpec) return aNonSpec < bNonSpec;
            const bool aCityState = a->isCityState();
            const bool bCityState = b->isCityState();
            if (aCityState != bCityState) return aCityState < bCityState;
            return collator_.compare(
                       models::translations::tr(a->name, /*hideIcons=*/true),
                       models::translations::tr(b->name, /*hideIcons=*/true)) < 0;
        });

    std::vector<objectdescriptions::FormattedLineData> lines;
    lines.reserve(nations.size());
    for (const auto* nation : nations) {
        objectdescriptions::FormattedLineData::Params params;
        params.text = "[" + spectatorToAnyCiv(nation->name) + "] starting location";
        params.link = nation->name;
        params.icon = "Nation/" + nation->name;
        params.size = 24;
        lines.emplace_back(params);
    }
    return lines;
}

void MapEditorEditStartsTab::addUsage() {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(5.0f);
    table->add(components::extensions::toLabel("Use for new game \"Select players\" button:"))
        .colspan(3)
        .row();

    using Usage = logic::map::TileMap::StartingLocation::Usage;
    constexpr std::array<Usage, 3> kUsageEntries = {Usage::Normal, Usage::Player, Usage::Human};
    const Usage defaultUsage = logic::map::TileMap::StartingLocation::defaultUsage();

    for (Usage usage : kUsageEntries) {
        auto checkBox = std::make_shared<gdx::CheckBox>(
            models::translations::tr(logic::map::TileMap::StartingLocation::usageLabel(usage)),
            /*checked=*/usage == defaultUsage);
        table->add(checkBox);
        usageOptionGroup_.add(checkBox);
        if (usage == defaultUsage) {
            usageOptionGroup_.setChecked(checkBox.get(), true, /*fireEvents=*/false);
        }
    }
    add(std::move(table)).row();
}

bool MapEditorEditStartsTab::isDisabled() const {
    return allowedNations().empty();
}

// ============================================================================
// MapEditorEditRiversTab
// ============================================================================

models::ruleset::tile::Terrain MapEditorEditRiversTab::selectShowOnTerrain(
    const models::ruleset::Ruleset& ruleset) {
    const models::ruleset::tile::Terrain* best = nullptr;
    float bestScore = -std::numeric_limits<float>::infinity();

    for (const auto& [key, terrain] : ruleset.terrains) {
        (void)key;
        if (!models::ruleset::tile::TerrainTypeUtil::isBaseTerrain(terrain.type) ||
            terrain.isRough()) {
            continue;
        }
        const float score = terrain.production * 2.0f + terrain.food;
        if (best == nullptr || score > bestScore) {
            best = &terrain;
            bestScore = score;
        }
    }
    if (best != nullptr) {
        return *best;
    }
    if (const auto* plains = ruleset.terrains.getPtr(Constants::plains)) {
        return *plains;
    }
    if (!ruleset.terrains.empty()) {
        return ruleset.terrains.begin()->second;
    }
    return models::ruleset::tile::Terrain(Constants::plains);
}

MapEditorEditRiversTab::MapEditorEditRiversTab(MapEditorEditTab& editTab,
                                               const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset), showOnTerrain_(selectShowOnTerrain(ruleset)) {
    const std::string pediaLink = "Terrain/River";

    top();
    defaults().pad(10.0f).left();

    auto removeLine = std::make_shared<gdx::Table>();
    removeLine->add(getRemoveRiverIcon()).padRight(10.0f);
    removeLine->add(components::extensions::toLabel("Remove rivers", gdx::Color::WHITE, 32));
    components::input::onClick(*removeLine, [this, pediaLink]() {
        editTab_.setBrush(
            MapEditorEditTab::BrushHandlerType::River,
            "Remove rivers",
            getRemoveRiverIcon(),
            pediaLink,
            [](logic::map::tile::Tile& tile) {
                tile.hasBottomLeftRiver = false;
                tile.hasBottomRightRiver = false;
                tile.hasBottomRiver = false;
                // User probably expects all six edges to be cleared
                if (tile.tileMap == nullptr) return;
                const int x = tile.position.x;
                const int y = tile.position.y;
                if (auto* t = tile.tileMap->getIfTileExistsOrNull(x, y + 1)) {
                    t->hasBottomLeftRiver = false;
                }
                if (auto* t = tile.tileMap->getIfTileExistsOrNull(x + 1, y)) {
                    t->hasBottomRightRiver = false;
                }
                if (auto* t = tile.tileMap->getIfTileExistsOrNull(x + 1, y + 1)) {
                    t->hasBottomRiver = false;
                }
            });
    });
    add(std::move(removeLine)).row();

    auto leftRiverLine = std::make_shared<gdx::Table>();
    leftRiverLine->add(getRiverIcon(RiverEdge::Left)).padRight(10.0f);
    leftRiverLine->add(components::extensions::toLabel("Bottom left river", gdx::Color::WHITE, 32));
    components::input::onClick(*leftRiverLine, [this, pediaLink]() {
        editTab_.setBrush(
            MapEditorEditTab::BrushHandlerType::Direct,
            "Bottom left river",
            getTileGroupWithRivers(RiverEdge::Left),
            pediaLink,
            [](logic::map::tile::Tile& tile) {
                tile.hasBottomLeftRiver = !tile.hasBottomLeftRiver;
            });
    });
    add(std::move(leftRiverLine)).row();

    auto bottomRiverLine = std::make_shared<gdx::Table>();
    bottomRiverLine->add(getRiverIcon(RiverEdge::Bottom)).padRight(10.0f);
    bottomRiverLine->add(components::extensions::toLabel("Bottom river", gdx::Color::WHITE, 32));
    components::input::onClick(*bottomRiverLine, [this, pediaLink]() {
        editTab_.setBrush(
            MapEditorEditTab::BrushHandlerType::Direct,
            "Bottom river",
            getTileGroupWithRivers(RiverEdge::Bottom),
            pediaLink,
            [](logic::map::tile::Tile& tile) { tile.hasBottomRiver = !tile.hasBottomRiver; });
    });
    add(std::move(bottomRiverLine)).row();

    auto rightRiverLine = std::make_shared<gdx::Table>();
    rightRiverLine->add(getRiverIcon(RiverEdge::Right)).padRight(10.0f);
    rightRiverLine->add(
        components::extensions::toLabel("Bottom right river", gdx::Color::WHITE, 32));
    components::input::onClick(*rightRiverLine, [this, pediaLink]() {
        editTab_.setBrush(
            MapEditorEditTab::BrushHandlerType::Direct,
            "Bottom right river",
            getTileGroupWithRivers(RiverEdge::Right),
            pediaLink,
            [](logic::map::tile::Tile& tile) {
                tile.hasBottomRightRiver = !tile.hasBottomRightRiver;
            });
    });
    add(std::move(rightRiverLine)).row();

    // River from/to spawn button using full river preview icon
    auto spawnRiverLine = std::make_shared<gdx::Table>();
    spawnRiverLine->add(getRiverIcon(RiverEdge::All)).padRight(10.0f);
    spawnRiverLine->add(
        components::extensions::toLabel("Spawn river from/to", gdx::Color::WHITE, 32));
    components::input::onClick(*spawnRiverLine, [this, pediaLink]() {
        editTab_.setBrush(
            MapEditorEditTab::BrushHandlerType::RiverFromTo,
            "Spawn river from/to",
            getTileGroupWithRivers(RiverEdge::All),
            pediaLink,
            [](logic::map::tile::Tile&) {
                // Actual effect performed via BrushHandlerType::RiverFromTo
            });
    });
    add(std::move(spawnRiverLine)).row();
}

bool MapEditorEditRiversTab::isDisabled() const {
    return false;
}

void MapEditorEditRiversTab::activated(int index,
                                       const std::string& caption,
                                       components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;
    (void)pager;
    editTab_.setBrushSize(1);
}

std::shared_ptr<components::tilegroups::TileGroup> MapEditorEditRiversTab::makeTileGroup(
    logic::map::tile::Tile tile) const {
    tile.ruleset = &ruleset_;
    tile.setTerrainTransients();

    const models::metadata::GameSettings settings =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings
                                          : models::metadata::GameSettings();
    auto tileSetStrings =
        std::make_shared<components::tilegroups::TileSetStrings>(ruleset_, settings);
    auto tileView = std::make_shared<view::TileView>(view::TileView::forSingleTile(std::move(tile)));
    auto group = std::make_shared<components::tilegroups::TileGroup>(
        tileView.get(), std::move(tileSetStrings), iconSize_ * 36.0f / 54.0f);
    // Keep tileView alive for the lifetime of the TileGroup even when placed in brushCell
    group->setUserObject(tileView);
    group->isForMapEditorIcon = true;
    group->update();
    return group;
}

std::shared_ptr<components::tilegroups::TileGroup>
MapEditorEditRiversTab::getTileGroupWithRivers(RiverEdge edge) const {
    logic::map::tile::Tile tile;
    tile.baseTerrain = showOnTerrain_.name;
    switch (edge) {
        case RiverEdge::Left:
            tile.hasBottomLeftRiver = true;
            break;
        case RiverEdge::Bottom:
            tile.hasBottomRiver = true;
            break;
        case RiverEdge::Right:
            tile.hasBottomRightRiver = true;
            break;
        case RiverEdge::All:
            tile.hasBottomLeftRiver = true;
            tile.hasBottomRightRiver = true;
            tile.hasBottomRiver = true;
            break;
    }
    return makeTileGroup(std::move(tile));
}

std::shared_ptr<gdx::Group> MapEditorEditRiversTab::getRemoveRiverIcon() const {
    return images::ImageGetter::getCrossedImage(getTileGroupWithRivers(RiverEdge::All), iconSize_);
}

std::shared_ptr<components::NonTransformGroup> MapEditorEditRiversTab::getRiverIcon(
    RiverEdge edge) const {
    // Wrap the same as getRemoveRiverIcon so the icons align identically
    auto wrapper = std::make_shared<components::NonTransformGroup>();
    wrapper->setSize(iconSize_, iconSize_);
    auto tileGroup = getTileGroupWithRivers(edge);
    components::extensions::center(*tileGroup, *wrapper);
    wrapper->addActor(std::move(tileGroup));
    return wrapper;
}

// ============================================================================
// MapEditorEditUnitsTab
// ============================================================================

MapEditorEditUnitsTab::MapEditorEditUnitsTab(MapEditorEditTab& editTab,
                                             const models::ruleset::Ruleset& ruleset)
    : editTab_(editTab), ruleset_(ruleset) {
    (void)editTab_;
    (void)ruleset_;
    top();
    defaults().pad(10.0f).left();
    add(components::extensions::toLabel("Work in progress", gdx::Color::FIREBRICK, 24));
}

bool MapEditorEditUnitsTab::isDisabled() const {
    return true;
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
