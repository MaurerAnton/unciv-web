#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorViewTab.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/objectdescriptions/TileDescription.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorEditSubTabs.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorOptionsTab.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& viewTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorViewTab::RuntimeHooks& viewTabHooksSlot() {
    static MapEditorViewTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorViewTab::RuntimeHooks currentViewTabHooks() {
    std::lock_guard<std::mutex> lock(viewTabHooksMutex());
    return viewTabHooksSlot();
}

std::shared_ptr<gdx::Table> renderMarkupWithHooks(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth,
    MarkupIconDisplay iconDisplay,
    std::function<void(const std::string&)> linkAction) {
    const auto markupHooks = getMapEditorMarkupRuntimeHooks();
    if (markupHooks.renderMarkup) {
        return markupHooks.renderMarkup(lines, labelWidth, 2.5f, iconDisplay, std::move(linkAction));
    }
    return renderMarkupFallback(lines, labelWidth, 2.5f, iconDisplay, std::move(linkAction));
}

} // namespace

MapEditorViewTab::MapEditorViewTab(MapEditorScreen* editorScreen)
    : editorScreen_(editorScreen),
      collator_(UncivGame::isCurrentInitialized()
                    ? UncivGame::current().settings.getCollatorFromLocale()
                    : models::metadata::LocaleCollator()) {
    const RuntimeHooks hooks = currentViewTabHooks();
    const float toolsWidth =
        (editorScreen_ != nullptr && hooks.getToolsWidth) ? hooks.getToolsWidth(*editorScreen_)
                                                          : 400.0f;
    labelWidth_ = toolsWidth - 40.0f;

    createMockCiv(resolveRuleset());

    top();
    // Note on width: max expander content width + 2 * expander.defaultPad + 2 * the following
    // horizontal pad should not exceed editorScreen.getToolsWidth() or the page scrolls horizontally
    components::extensions::pad(defaults(), 5.0f, 20.0f);
    update();
}

void MapEditorViewTab::createMockCiv(const models::ruleset::Ruleset& ruleset) {
    // Minimal mock civilization construct allowing Tile::TileStatFunctions::getTileStats
    mockGameInfo_ = std::make_unique<logic::GameInfo>();
    mockGameInfo_->ruleset = ruleset;
    mockGameInfo_->setGlobalTransients();
    lastMockRuleset_ = &ruleset;

    mockCiv_ = std::make_shared<logic::civilization::Civilization>();
    models::ruleset::nation::Nation testNation;
    testNation.name = "Test";
    mockCiv_->setNation(testNation);
    mockCiv_->gameInfo = mockGameInfo_.get();
    mockCiv_->cache.setCivInfo(mockCiv_.get());
    mockCiv_->cache.updateState();

    // Show yields of strategic resources too
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techPtr;
        mockCiv_->tech.techsResearched.insert(techName);
    }
}

void MapEditorViewTab::updateMockCiv(const models::ruleset::Ruleset& ruleset) {
    if (!mockGameInfo_ || !mockCiv_) {
        createMockCiv(ruleset);
        return;
    }
    if (lastMockRuleset_ == &ruleset) return;
    lastMockRuleset_ = &ruleset;
    mockGameInfo_->ruleset = ruleset;
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techPtr;
        mockCiv_->tech.techsResearched.insert(techName);
    }
}

void MapEditorViewTab::update() {
    clearChildren();
    clearActions();
    tileDataCell_ = nullptr;

    updateMockCiv(resolveRuleset());

    const RuntimeHooks hooks = currentViewTabHooks();
    logic::map::TileMap* tileMap = resolveTileMap();

    if (tileMap != nullptr) {
        const std::string headerText =
            tileMap->mapParameters.name.empty() ? "New map" : tileMap->mapParameters.name;

        components::widgets::ExpanderTab::Config headerCfg;
        headerCfg.title = headerText;
        headerCfg.startsOutOpened = false;
        headerCfg.defaultPad = 0.0f; // See width note in constructor
        const std::string paramString = tileMap->mapParameters.toString();
        const std::string namePrefix = "\"" + tileMap->mapParameters.name + "\" ";
        const float expectedWidth = labelWidth_;
        headerCfg.initContent = [paramString, namePrefix, expectedWidth](gdx::Table& inner) {
            const std::string mapParameterText =
                gdx::str::replaceAll(paramString, namePrefix, "");
            auto mapParameterLabel =
                std::make_shared<components::widgets::WrappableLabel>(mapParameterText, expectedWidth);
            mapParameterLabel->setWrap(true);
            inner.add(mapParameterLabel).row();
        };
        add(std::make_shared<components::widgets::ExpanderTab>(std::move(headerCfg))).row();

        try {
            tileMap->assignContinents(logic::map::TileMap::AssignContinentsMode::Ensure);
        } catch (const std::exception& ex) {
            showToast(std::string("Error assigning continents: ") + ex.what());
        } catch (...) {
            showToast("Error assigning continents: unknown error");
        }

        const int area = static_cast<int>(tileMap->values().size());
        int waterCount = 0;
        int impassableCount = 0;
        for (const auto& tilePtr : tileMap->values()) {
            if (!tilePtr) continue;
            if (tilePtr->isWater) ++waterCount;
            if (tilePtr->isImpassible()) ++impassableCount;
        }
        const int waterPercent =
            area > 0 ? static_cast<int>(static_cast<float>(waterCount) * 100.0f /
                                        static_cast<float>(area))
                     : 0;
        const int impassablePercent =
            area > 0 ? static_cast<int>(static_cast<float>(impassableCount) * 100.0f /
                                        static_cast<float>(area))
                     : 0;
        const std::size_t continents = tileMap->continentSizes.size();
        const std::string statsText =
            "Area: [" + std::to_string(area) + "] tiles, [" + std::to_string(waterPercent) +
            "]% water, [" + std::to_string(impassablePercent) + "]% impassable, [" +
            std::to_string(continents) + "] continents/islands";
        auto statsLabel =
            std::make_shared<components::widgets::WrappableLabel>(statsText, labelWidth_);
        statsLabel->setWrap(true);
        add(statsLabel).row();

        if (editorScreen_ != nullptr && hooks.getDescriptionTextField) {
            if (auto descField = hooks.getDescriptionTextField(*editorScreen_)) {
                add(descField).growX().row();
            }
        }

        // Map editor must not touch tileMap.naturalWonders as it is a lazily cached immutable set,
        // and we wouldn't be able to refresh it when natural wonders change
        const bool wondersNeedRefresh =
            editorScreen_ != nullptr && hooks.getNaturalWondersNeedRefresh &&
            hooks.getNaturalWondersNeedRefresh(*editorScreen_);
        if (wondersNeedRefresh) {
            naturalWonders_.clear();
            std::vector<std::string> wonderNames;
            for (const auto& tilePtr : tileMap->values()) {
                if (tilePtr && tilePtr->naturalWonder.has_value()) {
                    wonderNames.push_back(*tilePtr->naturalWonder);
                }
            }
            std::sort(wonderNames.begin(),
                      wonderNames.end(),
                      [this](const std::string& a, const std::string& b) {
                          return collator_.compare(
                                     models::translations::tr(a, /*hideIcons=*/true),
                                     models::translations::tr(b, /*hideIcons=*/true)) < 0;
                      });
            for (const auto& wonder : wonderNames) {
                naturalWonders_.add(wonder, 1);
            }
            if (hooks.setNaturalWondersNeedRefresh) {
                hooks.setNaturalWondersNeedRefresh(*editorScreen_, false);
            }
        }

        if (naturalWonders_.isNotEmpty()) {
            std::vector<objectdescriptions::FormattedLineData> lines;
            lines.reserve(naturalWonders_.size());
            for (const auto& [wonderName, count] : naturalWonders_) {
                objectdescriptions::FormattedLineData::Params params;
                params.text = (count == 1)
                                  ? wonderName
                                  : "{" + wonderName + "} (" + std::to_string(count) + ")";
                params.link = wonderName;
                params.icon = "Terrain/" + wonderName;
                lines.emplace_back(params);
            }

            components::widgets::ExpanderTab::Config wonderCfg;
            wonderCfg.title =
                "{Natural Wonders} (" + std::to_string(naturalWonders_.size()) + ")";
            wonderCfg.fontSize = 21;
            wonderCfg.startsOutOpened = false;
            wonderCfg.headerPad = 5.0f;
            wonderCfg.initContent = [this, lines](gdx::Table& inner) {
                inner.add(renderMarkupWithHooks(
                    lines,
                    /*labelWidth=*/0.0f,
                    MarkupIconDisplay::NoLink,
                    [this](const std::string& name) { scrollToWonder(name); }));
            };
            add(std::make_shared<components::widgets::ExpanderTab>(std::move(wonderCfg))).row();
        }

        // Starting locations not cached like natural wonders - storage is already compact
        if (!tileMap->startingLocationsByNation.empty()) {
            const auto summary = getStartingLocationSummary(*tileMap);
            std::vector<objectdescriptions::FormattedLineData> lines;
            lines.reserve(summary.size());
            for (const auto& [nationName, count] : summary) {
                objectdescriptions::FormattedLineData::Params params;
                params.text = (count == 1)
                                  ? nationName
                                  : "{" + nationName + "} (" + std::to_string(count) + ")";
                params.link = nationName;
                params.icon = "Nation/" + nationName;
                lines.emplace_back(params);
            }

            components::widgets::ExpanderTab::Config startCfg;
            startCfg.title =
                "{Starting locations} (" +
                std::to_string(tileMap->startingLocationsByNation.size()) + ")";
            startCfg.fontSize = 21;
            startCfg.startsOutOpened = false;
            startCfg.headerPad = 5.0f;
            startCfg.initContent = [this, lines](gdx::Table& inner) {
                inner.add(renderMarkupWithHooks(
                    lines,
                    /*labelWidth=*/0.0f,
                    MarkupIconDisplay::NoLink,
                    [this](const std::string& name) { scrollToStartOfNation(name); }));
            };
            add(std::make_shared<components::widgets::ExpanderTab>(std::move(startCfg))).row();
        }
    }

    components::extensions::addSeparator(*this);

    tileDataCell_ = &add(std::make_shared<gdx::Table>()).fillX();
    row();

    components::extensions::addSeparator(*this);

    auto exitButton = components::extensions::toTextButton("Exit map editor");
    components::input::onClick(*exitButton, [this]() {
        const RuntimeHooks curHooks = currentViewTabHooks();
        if (editorScreen_ != nullptr && curHooks.closeEditor) {
            curHooks.closeEditor(*editorScreen_);
        }
    });
    add(exitButton).row();

    invalidateHierarchy();
    validate();
}

void MapEditorViewTab::activated(int /*index*/,
                                 const std::string& /*caption*/,
                                 components::widgets::TabbedPager& /*pager*/) {
    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.setTileClickHandler) {
        hooks.setTileClickHandler(
            *editorScreen_, [this](logic::map::tile::Tile& tile) { tileClickHandler(tile); });
    }
    update();
}

void MapEditorViewTab::deactivated(int /*index*/,
                                   const std::string& /*caption*/,
                                   components::widgets::TabbedPager& /*pager*/) {
    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.hideSelection) {
        hooks.hideSelection(*editorScreen_);
    }
    replaceTableCellActor(*this, tileDataCell_, nullptr);
    if (editorScreen_ != nullptr && hooks.setTileClickHandler) {
        hooks.setTileClickHandler(*editorScreen_, nullptr);
    }
}

void MapEditorViewTab::tileClickHandler(logic::map::tile::Tile& tile) {
    if (tileDataCell_ == nullptr) return;

    std::vector<objectdescriptions::FormattedLineData> lines;
    lines.emplace_back("Position: [" + tile.position.toPrettyString() + "]");
    lines.emplace_back();

    const auto tdHooks = objectdescriptions::TileDescription::getRuntimeHooks();
    if (tile.tileMap != nullptr && (tdHooks.getBaseTerrain || tdHooks.unwrapTile)) {
        view::TileMapView mapView(*tile.tileMap, mockCiv_.get());
        auto descLines = objectdescriptions::TileDescription::toMarkup(mapView.getTile(tile));
        lines.insert(lines.end(), descLines.begin(), descLines.end());
    } else {
        auto descLines = objectdescriptions::TileDescription::toMarkup(tile, mockCiv_.get());
        lines.insert(lines.end(), descLines.begin(), descLines.end());
    }

    models::stats::Stats stats;
    try {
        stats = tile.stats.getTileStats(nullptr, mockCiv_.get());
    } catch (const std::exception& ex) {
        // Maps are not always fixed to remove dead references (e.g. removed resource "Gold")
        if (ex.what() != nullptr && ex.what()[0] != '\0') {
            showToast(ex.what());
        }
        stats = models::stats::Stats();
    } catch (...) {
        stats = models::stats::Stats();
    }
    if (!stats.isEmpty()) {
        lines.emplace_back();
        lines.emplace_back(stats.toString());
    }

    if (tile.tileMap != nullptr) {
        const std::string nations = getTileStartingLocationSummary(*tile.tileMap, tile);
        if (!nations.empty()) {
            lines.emplace_back();
            lines.emplace_back("Starting location(s): [" + nations + "]");
        }
    }

    const int continent = tile.getContinent();
    if (continent >= 0 && tile.tileMap != nullptr) {
        int continentTileCount = 0;
        const auto it = tile.tileMap->continentSizes.find(continent);
        if (it != tile.tileMap->continentSizes.end()) {
            continentTileCount = it->second;
        }
        lines.emplace_back();
        objectdescriptions::FormattedLineData::Params contParams;
        contParams.text = "Continent: [" + std::to_string(continent) + "] ([" +
                          std::to_string(continentTileCount) + "] tiles)";
        contParams.link = "continent";
        lines.emplace_back(contParams);
    }

    logic::map::TileMap* tileMapPtr = tile.tileMap;
    auto renderedInfo = renderMarkupWithHooks(
        lines,
        labelWidth_,
        MarkupIconDisplay::All,
        [this, continent, tileMapPtr](const std::string& link) {
            const RuntimeHooks hooks = currentViewTabHooks();
            if (link == "continent") {
                // Visualize the continent this tile is on
                if (editorScreen_ != nullptr && hooks.hideSelection) {
                    hooks.hideSelection(*editorScreen_);
                }
                const gdx::Color color = components::extensions::darken(gdx::Color::BROWN, 0.5f);
                if (tileMapPtr != nullptr && editorScreen_ != nullptr && hooks.highlightTile) {
                    for (const auto& markTile : tileMapPtr->values()) {
                        if (markTile && markTile->getContinent() == continent) {
                            hooks.highlightTile(*editorScreen_, *markTile, color);
                        }
                    }
                }
            } else {
                // Requires CivilopediaScreen to work without a GameInfo
                if (editorScreen_ != nullptr && hooks.openCivilopedia) {
                    hooks.openCivilopedia(*editorScreen_, link);
                }
            }
        });

    const auto* tileResource = tile.getTileResource();
    if (tileResource != nullptr &&
        (tile.resourceAmount > 0 ||
         tileResource->resourceType == models::ruleset::tile::ResourceType::Strategic)) {
        components::extensions::addSeparator(*renderedInfo, gdx::Color::GRAY);
        auto sliderTable = std::make_shared<gdx::Table>();
        sliderTable
            ->add(components::extensions::toLabel(
                "Resource abundance", gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left))
            .left()
            .growX();
        logic::map::tile::Tile* tilePtr = &tile;
        auto slider = std::make_shared<components::widgets::UncivSlider>(
            0.0f,
            42.0f,
            1.0f,
            /*vertical=*/false,
            /*plusMinus=*/true,
            /*initial=*/static_cast<float>(tile.resourceAmount),
            models::UncivSound::Slider,
            components::widgets::UncivSlider::TipType::Permanent,
            nullptr,
            [this, tilePtr](float value) {
                tilePtr->resourceAmount = static_cast<int>(value);
                const RuntimeHooks hooks = currentViewTabHooks();
                if (editorScreen_ != nullptr && hooks.updateTile) {
                    hooks.updateTile(*editorScreen_, *tilePtr);
                }
                if (editorScreen_ != nullptr && hooks.setIsDirty) {
                    hooks.setIsDirty(*editorScreen_, true);
                }
            });
        slider->setSnapToValues(
            5.0f,
            {0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 12.0f, 15.0f,
             20.0f, 30.0f, 40.0f},
            "{Resource abundance}:");
        sliderTable->add(slider).right().minWidth(80.0f).fillX().padTop(15.0f);
        renderedInfo->add(sliderTable).fillX();
    }

    replaceTableCellActor(*this, tileDataCell_, renderedInfo);

    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.hideSelection) {
        hooks.hideSelection(*editorScreen_);
    }
    if (editorScreen_ != nullptr && hooks.highlightTile) {
        hooks.highlightTile(*editorScreen_, tile, gdx::Color::CORAL);
    }
}

void MapEditorViewTab::scrollToWonder(const std::string& name) {
    auto* tileMap = resolveTileMap();
    if (tileMap == nullptr) return;
    std::vector<logic::map::tile::Tile*> tiles;
    for (const auto& tilePtr : tileMap->values()) {
        if (tilePtr && tilePtr->naturalWonder.has_value() && *tilePtr->naturalWonder == name) {
            tiles.push_back(tilePtr.get());
        }
    }
    scrollToNextTileOf(tiles);
}

void MapEditorViewTab::scrollToStartOfNation(const std::string& name) {
    auto* tileMap = resolveTileMap();
    if (tileMap == nullptr) return;
    const auto it = tileMap->startingLocationsByNation.find(name);
    if (it == tileMap->startingLocationsByNation.end()) return;
    std::vector<logic::map::tile::Tile*> tiles(it->second.begin(), it->second.end());
    scrollToNextTileOf(tiles);
}

void MapEditorViewTab::scrollToNextTileOf(const std::vector<logic::map::tile::Tile*>& tiles) {
    if (tiles.empty()) return;
    if (roundRobinIndex_ < 0 || roundRobinIndex_ >= static_cast<int>(tiles.size())) {
        roundRobinIndex_ = 0;
    }
    logic::map::tile::Tile* tile = tiles[static_cast<std::size_t>(roundRobinIndex_++)];
    if (tile == nullptr) return;

    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.setMapCenterPosition) {
        hooks.setMapCenterPosition(*editorScreen_, tile->position, /*blink=*/true);
    }
    tileClickHandler(*tile);
}

std::string MapEditorViewTab::getTileStartingLocationSummary(
    const logic::map::TileMap& tileMap,
    const logic::map::tile::Tile& tile) const {
    if (tileMap.ruleset == nullptr) return "";
    using Usage = logic::map::TileMap::StartingLocation::Usage;
    std::vector<std::pair<const models::ruleset::nation::Nation*, Usage>> entries;
    for (const auto& loc : tileMap.startingLocations) {
        if (loc.position != tile.position) continue;
        const auto* nation = tileMap.ruleset->nations.getPtr(loc.nation);
        if (nation != nullptr) {
            entries.emplace_back(nation, loc.usage);
        }
    }

    std::sort(entries.begin(),
              entries.end(),
              [this](const auto& a, const auto& b) {
                  if (a.first->isCityState() != b.first->isCityState()) {
                      return !a.first->isCityState() && b.first->isCityState();
                  }
                  return collator_.compare(
                             models::translations::tr(a.first->name, /*hideIcons=*/true),
                             models::translations::tr(b.first->name, /*hideIcons=*/true)) < 0;
              });

    std::vector<std::string> formatted;
    formatted.reserve(entries.size());
    for (const auto& [nation, usage] : entries) {
        const std::string& label = logic::map::TileMap::StartingLocation::usageLabel(usage);
        formatted.push_back(
            models::translations::tr("{" + nation->name + "} ({" + label + "})"));
    }
    return gdx::str::join(formatted, ", ");
}

std::vector<std::pair<std::string, int>> MapEditorViewTab::getStartingLocationSummary(
    const logic::map::TileMap& tileMap) const {
    if (tileMap.ruleset == nullptr) return {};
    std::vector<std::pair<const models::ruleset::nation::Nation*, int>> entries;
    for (const auto& [nationName, tileSet] : tileMap.startingLocationsByNation) {
        const auto* nation = tileMap.ruleset->nations.getPtr(nationName);
        if (nation != nullptr) {
            entries.emplace_back(nation, static_cast<int>(tileSet.size()));
        }
    }

    std::sort(entries.begin(),
              entries.end(),
              [this](const auto& a, const auto& b) {
                  if (a.first->isCityState() != b.first->isCityState()) {
                      return !a.first->isCityState() && b.first->isCityState();
                  }
                  return collator_.compare(
                             models::translations::tr(a.first->name, /*hideIcons=*/true),
                             models::translations::tr(b.first->name, /*hideIcons=*/true)) < 0;
              });

    std::vector<std::pair<std::string, int>> result;
    result.reserve(entries.size());
    for (const auto& [nation, count] : entries) {
        result.emplace_back(nation->name, count);
    }
    return result;
}

const models::ruleset::Ruleset& MapEditorViewTab::resolveRuleset() const {
    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.getRuleset) {
        if (const auto* rs = hooks.getRuleset(*editorScreen_)) {
            return *rs;
        }
    }
    return fallbackRuleset_;
}

logic::map::TileMap* MapEditorViewTab::resolveTileMap() const {
    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.getTileMap) {
        return hooks.getTileMap(*editorScreen_);
    }
    return nullptr;
}

void MapEditorViewTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentViewTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

void MapEditorViewTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(viewTabHooksMutex());
    viewTabHooksSlot() = std::move(hooks);
}

MapEditorViewTab::RuntimeHooks MapEditorViewTab::getRuntimeHooks() {
    return currentViewTabHooks();
}

void MapEditorViewTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(viewTabHooksMutex());
    viewTabHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
