#include "unciv/ui/popups/options/DebugTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

DebugTab::DebugTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {}

void DebugTab::lateInitialize() {
    if (GUI::isWorldLoaded()) {
        addSimulationControls();
    }

    addCheckbox("Supercharged", utils::DebugUtils::SUPERCHARGED);
    addCheckbox("View entire map", utils::DebugUtils::VISIBLE_MAP, /*updateWorld=*/true);
    addCheckbox("Show coordinates on tiles", utils::DebugUtils::SHOW_TILE_COORDS,
                /*updateWorld=*/true);
    addCheckbox("Show settler scores on tiles", utils::DebugUtils::SHOW_SETTLER_SCORES,
                /*updateWorld=*/true);
    addCheckbox("Show tile image locations", utils::DebugUtils::SHOW_TILE_IMAGE_LOCATIONS,
                /*updateWorld=*/true);
    addCheckbox("Show FPS", utils::DebugUtils::SHOW_FPS, /*updateWorld=*/true);

    auto curGameInfo = game.gameInfo;
    if (curGameInfo) {
        addCheckbox("God mode (current game)", curGameInfo->gameParameters.godMode);
    }

    addCheckbox("Save games compressed", logic::files::UncivFiles::saveZipped);
    addCheckbox("Save maps compressed", logic::files::MapSaver::saveZipped);

    MutableProperty<SceneDebugModeOption> sceneDebugProp(
        []() { return OptionsPopupHelpers::getSceneDebugMode(); },
        [](const SceneDebugModeOption& mode) { OptionsPopupHelpers::setSceneDebugMode(mode); });
    addSelectBox("Gdx Scene2D debug", std::move(sceneDebugProp), sceneDebugModeEntries(),
                 [this](const SceneDebugModeOption& mode, const SceneDebugModeOption& /*oldMode*/) {
                     OptionsPopupHelpers::applyStageSceneDebugMode(getStage(), mode);
                 });

    using LongPressSetting = models::metadata::GameSettings::LongPressIndicatorSetting;
    static constexpr std::array<LongPressSetting, 4> kLongPressEntries = {
        LongPressSetting::Default,
        LongPressSetting::Off,
        LongPressSetting::On,
        LongPressSetting::Debug
    };
    addSelectBox("Show long-press indicators", settings.showLongPressIndicators, kLongPressEntries);

    addSlider<double>("Unique misspelling threshold",
                      models::ruleset::RulesetCache::instance().uniqueMisspellingThreshold,
                      0.0,
                      0.5,
                      0.05,
                      [](float value, bool /*isDragging*/) {
                          models::ruleset::RulesetCache::instance().uniqueMisspellingThreshold =
                              static_cast<double>(value);
                      });

    if (curGameInfo) {
        auto unlockTechsButton = components::extensions::toTextButton("Unlock all techs");
        components::input::onClick(*unlockTechsButton,
                                   [curGameInfo]() { unlockAllTechs(*curGameInfo); });
        add(unlockTechsButton).colspan(2).row();

        auto giveResourcesButton =
            components::extensions::toTextButton("Get all strategic resources");
        components::input::onClick(*giveResourcesButton,
                                   [curGameInfo]() { giveResources(*curGameInfo); });
        add(giveResourcesButton).colspan(2).row();
    }

    auto loadAsHotseatFromClipboardButton = components::extensions::toTextButton(
        "Load online multiplayer game as hotseat from clipboard");
    components::input::onClick(*loadAsHotseatFromClipboardButton,
                               [this]() { loadAsHotseatFromClipboard(); });
    add(loadAsHotseatFromClipboardButton).colspan(2).row();

    if (gdx::Gdx::isInitialized() &&
        gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop) {
        auto updateModCategoriesButton =
            components::extensions::toTextButton("Update Mod categories");
        std::weak_ptr<gdx::TextButton> weakUpdateButton = updateModCategoriesButton;

        components::input::onClick(*updateModCategoriesButton, [weakUpdateButton]() {
            if (auto btn = weakUpdateButton.lock()) {
                btn->setText(models::translations::tr(Constants::working));
            }
            utils::Concurrency::run("GithubTopicQuery",
                                    [weakUpdateButton](utils::CoroutineScope& scope) {
                                        const std::string result =
                                            models::metadata::ModCategories::mergeOnline();
                                        scope.launchOnGLThread([weakUpdateButton, result]() {
                                            if (auto btn = weakUpdateButton.lock()) {
                                                btn->setText(models::translations::tr(result));
                                            }
                                        });
                                    });
        });
        add(updateModCategoriesButton).colspan(2).row();
    }

    components::extensions::addSeparator(*this);

    auto crashButton = components::extensions::toTextButton(
        "* Crash Unciv! *", OptionsPopupHelpers::resolveNegativeTextButtonStyle());
    components::input::onClick(*crashButton, []() {
        throw logic::UncivShowableException("Intentional crash");
    });
    add(crashButton).colspan(2).row();

    components::extensions::addSeparator(*this);

    OptionsPopupTab::lateInitialize();
}

void DebugTab::addSimulationControls() {
    auto simulateButton = components::extensions::toTextButton("Simulate until turn:");
    auto simulateTextField = std::make_shared<components::widgets::UncivTextField::Numeric>(
        "Turn",
        static_cast<double>(utils::DebugUtils::SIMULATE_UNTIL_TURN),
        /*integerOnly=*/true);
    auto invalidInputLabel = components::extensions::toLabel("This is not a valid integer!");
    invalidInputLabel->setVisible(false);

    std::weak_ptr<components::widgets::UncivTextField::Numeric> weakField = simulateTextField;
    std::weak_ptr<gdx::Label> weakInvalidLabel = invalidInputLabel;

    components::input::onClick(*simulateButton, [weakField, weakInvalidLabel]() {
        auto field = weakField.lock();
        auto invalidLabel = weakInvalidLabel.lock();
        if (!field) {
            return;
        }
        const auto valueOpt = field->getValue();
        if (!valueOpt.has_value()) {
            if (invalidLabel) {
                invalidLabel->setVisible(true);
            }
            return;
        }
        utils::DebugUtils::SIMULATE_UNTIL_TURN = static_cast<int>(*valueOpt);
        if (invalidLabel) {
            invalidLabel->setVisible(false);
        }
        auto worldScreen = GUI::getWorldScreenPtr();
        if (worldScreen) {
            const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
            if (hooks.worldScreenNextTurn) {
                hooks.worldScreenNextTurn(*worldScreen);
            }
        }
    });

    add(simulateButton);
    add(simulateTextField).row();
    add(invalidInputLabel).colspan(2).row();
}

void DebugTab::unlockAllTechs(logic::GameInfo& gameInfo) {
    auto& currentCiv = gameInfo.getCurrentPlayerCivilization();
    for (const auto& [techName, techPtr] : gameInfo.ruleset.technologies) {
        (void)techPtr;
        if (!currentCiv.tech.techsResearched.contains(techName)) {
            currentCiv.tech.addTechnology(techName);
            if (!currentCiv.popupAlerts.empty()) {
                currentCiv.popupAlerts.pop_back();
            }
        }
    }
    currentCiv.cache.updateSightAndResources();
    GUI::setUpdateWorldOnNextRender();
}

void DebugTab::giveResources(logic::GameInfo& gameInfo) {
    auto& currentCiv = gameInfo.getCurrentPlayerCivilization();

    std::vector<logic::map::tile::Tile*> ownedTiles;
    for (const auto& tilePtr : gameInfo.tileMap.values()) {
        if (tilePtr && tilePtr->getOwner() == &currentCiv) {
            ownedTiles.push_back(tilePtr.get());
        }
    }

    std::vector<const models::ruleset::tile::TileResource*> strategicResources;
    for (const auto& [resName, res] : gameInfo.ruleset.tileResources) {
        (void)resName;
        if (res.resourceType == models::ruleset::tile::ResourceType::Strategic) {
            strategicResources.push_back(&res);
        }
    }

    const std::size_t count = (std::min)(ownedTiles.size(), strategicResources.size());
    for (std::size_t i = 0; i < count; ++i) {
        logic::map::tile::Tile* tile = ownedTiles[i];
        const models::ruleset::tile::TileResource* resource = strategicResources[i];
        tile->setTileResourceObject(resource);
        tile->resourceAmount = 999;
        const auto& improvements = resource->getImprovements();
        if (!improvements.empty()) {
            tile->setImprovement(*improvements.begin());
        }
    }

    currentCiv.cache.updateSightAndResources();
    GUI::setUpdateWorldOnNextRender();
}

void DebugTab::loadAsHotseatFromClipboard() {
    // Mirrors LoadGameScreen.getLoadFromClipboardButton.
    utils::Concurrency::run([this]() {
        try {
            const std::string rawClipboard =
                gdx::Gdx::isInitialized() ? gdx::Gdx::app().getClipboard().getContents()
                                          : std::string{};
            const std::string clipboardContentsString = gdx::str::trim(rawClipboard);
            auto loadedGame = std::make_shared<logic::GameInfo>(
                logic::files::UncivFiles::gameInfoFromString(clipboardContentsString));
            loadedGame->gameParameters.isOnlineMultiplayer = false;
            game.loadGame(loadedGame, /*autoPlay=*/nullptr, /*callFromLoadScreen=*/true);
            optionsPopup.close();
        } catch (const std::exception& ex) {
            std::string message = ex.what();
            if (message.empty()) {
                message = "Exception";
            }
            OptionsPopupHelpers::openToastPopup(message, optionsPopup.stageToShowOn);
        }
    });
}

} // namespace unciv::ui::popups::options
