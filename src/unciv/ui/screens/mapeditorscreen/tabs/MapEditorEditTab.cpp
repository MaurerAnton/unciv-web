#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorEditTab.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/logic/map/mapgenerator/RiverGenerator.hpp"
#include "unciv/logic/map/tile/TileNormalizer.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/mapeditorscreen/tabs/MapEditorEditSubTabs.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen::tabs {

namespace {

std::mutex& editTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorEditTab::RuntimeHooks& editTabHooksSlot() {
    static MapEditorEditTab::RuntimeHooks hooks;
    return hooks;
}

MapEditorEditTab::RuntimeHooks currentEditTabHooks() {
    std::lock_guard<std::mutex> lock(editTabHooksMutex());
    return editTabHooksSlot();
}

} // namespace

const std::array<MapEditorEditTab::EditSubTabInfo, MapEditorEditTab::ALL_EDIT_SUB_TABS_COUNT>&
MapEditorEditTab::allEditSubTabInfos() {
    static const std::array<EditSubTabInfo, ALL_EDIT_SUB_TABS_COUNT> kInfos = {{
        {AllEditSubTabs::Terrain, "Terrain", 't', "OtherIcons/Terrains"},
        {AllEditSubTabs::TerrainFeatures, "Features", 'f', "OtherIcons/Star"},
        {AllEditSubTabs::NaturalWonders, "Wonders", 'w', "OtherIcons/Star"},
        {AllEditSubTabs::Resources, "Resources", 'r', "OtherIcons/Resources"},
        {AllEditSubTabs::Improvements, "Improvements", 'i', "OtherIcons/Improvements"},
        {AllEditSubTabs::Rivers, "Rivers", 'v', "OtherIcons/Star"},
        {AllEditSubTabs::StartingLocations, "Starting locations", 's', "OtherIcons/Nations"}
    }};
    return kInfos;
}

std::shared_ptr<gdx::Table> MapEditorEditTab::instantiateSubTab(
    AllEditSubTabs tab,
    const models::ruleset::Ruleset& activeRuleset) {
    switch (tab) {
        case AllEditSubTabs::Terrain:
            return std::make_shared<MapEditorEditTerrainTab>(*this, activeRuleset);
        case AllEditSubTabs::TerrainFeatures:
            return std::make_shared<MapEditorEditFeaturesTab>(*this, activeRuleset);
        case AllEditSubTabs::NaturalWonders:
            return std::make_shared<MapEditorEditWondersTab>(*this, activeRuleset);
        case AllEditSubTabs::Resources:
            return std::make_shared<MapEditorEditResourcesTab>(*this, activeRuleset);
        case AllEditSubTabs::Improvements:
            return std::make_shared<MapEditorEditImprovementsTab>(*this, activeRuleset);
        case AllEditSubTabs::Rivers:
            return std::make_shared<MapEditorEditRiversTab>(*this, activeRuleset);
        case AllEditSubTabs::StartingLocations:
            return std::make_shared<MapEditorEditStartsTab>(*this, activeRuleset);
    }
    return std::make_shared<MapEditorEditTerrainTab>(*this, activeRuleset);
}

MapEditorEditTab::MapEditorEditTab(MapEditorScreen* editorScreen, float headerHeight)
    : editorScreen_(editorScreen),
      brushTable_(std::make_shared<gdx::Table>()),
      brushLabel_(components::extensions::toLabel("Brush ([1]):")) {
    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.getRuleset) {
        ruleset_ = hooks.getRuleset(*editorScreen_);
    }
    if (ruleset_ == nullptr) {
        ruleset_ = &fallbackRuleset_;
    }

    top();

    brushTable_->pad(5.0f);
    brushTable_->defaults().pad(10.0f).left();
    brushTable_->add(brushLabel_);
    brushCell_ = &brushTable_->add().padLeft(0.0f);

    brushSlider_ = std::make_shared<components::widgets::UncivSlider>(
        1.0f,
        6.0f,
        1.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        /*initial=*/1.0f,
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Auto,
        [](float value) { return models::translations::tr(getBrushTip(value)); },
        [this](float value) {
            brushSize_ = (value > 5.0f) ? -1 : static_cast<int>(value);
            brushLabel_->setText(
                models::translations::tr("Brush ([" + getBrushTip(value, true) + "]):"));
        });
    brushTable_->add(brushSlider_).padLeft(0.0f);

    // TabbedPager parameters specify content page area. Assume subTabs will have the same
    // headerHeight as the master tabs, 2f is for the separator, and 10f for reduced header padding.
    float stageHeight = 720.0f;
    if (editorScreen_ != nullptr && hooks.getStage) {
        if (const gdx::Stage* st = hooks.getStage(*editorScreen_)) {
            stageHeight = st->getHeight();
        }
    }
    float subTabsWidth = 400.0f;
    if (editorScreen_ != nullptr && hooks.getToolsWidth) {
        subTabsWidth = hooks.getToolsWidth(*editorScreen_);
    }
    const float subTabsHeight =
        stageHeight - 2.0f * headerHeight - brushTable_->getPrefHeight() - 2.0f + 10.0f;

    subTabs_ = std::make_shared<components::widgets::TabbedPager>(
        /*minimumWidth=*/subTabsWidth,
        /*maximumWidth=*/subTabsWidth,
        /*minimumHeight=*/subTabsHeight,
        /*maximumHeight=*/subTabsHeight,
        /*headerFontSize=*/Constants::defaultFontSize,
        /*headerFontColor=*/gdx::Color::WHITE,
        /*highlightColor=*/gdx::Color::BLUE,
        /*backgroundColor=*/std::nullopt,
        /*headerPadding=*/5.0f,
        /*separatorColor=*/gdx::Color::CLEAR,
        /*shortcutScreen=*/nullptr,
        /*capacity=*/static_cast<int>(ALL_EDIT_SUB_TABS_COUNT));

    for (const auto& page : allEditSubTabInfos()) {
        // Empty tabs with placeholders, filled when activated()
        const int pageIndex = subTabs_->addPage(
            page.caption,
            std::make_shared<gdx::Group>(),
            images::ImageGetter::getImage(page.icon),
            20.0f,
            /*insertBefore=*/-1,
            /*secret=*/false,
            /*disabled=*/true);
        if (auto btn = subTabs_->getPageButton(pageIndex)) {
            const components::input::KeyCharAndCode shortcut(page.key);
            components::input::keyShortcuts(*btn).add(
                shortcut, [this, pageIndex]() { selectPage(pageIndex); });
            components::UncivTooltipBase::addTooltip(*btn, shortcut, 20.0f);
        }
    }
    subTabs_->selectPage(0);

    add(brushTable_).fillX().row();
    components::extensions::addSeparator(*this, gdx::Color::GRAY);
    add(subTabs_).left().fillX().row();

    auto& shortcuts = components::input::keyShortcuts(*this);
    shortcuts.add('t', [this]() { selectPage(0); });
    shortcuts.add('f', [this]() { selectPage(1); });
    shortcuts.add('w', [this]() { selectPage(2); });
    shortcuts.add('r', [this]() { selectPage(3); });
    shortcuts.add('i', [this]() { selectPage(4); });
    shortcuts.add('v', [this]() { selectPage(5); });
    shortcuts.add('s', [this]() { selectPage(6); });
    shortcuts.add('u', [this]() { selectPage(7); });
    shortcuts.add('1', [this]() { setBrushSize(1); });
    shortcuts.add('2', [this]() { setBrushSize(2); });
    shortcuts.add('3', [this]() { setBrushSize(3); });
    shortcuts.add('4', [this]() { setBrushSize(4); });
    shortcuts.add('5', [this]() { setBrushSize(5); });
    shortcuts.add(components::input::KeyCharAndCode::ctrl('f'), [this]() { setBrushSize(-1); });
}

void MapEditorEditTab::setBrushSize(int value) {
    brushSize_ = value;
    const float sliderTarget = (value < 0) ? 6.0f : static_cast<float>(value);
    if (brushSlider_) {
        if (brushSlider_->getValue() != sliderTarget) {
            brushSlider_->setValue(sliderTarget);
        } else if (brushLabel_) {
            brushLabel_->setText(
                models::translations::tr("Brush ([" + getBrushTip(sliderTarget, true) + "]):"));
        }
    }
}

bool MapEditorEditTab::selectPage(int index) {
    return subTabs_ ? subTabs_->selectPage(index) : false;
}

void MapEditorEditTab::linkCivilopedia(gdx::Actor& brushActor, const std::string& link) {
    if (link.empty()) return;
    brushActor.setTouchable(gdx::Touchable::enabled);
    // Binding separately avoids adding a tooltip
    components::input::onActivation(brushActor, [this, link]() {
        const RuntimeHooks hooks = currentEditTabHooks();
        if (editorScreen_ != nullptr && hooks.openCivilopedia) {
            hooks.openCivilopedia(*editorScreen_, link);
        }
    });
    components::input::keyShortcuts(brushActor).add(components::input::KeyboardBinding::Civilopedia);
}

void MapEditorEditTab::setBrush(const std::string& name,
                                const std::string& icon,
                                BrushHandlerType handlerType,
                                const std::string& pediaLink,
                                bool isRemove,
                                std::function<void(logic::map::tile::Tile&)> applyAction) {
    brushHandlerType_ = handlerType;
    objectdescriptions::FormattedLineData::Params params;
    params.text = name;
    params.icon = icon;
    params.iconCrossed = isRemove;
    auto brushActor = renderBrushLine(objectdescriptions::FormattedLineData(params));
    if (brushActor) {
        linkCivilopedia(*brushActor, pediaLink);
    }
    replaceTableCellActor(*brushTable_, brushCell_, std::move(brushActor));
    brushAction_ = std::move(applyAction);
}

void MapEditorEditTab::setBrush(const std::string& name,
                                const std::string& icon,
                                std::function<void(logic::map::tile::Tile&)> applyAction) {
    setBrush(name, icon, BrushHandlerType::Tile, icon, false, std::move(applyAction));
}

void MapEditorEditTab::setBrush(const std::string& name,
                                const std::string& icon,
                                BrushHandlerType handlerType,
                                std::function<void(logic::map::tile::Tile&)> applyAction) {
    setBrush(name, icon, handlerType, icon, false, std::move(applyAction));
}

void MapEditorEditTab::setBrush(const std::string& name,
                                const std::string& icon,
                                BrushHandlerType handlerType,
                                const std::string& pediaLink,
                                std::function<void(logic::map::tile::Tile&)> applyAction) {
    setBrush(name, icon, handlerType, pediaLink, false, std::move(applyAction));
}

void MapEditorEditTab::setBrush(BrushHandlerType handlerType,
                                const std::string& name,
                                std::shared_ptr<gdx::Actor> icon,
                                const std::string& pediaLink,
                                std::function<void(logic::map::tile::Tile&)> applyAction) {
    brushHandlerType_ = handlerType;
    auto brushActor = std::make_shared<gdx::Table>();
    brushActor->add(std::move(icon)).padRight(10.0f);
    brushActor->add(components::extensions::toLabel(name));
    linkCivilopedia(*brushActor, pediaLink);
    replaceTableCellActor(*brushTable_, brushCell_, std::move(brushActor));
    brushAction_ = std::move(applyAction);
}

void MapEditorEditTab::activated(int index,
                                 const std::string& caption,
                                 components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;

    const RuntimeHooks hooks = currentEditTabHooks();
    const bool needsRefresh =
        (editorScreen_ != nullptr && hooks.getEditTabsNeedRefresh)
            ? hooks.getEditTabsNeedRefresh(*editorScreen_)
            : false;

    if (needsRefresh) {
        // Ruleset has changed
        if (editorScreen_ != nullptr && hooks.getRuleset) {
            if (const auto* rs = hooks.getRuleset(*editorScreen_)) {
                ruleset_ = rs;
            }
        }
        if (ruleset_ != nullptr) {
            images::ImageGetter::setNewRuleset(*ruleset_);
            for (const auto& page : allEditSubTabInfos()) {
                auto tab = instantiateSubTab(page.id, *ruleset_);
                subTabs_->replacePage(page.caption, tab);
                bool disabled = false;
                if (const auto* subTab = dynamic_cast<const IMapEditorEditSubTabs*>(tab.get())) {
                    disabled = subTab->isDisabled();
                }
                subTabs_->setPageDisabled(page.caption, disabled);
            }
        }
        brushHandlerType_ = BrushHandlerType::None;
        if (editorScreen_ != nullptr && hooks.setEditTabsNeedRefresh) {
            hooks.setEditTabsNeedRefresh(*editorScreen_, false);
        }
    }

    if (editorScreen_ != nullptr && hooks.setTileClickHandler) {
        hooks.setTileClickHandler(*editorScreen_,
                                  [this](logic::map::tile::Tile& tile) { tileClickHandler(tile); });
    }
    pager.setScrollDisabled(true);
    if (editorScreen_ != nullptr && hooks.getTileMatchFuzziness) {
        tileMatchFuzziness_ = hooks.getTileMatchFuzziness(*editorScreen_);
    }
}

void MapEditorEditTab::deactivated(int index,
                                   const std::string& caption,
                                   components::widgets::TabbedPager& pager) {
    (void)index;
    (void)caption;

    pager.setScrollDisabled(true);
    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.setTileClickHandler) {
        hooks.setTileClickHandler(*editorScreen_, nullptr);
    }
}

void MapEditorEditTab::tileClickHandler(logic::map::tile::Tile& tile) {
    if (brushSize_ < -1 || brushSize_ > 5 || brushHandlerType_ == BrushHandlerType::None) return;

    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.isMapHolderPanningOrZooming &&
        hooks.isMapHolderPanningOrZooming(*editorScreen_)) {
        return;
    }
    if (editorScreen_ != nullptr && hooks.hideSelection) {
        hooks.hideSelection(*editorScreen_);
    }

    switch (brushHandlerType_) {
        case BrushHandlerType::None:
            break;
        case BrushHandlerType::RiverFromTo:
            selectRiverFromOrTo(tile);
            break;
        default:
            paintTilesWithBrush(tile);
            break;
    }
}

void MapEditorEditTab::selectRiverFromOrTo(logic::map::tile::Tile& tile) {
    const RuntimeHooks hooks = currentEditTabHooks();
    std::unordered_set<logic::map::tile::Tile*> tilesToHighlight;
    tilesToHighlight.insert(&tile);

    if (tile.isLand) {
        // Land means river from. Start the river if we have a 'to', choose a 'to' if not.
        riverStartTile_ = &tile;
        if (riverEndTile_ != nullptr) {
            paintRiverFromTo();
            return;
        }
        logic::map::TileMap* tileMap =
            (editorScreen_ != nullptr && hooks.getTileMap) ? hooks.getTileMap(*editorScreen_)
                                                           : tile.tileMap;
        if (tileMap != nullptr && ruleset_ != nullptr) {
            logic::map::mapgenerator::RiverGenerator riverGenerator(*tileMap, randomness, *ruleset_);
            riverEndTile_ = riverGenerator.getClosestWaterTile(tile);
            if (riverEndTile_ != nullptr) {
                tilesToHighlight.insert(riverEndTile_);
            }
        }
    } else {
        // Water means river to. Start the river if we have a 'from'.
        riverEndTile_ = &tile;
        if (riverStartTile_ != nullptr) {
            paintRiverFromTo();
            return;
        }
    }

    if (editorScreen_ != nullptr && hooks.highlightTile) {
        for (logic::map::tile::Tile* tileToHighlight : tilesToHighlight) {
            if (tileToHighlight != nullptr) {
                hooks.highlightTile(*editorScreen_, *tileToHighlight, gdx::Color::BLUE);
            }
        }
    }
}

void MapEditorEditTab::paintRiverFromTo() {
    const RuntimeHooks hooks = currentEditTabHooks();
    std::unordered_set<logic::map::tile::Tile*> resultingTiles;

    if (editorScreen_ != nullptr && hooks.getNewMapParameters) {
        if (const auto* params = hooks.getNewMapParameters(*editorScreen_)) {
            randomness.seedRNG(params->seed);
        }
    }

    try {
        logic::map::TileMap* tileMap =
            (editorScreen_ != nullptr && hooks.getTileMap)
                ? hooks.getTileMap(*editorScreen_)
                : (riverStartTile_ != nullptr ? riverStartTile_->tileMap : nullptr);
        if (tileMap != nullptr && ruleset_ != nullptr && riverStartTile_ != nullptr &&
            riverEndTile_ != nullptr) {
            logic::map::mapgenerator::RiverGenerator riverGenerator(*tileMap, randomness, *ruleset_);
            riverGenerator.spawnRiver(*riverStartTile_, *riverEndTile_, &resultingTiles);
            logic::map::mapgenerator::MapGenerator(*ruleset_).convertTerrains(resultingTiles);
        }
    } catch (const std::exception& ex) {
        utils::Log::error("Exception while generating rivers", ex);
        showToast("River generation failed!");
    } catch (...) {
        utils::Log::error("Exception while generating rivers", std::current_exception());
        showToast("River generation failed!");
    }

    riverStartTile_ = nullptr;
    riverEndTile_ = nullptr;
    if (editorScreen_ != nullptr && hooks.setIsDirty) {
        hooks.setIsDirty(*editorScreen_, true);
    }
    if (editorScreen_ != nullptr && hooks.updateAndHighlight) {
        for (logic::map::tile::Tile* tile : resultingTiles) {
            if (tile != nullptr) {
                hooks.updateAndHighlight(*editorScreen_, *tile, gdx::Color::SKY);
            }
        }
    }
}

void MapEditorEditTab::paintTilesWithBrush(logic::map::tile::Tile& tile) {
    std::unordered_set<logic::map::tile::Tile*> tiles;
    if (brushSize_ == -1) {
        logic::map::BFS bfs(&tile, [this, &tile](logic::map::tile::Tile* other) {
            return other != nullptr && isSimilarEnough(*other, tile);
        });
        bfs.stepToEnd();
        tiles = bfs.getReachedTiles();
    } else {
        const auto inDistance = tile.getTilesInDistance(brushSize_ - 1);
        tiles.insert(inDistance.begin(), inDistance.end());
    }

    for (logic::map::tile::Tile* tileToPaint : tiles) {
        if (tileToPaint == nullptr) continue;
        switch (brushHandlerType_) {
            case BrushHandlerType::Direct:
            case BrushHandlerType::River:
                directPaintTile(*tileToPaint);
                break;
            case BrushHandlerType::Tile:
            case BrushHandlerType::Road:
                paintTile(*tileToPaint);
                break;
            case BrushHandlerType::None:
            case BrushHandlerType::RiverFromTo:
                break;
        }
    }

    // Adjacent tiles could have images changed as well, due to rivers/edge tiles/roads.
    std::unordered_set<logic::map::tile::Tile*> tilesToUpdate;
    for (logic::map::tile::Tile* painted : tiles) {
        if (painted == nullptr) continue;
        tilesToUpdate.insert(painted);
        for (logic::map::tile::Tile* neighbor : painted->neighbors()) {
            if (neighbor != nullptr) {
                tilesToUpdate.insert(neighbor);
            }
        }
    }
    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.updateTile) {
        for (logic::map::tile::Tile* tileToUpdate : tilesToUpdate) {
            hooks.updateTile(*editorScreen_, *tileToUpdate);
        }
    }
}

void MapEditorEditTab::directPaintTile(logic::map::tile::Tile& tile) {
    if (brushAction_) {
        brushAction_(tile);
    }
    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.setIsDirty) {
        hooks.setIsDirty(*editorScreen_, true);
    }
    if (editorScreen_ != nullptr && hooks.highlightTile) {
        hooks.highlightTile(*editorScreen_, tile, gdx::Color::WHITE);
    }
}

bool MapEditorEditTab::paintTile(logic::map::tile::Tile& tile) {
    // Approach is "Try - matches - leave or revert" because an off-map simulation
    // would fail some tile filters.
    const logic::map::tile::Tile savedTile = tile.clone();
    logic::map::tile::Tile paintedTile = tile.clone();
    if (brushAction_) {
        brushAction_(paintedTile);
    }
    paintedTile.ruleset = ruleset_;
    try {
        paintedTile.setTerrainTransients();
    } catch (const std::exception& ex) {
        const std::string message = ex.what() ? std::string(ex.what()) : std::string();
        if (message.empty() || !gdx::str::endsWith(message, "not exist in this ruleset!")) {
            throw;
        }
        showToast(message);
    }

    if (brushAction_) {
        brushAction_(tile);
    }
    tile.setTerrainTransients();
    if (ruleset_ != nullptr) {
        logic::map::tile::TileNormalizer::normalizeToRuleset(tile, *ruleset_);
    }
    if (!isSimilarEnough(paintedTile, tile)) {
        // Revert tile to original state
        applyFrom(tile, savedTile);
        return false;
    }

    const RuntimeHooks hooks = currentEditTabHooks();
    if (tile.naturalWonder != savedTile.naturalWonder) {
        if (editorScreen_ != nullptr && hooks.setNaturalWondersNeedRefresh) {
            hooks.setNaturalWondersNeedRefresh(*editorScreen_, true);
        }
    }
    if (editorScreen_ != nullptr && hooks.setIsDirty) {
        hooks.setIsDirty(*editorScreen_, true);
    }
    if (editorScreen_ != nullptr && hooks.highlightTile) {
        hooks.highlightTile(*editorScreen_, tile, gdx::Color::WHITE);
    }
    return true;
}

bool MapEditorEditTab::isSimilarEnough(const logic::map::tile::Tile& lhs,
                                       const logic::map::tile::Tile& rhs) const {
    using Fuzz = MapEditorOptionsTab::TileMatchFuzziness;
    if ((tileMatchFuzziness_ <= Fuzz::CompleteMatch && lhs.improvement != rhs.improvement) ||
        lhs.roadStatus != rhs.roadStatus) {
        return false;
    }
    if (tileMatchFuzziness_ <= Fuzz::NoImprovement && lhs.resource != rhs.resource) {
        return false;
    }
    if (tileMatchFuzziness_ <= Fuzz::BaseAndFeatures) {
        const std::unordered_set<std::string> lhsFeatures(lhs.terrainFeatures.begin(),
                                                          lhs.terrainFeatures.end());
        const std::unordered_set<std::string> rhsFeatures(rhs.terrainFeatures.begin(),
                                                          rhs.terrainFeatures.end());
        if (lhsFeatures != rhsFeatures) {
            return false;
        }
    }
    if (tileMatchFuzziness_ <= Fuzz::BaseTerrain && lhs.baseTerrain != rhs.baseTerrain) {
        return false;
    }
    if (tileMatchFuzziness_ <= Fuzz::LandOrWater && lhs.isLand != rhs.isLand) {
        return false;
    }
    return lhs.naturalWonder == rhs.naturalWonder;
}

void MapEditorEditTab::applyFrom(logic::map::tile::Tile& target,
                                 const logic::map::tile::Tile& other) {
    // Copy core tile state without position, improvement times, or transients.
    target.baseTerrain = other.baseTerrain;
    target.setTerrainFeatures(other.terrainFeatures);
    target.setTileResourceObject(other.getTileResource());
    target.setImprovementBasic(other.getTileImprovement());
    target.naturalWonder = other.naturalWonder;
    target.roadStatus = other.roadStatus;
    target.hasBottomLeftRiver = other.hasBottomLeftRiver;
    target.hasBottomRightRiver = other.hasBottomRightRiver;
    target.hasBottomRiver = other.hasBottomRiver;
    target.setTerrainTransients();
}

std::shared_ptr<gdx::Actor> MapEditorEditTab::renderBrushLine(
    const objectdescriptions::FormattedLineData& line) const {
    const RuntimeHooks hooks = currentEditTabHooks();
    if (hooks.renderFormattedLine) {
        if (auto actor = hooks.renderFormattedLine(line, 0.0f)) {
            return actor;
        }
    }
    return renderFormattedLineFallback(line, 0.0f, MarkupIconDisplay::All);
}

void MapEditorEditTab::showToast(const std::string& message, std::int64_t timeMs) const {
    const RuntimeHooks hooks = currentEditTabHooks();
    if (editorScreen_ != nullptr && hooks.showToast) {
        hooks.showToast(message, *editorScreen_, timeMs);
    }
}

std::string MapEditorEditTab::getBrushTip(float value, bool abbreviate) {
    if (value <= 5.0f) {
        return models::translations::tr(static_cast<int>(value));
    }
    if (abbreviate) {
        return "Floodfill_Abbreviation";
    }
    return "Floodfill";
}

void MapEditorEditTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(editTabHooksMutex());
    editTabHooksSlot() = std::move(hooks);
}

MapEditorEditTab::RuntimeHooks MapEditorEditTab::getRuntimeHooks() {
    return currentEditTabHooks();
}

void MapEditorEditTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(editTabHooksMutex());
    editTabHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen::tabs
