#include "unciv/ui/screens/newgamescreen/NewGameScreen.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/IdChecker.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/logic/multiplayer/storage/SimpleHttp.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <mutex>
#include <sstream>
#include <typeinfo>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& newGameScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NewGameScreen::RuntimeHooks& newGameScreenHooksSlot() {
    static NewGameScreen::RuntimeHooks hooks;
    return hooks;
}

std::string formatExceptionTrace(const std::exception& ex) {
    std::ostringstream oss;
    oss << typeid(ex).name() << ": " << (ex.what() ? ex.what() : "");
    return oss.str();
}

void ensureMapParametersLoaded(models::metadata::GameSetupInfo& setupInfo) {
    if (!setupInfo.mapParameters) {
        try {
            setupInfo.mapParameters = std::make_shared<logic::map::MapParameters>(
                logic::map::MapParameters::fromJson(setupInfo.mapParametersJson));
        } catch (...) {
            setupInfo.mapParameters = std::make_shared<logic::map::MapParameters>();
        }
    }
}

void attachFallbackModalPopup(gdx::Stage& stage, const std::shared_ptr<gdx::Table>& popup) {
    popup->pack();
    stage.addActor(popup);
}

} // namespace

// ============================================================================
// RuntimeHooks management
// ============================================================================

void NewGameScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(newGameScreenHooksMutex());
    newGameScreenHooksSlot() = std::move(hooks);
}

NewGameScreen::RuntimeHooks NewGameScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(newGameScreenHooksMutex());
    return newGameScreenHooksSlot();
}

void NewGameScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(newGameScreenHooksMutex());
    newGameScreenHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& NewGameScreen::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const auto* s = hooks.getSkinStrings()) {
            return *s;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* s = extHooks.getSkinStrings()) {
            return *s;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

void NewGameScreen::invokeSetSkin() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setBaseScreenSkin) {
        hooks.setBaseScreenSkin();
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setBaseScreenSkin) {
        gameHooks.setBaseScreenSkin();
    }
}

// ============================================================================
// Construction & destruction
// ============================================================================

NewGameScreen::NewGameScreen(std::optional<models::metadata::GameSetupInfo> defaultGameSetupInfo)
    : game(UncivGame::currentOrNull()),
      gameSetupInfo(defaultGameSetupInfo.has_value()
                        ? std::move(*defaultGameSetupInfo)
                        : models::metadata::GameSetupInfo::fromSettings()) {
    ensureMapParametersLoaded(gameSetupInfo);
    initStageAndPickerPane();

    const bool isPortrait = isNarrowerThan4to3();

    // The mods loaded here may come from the last-started game (see GameSetupInfo.fromSettings) -
    // if that combination is now broken (e.g. a mod was updated/removed), silently fall back to
    // defaults instead of opening straight into an unusable, error-flagged mod selection.
    if (!defaultGameSetupInfo.has_value()) {
        resetIfInitialModsAreBroken();
    }

    // Must come before playerPickerTable so mod nations from fromSettings are present
    tryUpdateRuleset(/*updateUI=*/false);

    // Remove the victory types which are not in the rule set (e.g. were in the recently disabled mod)
    auto& victoryTypes = gameSetupInfo.gameParameters.victoryTypes;
    victoryTypes.erase(
        std::remove_if(victoryTypes.begin(),
                       victoryTypes.end(),
                       [this](const std::string& victoryName) {
                           return !ruleset.victories.contains(victoryName);
                       }),
        victoryTypes.end());

    if (victoryTypes.empty()) {
        for (const auto* victory : ruleset.selectableVictories()) {
            if (victory != nullptr) {
                victoryTypes.push_back(victory->name);
            }
        }
    }

    // Now because PlayerPickerTable init might disable it again
    components::extensions::enable(*rightSideButton);

    playerPickerTable = std::make_shared<PlayerPickerTable>(
        asPreviousScreenContext(),
        gameSetupInfo.gameParameters,
        isPortrait ? (stage_->getWidth() - 20.0f) : 0.0f);

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createGameOptionsTable) {
        newGameOptionsTable_ = hooks.createGameOptionsTable(
            *this,
            isPortrait,
            [this](const std::string& desiredCiv) {
                if (playerPickerTable) {
                    playerPickerTable->update(desiredCiv);
                }
            },
            [this]() {
                if (playerPickerTable) {
                    playerPickerTable->updateRandomNumberLabel();
                }
            });
    } else {
        newGameOptionsTable_ = buildDefaultGameOptionsTable();
    }

    if (hooks.createMapOptionsTable) {
        mapOptionsTable_ = hooks.createMapOptionsTable(*this);
    } else {
        mapOptionsTable_ = buildDefaultMapOptionsTable();
    }
    mapOptionsTableInitialized_ = true;

    components::input::onActivation(*closeButton, [this]() {
        if (mapOptionsTable_.cancelBackgroundJobs) {
            mapOptionsTable_.cancelBackgroundJobs();
        }
        if (game != nullptr) {
            game->popScreen();
        }
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);

    if (isPortrait) {
        initPortrait();
    } else {
        initLandscape();
    }

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings();
    bottomTable->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/BottomTable", std::nullopt, skinStrings.skinConfig.clearColor));
    topTable->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/TopTable", std::nullopt, skinStrings.skinConfig.clearColor));

    // HorizontalGroup().padBottom(5f).space(10f)
    auto horizontalGroup = std::make_shared<gdx::Table>();
    horizontalGroup->pad(0.0f, 0.0f, 5.0f, 0.0f);
    horizontalGroup->defaults().space(10.0f);
    rightSideGroup->addActorAt(0, horizontalGroup);

    if (UncivGame::isCurrentInitialized() && UncivGame::current().settings.lastGameSetup != nullptr) {
        resetToDefaultsButton = components::extensions::toTextButton("Reset to defaults");
        components::input::onClick(*resetToDefaultsButton, [this]() { openResetConfirmPopup(); });
        horizontalGroup->add(resetToDefaultsButton);
    }

    startGameButton = components::extensions::toTextButton("Start game!");
    startGameButton->setColor(gdx::Color::GREEN);
    components::input::onClick(*startGameButton, [this]() { startGameAvoidANRs(); });
    horizontalGroup->add(startGameButton);
    horizontalGroup->pack();

    rightSideButton->remove();
}

NewGameScreen::~NewGameScreen() {
    alive_->store(false);
    if (!disposed_) {
        dispose();
    }
}

void NewGameScreen::initStageAndPickerPane() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        skin_ = hooks.getSkin();
    }
    if (!skin_) {
        skin_ = std::make_shared<gdx::Skin>();
        skin_->defaultFont = std::make_shared<gdx::BitmapFont>(
            models::metadata::GameSettings::kOriginalFontSize);
    }

    float virtualHeight = 600.0f;
    if (UncivGame::isCurrentInitialized()) {
        virtualHeight = models::metadata::GameSettings::screenSizeGetHeight(
            UncivGame::current().settings.screenSize);
    }
    if (virtualHeight <= 0.0f) {
        virtualHeight = 600.0f;
    }

    auto viewport = std::make_shared<gdx::ExtendViewport>(virtualHeight, virtualHeight);
    if (gdx::Gdx::isInitialized()) {
        const int screenW = std::max(1, gdx::Gdx::graphics().getWidth());
        const int screenH = std::max(1, gdx::Gdx::graphics().getHeight());
        viewport->update(screenW, screenH, true);
    }
    stage_ = std::make_shared<gdx::Stage>(std::move(viewport));
    components::input::installShortcutDispatcher(*stage_, &globalShortcuts);

    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);
    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();
    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("");
    descriptionLabel->setWrap(true);
    rightSideGroup = std::make_shared<gdx::Group>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    auto descriptionWrapper = std::make_shared<gdx::Table>();
    descriptionWrapper->add(descriptionLabel).pad(10.0f).grow();
    auto descriptionScroll =
        std::make_shared<components::widgets::AutoScrollPane>(descriptionWrapper);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage_->addActor(pickerPane);
    pickerPane->validate();
}

NewGameScreen::GameOptionsTableHandle NewGameScreen::buildDefaultGameOptionsTable() {
    GameOptionsTableHandle handle;
    handle.actor = std::make_shared<gdx::Table>();
    handle.modCheckboxesActor = std::make_shared<gdx::Table>();
    handle.takeSavedModcheckResult = []() -> std::optional<std::string> { return std::nullopt; };
    handle.updateRuleset = [](const models::ruleset::Ruleset&) {};
    handle.changeGameParameters = [](models::metadata::GameParameters&) {};
    handle.update = []() {};
    handle.setLocked = [](bool) {};
    return handle;
}

NewGameScreen::MapOptionsTableHandle NewGameScreen::buildDefaultMapOptionsTable() {
    MapOptionsTableHandle handle;
    auto table = std::make_shared<gdx::Table>();
    fallbackScenarioTable_ = std::make_shared<ScenarioSelectTable>(*this);

    std::vector<std::string> mapTypes = {
        logic::map::MapGeneratedMainType::generated,
        logic::map::MapGeneratedMainType::randomGenerated
    };
    if (game != nullptr && game->files && !game->files->getScenarioFiles().empty()) {
        mapTypes.emplace_back(logic::map::MapGeneratedMainType::scenario);
    }

    ensureMapParametersLoaded(gameSetupInfo);
    const std::string& currentType = gameSetupInfo.mapParameters->type;
    const bool hasCurrent =
        std::find(mapTypes.begin(), mapTypes.end(), currentType) != mapTypes.end();
    const std::string initialMapType =
        hasCurrent ? currentType : std::string(logic::map::MapGeneratedMainType::generated);

    auto mapTypeSelectBox =
        std::make_shared<components::widgets::TranslatedSelectBox>(mapTypes, initialMapType);
    table->add(components::extensions::toLabel("{Map Type}:")).left().expandX();
    table->add(mapTypeSelectBox).right().row();

    handle.actor = table;
    handle.getSelectedMapType = [mapTypeSelectBox]() {
        const auto selected = mapTypeSelectBox->getSelected();
        return selected.has_value()
                   ? selected->value
                   : std::string(logic::map::MapGeneratedMainType::generated);
    };
    handle.syncGeneratedMapSizeFields = [](int, int, int) {};
    handle.getSelectedScenario = [this, mapTypeSelectBox]()
        -> std::optional<ScenarioSelectTable::ScenarioData> {
        const auto selected = mapTypeSelectBox->getSelected();
        if (!selected.has_value() ||
            selected->value != logic::map::MapGeneratedMainType::scenario) {
            return std::nullopt;
        }
        return fallbackScenarioTable_ ? fallbackScenarioTable_->selectedScenario : std::nullopt;
    };
    handle.cancelBackgroundJobs = []() {};
    handle.refreshExampleMap = []() {};
    return handle;
}

// ============================================================================
// Layout helpers
// ============================================================================

bool NewGameScreen::isNarrowerThan4to3() const {
    return stage_ ? components::extensions::isNarrowerThan4to3(*stage_) : false;
}

void NewGameScreen::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
    if (startGameButton) {
        components::extensions::setEnabled(*startGameButton, enabled);
    }
}

PlayerPickerTable::PreviousScreenContext NewGameScreen::asPreviousScreenContext() {
    PlayerPickerTable::PreviousScreenContext ctx;
    ctx.gameSetupInfo = &gameSetupInfo;
    ctx.stage = stage_.get();
    ctx.ruleset = &ruleset;
    ctx.setRightSideButtonEnabled = [this](bool enabled) {
        setRightSideButtonEnabled(enabled);
    };
    return ctx;
}

float NewGameScreen::getColumnWidth() const {
    const float w = stage_ ? stage_->getWidth() : 1280.0f;
    return std::floor(w / (isNarrowerThan4to3() ? 1.0f : 3.0f));
}

void NewGameScreen::refreshExampleMap() {
    if (mapOptionsTableInitialized_ && mapOptionsTable_.refreshExampleMap) {
        mapOptionsTable_.refreshExampleMap();
    }
}

void NewGameScreen::initLandscape() {
    scrollPane->setScrollingDisabled(true, true);

    components::extensions::pad(
        topTable->add(components::extensions::toLabel(
            "Game Options", gdx::Color::WHITE, Constants::headingFontSize)),
        20.0f, 0.0f);
    components::extensions::addSeparatorVertical(*topTable, images::ImageGetter::charcoal(), 1.0f);
    components::extensions::pad(
        topTable->add(components::extensions::toLabel(
            "Map Options", gdx::Color::WHITE, Constants::headingFontSize)),
        20.0f, 0.0f);
    components::extensions::addSeparatorVertical(*topTable, images::ImageGetter::charcoal(), 1.0f);
    components::extensions::pad(
        topTable->add(components::extensions::toLabel(
            "Civilizations", gdx::Color::WHITE, Constants::headingFontSize)),
        20.0f, 0.0f);
    components::extensions::addSeparator(*topTable, gdx::Color::CLEAR, 0, 1.0f);

    const float colWidth = stage_->getWidth() / 3.0f;

    auto gameOptionsScroll =
        std::make_shared<components::widgets::AutoScrollPane>(newGameOptionsTable_.actor);
    gameOptionsScroll->setOverscroll(false, false);
    topTable->add(gameOptionsScroll).width(colWidth).top();
    components::extensions::addSeparatorVertical(*topTable, gdx::Color::CLEAR, 1.0f);

    auto mapOptionsScroll =
        std::make_shared<components::widgets::AutoScrollPane>(mapOptionsTable_.actor);
    mapOptionsScroll->setOverscroll(false, false);
    topTable->add(mapOptionsScroll).width(colWidth).top();
    components::extensions::addSeparatorVertical(*topTable, gdx::Color::CLEAR, 1.0f);

    // No ScrollPane, PlayerPickerTable has its own
    topTable->add(playerPickerTable).width(colWidth).top();
}

void NewGameScreen::initPortrait() {
    scrollPane->setScrollingDisabled(false, false);

    auto gameOptionsExpander = std::make_shared<components::widgets::ExpanderTab>(
        "Game Options",
        Constants::headingFontSize,
        nullptr,
        true,
        10.0f,
        std::nullopt,
        10.0f,
        0.0f,
        0.0f,
        std::nullopt,
        "None",
        nullptr,
        [this](gdx::Table& inner) { inner.add(newGameOptionsTable_.actor).row(); });
    topTable->add(gameOptionsExpander).expandX().fillX().row();
    components::extensions::addSeparator(*topTable, gdx::Color::DARK_GRAY, 0, 1.0f);

    if (newGameOptionsTable_.modCheckboxesActor) {
        topTable->add(newGameOptionsTable_.modCheckboxesActor).expandX().fillX().row();
        components::extensions::addSeparator(*topTable, gdx::Color::DARK_GRAY, 0, 1.0f);
    }

    auto mapOptionsExpander = std::make_shared<components::widgets::ExpanderTab>(
        "Map Options",
        Constants::headingFontSize,
        nullptr,
        true,
        10.0f,
        std::nullopt,
        10.0f,
        0.0f,
        0.0f,
        std::nullopt,
        "None",
        nullptr,
        [this](gdx::Table& inner) { inner.add(mapOptionsTable_.actor).row(); });
    topTable->add(mapOptionsExpander).expandX().fillX().row();
    components::extensions::addSeparator(*topTable, gdx::Color::DARK_GRAY, 0, 1.0f);

    if (playerPickerTable && playerPickerTable->playerListTable) {
        if (auto* parentScroll =
                dynamic_cast<components::widgets::AutoScrollPane*>(
                    playerPickerTable->playerListTable->getParent())) {
            parentScroll->setScrollingDisabled(true, true);
        } else if (auto* baseScroll =
                       dynamic_cast<gdx::ScrollPane*>(
                           playerPickerTable->playerListTable->getParent())) {
            baseScroll->setScrollingDisabled(true, true);
        }
    }

    auto civsExpander = std::make_shared<components::widgets::ExpanderTab>(
        "Civilizations",
        Constants::headingFontSize,
        nullptr,
        true,
        10.0f,
        std::nullopt,
        10.0f,
        0.0f,
        0.0f,
        std::nullopt,
        "None",
        nullptr,
        [this](gdx::Table& inner) { inner.add(playerPickerTable).row(); });
    topTable->add(civsExpander).expandX().fillX().row();
}

// ============================================================================
// Validation & game startup
// ============================================================================

void NewGameScreen::startGameAvoidANRs() {
    // Don't allow players to click the game while we're checking if it's ok
    if (gdx::Gdx::isInitialized()) {
        gdx::Gdx::input().setInputProcessor(nullptr);
    }
    if (mapOptionsTable_.cancelBackgroundJobs) {
        mapOptionsTable_.cancelBackgroundJobs();
    }

    std::shared_ptr<std::atomic<bool>> alive = alive_;
    utils::Concurrency::run([this, alive]() {
        if (!alive->load()) {
            return;
        }
        const std::optional<std::string> errorMessage = getErrorMessage();
        if (errorMessage.has_value()) {
            utils::Concurrency::runOnGLThread([this, alive, msg = *errorMessage]() {
                if (!alive->load()) {
                    return;
                }
                openErrorPopup(msg);
                if (gdx::Gdx::isInitialized()) {
                    gdx::Gdx::input().setInputProcessor(stage_.get());
                }
            });
            return;
        }

        // Requires a custom popup so can't be folded into getErrorMessage
        std::optional<std::string> modCheckResult;
        if (newGameOptionsTable_.takeSavedModcheckResult) {
            modCheckResult = newGameOptionsTable_.takeSavedModcheckResult();
        }
        if (modCheckResult.has_value()) {
            utils::Concurrency::runOnGLThread([this, alive, checkResult = *modCheckResult]() {
                if (!alive->load()) {
                    return;
                }
                openAcceptModErrorsPopup(checkResult, [this, checkResult]() {
                    gameSetupInfo.gameParameters.acceptedModCheckErrors = checkResult;
                    startGameAvoidANRs();
                });
                if (gdx::Gdx::isInitialized()) {
                    gdx::Gdx::input().setInputProcessor(stage_.get());
                }
            });
            return;
        }

        startGame();
    });
}

std::optional<std::string> NewGameScreen::getErrorMessage() {
    const auto& params = gameSetupInfo.gameParameters;

    if (params.isOnlineMultiplayer &&
        UncivGame::isCurrentInitialized() &&
        !UncivGame::current().supportsOnlineMultiplayer()) {
        return std::string("Online multiplayer is unavailable in this browser preview.");
    }

    if (params.isOnlineMultiplayer) {
        if (!checkConnectionToMultiplayerServer()) {
            return logic::multiplayer::Multiplayer::usesCustomServer()
                       ? std::string("Couldn't connect to Multiplayer Server!")
                       : std::string("Couldn't connect to Dropbox!");
        }

        for (const auto& player : params.players) {
            if (player.playerType != models::metadata::PlayerType::Human) {
                continue;
            }
            const auto friendOpt = logic::IdChecker::checkAndReturnPlayerUuid(player.playerId);
            if (!friendOpt.has_value() || !utils::isUUID(friendOpt->playerID)) {
                return std::string("Invalid player ID!");
            }
        }

        if (!params.anyoneCanSpectate && UncivGame::isCurrentInitialized()) {
            const std::string userId = UncivGame::current().settings.multiplayer.getUserId();
            const bool hasSelf = std::any_of(
                params.players.begin(),
                params.players.end(),
                [&userId](const models::metadata::Player& p) { return p.playerId == userId; });
            if (!hasSelf) {
                return std::string("You are not allowed to spectate!");
            }
        }
    }

    const bool hasValidHumanPlayer = std::any_of(
        params.players.begin(),
        params.players.end(),
        [&params](const models::metadata::Player& p) {
            return p.playerType == models::metadata::PlayerType::Human &&
                   // Do not allow multiplayer with only spectator(s) and AI(s) - non-MP that works
                   !(p.chosenCiv == Constants::spectator && params.isOnlineMultiplayer);
        });
    if (!hasValidHumanPlayer) {
        return std::string("No human players selected!");
    }

    if (params.victoryTypes.empty()) {
        return std::string("No victory conditions were selected!");
    }

    const std::string selectedMapType =
        mapOptionsTable_.getSelectedMapType
            ? mapOptionsTable_.getSelectedMapType()
            : std::string(logic::map::MapGeneratedMainType::generated);

    if (selectedMapType == logic::map::MapGeneratedMainType::custom) {
        if (!gameSetupInfo.mapFile.has_value()) {
            return std::string("Could not load map");
        }
        logic::map::TileMap map;
        try {
            map = logic::files::MapSaver::loadMap(*gameSetupInfo.mapFile);
        } catch (...) {
            return std::string("Could not load map");
        }

        const auto incompatibilities = map.getRulesetIncompatibility(ruleset);
        if (!incompatibilities.empty()) {
            std::vector<std::string> translatedLines;
            translatedLines.reserve(incompatibilities.size());
            for (const auto& entry : incompatibilities) {
                translatedLines.push_back(models::translations::tr(entry));
            }
            return models::translations::tr("Map is incompatible with the chosen ruleset!") + "\n" +
                   gdx::str::join(translatedLines, "\n");
        }
    } else {
        // Generated map - check for sensible dimensions and if exceeded correct them and notify user
        ensureMapParametersLoaded(gameSetupInfo);
        auto& mapSize = gameSetupInfo.mapParameters->mapSize;
        const std::optional<std::string> message =
            mapSize.fixUndesiredSizes(gameSetupInfo.mapParameters->worldWrap);
        if (message.has_value()) {
            if (mapOptionsTable_.syncGeneratedMapSizeFields) {
                mapOptionsTable_.syncGeneratedMapSizeFields(
                    mapSize.radius, mapSize.width, mapSize.height);
            }
            return message;
        }
    }

    return std::nullopt;
}

void NewGameScreen::startGame() {
    std::shared_ptr<std::atomic<bool>> alive = alive_;
    utils::Concurrency::runOnGLThread([this, alive]() {
        if (!alive->load()) {
            return;
        }
        if (rightSideButton) {
            components::extensions::disable(*rightSideButton);
            rightSideButton->setText(models::translations::tr(Constants::working));
        }
        invokeSetSkin();

        // Creating a new game can take a while and we don't want ANRs
        utils::Concurrency::runOnNonDaemonThreadPool("NewGame", [this, alive](utils::CoroutineScope& scope) {
            if (!alive->load()) {
                return;
            }
            startNewGame(scope);
        });
    });
}

bool NewGameScreen::checkConnectionToMultiplayerServer() const {
    try {
        const std::string multiplayerServer =
            UncivGame::isCurrentInitialized()
                ? UncivGame::current().settings.multiplayer.getServer()
                : std::string(Constants::uncivXyzServer);
        const std::string targetUrl =
            logic::multiplayer::Multiplayer::usesDropbox()
                ? std::string("https://content.dropboxapi.com")
                : multiplayerServer;
        if (targetUrl.empty()) {
            return false;
        }

        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.checkServerConnection) {
            return hooks.checkServerConnection(targetUrl, 3000);
        }

        const auto response = logic::multiplayer::storage::SimpleHttp::openStream(
            logic::multiplayer::storage::SimpleHttp::kMethodGet, targetUrl, "", 3000);
        return response.code > 0;
    } catch (...) {
        return false;
    }
}

void NewGameScreen::startNewGame(const utils::CoroutineScope& scope) {
    auto popupHandle = std::make_shared<PopupHandle>();
    std::shared_ptr<std::atomic<bool>> alive = alive_;

    utils::launchOnGLThread(scope, [this, alive, popupHandle]() {
        if (!alive->load()) {
            return;
        }
        *popupHandle = openWorkingPopup(Constants::working);
        images::ImageGetter::setNewRuleset(ruleset); // To build the temp atlases
    });

    std::shared_ptr<logic::GameInfo> newGame;
    try {
        const std::optional<ScenarioSelectTable::ScenarioData> selectedScenario =
            mapOptionsTable_.getSelectedScenario ? mapOptionsTable_.getSelectedScenario()
                                                 : std::nullopt;
        if (!selectedScenario.has_value()) {
            newGame = logic::GameStarter::startNewGameShared(gameSetupInfo);
        } else {
            if (game == nullptr || !game->files) {
                throw std::runtime_error("UncivFiles is not initialized");
            }
            auto loadedInfo = game->files->loadGameFromFile(selectedScenario->file);
            newGame = std::make_shared<logic::GameInfo>(std::move(loadedInfo));

            // Remove the Spectator - it was recommended by the wiki as Scenario builder
            newGame->civilizations.erase(
                std::remove_if(newGame->civilizations.begin(),
                               newGame->civilizations.end(),
                               [](const std::shared_ptr<logic::civilization::Civilization>& civ) {
                                   return civ && civ->civID == Constants::spectator;
                               }),
                newGame->civilizations.end());
            newGame->updateCivMap();

            for (const auto& civ : newGame->civilizations) {
                if (!civ) {
                    continue;
                }
                civ->playerType = logic::civilization::PlayerType::AI;
                civ->diplomacy.erase(Constants::spectator);
                civ->popupAlerts.erase(
                    std::remove_if(
                        civ->popupAlerts.begin(),
                        civ->popupAlerts.end(),
                        [](const logic::civilization::PopupAlert& alert) {
                            return alert.type == logic::civilization::AlertType::FirstContact &&
                                   alert.value == Constants::spectator;
                        }),
                    civ->popupAlerts.end());
            }

            // Ergo the Spectator can't be chosen from NewGameScreen - make sure
            auto& setupPlayers = gameSetupInfo.gameParameters.players;
            setupPlayers.erase(
                std::remove_if(setupPlayers.begin(),
                               setupPlayers.end(),
                               [](const models::metadata::Player& p) {
                                   return p.chosenCiv == Constants::spectator;
                               }),
                setupPlayers.end());

            // Assign player types to explicit player Nation choices that exist in the game,
            // remembering which are already "used".
            gdx::OrderedSet<std::string> randomPool;
            for (const auto& civ : newGame->civilizations) {
                if (civ && civ->isMajorCiv) {
                    randomPool.insert(civ->civID);
                }
            }

            auto assignCiv = [&randomPool](logic::civilization::Civilization& civ,
                                           const models::metadata::Player& playerInfo) {
                civ.playerType = logic::civilization::PlayerTypeUtil::fromMetadataPlayerType(
                    playerInfo.playerType);
                randomPool.erase(civ.civID);
            };

            for (const auto& playerInfo : setupPlayers) {
                if (playerInfo.chosenCiv == Constants::random) {
                    continue;
                }
                if (auto* civ = newGame->getCivilizationOrNull(playerInfo.chosenCiv)) {
                    assignCiv(*civ, playerInfo);
                }
            }

            // Now assign player types for "Random" entries
            for (const auto& playerInfo : setupPlayers) {
                if (playerInfo.chosenCiv != Constants::random) {
                    continue;
                }
                if (randomPool.empty()) {
                    continue;
                }
                const std::vector<std::string> poolVec = randomPool.toVector();
                const std::string civID = gdx::Random::Default().random(poolVec);
                if (auto* civ = newGame->getCivilizationOrNull(civID)) {
                    assignCiv(*civ, playerInfo);
                }
            }

            // If the Spectator was active when saved, skip it
            if (newGame->currentPlayer == Constants::spectator) {
                newGame->currentPlayer.clear();
                newGame->nextTurn();
                newGame->turns--;
            }
        }
    } catch (const std::exception& exception) {
        utils::Log::error("Error starting new game", exception);
        const std::string traceStr = formatExceptionTrace(exception);
        utils::launchOnGLThread(scope, [this, alive, popupHandle, traceStr]() {
            if (!alive->load()) {
                return;
            }
            if (popupHandle->reuseWith) {
                popupHandle->reuseWith(
                    "It looks like we can't make a map with the parameters you requested!", false);
            }
            if (popupHandle->addGoodSizedLabelRow) {
                popupHandle->addGoodSizedLabelRow(
                    "Maybe you put too many players into too small a map?");
            }
            if (popupHandle->addButton) {
                popupHandle->addButton("Copy to clipboard", [traceStr]() {
                    if (gdx::Gdx::isInitialized()) {
                        gdx::Gdx::app().getClipboard().setContents(traceStr);
                    }
                });
            }
            if (popupHandle->addCloseButton) {
                popupHandle->addCloseButton();
            }
            if (gdx::Gdx::isInitialized()) {
                gdx::Gdx::input().setInputProcessor(stage_.get());
            }
            if (rightSideButton) {
                components::extensions::enable(*rightSideButton);
                rightSideButton->setText(models::translations::tr("Start game!"));
            }
        });
        return;
    }

    if (gameSetupInfo.gameParameters.isOnlineMultiplayer) {
        // Mark up to date so we don't immediately re-download from Dropbox after upload
        newGame->isUpToDate = true;
        try {
            if (game == nullptr || !game->onlineMultiplayer || !game->files) {
                throw std::runtime_error("Multiplayer or UncivFiles is not initialized");
            }
            game->onlineMultiplayer->createGame(*newGame);
            game->files->autosaves.requestAutoSave(*newGame);
        } catch (const logic::multiplayer::storage::FileStorageRateLimitReached& ex) {
            const int remaining = ex.limitRemainingSeconds;
            utils::launchOnGLThread(scope, [this, alive, popupHandle, remaining]() {
                if (!alive->load()) {
                    return;
                }
                if (popupHandle->reuseWith) {
                    popupHandle->reuseWith(
                        "Server limit reached! Please wait for [" + std::to_string(remaining) +
                            "] seconds",
                        true);
                }
                if (rightSideButton) {
                    components::extensions::enable(*rightSideButton);
                    rightSideButton->setText(models::translations::tr("Start game!"));
                }
            });
            if (gdx::Gdx::isInitialized()) {
                gdx::Gdx::input().setInputProcessor(stage_.get());
            }
            return;
        } catch (const std::exception& ex) {
            utils::Log::error("Error while creating game", ex);
            utils::launchOnGLThread(scope, [this, alive, popupHandle]() {
                if (!alive->load()) {
                    return;
                }
                if (popupHandle->reuseWith) {
                    popupHandle->reuseWith("Could not upload game!", true);
                }
                if (rightSideButton) {
                    components::extensions::enable(*rightSideButton);
                    rightSideButton->setText(models::translations::tr("Start game!"));
                }
            });
            if (gdx::Gdx::isInitialized()) {
                gdx::Gdx::input().setInputProcessor(stage_.get());
            }
            return;
        }
    }

    if (game == nullptr) {
        return;
    }

    const auto worldScreen = game->loadGame(newGame);
    const RuntimeHooks hooks = getRuntimeHooks();
    if (worldScreen && hooks.worldScreenAutoSave) {
        hooks.worldScreenAutoSave(*worldScreen);
    } else if (game->files) {
        game->files->autosaves.requestAutoSave(*newGame, /*nextTurn=*/true);
    }

    if (newGame->gameParameters.isOnlineMultiplayer) {
        const std::string gameId = newGame->gameId;
        utils::launchOnGLThread(scope, [worldScreen, gameId]() {
            // Save gameId to clipboard because you have to do it anyway.
            if (gdx::Gdx::isInitialized()) {
                gdx::Gdx::app().getClipboard().setContents(gameId);
            }
            // Popup to notify the User that the gameID got copied to the clipboard
            const RuntimeHooks currentHooks = getRuntimeHooks();
            const std::string copiedText =
                models::translations::tr("Game ID copied to clipboard!");
            if (worldScreen && currentHooks.showWorldScreenToast) {
                currentHooks.showWorldScreenToast(copiedText, worldScreen, 2500);
            }
        });
    }
}

// ============================================================================
// Ruleset & table management
// ============================================================================

void NewGameScreen::resetIfInitialModsAreBroken() {
    auto& gameParameters = gameSetupInfo.gameParameters;
    if (gameParameters.mods.empty()) {
        return;
    }
    const auto [combinedRuleset, errors] =
        models::ruleset::RulesetCache::instance().checkCombinedModLinks(
            gameParameters.mods, gameParameters.baseRuleset);
    (void)combinedRuleset;
    if (!errors.isError()) {
        return;
    }
    gameParameters.mods.clear();
    gameParameters.baseRuleset =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
}

bool NewGameScreen::tryUpdateRuleset(bool updateUI) {
    bool success = true;
    auto handleFailure = [this, &success](const std::string& message) -> models::ruleset::Ruleset {
        success = false;
        showToast(message, 5000);
        gameSetupInfo.gameParameters.mods.clear();
        const std::string gnkName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
        gameSetupInfo.gameParameters.baseRuleset = gnkName;
        if (const auto* gnk = models::ruleset::RulesetCache::instance().get(gnkName)) {
            return gnk->clone();
        }
        return models::ruleset::Ruleset();
    };

    models::ruleset::Ruleset newRuleset;
    try {
        // This can throw with non-default gameSetupInfo, e.g. when Mods change or impact of Mod errors changes
        newRuleset =
            models::ruleset::RulesetCache::instance().getComplexRuleset(gameSetupInfo.gameParameters);
    } catch (const logic::UncivShowableException& ex) {
        newRuleset = handleFailure(
            std::string("\xC2\xAB" "YELLOW" "\xC2\xBB"
                        "{Your previous options needed to be reset to defaults.}"
                        "\xC2\xAB\xC2\xBB" "\n\n") +
            ex.getLocalizedMessage());
    } catch (const std::exception& ex) {
        utils::Log::debug("updateRuleset failed", ex);
        newRuleset = handleFailure(
            "\xC2\xAB" "RED" "\xC2\xBB"
            "{Your previous options needed to be reset to defaults.}"
            "\xC2\xAB\xC2\xBB");
    } catch (...) {
        utils::Log::debug("updateRuleset failed", std::current_exception());
        newRuleset = handleFailure(
            "\xC2\xAB" "RED" "\xC2\xBB"
            "{Your previous options needed to be reset to defaults.}"
            "\xC2\xAB\xC2\xBB");
    }

    ruleset.clear();
    ruleset.add(newRuleset);
    // Activate restored mod translations before constructing or updating the options tables.
    if (game != nullptr) {
        game->translations.translationActiveMods =
            gameSetupInfo.gameParameters.getModsAndBaseRuleset();
    }
    images::ImageGetter::setNewRuleset(ruleset);
    if (game != nullptr && game->musicController) {
        game->musicController->setModList(gameSetupInfo.gameParameters.getModsAndBaseRuleset());
    }

    if (updateUI && newGameOptionsTable_.updateRuleset) {
        newGameOptionsTable_.updateRuleset(ruleset);
    }
    return success;
}

void NewGameScreen::lockTables() {
    if (playerPickerTable) {
        playerPickerTable->locked = true;
    }
    if (newGameOptionsTable_.setLocked) {
        newGameOptionsTable_.setLocked(true);
    }
}

void NewGameScreen::unlockTables() {
    if (playerPickerTable) {
        playerPickerTable->locked = false;
    }
    if (newGameOptionsTable_.setLocked) {
        newGameOptionsTable_.setLocked(false);
    }
}

void NewGameScreen::updateTables() {
    if (playerPickerTable) {
        playerPickerTable->setGameParameters(gameSetupInfo.gameParameters);
        playerPickerTable->update();
    }
    if (newGameOptionsTable_.changeGameParameters) {
        newGameOptionsTable_.changeGameParameters(gameSetupInfo.gameParameters);
    }
    if (newGameOptionsTable_.update) {
        newGameOptionsTable_.update();
    }
}

std::shared_ptr<NewGameScreen> NewGameScreen::recreateNewGameScreen() const {
    return std::make_shared<NewGameScreen>(gameSetupInfo);
}

std::shared_ptr<basescreen::BaseScreen> NewGameScreen::recreate() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.asBaseScreen) {
        return hooks.asBaseScreen(recreateNewGameScreen());
    }
    return nullptr;
}

// ============================================================================
// Popup & toast helpers
// ============================================================================

void NewGameScreen::showToast(const std::string& message, std::int64_t timeMs) {
    if (disposed_) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        hooks.showToast(message, *this, timeMs);
        return;
    }
    if (!stage_) {
        return;
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    toastTable->add(label).width(stage_->getWidth() * 0.5f);
    toastTable->pack();
    toastTable->setPosition(
        (stage_->getWidth() - toastTable->getWidth()) * 0.5f,
        stage_->getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(static_cast<float>(timeMs) / 1000.0f),
        gdx::Actions::removeActor()
    }));
    stage_->addActor(std::move(toastTable));
}

void NewGameScreen::openErrorPopup(const std::string& errorMessage) {
    auto handle = openWorkingPopup(errorMessage);
    if (handle.addCloseButton) {
        handle.addCloseButton();
    }
}

void NewGameScreen::openAcceptModErrorsPopup(const std::string& modCheckResult,
                                             std::function<void()> onAccept) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showAcceptModErrorsPopup) {
        hooks.showAcceptModErrorsPopup(*this, modCheckResult, std::move(onAccept));
        return;
    }
    if (!stage_) {
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("AcceptModErrorsPopup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);

    const float maxRowWidth = stage_->getWidth() * 0.9f - 50.0f;
    auto questionLabel = std::make_shared<components::widgets::ColorMarkupLabel>(
        "Are you really sure you want to play with the following known problems?",
        Constants::headingFontSize);
    questionLabel->setAlignment(gdx::Align::center);
    questionLabel->setWrap(true);
    inner->add(questionLabel).width(maxRowWidth).padBottom(15.0f).colspan(2).row();

    std::string warnings = gdx::str::replaceAll(
        modCheckResult, "Error:", "\xC2\xAB" "RED" "\xC2\xBB" "Error" "\xC2\xAB\xC2\xBB" ":");
    warnings = gdx::str::replaceAll(
        warnings, "Warning:", "\xC2\xAB" "GOLD" "\xC2\xBB" "Warning" "\xC2\xAB\xC2\xBB" ":");
    warnings = gdx::str::replaceAll(
        warnings, "OK:", "\xC2\xAB" "GREEN" "\xC2\xBB" "OK" "\xC2\xAB\xC2\xBB" ":");
    auto detailsLabel = std::make_shared<components::widgets::ColorMarkupLabel>(warnings);
    detailsLabel->setWrap(true);
    inner->add(detailsLabel).width(maxRowWidth).padBottom(15.0f).colspan(2).row();

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto cancelBtn = components::extensions::toTextButton(Constants::cancel);
    components::input::onActivation(*cancelBtn, [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    });
    auto acceptBtn = components::extensions::toTextButton("Accept");
    components::input::onActivation(*acceptBtn, [weakPopup, onAccept = std::move(onAccept)]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
        if (onAccept) {
            onAccept();
        }
    });
    inner->add(cancelBtn).pad(5.0f);
    inner->add(acceptBtn).pad(5.0f);

    popup->add(inner);
    attachFallbackModalPopup(*stage_, popup);
}

void NewGameScreen::openResetConfirmPopup() {
    auto resetAction = [this]() {
        models::metadata::GameSetupInfo freshSetup;
        freshSetup.gameParameters.espionageEnabled = true;
        if (game != nullptr) {
            const RuntimeHooks hooks = getRuntimeHooks();
            if (hooks.asBaseScreen) {
                game->replaceCurrentScreen([freshSetup, asBase = hooks.asBaseScreen]() {
                    return asBase(std::make_shared<NewGameScreen>(freshSetup));
                });
            }
        }
    };

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup) {
        hooks.showConfirmPopup(
            *this,
            "Are you sure you want to reset all game options to defaults?",
            "Reset to defaults",
            std::move(resetAction),
            /*force=*/true);
        return;
    }

    if (!stage_) {
        return;
    }
    auto popup = std::make_shared<gdx::Table>();
    popup->setName("ConfirmPopup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);
    auto prompt = components::extensions::toLabel(
        "Are you sure you want to reset all game options to defaults?");
    prompt->setAlignment(gdx::Align::center);
    inner->add(prompt).colspan(2).padBottom(15.0f).row();

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto cancelBtn = components::extensions::toTextButton(Constants::cancel);
    components::input::onActivation(*cancelBtn, [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    });
    auto confirmBtn = components::extensions::toTextButton("Reset to defaults");
    components::input::onActivation(*confirmBtn, [weakPopup, resetAction = std::move(resetAction)]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
        resetAction();
    });
    inner->add(cancelBtn).pad(5.0f);
    inner->add(confirmBtn).pad(5.0f);

    popup->add(inner);
    attachFallbackModalPopup(*stage_, popup);
}

NewGameScreen::PopupHandle NewGameScreen::openWorkingPopup(const std::string& initialLabel) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openWorkingPopup) {
        return hooks.openWorkingPopup(*this, initialLabel);
    }

    PopupHandle handle;
    if (!stage_) {
        return handle;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("Popup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);

    const float labelWidth = stage_->getWidth() * 0.6f;
    auto addLabelRow = [inner, labelWidth](const std::string& text) {
        auto lbl = std::make_shared<components::widgets::WrappableLabel>(text, labelWidth);
        lbl->setAlignment(gdx::Align::center);
        lbl->setWrap(true);
        inner->add(lbl).width(labelWidth).pad(5.0f).row();
    };

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto addClose = [inner, weakPopup]() {
        auto btn = components::extensions::toTextButton(Constants::close);
        components::input::onActivation(*btn, [weakPopup]() {
            if (auto locked = weakPopup.lock()) {
                locked->remove();
            }
        });
        components::input::keyShortcuts(*btn).add(components::input::KeyCharAndCode::BACK);
        inner->add(btn).pad(5.0f).row();
    };

    addLabelRow(initialLabel);
    popup->add(inner);
    attachFallbackModalPopup(*stage_, popup);

    handle.reuseWith = [inner, popup, addLabelRow, addClose](const std::string& text,
                                                             bool withCloseButton) {
        inner->clearChildren();
        addLabelRow(text);
        if (withCloseButton) {
            addClose();
        }
        popup->pack();
    };
    handle.addGoodSizedLabelRow = [popup, addLabelRow](const std::string& text) {
        addLabelRow(text);
        popup->pack();
    };
    handle.addButton = [inner, popup](const std::string& text, std::function<void()> action) {
        auto btn = components::extensions::toTextButton(text);
        components::input::onActivation(*btn, std::move(action));
        inner->add(btn).pad(5.0f).row();
        popup->pack();
    };
    handle.addCloseButton = [popup, addClose]() {
        addClose();
        popup->pack();
    };
    handle.close = [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    };
    return handle;
}

// ============================================================================
// gdx::Screen lifecycle overrides
// ============================================================================

void NewGameScreen::show() {}

void NewGameScreen::render(float delta) {
    if (!stage_) {
        return;
    }
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void NewGameScreen::resize(int width, int height) {
    if (!stage_ || !stage_->getViewport()) {
        return;
    }
    const auto vp = stage_->getViewport();
    if (vp->getScreenWidth() != width || vp->getScreenHeight() != height) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (game != nullptr && hooks.asBaseScreen) {
            game->replaceCurrentScreen([this]() { return recreate(); });
            return;
        }
        vp->update(width, height, true);
    }
}

void NewGameScreen::pause() {}
void NewGameScreen::resume() {}
void NewGameScreen::hide() {}

void NewGameScreen::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    alive_->store(false);
    if (mapOptionsTable_.cancelBackgroundJobs) {
        mapOptionsTable_.cancelBackgroundJobs();
    }
    if (stage_) {
        stage_->dispose();
    }
}

} // namespace unciv::ui::screens::newgamescreen
