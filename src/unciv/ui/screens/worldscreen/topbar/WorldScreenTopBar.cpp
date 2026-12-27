#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBar.hpp"

#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"
#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBarResources.hpp"
#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBarStats.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen::topbar {

namespace {

std::mutex& topBarHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorldScreenTopBar::RuntimeHooks& topBarHooksSlot() {
    static WorldScreenTopBar::RuntimeHooks hooks;
    return hooks;
}

WorldScreenTopBar::RuntimeHooks currentTopBarHooks() {
    std::lock_guard<std::mutex> lock(topBarHooksMutex());
    return topBarHooksSlot();
}

bool isAlignCenterHorizontal(int align) noexcept {
    return (align & gdx::Align::left) == 0 && (align & gdx::Align::right) == 0;
}

bool isAlignCenterVertical(int align) noexcept {
    return (align & gdx::Align::top) == 0 && (align & gdx::Align::bottom) == 0;
}

/**
 * Standalone fallback mirroring `com.unciv.ui.screens.worldscreen.BackgroundActor` when no
 * external `RuntimeHooks::createBackgroundActor` factory is registered.
 */
class FallbackBackgroundActor : public gdx::Actor {
public:
    FallbackBackgroundActor(std::shared_ptr<gdx::Drawable> background, int align)
        : background_(std::move(background)),
          widthMultiplier_(isAlignCenterHorizontal(align) ? 1.0f : 2.0f),
          heightMultiplier_(isAlignCenterVertical(align) ? 1.0f : 2.0f),
          noClip_(isAlignCenterHorizontal(align) && isAlignCenterVertical(align)),
          xOffset_((align & gdx::Align::left) != 0 ? 0.5f : 0.0f),
          yOffset_((align & gdx::Align::bottom) != 0 ? 0.5f : 0.0f) {
        setTouchable(gdx::Touchable::disabled);
    }

    gdx::Actor* hit(float /*x*/, float /*y*/, bool /*touchable*/) override {
        return nullptr;
    }

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        if (!background_) {
            return;
        }
        if (noClip_) {
            drawBackground(batch, parentAlpha, getX(), getY(), getWidth(), getHeight());
            return;
        }
        batch.flush();
        const float w = getWidth() * widthMultiplier_;
        const float h = getHeight() * heightMultiplier_;
        drawBackground(batch, parentAlpha, getX() - xOffset_ * w, getY() - yOffset_ * h, w, h);
        batch.flush();
    }

private:
    void drawBackground(gdx::SpriteBatch& batch,
                        float parentAlpha,
                        float x,
                        float y,
                        float w,
                        float h) const {
        const gdx::Color& col = getColor();
        batch.setColor(col.r, col.g, col.b, col.a * parentAlpha);
        background_->draw(batch, x, y, w, h);
    }

    std::shared_ptr<gdx::Drawable> background_;
    float widthMultiplier_ = 1.0f;
    float heightMultiplier_ = 1.0f;
    bool noClip_ = true;
    float xOffset_ = 0.0f;
    float yOffset_ = 0.0f;
};

} // namespace

// ============================================================================
// RuntimeHooks & WorldScreen helpers
// ============================================================================

void WorldScreenTopBar::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(topBarHooksMutex());
    topBarHooksSlot() = std::move(hooks);
}

WorldScreenTopBar::RuntimeHooks WorldScreenTopBar::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(topBarHooksMutex());
    return topBarHooksSlot();
}

void WorldScreenTopBar::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(topBarHooksMutex());
    topBarHooksSlot() = RuntimeHooks{};
}

logic::GameInfo* WorldScreenTopBar::resolveGameInfo(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.getGameInfo) {
        if (logic::GameInfo* gi = hooks.getGameInfo(ws)) {
            return gi;
        }
    }
    const auto victoryHooks = victoryscreen::VictoryScreen::getRuntimeHooks();
    if (victoryHooks.getWorldScreenGameInfo) {
        if (auto gi = victoryHooks.getWorldScreenGameInfo(ws)) {
            return gi.get();
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto gi = gameHooks.getWorldScreenGameInfo(ws)) {
            return gi.get();
        }
    }
    if (auto gi = UncivGame::getGameInfoOrNull()) {
        return gi.get();
    }
    return nullptr;
}

logic::civilization::Civilization* WorldScreenTopBar::resolveSelectedCiv(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.getSelectedCiv) {
        if (logic::civilization::Civilization* civ = hooks.getSelectedCiv(ws)) {
            return civ;
        }
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        if (logic::civilization::Civilization* civ =
                guiHooks.getWorldScreenSelectedCiv(const_cast<WorldScreen&>(ws))) {
            return civ;
        }
    }
    const auto victoryHooks = victoryscreen::VictoryScreen::getRuntimeHooks();
    if (victoryHooks.getWorldScreenSelectedCiv) {
        if (logic::civilization::Civilization* civ = victoryHooks.getWorldScreenSelectedCiv(ws)) {
            return civ;
        }
    }
    return nullptr;
}

std::optional<view::CivView> WorldScreenTopBar::resolveSelectedCivView(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.getSelectedCivView) {
        if (auto civView = hooks.getSelectedCivView(ws); civView.has_value()) {
            return civView;
        }
    }
    if (logic::civilization::Civilization* civ = resolveSelectedCiv(ws)) {
        return view::CivView(*civ, civ, civ->isSpectator, nullptr);
    }
    return std::nullopt;
}

bool WorldScreenTopBar::resolveCanChangeState(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.canChangeState) {
        return hooks.canChangeState(ws);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(ws);
    }
    return true;
}

gdx::Stage* WorldScreenTopBar::resolveStage(const WorldScreen& ws, gdx::Stage* fallbackStage) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.getStage) {
        if (gdx::Stage* stage = hooks.getStage(ws)) {
            return stage;
        }
    }
    if (fallbackStage != nullptr) {
        return fallbackStage;
    }
    if (basescreen::BaseScreen* base = resolveBaseScreen(const_cast<WorldScreen&>(ws))) {
        if (base->stage != nullptr) {
            return base->stage.get();
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        if (auto screen = UncivGame::current().getScreen()) {
            if (screen->stage != nullptr) {
                return screen->stage.get();
            }
        }
    }
    return nullptr;
}

float WorldScreenTopBar::resolveStageWidth(const WorldScreen& ws, gdx::Stage* fallbackStage) {
    if (gdx::Stage* st = resolveStage(ws, fallbackStage)) {
        return st->getWidth();
    }
    const auto victoryHooks = victoryscreen::VictoryScreen::getRuntimeHooks();
    if (victoryHooks.getWorldScreenStageWidth) {
        return victoryHooks.getWorldScreenStageWidth(ws);
    }
    return 1280.0f;
}

float WorldScreenTopBar::resolveStageHeight(const WorldScreen& ws, gdx::Stage* fallbackStage) {
    if (gdx::Stage* st = resolveStage(ws, fallbackStage)) {
        return st->getHeight();
    }
    const auto victoryHooks = victoryscreen::VictoryScreen::getRuntimeHooks();
    if (victoryHooks.getWorldScreenStageHeight) {
        return victoryHooks.getWorldScreenStageHeight(ws);
    }
    return 720.0f;
}

UncivGame* WorldScreenTopBar::resolveGame(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.getGame) {
        if (UncivGame* game = hooks.getGame(ws)) {
            return game;
        }
    }
    if (basescreen::BaseScreen* base = resolveBaseScreen(const_cast<WorldScreen&>(ws))) {
        if (base->game != nullptr) {
            return base->game;
        }
    }
    return UncivGame::currentOrNull();
}

basescreen::BaseScreen* WorldScreenTopBar::resolveBaseScreen(WorldScreen& ws) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.asBaseScreen) {
        if (basescreen::BaseScreen* base = hooks.asBaseScreen(ws)) {
            return base;
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        const auto activeWs = UncivGame::current().worldScreen();
        if (activeWs != nullptr && activeWs.get() == &ws) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.worldScreenToBaseScreen) {
                if (auto base = gameHooks.worldScreenToBaseScreen(activeWs)) {
                    return base.get();
                }
            }
        }
    }
    return nullptr;
}

void WorldScreenTopBar::openEmpireOverview(
    WorldScreen& ws,
    std::optional<overviewscreen::EmpireOverviewCategories> category) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.openEmpireOverview) {
        hooks.openEmpireOverview(ws, category);
        return;
    }
    if (UncivGame* game = resolveGame(ws)) {
        if (auto civView = resolveSelectedCivView(ws); civView.has_value()) {
            game->pushScreen([civView = *civView, category]() {
                return std::make_shared<overviewscreen::EmpireOverviewScreen>(civView, category);
            });
        }
    }
}

void WorldScreenTopBar::openCivilopedia(WorldScreen& ws, const std::string& link) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.openCivilopedia) {
        hooks.openCivilopedia(ws, link);
        return;
    }
    if (basescreen::BaseScreen* base = resolveBaseScreen(ws)) {
        base->openCivilopedia(link);
        return;
    }
    GUI::openCivilopedia(link);
}

void WorldScreenTopBar::openMenuPopup(WorldScreen& ws, bool isRightClick) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.openMenuPopup) {
        hooks.openMenuPopup(ws, isRightClick);
    }
}

std::shared_ptr<gdx::Actor> WorldScreenTopBar::createBackgroundActor(
    std::shared_ptr<gdx::Drawable> background, int align) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.createBackgroundActor) {
        if (auto actor = hooks.createBackgroundActor(background, align)) {
            return actor;
        }
    }
    return std::make_shared<FallbackBackgroundActor>(std::move(background), align);
}

std::shared_ptr<basescreen::BaseScreen> WorldScreenTopBar::createTechPickerScreen(
    logic::civilization::Civilization& civ) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.createTechPickerScreen) {
        return hooks.createTechPickerScreen(civ);
    }
    return nullptr;
}

std::shared_ptr<basescreen::BaseScreen> WorldScreenTopBar::createPolicyPickerScreen(
    logic::civilization::Civilization& civ, bool canChangeState) {
    const RuntimeHooks hooks = currentTopBarHooks();
    if (hooks.createPolicyPickerScreen) {
        return hooks.createPolicyPickerScreen(civ, canChangeState);
    }
    return nullptr;
}

// ============================================================================
// WorldScreenTopBar
// ============================================================================

WorldScreenTopBar::WorldScreenTopBar(WorldScreen& worldScreenRef)
    : gdx::Table(),
      worldScreen(worldScreenRef),
      statsTable_(std::make_shared<WorldScreenTopBarStats>(*this)),
      resourceTable_(std::make_shared<WorldScreenTopBarResources>(*this)),
      selectedCivTable_(std::make_shared<SelectedCivilizationTable>(worldScreenRef)),
      overviewButton_(std::make_shared<OverviewAndSupplyTable>(worldScreenRef)) {
    // init only prepares; the cells are created by update().
    setTouchable(gdx::Touchable::childrenOnly);
    defaults().center();
    setRound(false); // Prevent Table from doing internal rounding which would provoke gaps

    const gdx::Color backColor = components::extensions::darken(
        basescreen::BaseScreen::skinStrings.skinConfig.baseColor, 0.5f);
    statsTable_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TopBar/StatsTable", std::nullopt, backColor));
    resourceTable_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TopBar/ResourceTable", std::nullopt, backColor));

    auto leftFillerBG = basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TopBar/LeftAttachment",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        backColor);
    leftFiller_ = createBackgroundActor(std::move(leftFillerBG), gdx::Align::topLeft);

    auto rightFillerBG = basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TopBar/RightAttachment",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        backColor);
    rightFiller_ = createBackgroundActor(std::move(rightFillerBG), gdx::Align::topRight);
}

void WorldScreenTopBar::update(logic::civilization::Civilization& civInfo) {
    // Labels must invalidate their preferred sizes before updateLayout measures the rows.
    statsTable_->update(civInfo);
    resourceTable_->update(civInfo);
    selectedCivTable_->update(worldScreen);
    overviewButton_->update(worldScreen);
    updateLayout();
}

float WorldScreenTopBar::getYForTutorialTask() const noexcept {
    return getY() + getHeight() - baseHeight_;
}

float WorldScreenTopBar::getRowHeight(int rowIndex) const {
    const auto& cells = getCells();
    if (cells.empty() || rowIndex < 0) {
        return 0.0f;
    }
    int currentRow = 0;
    float rowHeight = 0.0f;
    for (const auto& cellPtr : cells) {
        if (!cellPtr) {
            continue;
        }
        if (currentRow == rowIndex) {
            float cellHeight = cellPtr->height_.value_or(
                cellPtr->actor ? cellPtr->actor->getPrefHeight() : 0.0f);
            if (cellPtr->minHeight_) {
                cellHeight = std::max(cellHeight, *cellPtr->minHeight_);
            }
            if (cellPtr->maxHeight_) {
                cellHeight = std::min(cellHeight, *cellPtr->maxHeight_);
            }
            rowHeight = std::max(rowHeight, cellHeight + cellPtr->padTop_ + cellPtr->padBottom_);
        }
        if (cellPtr->endRow_) {
            if (currentRow == rowIndex) {
                break;
            }
            ++currentRow;
        }
    }
    return rowHeight;
}

void WorldScreenTopBar::updateLayout() {
    const float targetWidth = resolveStageWidth(worldScreen, getStage());
    const float stageHeight = resolveStageHeight(worldScreen, getStage());
    const float statsWidth = statsTable_->getPrefWidth();
    const float resourceWidth = resourceTable_->getPrefWidth();
    const float overviewWidth = overviewButton_->getMinWidth();
    const float overviewHeight = overviewButton_->getMinHeight();
    const float selectedCivWidth = selectedCivTable_->getMinWidth();
    const float selectedCivHeight = selectedCivTable_->getMinHeight();
    // Since stats/resource lines are centered, the max decides when to snap the overlaid elements down
    const float leftRightNeeded = std::max(selectedCivWidth, overviewWidth);
    // Height of the two "overlay" elements should be equal, but just in case:
    const float overlayHeight = std::max(overviewHeight, selectedCivHeight);

    clearChildren();
    // Without the explicit cell width, a 'stats' line wider than the stage can force the Table to
    // misbehave and place the filler actors out of bounds, even if Table.width is correct.
    add(statsTable_).colspan(3).growX().width(targetWidth).row();
    // Probability of a too-wide resources line is low in Vanilla, but mods may have lots more...
    add(resourceTable_).colspan(3).growX().width(targetWidth).row();
    layout(); // force rowHeight calculation - validate is not enough - Table quirks
    const float statsRowHeight = getRowHeight(0);
    baseHeight_ = statsRowHeight + getRowHeight(1);

    auto addFillers = [&](float fillerHeight) {
        add(leftFiller_).size(selectedCivWidth, fillerHeight + gapFillingExtraHeight);
        add().growX();
        add(rightFiller_).size(overviewWidth, fillerHeight + gapFillingExtraHeight);
    };

    // Check whether it gets cramped on narrow aspect ratios
    float centerButtonsToHeight = baseHeight_;
    if (leftRightNeeded * 2.0f > targetWidth - resourceWidth) {
        // Need to shift buttons down to below both stats and resources
        addFillers(overlayHeight);
        centerButtonsToHeight = overlayHeight;
    } else if (leftRightNeeded * 2.0f > targetWidth - statsWidth) {
        // Shifting buttons down to below stats row is enough
        addFillers(statsRowHeight);
        centerButtonsToHeight = overlayHeight;
    } else {
        // Enough space to keep buttons to the left and right of stats and resources - no fillers
        centerButtonsToHeight = baseHeight_;
    }

    // Don't use align with setPosition as we haven't pack()ed and element dimensions might not be final
    const float prefH = getPrefHeight();
    setSize(targetWidth, prefH); // sizing to prefHeight is half a pack()
    setPosition(0.0f, stageHeight - prefH);

    selectedCivTable_->setPosition(0.0f, (centerButtonsToHeight - selectedCivHeight) / 2.0f);
    overviewButton_->setPosition(
        targetWidth - overviewWidth, (centerButtonsToHeight - overviewHeight) / 2.0f);
    addActor(selectedCivTable_); // needs to be after size
    addActor(overviewButton_);
}

void WorldScreenTopBar::act(float delta) {
    gdx::Table::act(delta);
}

void WorldScreenTopBar::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

gdx::Actor* WorldScreenTopBar::hit(float x, float y, bool touchable) {
    return gdx::Table::hit(x, y, touchable);
}

// ============================================================================
// WorldScreenTopBar::OverviewAndSupplyTable
// ============================================================================

WorldScreenTopBar::OverviewAndSupplyTable::OverviewAndSupplyTable(WorldScreen& worldScreenRef)
    : gdx::Table(),
      unitSupplyImage(images::ImageGetter::getImage("OtherIcons/ExclamationMark")) {
    unitSupplyImage->setColor(gdx::Color::FIREBRICK);
    components::input::onClick(*unitSupplyImage, [&worldScreenRef]() {
        WorldScreenTopBar::openEmpireOverview(
            worldScreenRef, overviewscreen::EmpireOverviewCategories::Units);
    });

    auto overviewButton = components::extensions::toTextButton("Overview");
    components::input::onActivation(
        *overviewButton,
        components::input::KeyboardBinding::EmpireOverview,
        [&worldScreenRef]() {
            WorldScreenTopBar::openEmpireOverview(worldScreenRef, std::nullopt);
        });

    unitSupplyCell = &add();
    add(std::move(overviewButton)).pad(10.0f);
    pack();
}

void WorldScreenTopBar::OverviewAndSupplyTable::update(WorldScreen& worldScreenRef) {
    logic::civilization::Civilization* selectedCiv =
        WorldScreenTopBar::resolveSelectedCiv(worldScreenRef);
    if (selectedCiv == nullptr || unitSupplyCell == nullptr) {
        return;
    }
    const bool newVisible = selectedCiv->stats.getUnitSupplyDeficit() > 0;
    const bool hasActor = unitSupplyCell->actor != nullptr;
    if (newVisible == hasActor) {
        return;
    }
    if (newVisible) {
        addActor(unitSupplyImage);
        unitSupplyCell->setActor(unitSupplyImage).size(50.0f).padLeft(10.0f);
    } else {
        if (unitSupplyCell->actor) {
            removeActor(unitSupplyCell->actor.get());
        }
        unitSupplyCell->setActor(std::shared_ptr<gdx::Actor>{}).size(0.0f).pad(0.0f);
    }
    invalidate();
    pack();
}

// ============================================================================
// WorldScreenTopBar::SelectedCivilizationTable
// ============================================================================

WorldScreenTopBar::SelectedCivilizationTable::SelectedCivilizationTable(WorldScreen& worldScreenRef)
    : gdx::Table(),
      selectedCivIcon_(std::make_shared<gdx::Group>()),
      selectedCivLabel_(components::extensions::toLabel("")),
      menuButton_(images::ImageGetter::getImage("OtherIcons/MenuIcon")),
      menuButtonWrapper_(std::make_shared<gdx::Container>(menuButton_)),
      menuButtonHitArea_(std::make_shared<components::input::ClickableCircle>(
          static_cast<float>(Constants::headingFontSize) * 2.25f)) {
    left();
    pad(10.0f);

    const float menuButtonSize = static_cast<float>(Constants::headingFontSize) * 1.5f;
    menuButton_->setTouchable(gdx::Touchable::disabled);
    menuButton_->setSize(menuButtonSize, menuButtonSize);
    menuButtonWrapper_->setSize(menuButtonSize, menuButtonSize);
    menuButtonWrapper_->fill();

    components::input::onActivation(
        *menuButtonHitArea_,
        components::input::KeyboardBinding::Menu,
        [&worldScreenRef]() { WorldScreenTopBar::openMenuPopup(worldScreenRef, false); });
    components::input::onRightClick(
        *menuButtonHitArea_,
        [&worldScreenRef]() { WorldScreenTopBar::openMenuPopup(worldScreenRef, true); });

    onNationClick_ = [&worldScreenRef]() {
        if (logic::civilization::Civilization* civ =
                WorldScreenTopBar::resolveSelectedCiv(worldScreenRef)) {
            WorldScreenTopBar::openCivilopedia(worldScreenRef, civ->nation().makeLink());
        }
    };
    components::extensions::setFontSize(*selectedCivLabel_, Constants::headingFontSize);
    components::input::onClick(*selectedCivLabel_, onNationClick_);
    components::input::onClick(*selectedCivIcon_, onNationClick_);

    add(menuButtonWrapper_).size(menuButtonSize);
    addActor(menuButtonHitArea_); // Will be positioned over menuButtonWrapper in [update]
    selectedCivIconCell_ = &add(selectedCivIcon_)
                                .padLeft(static_cast<float>(Constants::defaultFontSize) / 1.5f);
    add(selectedCivLabel_)
        .padTop(10.0f - components::fonts::Fonts::getDescenderHeight(Constants::headingFontSize))
        .padLeft(static_cast<float>(Constants::defaultFontSize) / 2.0f);
    pack();
}

void WorldScreenTopBar::SelectedCivilizationTable::update(WorldScreen& worldScreenRef) {
    logic::civilization::Civilization* civ =
        WorldScreenTopBar::resolveSelectedCiv(worldScreenRef);
    if (civ == nullptr || selectedCivIconCell_ == nullptr) {
        return;
    }
    const std::string& newCiv = civ->civID;
    if (selectedCiv_ == newCiv) {
        return;
    }
    selectedCiv_ = newCiv;

    if (selectedCivIconCell_->actor) {
        removeActor(selectedCivIconCell_->actor.get());
    }
    selectedCivIcon_ = images::ImageGetter::getNationPortrait(civ->nation(), 25.0f);
    components::input::onClick(*selectedCivIcon_, onNationClick_);
    addActor(selectedCivIcon_);
    selectedCivIconCell_->setActor(selectedCivIcon_);
    selectedCivLabel_->setText(models::translations::tr(newCiv, true));
    invalidate();
    pack();
    components::extensions::center(*menuButtonHitArea_, *menuButtonWrapper_);
    menuButtonHitArea_->moveBy(menuButtonWrapper_->getX(), menuButtonWrapper_->getY());
}

} // namespace unciv::ui::screens::worldscreen::topbar
