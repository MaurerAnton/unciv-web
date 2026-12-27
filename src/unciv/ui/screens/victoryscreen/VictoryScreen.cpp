#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/newgamescreen/NewGameScreen.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenCharts.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenCivRankings.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenDemographics.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenGlobalVictory.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenIllustrations.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenOurVictory.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenReplay.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

namespace {

std::mutex& victoryScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

VictoryScreen::RuntimeHooks& victoryScreenHooksSlot() {
    static VictoryScreen::RuntimeHooks hooks;
    return hooks;
}

VictoryScreen::RuntimeHooks currentVictoryScreenHooks() {
    std::lock_guard<std::mutex> lock(victoryScreenHooksMutex());
    return victoryScreenHooksSlot();
}

// Emulates LibGDX Table.getRowHeight(0) on TabbedPager (row 0 is the header row).
float getTabbedPagerRowHeight(const components::widgets::TabbedPager& tabs, int rowIndex) {
    const auto& cells = tabs.getCells();
    if (cells.empty()) {
        return tabs.getMinHeight();
    }
    int currentRow = 0;
    float rowHeight = 0.0f;
    bool foundAny = false;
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
            foundAny = true;
        }
        if (cellPtr->endRow_) {
            if (currentRow == rowIndex) {
                break;
            }
            ++currentRow;
        }
    }
    if (!foundAny) {
        return tabs.getMinHeight();
    }
    return rowHeight;
}

float resolveDefaultStageWidth() {
    if (UncivGame::isCurrentInitialized()) {
        if (auto screen = UncivGame::current().getScreen()) {
            const auto hooks = UncivGame::getRuntimeHooks();
            if (hooks.getScreenStage) {
                if (gdx::Stage* st = hooks.getScreenStage(*screen)) {
                    return st->getWidth();
                }
            }
        }
    }
    return 1280.0f;
}

float resolveDefaultStageHeight() {
    if (UncivGame::isCurrentInitialized()) {
        if (auto screen = UncivGame::current().getScreen()) {
            const auto hooks = UncivGame::getRuntimeHooks();
            if (hooks.getScreenStage) {
                if (gdx::Stage* st = hooks.getScreenStage(*screen)) {
                    return st->getHeight();
                }
            }
        }
    }
    return 720.0f;
}

} // namespace

// ============================================================================
// RuntimeHooks
// ============================================================================

void VictoryScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(victoryScreenHooksMutex());
    victoryScreenHooksSlot() = std::move(hooks);
}

VictoryScreen::RuntimeHooks VictoryScreen::getRuntimeHooks() {
    return currentVictoryScreenHooks();
}

void VictoryScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(victoryScreenHooksMutex());
    victoryScreenHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Static tab metadata & helpers
// ============================================================================

const std::vector<VictoryScreen::VictoryTabs>& VictoryScreen::getTabEntries() {
    static const std::vector<VictoryTabs> kEntries = {
        VictoryTabs::OurStatus,
        VictoryTabs::Global,
        VictoryTabs::Illustration,
        VictoryTabs::Demographics,
        VictoryTabs::Rankings,
        VictoryTabs::Charts,
        VictoryTabs::Replay
    };
    return kEntries;
}

const std::string& VictoryScreen::getTabName(VictoryTabs tab) {
    static const std::string kOurStatus = "OurStatus";
    static const std::string kGlobal = "Global";
    static const std::string kIllustration = "Illustration";
    static const std::string kDemographics = "Demographics";
    static const std::string kRankings = "Rankings";
    static const std::string kCharts = "Charts";
    static const std::string kReplay = "Replay";
    switch (tab) {
        case VictoryTabs::OurStatus: return kOurStatus;
        case VictoryTabs::Global: return kGlobal;
        case VictoryTabs::Illustration: return kIllustration;
        case VictoryTabs::Demographics: return kDemographics;
        case VictoryTabs::Rankings: return kRankings;
        case VictoryTabs::Charts: return kCharts;
        case VictoryTabs::Replay: return kReplay;
    }
    return kReplay;
}

char VictoryScreen::getTabKey(VictoryTabs tab) {
    switch (tab) {
        case VictoryTabs::OurStatus: return 'O';
        case VictoryTabs::Global: return 'G';
        case VictoryTabs::Illustration: return 'I';
        case VictoryTabs::Demographics: return 'D';
        case VictoryTabs::Rankings: return 'R';
        case VictoryTabs::Charts: return 'C';
        case VictoryTabs::Replay: return 'P';
    }
    return 'P';
}

std::optional<std::string> VictoryScreen::getTabCaption(VictoryTabs tab) {
    switch (tab) {
        case VictoryTabs::OurStatus: return std::string("Our status");
        case VictoryTabs::Global: return std::string("Global status");
        case VictoryTabs::Illustration:
        case VictoryTabs::Demographics:
        case VictoryTabs::Rankings:
        case VictoryTabs::Charts:
        case VictoryTabs::Replay:
            return std::nullopt;
    }
    return std::nullopt;
}

bool VictoryScreen::getTabAllowAsSecret(VictoryTabs tab) {
    switch (tab) {
        case VictoryTabs::Demographics:
        case VictoryTabs::Rankings:
        case VictoryTabs::Replay:
            return true;
        case VictoryTabs::OurStatus:
        case VictoryTabs::Global:
        case VictoryTabs::Illustration:
        case VictoryTabs::Charts:
            return false;
    }
    return false;
}

bool VictoryScreen::isTabHidden(VictoryTabs tab,
                                logic::civilization::Civilization& playerCiv) {
    const logic::GameInfo* gameInfo = playerCiv.gameInfo;
    switch (tab) {
        case VictoryTabs::OurStatus:
            return playerCiv.isSpectator;
        case VictoryTabs::Global:
            return false;
        case VictoryTabs::Illustration:
            return !VictoryScreenIllustrations::enablePage(playerCiv);
        case VictoryTabs::Demographics:
            return !playerCiv.isSpectator &&
                   !(gameInfo && gameInfo->gameParameters.getShowCivilizationStats() &&
                     gameInfo->gameParameters.showDemographics) &&
                   !(gameInfo && gameInfo->victoryData.has_value());
        case VictoryTabs::Rankings:
            return !playerCiv.isSpectator &&
                   !(gameInfo && gameInfo->gameParameters.getShowCivilizationStats() &&
                     gameInfo->gameParameters.showRankings) &&
                   !(gameInfo && gameInfo->victoryData.has_value());
        case VictoryTabs::Charts:
            if (playerCiv.isSpectator) {
                if (!gameInfo) {
                    return true;
                }
                for (const auto& civPtr : gameInfo->civilizations) {
                    if (civPtr && civPtr->statsHistory.size() >= 2) {
                        return false;
                    }
                }
                return true;
            }
            return (playerCiv.statsHistory.size() < 2 ||
                    !(gameInfo && gameInfo->gameParameters.getShowCivilizationStats() &&
                      gameInfo->gameParameters.showCharts)) &&
                   !(gameInfo && gameInfo->victoryData.has_value());
        case VictoryTabs::Replay:
            return !playerCiv.isSpectator &&
                   !(gameInfo && gameInfo->victoryData.has_value()) &&
                   playerCiv.isAlive() &&
                   (!gameInfo || gameInfo->turns < 5);
    }
    return false;
}

bool VictoryScreen::canViewCivStats(
    const logic::GameInfo& gameInfo,
    const logic::civilization::Civilization& viewingCiv,
    const logic::civilization::Civilization& viewedCiv) {
    return gameInfo.victoryData.has_value() ||
           viewingCiv.isSpectator ||
           !gameInfo.gameParameters.hideOtherCivilizationStats ||
           &viewedCiv == &viewingCiv;
}

VictoryScreenContext VictoryScreen::makeContext(
    worldscreen::WorldScreen& worldScreen) {
    VictoryScreenContext ctx;
    ctx.worldScreen = &worldScreen;
    const RuntimeHooks hooks = getRuntimeHooks();

    if (hooks.getWorldScreenGameInfo) {
        ctx.gameInfo = hooks.getWorldScreenGameInfo(worldScreen);
    }
    if (!ctx.gameInfo) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.getWorldScreenGameInfo) {
            ctx.gameInfo = gameHooks.getWorldScreenGameInfo(worldScreen);
        }
    }
    if (!ctx.gameInfo && UncivGame::isCurrentInitialized()) {
        ctx.gameInfo = UncivGame::current().gameInfo;
    }

    logic::civilization::Civilization* selected = nullptr;
    if (hooks.getWorldScreenSelectedCiv) {
        selected = hooks.getWorldScreenSelectedCiv(worldScreen);
    }
    if (selected == nullptr && ctx.gameInfo) {
        if (ctx.gameInfo->currentPlayerCiv != nullptr) {
            selected = ctx.gameInfo->currentPlayerCiv;
        } else {
            for (const auto& civPtr : ctx.gameInfo->civilizations) {
                if (civPtr) {
                    if (civPtr->playerType == logic::civilization::PlayerType::Human) {
                        selected = civPtr.get();
                        break;
                    }
                    if (selected == nullptr) {
                        selected = civPtr.get();
                    }
                }
            }
        }
    }
    ctx.selectedCiv = selected;

    logic::civilization::Civilization* viewing = nullptr;
    if (hooks.getWorldScreenViewingCiv) {
        viewing = hooks.getWorldScreenViewingCiv(worldScreen);
    }
    if (viewing == nullptr) {
        viewing = selected;
    }
    ctx.viewingCiv = viewing;

    if (hooks.getWorldScreenStageWidth) {
        ctx.stageWidth = hooks.getWorldScreenStageWidth(worldScreen);
    } else {
        ctx.stageWidth = resolveDefaultStageWidth();
    }
    if (hooks.getWorldScreenStageHeight) {
        ctx.stageHeight = hooks.getWorldScreenStageHeight(worldScreen);
    } else {
        ctx.stageHeight = resolveDefaultStageHeight();
    }
    if (hooks.getWorldScreenIsPortrait) {
        ctx.isPortrait = hooks.getWorldScreenIsPortrait(worldScreen);
    } else {
        ctx.isPortrait = ctx.stageHeight > ctx.stageWidth;
    }

    return ctx;
}

// ============================================================================
// VictoryScreen lifecycle
// ============================================================================

VictoryScreen::VictoryScreen(worldscreen::WorldScreen& worldScreen, int pageNumber)
    : worldScreen_(&worldScreen) {
    stopAutoPlay();

    const VictoryScreenContext ctx = makeContext(worldScreen);
    gameInfo_ = ctx.gameInfo;
    playerCiv_ = ctx.selectedCiv ? ctx.selectedCiv : ctx.viewingCiv;
    if (!gameInfo_ || playerCiv_ == nullptr) {
        return;
    }

    //**************** Set up picker pane layout ****************
    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);
    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();
    splitPane = std::make_shared<gdx::Table>();

    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("");
    descriptionLabel->setWrap(true);

    auto descriptionWrapper = std::make_shared<gdx::Table>();
    descriptionWrapper->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll =
        std::make_shared<components::widgets::AutoScrollPane>(descriptionWrapper);

    rightSideGroup = std::make_shared<gdx::Group>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);

    //**************** Set up the tabs ****************
    tabs_ = std::make_shared<components::widgets::TabbedPager>(
        0.0f,
        std::numeric_limits<float>::max(),
        0.0f,
        std::numeric_limits<float>::max(),
        Constants::defaultFontSize,
        gdx::Color::WHITE,
        gdx::Color::BLUE,
        std::nullopt,
        10.0f,
        gdx::Color::WHITE,
        this,
        4);
    scrollPane->setActor(tabs_);

    splitPane->add(tabs_).grow().row();
    splitPane->add(bottomTable).growX().maxHeight(150.0f);
    pickerPane->add(splitPane).grow();

    if (stage) {
        stage->addActor(pickerPane);
    }

    const float iconSize = static_cast<float>(Constants::headingFontSize);
    const bool secretKeysPressed =
        gdx::Gdx::isInitialized() &&
        components::extensions::areSecretKeysPressed(gdx::Gdx::input());

    for (VictoryTabs tab : getTabEntries()) {
        const bool tabHidden = isTabHidden(tab, *playerCiv_);
        if (tabHidden && !(getTabAllowAsSecret(tab) && secretKeysPressed)) {
            continue;
        }
        const std::string tabName = getTabName(tab);
        auto icon = images::ImageGetter::getImage("VictoryScreenIcons/" + tabName);
        const std::string caption = getTabCaption(tab).value_or(tabName);
        const components::input::KeyCharAndCode shortcutKey(getTabKey(tab));
        tabs_->addPage(
            caption,
            getTabContent(tab),
            icon,
            iconSize,
            -1,
            /*secret=*/tabHidden,
            /*disabled=*/false,
            shortcutKey,
            gdx::Align::topLeft,
            /*syncScroll=*/true);
    }
    tabs_->selectPage(pageNumber);

    //**************** Set up bottom area - buttons and description label ****************
    if (gameInfo_->victoryData.has_value()) {
        displayWinner(*gameInfo_->victoryData);
    } else if (playerCiv_->isDefeated()) {
        models::ruleset::Victory defaultVictory;
        displayWonOrLost({defaultVictory.defeatString});
        if (auto music = resolveMusicController()) {
            music->chooseTrack(
                playerCiv_->civName,
                audio::MusicMood::Defeat,
                audio::MusicTrackChooserFlagSet{audio::MusicTrackChooserFlags::SuffixMustMatch});
        }
    } else {
        rightSideButton->setVisible(false);
        setDefaultCloseAction();
    }

    //**************** Set up floating info panels ****************
    tabs_->pack();

    auto topRightPanel = std::make_shared<gdx::Table>();
    topRightPanel->defaults().space(5.0f);
    topRightPanel->align(gdx::Align::right);
    topRightPanel->add(components::extensions::toLabel(
        "{Game Speed}: {" + gameInfo_->gameParameters.speed + "}")).row();
    const auto& victoryTypes = gameInfo_->gameParameters.victoryTypes;
    if (std::find(victoryTypes.begin(), victoryTypes.end(), "Time") != victoryTypes.end()) {
        topRightPanel->add(components::extensions::toLabel(
            "{Max Turns}: " + models::translations::tr(gameInfo_->gameParameters.maxTurns)))
            .row();
    }
    topRightPanel->pack();

    auto difficultyLabel = components::extensions::toLabel(
        "{Difficulty}: {" + gameInfo_->difficulty + "}");
    const float maxPanelWidth =
        std::max(topRightPanel->getWidth(), difficultyLabel->getWidth());
    const float neededSpace = maxPanelWidth * 2.0f + tabs_->getHeaderPrefWidth();

    const float stageWidth = stage ? stage->getWidth() : ctx.stageWidth;
    const float stageHeight = stage ? stage->getHeight() : ctx.stageHeight;
    if (neededSpace > stageWidth) {
        tabs_->decorateHeader(difficultyLabel, /*leftSide=*/true, /*fixed=*/false);
        tabs_->decorateHeader(topRightPanel, /*leftSide=*/false, /*fixed=*/false);
        if (tabs_->headerScroll) {
            tabs_->headerScroll->setFadeScrollBars(false);
        }
    } else if (stage) {
        const float panelY =
            stageHeight - getTabbedPagerRowHeight(*tabs_, 0) * 0.5f;
        stage->addActor(topRightPanel);
        topRightPanel->setPosition(stageWidth - 10.0f, panelY, gdx::Align::right);
        stage->addActor(difficultyLabel);
        difficultyLabel->setPosition(10.0f, panelY, gdx::Align::left);
    }
}

std::shared_ptr<gdx::Table> VictoryScreen::getTabContent(VictoryTabs tab) {
    const VictoryScreenContext ctx = makeContext(*worldScreen_);
    switch (tab) {
        case VictoryTabs::OurStatus:
            return std::make_shared<VictoryScreenOurVictory>(*worldScreen_, ctx);
        case VictoryTabs::Global:
            return std::make_shared<VictoryScreenGlobalVictory>(*worldScreen_, ctx);
        case VictoryTabs::Illustration:
            return std::make_shared<VictoryScreenIllustrations>(*this, *worldScreen_, ctx);
        case VictoryTabs::Demographics:
            return std::make_shared<VictoryScreenDemographics>(*worldScreen_, ctx);
        case VictoryTabs::Rankings:
            return std::make_shared<VictoryScreenCivRankings>(*worldScreen_, ctx);
        case VictoryTabs::Charts:
            return std::make_shared<VictoryScreenCharts>(*worldScreen_, ctx);
        case VictoryTabs::Replay:
            return std::make_shared<VictoryScreenReplay>(*worldScreen_, ctx);
    }
    return std::make_shared<gdx::Table>();
}

void VictoryScreen::displayWinner(const logic::VictoryData& victoryData) {
    const std::string& victoryType = victoryData.victoryType;
    logic::civilization::Civilization* winningCiv = victoryData.winningCivObject;
    if (winningCiv == nullptr && gameInfo_) {
        winningCiv = gameInfo_->getCivilizationOrNull(victoryData.winningCiv);
    }
    if (winningCiv == nullptr) {
        return;
    }
    const models::ruleset::Victory* rulesetVictory = gameInfo_
        ? gameInfo_->ruleset.victories.getPtr(victoryType)
        : nullptr;
    models::ruleset::Victory fallbackVictory;
    if (rulesetVictory == nullptr) {
        fallbackVictory = models::ruleset::Victory(victoryType);
        rulesetVictory = &fallbackVictory;
    }

    if (winningCiv->civID == playerCiv_->civID) {
        displayWonOrLost({
            "You have won a [" + victoryType + "] Victory!",
            rulesetVictory->victoryString});
        if (auto music = resolveMusicController()) {
            if (!music->chooseTrack(
                    rulesetVictory->name,
                    audio::MusicMood::Victory,
                    audio::MusicTrackChooserFlagsUtil::setSpecific())) {
                music->chooseTrack(
                    playerCiv_->civName,
                    std::vector<std::string>{
                        audio::MusicMood::Victory,
                        audio::MusicMood::Theme},
                    audio::MusicTrackChooserFlagSet{
                        audio::MusicTrackChooserFlags::SuffixMustMatch});
            }
        }
    } else {
        displayWonOrLost({
            "[" + winningCiv->civName + "] has won a [" + victoryType + "] Victory!",
            rulesetVictory->defeatString});
        if (auto music = resolveMusicController()) {
            if (!music->chooseTrack(
                    rulesetVictory->name,
                    audio::MusicMood::Defeat,
                    audio::MusicTrackChooserFlagsUtil::setSpecific())) {
                music->chooseTrack(
                    playerCiv_->civName,
                    audio::MusicMood::Defeat,
                    audio::MusicTrackChooserFlagSet{
                        audio::MusicTrackChooserFlags::SuffixMustMatch});
            }
        }
    }
    stopAutoPlay();
}

void VictoryScreen::displayWonOrLost(const std::vector<std::string>& descriptions) {
    std::string joined;
    for (std::size_t i = 0; i < descriptions.size(); ++i) {
        if (i > 0) {
            joined.push_back('\n');
        }
        joined += models::translations::tr(descriptions[i]);
    }
    descriptionLabel->setText(joined);

    rightSideButton->setText(models::translations::tr("Start new game"));
    components::extensions::enable(*rightSideButton);
    components::input::onClick(*rightSideButton, [this]() {
        if (!gameInfo_) {
            return;
        }
        models::metadata::GameSetupInfo newGameSetupInfo =
            models::metadata::GameSetupInfo::fromGameInfo(*gameInfo_);
        newGameSetupInfo.reseedMapParameters();
        UncivGame* gamePtr = resolveGamePtr();
        if (gamePtr == nullptr) {
            return;
        }
        const auto screenFactory = [newGameSetupInfo]() -> std::shared_ptr<basescreen::BaseScreen> {
            const RuntimeHooks hooks = VictoryScreen::getRuntimeHooks();
            if (hooks.createNewGameScreen) {
                return hooks.createNewGameScreen(newGameSetupInfo);
            }
            auto newGameScreen =
                std::make_shared<newgamescreen::NewGameScreen>(newGameSetupInfo);
            const auto newGameHooks = newgamescreen::NewGameScreen::getRuntimeHooks();
            if (newGameHooks.asBaseScreen) {
                return newGameHooks.asBaseScreen(newGameScreen);
            }
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.gdxScreenToBaseScreen) {
                return gameHooks.gdxScreenToBaseScreen(
                    std::static_pointer_cast<gdx::Screen>(newGameScreen));
            }
            return nullptr;
        };
        gamePtr->pushScreen(screenFactory);
    });

    closeButton->setText(models::translations::tr("One more turn...!"));
    components::input::onClick(*closeButton, [this]() {
        if (gameInfo_) {
            gameInfo_->oneMoreTurnMode = true;
        }
        if (UncivGame* gamePtr = resolveGamePtr()) {
            gamePtr->popScreen();
        }
    });
}

void VictoryScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        if (UncivGame* gamePtr = resolveGamePtr()) {
            gamePtr->popScreen();
        }
    });
    components::input::keyShortcuts(*closeButton)
        .add(components::input::KeyCharAndCode::BACK);
}

void VictoryScreen::stopAutoPlay() {
    if (worldScreen_ == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.stopAutoPlay) {
        hooks.stopAutoPlay(*worldScreen_);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.stopWorldScreenAutoPlay) {
        gameHooks.stopWorldScreenAutoPlay(*worldScreen_);
    }
}

std::shared_ptr<audio::MusicController> VictoryScreen::resolveMusicController() const {
    if (UncivGame* gamePtr = resolveGamePtr()) {
        return gamePtr->musicController;
    }
    return nullptr;
}

UncivGame* VictoryScreen::resolveGamePtr() const noexcept {
    if (game != nullptr) {
        return game;
    }
    return UncivGame::currentOrNull();
}

void VictoryScreen::show() {
    basescreen::BaseScreen::show();
    if (tabs_) {
        tabs_->askForPassword(2747985);
    }
}

void VictoryScreen::dispose() {
    if (tabs_) {
        tabs_->selectPage(-1); // Tells Replay page to stop its timer
    }
    basescreen::BaseScreen::dispose();
}

std::shared_ptr<basescreen::BaseScreen> VictoryScreen::recreate() {
    if (worldScreen_ == nullptr) {
        return nullptr;
    }
    const int activePage = tabs_ ? tabs_->getActivePage() : 0;
    return std::make_shared<VictoryScreen>(*worldScreen_, activePage);
}

} // namespace unciv::ui::screens::victoryscreen
