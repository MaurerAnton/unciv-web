#include "unciv/ui/screens/newgamescreen/GameOptionsTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/InputDisabling.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& gameOptionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GameOptionsTable::RuntimeHooks& gameOptionsHooksSlot() {
    static GameOptionsTable::RuntimeHooks hooks;
    return hooks;
}

GameOptionsTable::RuntimeHooks currentGameOptionsHooks() {
    std::lock_guard<std::mutex> lock(gameOptionsHooksMutex());
    return gameOptionsHooksSlot();
}

const models::skins::SkinStrings& resolveSkinStrings(const GameOptionsTable::RuntimeHooks& hooks) {
    if (hooks.getSkinStrings) {
        if (const auto* ss = hooks.getSkinStrings()) {
            return *ss;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* ss = extHooks.getSkinStrings()) {
            return *ss;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

std::shared_ptr<gdx::Table> createFallbackNationTable(
    const models::ruleset::nation::Nation& nation,
    float width,
    float minHeight,
    const models::skins::SkinStrings& skinStrings) {
    auto table = std::make_shared<gdx::Table>();
    auto innerTable = std::make_shared<gdx::Table>();

    const gdx::Color innerColor = nation.getInnerColor().cpy();
    const gdx::Color outerColor = nation.getOuterColor().cpy();
    constexpr float borderWidth = 5.0f;
    constexpr float totalPadding = 10.0f + 4.0f * borderWidth;
    const float internalWidth = width - totalPadding;

    auto titleTable = std::make_shared<gdx::Table>();
    titleTable->setBackground(
        skinStrings.getUiBackground("NewGameScreen/NationTable/Title", std::nullopt, outerColor));
    auto nationIndicator = images::ImageGetter::getNationPortrait(nation, 50.0f);
    titleTable->add(std::move(nationIndicator)).pad(10.0f).padLeft(0.0f);

    const float leaderDisplayNameMaxWidth = internalWidth - 70.0f;
    auto leaderLabel = std::make_shared<components::widgets::WrappableLabel>(
        nation.name, leaderDisplayNameMaxWidth, innerColor, Constants::headingFontSize,
        /*hideIcons=*/true);
    if (leaderLabel->getPrefWidth() > leaderDisplayNameMaxWidth - 2.0f) {
        leaderLabel->setWrap(true);
        titleTable->add(std::move(leaderLabel)).width(leaderDisplayNameMaxWidth);
    } else {
        components::extensions::pad(
            titleTable->add(std::move(leaderLabel)).align(gdx::Align::center), 10.0f, 0.0f);
    }

    innerTable->add(std::move(titleTable)).growX().fillY().row();
    table->add(std::move(innerTable)).width(width).minHeight(minHeight - totalPadding);
    table->setTouchable(gdx::Touchable::enabled);
    table->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/NationTable/Background", std::nullopt, innerColor));
    return table;
}

models::metadata::LocaleCollator resolveCollator() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.getCollatorFromLocale();
    }
    return models::metadata::LocaleCollator(models::metadata::Locale::getDefault());
}

} // namespace

// --- GameOptionsTable hooks ---

void GameOptionsTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gameOptionsHooksMutex());
    gameOptionsHooksSlot() = std::move(hooks);
}

GameOptionsTable::RuntimeHooks GameOptionsTable::getRuntimeHooks() {
    return currentGameOptionsHooks();
}

void GameOptionsTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameOptionsHooksMutex());
    gameOptionsHooksSlot() = RuntimeHooks{};
}

// --- GameOptionsTable::DurationSelector ---

GameOptionsTable::DurationSelector::DurationSelector(
    models::metadata::GameParameters* gameParameters,
    int models::metadata::GameParameters::* param,
    int defaultDayValue,
    int defaultHourValue,
    int defaultMinuteValue,
    std::vector<int> dayValues,
    std::vector<int> hourValues,
    std::vector<int> minuteValues)
    : gameParameters_(gameParameters),
      param_(param),
      dayValues_(std::move(dayValues)),
      hourValues_(std::move(hourValues)),
      minuteValues_(std::move(minuteValues)) {
    dayBox = createTimeCell(dayValues_, defaultDayValue, "Days");
    hourBox = createTimeCell(hourValues_, defaultHourValue, "Hours");
    minuteBox = createTimeCell(minuteValues_, defaultMinuteValue, "Minutes");
    boxes = {dayBox, hourBox, minuteBox};
}

void GameOptionsTable::DurationSelector::attachListeners(
    const std::weak_ptr<DurationSelector>& selfWeak) {
    for (const auto& box : boxes) {
        if (!box) {
            continue;
        }
        components::input::onChange(*box, [selfWeak](gdx::ChangeEvent*) {
            if (auto self = selfWeak.lock()) {
                self->preventNullTime();
                self->updateGameParameter();
            }
        });
    }
}

void GameOptionsTable::DurationSelector::preventNullTime() {
    const int dIdx = dayBox->getSelectedIndex();
    const int hIdx = hourBox->getSelectedIndex();
    const int mIdx = minuteBox->getSelectedIndex();
    if (dIdx < 0 || dIdx >= static_cast<int>(dayValues_.size()) ||
        hIdx < 0 || hIdx >= static_cast<int>(hourValues_.size()) ||
        mIdx < 0 || mIdx >= static_cast<int>(minuteValues_.size())) {
        return;
    }
    if (dayValues_[static_cast<std::size_t>(dIdx)] == 0 &&
        hourValues_[static_cast<std::size_t>(hIdx)] == 0 &&
        minuteValues_[static_cast<std::size_t>(mIdx)] == 0) {
        const auto it = std::find(minuteValues_.begin(), minuteValues_.end(), 3);
        if (it != minuteValues_.end()) {
            minuteBox->setSelectedIndex(static_cast<int>(std::distance(minuteValues_.begin(), it)));
        }
    }
}

void GameOptionsTable::DurationSelector::updateGameParameter() {
    if (gameParameters_ == nullptr || param_ == nullptr) {
        return;
    }
    const int dIdx = dayBox->getSelectedIndex();
    const int hIdx = hourBox->getSelectedIndex();
    const int mIdx = minuteBox->getSelectedIndex();
    if (dIdx < 0 || dIdx >= static_cast<int>(dayValues_.size()) ||
        hIdx < 0 || hIdx >= static_cast<int>(hourValues_.size()) ||
        mIdx < 0 || mIdx >= static_cast<int>(minuteValues_.size())) {
        return;
    }
    const int value = dayValues_[static_cast<std::size_t>(dIdx)] * 24 * 60 +
                      hourValues_[static_cast<std::size_t>(hIdx)] * 60 +
                      minuteValues_[static_cast<std::size_t>(mIdx)];
    gameParameters_->*param_ = value;
}

std::shared_ptr<gdx::SelectBox<std::string>> GameOptionsTable::DurationSelector::createTimeCell(
    const std::vector<int>& intValues, int initialValue, const std::string& unit) {
    auto timeBox = std::make_shared<gdx::SelectBox<std::string>>();
    std::vector<std::string> stringValues;
    stringValues.reserve(intValues.size());
    for (int v : intValues) {
        stringValues.push_back(
            models::translations::tr("[" + std::to_string(v) + "] " + unit));
    }
    timeBox->setItems(std::move(stringValues));
    const auto it = std::find(intValues.begin(), intValues.end(), initialValue);
    if (it != intValues.end()) {
        timeBox->setSelectedIndex(static_cast<int>(std::distance(intValues.begin(), it)));
    }
    return timeBox;
}

// --- GameOptionsTable ---

GameOptionsTable::GameOptionsTable(
    IPreviousScreen& previousScreen,
    bool isPortrait,
    std::function<void(const std::string& desiredCiv)> updatePlayerPickerTable,
    std::function<void()> updatePlayerPickerRandomLabel)
    : gdx::Table(),
      previousScreen_(&previousScreen),
      isPortrait_(isPortrait),
      updatePlayerPickerTable_(std::move(updatePlayerPickerTable)),
      updatePlayerPickerRandomLabel_(std::move(updatePlayerPickerRandomLabel)),
      gameParameters_(&previousScreen.getGameSetupInfo().gameParameters),
      ruleset_(&previousScreen.getRuleset()),
      baseRulesetHash_(
          models::ruleset::unique::GameContext::javaStringHashCode(gameParameters_->baseRuleset)) {
    modCheckboxes = getModCheckboxes(isPortrait_);

    const RuntimeHooks hooks = currentGameOptionsHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);
    setBackground(skinStrings.getUiBackground(
        "NewGameScreen/GameOptionsTable", std::nullopt, skinStrings.skinConfig.clearColor));
    top();
    defaults().pad(5.0f);
    update();
}

basescreen::BaseScreen* GameOptionsTable::resolveBaseScreen() const {
    const RuntimeHooks hooks = currentGameOptionsHooks();
    if (hooks.asBaseScreen) {
        return hooks.asBaseScreen(previousScreen_);
    }
    return nullptr;
}

void GameOptionsTable::update() {
    clearChildren();
    durationSelectors_.clear();

    // Mods may have changed (e.g. custom map selection)
    modCheckboxes->updateSelection();
    const std::int32_t newBaseRulesetHash =
        models::ruleset::unique::GameContext::javaStringHashCode(gameParameters_->baseRuleset);
    if (newBaseRulesetHash != baseRulesetHash_) {
        baseRulesetHash_ = newBaseRulesetHash;
        modCheckboxes->setBaseRuleset(gameParameters_->baseRuleset);
    }

    auto topSelectsTable = std::make_shared<gdx::Table>();
    topSelectsTable->defaults().pad(5.0f);
    addBaseRulesetSelectBox(*topSelectsTable);
    addDifficultySelectBox(*topSelectsTable);
    addGameSpeedSelectBox(*topSelectsTable);
    addEraSelectBox(*topSelectsTable);

    // Align left and right edges with other SelectBoxes but allow independent dropdown width
    auto slidersTable = std::make_shared<gdx::Table>();
    if (auto turnSlider = addMaxTurnsSlider(*slidersTable)) {
        slidersTable->add(std::move(turnSlider)).padTop(10.0f).row();
    }
    if (gameParameters_->randomNumberOfPlayers) {
        addMinMaxPlayersSliders(*slidersTable);
    }
    if (gameParameters_->randomNumberOfCityStates) {
        addMinMaxCityStatesSliders(*slidersTable);
    } else {
        addCityStatesSlider(*slidersTable);
    }
    topSelectsTable->add(std::move(slidersTable)).colspan(2).fillX().row();
    add(std::move(topSelectsTable)).row();

    addVictoryTypeCheckboxes();

    auto checkboxTable = std::make_shared<gdx::Table>();
    checkboxTable->defaults().left().pad(2.5f);
    auto selectBoxTable = std::make_shared<gdx::Table>();
    if (UncivGame::isCurrentInitialized() && UncivGame::current().supportsOnlineMultiplayer()) {
        addIsOnlineMultiplayerCheckbox(*checkboxTable);
    }
    if (gameParameters_->isOnlineMultiplayer) {
        addAnyoneCanSpectateCheckbox(*checkboxTable);
        addDurationSelectBox(*selectBoxTable,
                             "Time until skip turn:",
                             &models::metadata::GameParameters::minutesUntilSkipTurn,
                             1, 0, 0);
        addDurationSelectBox(*selectBoxTable,
                             "Total time to play:",
                             &models::metadata::GameParameters::minutesUntilForceResign,
                             3, 0, 0);
        addDurationSelectBox(*selectBoxTable,
                             "Time recovered per turn:",
                             &models::metadata::GameParameters::minutesRecoveredPerTurn,
                             3, 0, 0);
    }
    add(std::move(checkboxTable)).center().row();
    add(std::move(selectBoxTable)).center().row();

    auto settingsIcon = images::ImageGetter::getImage("OtherIcons/Settings");
    if (settingsIcon) {
        settingsIcon->setSize(20.0f, 20.0f);
    }
    components::widgets::ExpanderTab::Config expanderCfg;
    expanderCfg.title = "Advanced Settings";
    expanderCfg.icon = std::move(settingsIcon);
    expanderCfg.startsOutOpened = gameParameters_->enableRandomNationsPool;
    expanderCfg.persistenceID = "GameOptionsTable.Advanced";
    expanderCfg.initContent = [this](gdx::Table& contentTable) {
        components::extensions::pad(contentTable.defaults(), 5.0f, 0.0f);
        addNoCityRazingCheckbox(contentTable);
        addNoBarbariansCheckbox(contentTable);
        addRagingBarbariansCheckbox(contentTable);
        addOneCityChallengeCheckbox(contentTable);
        addNuclearWeaponsCheckbox(contentTable);
        addEnableEspionageCheckbox(contentTable);
        addNoStartBiasCheckbox(contentTable);
        addRandomPlayersCheckbox(contentTable);
        addRandomCityStatesCheckbox(contentTable);
        addRandomNationsPoolCheckbox(contentTable);
        if (gameParameters_->enableRandomNationsPool) {
            addNationsSelectTextButton(contentTable);
        }
        addShowCivilizationStatsCheckbox(contentTable);
        if (gameParameters_->getShowCivilizationStats()) {
            auto statsTable = std::make_shared<gdx::Table>();
            statsTable->defaults().growX().left().padLeft(30.0f).padBottom(10.0f);
            addShowRankingsCheckbox(*statsTable);
            addShowChartsCheckbox(*statsTable);
            addShowDemographicsCheckbox(*statsTable);
            addCensorStatsCheckbox(*statsTable);
            addShowAdditionalRankingTypesCheckbox(*statsTable);
            contentTable.add(std::move(statsTable)).left();
        }
    };
    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(expanderCfg));
    add(std::move(expander)).pad(10.0f).row();

    if (!isPortrait_) {
        add(modCheckboxes).padTop(0.0f).row();
    }

    pack();
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addCheckbox(gdx::Table& target,
                                                             const std::string& text,
                                                             bool initialState,
                                                             bool lockable,
                                                             std::function<void(bool)> onChange) {
    auto checkbox =
        components::extensions::toCheckBox(text, initialState, std::move(onChange));
    checkbox->setDisabled(lockable && locked);
    checkbox->align(gdx::Align::left);
    target.add(checkbox).colspan(2).row();
    return checkbox;
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addNoCityRazingCheckbox(gdx::Table& target) {
    return addCheckbox(target, "No City Razing", gameParameters_->noCityRazing, true,
                       [this](bool val) { gameParameters_->noCityRazing = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addNoBarbariansCheckbox(gdx::Table& target) {
    return addCheckbox(target, "No Barbarians", gameParameters_->noBarbarians, true,
                       [this](bool val) { gameParameters_->noBarbarians = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addRagingBarbariansCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Raging Barbarians", gameParameters_->ragingBarbarians, true,
                       [this](bool val) { gameParameters_->ragingBarbarians = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addOneCityChallengeCheckbox(gdx::Table& target) {
    return addCheckbox(target, "One City Challenge", gameParameters_->oneCityChallenge, true,
                       [this](bool val) { gameParameters_->oneCityChallenge = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addNuclearWeaponsCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Enable Nuclear Weapons", gameParameters_->nuclearWeaponsEnabled,
                       true, [this](bool val) { gameParameters_->nuclearWeaponsEnabled = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addIsOnlineMultiplayerCheckbox(
    gdx::Table& target) {
    return addCheckbox(
        target, "Online Multiplayer", gameParameters_->isOnlineMultiplayer, false,
        [this](bool shouldUseMultiplayer) {
            gameParameters_->isOnlineMultiplayer = shouldUseMultiplayer;
            if (updatePlayerPickerTable_) {
                updatePlayerPickerTable_("");
            }
            if (shouldUseMultiplayer) {
                const RuntimeHooks hooks = currentGameOptionsHooks();
                if (hooks.showDropboxWarning) {
                    hooks.showDropboxWarning(resolveBaseScreen());
                }
            }
            update();
        });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addAnyoneCanSpectateCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Allow anyone to spectate", gameParameters_->anyoneCanSpectate, true,
                       [this](bool val) { gameParameters_->anyoneCanSpectate = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addEnableEspionageCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Enable Espionage", gameParameters_->espionageEnabled, true,
                       [this](bool val) { gameParameters_->espionageEnabled = val; });
}

void GameOptionsTable::addRandomNationsPoolCheckbox(gdx::Table& target) {
    randomNationsPoolCheckbox_ = addCheckbox(
        target, "Set available nations for random pool", gameParameters_->enableRandomNationsPool,
        true, [this](bool val) {
            gameParameters_->enableRandomNationsPool = val;
            update(); // To show the button opening the chooser popup
        });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addShowCivilizationStatsCheckbox(
    gdx::Table& target) {
    return addCheckbox(target, "Show Civilization Stats",
                       gameParameters_->getShowCivilizationStats(), true, [this](bool val) {
                           gameParameters_->setShowCivilizationStats(val);
                           update(); // To update checkboxTable
                       });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addShowDemographicsCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Show Demographics", gameParameters_->showDemographics, true,
                       [this](bool val) { gameParameters_->showDemographics = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addShowRankingsCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Show Rankings", gameParameters_->showRankings, true,
                       [this](bool val) { gameParameters_->showRankings = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addShowChartsCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Show Charts", gameParameters_->showCharts, true,
                       [this](bool val) { gameParameters_->showCharts = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addCensorStatsCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Restrict to own civilization",
                       gameParameters_->hideOtherCivilizationStats, true,
                       [this](bool val) { gameParameters_->hideOtherCivilizationStats = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addShowAdditionalRankingTypesCheckbox(
    gdx::Table& target) {
    return addCheckbox(target, "Show additional stat types",
                       gameParameters_->showAdditionalRankingTypes, true,
                       [this](bool val) { gameParameters_->showAdditionalRankingTypes = val; });
}

void GameOptionsTable::addNationsSelectTextButton(gdx::Table& target) {
    auto button = components::extensions::toTextButton("Select nations");
    components::input::onClick(*button, [this]() {
        auto popup = std::make_shared<RandomNationPickerPopup>(
            *previousScreen_, *gameParameters_, [this]() {
                if (gameParameters_->randomNationsPool.empty()) {
                    gameParameters_->enableRandomNationsPool = false;
                    if (randomNationsPoolCheckbox_) {
                        randomNationsPoolCheckbox_->setChecked(false);
                    }
                }
            });
        popup->open();
        popup->update();
    });
    target.add(std::move(button)).row();
}

int GameOptionsTable::numberOfMajorCivs() const {
    int count = 0;
    for (const auto& entry : ruleset_->nations) {
        if (entry.second.isMajorCiv() &&
            !entry.second.hasUnique(
                models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            ++count;
        }
    }
    return count;
}

int GameOptionsTable::numberOfCityStates() const {
    int count = 0;
    for (const auto& entry : ruleset_->nations) {
        if (entry.second.isCityState() &&
            !entry.second.hasUnique(
                models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            ++count;
        }
    }
    return count;
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addNoStartBiasCheckbox(gdx::Table& target) {
    return addCheckbox(target, "Disable starting bias", gameParameters_->noStartBias, true,
                       [this](bool val) { gameParameters_->noStartBias = val; });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addRandomPlayersCheckbox(gdx::Table& target) {
    return addCheckbox(
        target, "Random number of Civilizations", gameParameters_->randomNumberOfPlayers, true,
        [this](bool newRandomNumberOfPlayers) {
            gameParameters_->randomNumberOfPlayers = newRandomNumberOfPlayers;
            if (newRandomNumberOfPlayers) {
                // Remove all random AI from player picker
                std::vector<models::metadata::Player> filtered;
                filtered.reserve(gameParameters_->players.size());
                for (const auto& player : gameParameters_->players) {
                    if (!(player.playerType == models::metadata::PlayerType::AI &&
                          player.chosenCiv == Constants::random)) {
                        filtered.push_back(player);
                    }
                }
                gameParameters_->players = std::move(filtered);
                if (updatePlayerPickerTable_) {
                    updatePlayerPickerTable_("");
                }
            } else {
                // Fill up player picker with random AI until previously active min reached
                const int additionalRandom =
                    gameParameters_->minNumberOfPlayers -
                    static_cast<int>(gameParameters_->players.size());
                if (additionalRandom > 0) {
                    for (int i = 0; i < additionalRandom; ++i) {
                        gameParameters_->players.emplace_back(Constants::random);
                    }
                    if (updatePlayerPickerTable_) {
                        updatePlayerPickerTable_("");
                    }
                }
            }
            update(); // To see the new sliders
        });
}

std::shared_ptr<gdx::CheckBox> GameOptionsTable::addRandomCityStatesCheckbox(gdx::Table& target) {
    return addCheckbox(
        target, "Random number of City-States", gameParameters_->randomNumberOfCityStates, true,
        [this](bool val) {
            gameParameters_->randomNumberOfCityStates = val;
            if (val) {
                if (gameParameters_->numberOfCityStates > gameParameters_->maxNumberOfCityStates) {
                    gameParameters_->maxNumberOfCityStates = gameParameters_->numberOfCityStates;
                }
                if (gameParameters_->numberOfCityStates < gameParameters_->minNumberOfCityStates) {
                    gameParameters_->minNumberOfCityStates = gameParameters_->numberOfCityStates;
                }
            } else {
                if (gameParameters_->numberOfCityStates > gameParameters_->maxNumberOfCityStates) {
                    gameParameters_->numberOfCityStates = gameParameters_->maxNumberOfCityStates;
                }
                if (gameParameters_->numberOfCityStates < gameParameters_->minNumberOfCityStates) {
                    gameParameters_->numberOfCityStates = gameParameters_->minNumberOfCityStates;
                }
            }
            update(); // To see the changed sliders
        });
}

void GameOptionsTable::addLinkedMinMaxSliders(
    gdx::Table& target,
    int minValue,
    int maxValue,
    const std::string& minText,
    const std::string& maxText,
    int models::metadata::GameParameters::* minField,
    int models::metadata::GameParameters::* maxField,
    std::function<void()> onChangeCallback) {
    if (maxValue < minValue) {
        return;
    }

    auto minSliderWeakHolder =
        std::make_shared<std::weak_ptr<components::widgets::UncivSlider>>();
    auto maxSliderWeakHolder =
        std::make_shared<std::weak_ptr<components::widgets::UncivSlider>>();

    auto minSlider = std::make_shared<components::widgets::UncivSlider>(
        static_cast<float>(minValue),
        static_cast<float>(maxValue),
        1.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        /*initial=*/static_cast<float>(gameParameters_->*minField),
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        nullptr,
        [this, minField, maxField, maxSliderWeakHolder, onChangeCallback](float val) {
            const int newMin = static_cast<int>(val);
            gameParameters_->*minField = newMin;
            if (auto maxSlider = maxSliderWeakHolder->lock()) {
                if (newMin > static_cast<int>(maxSlider->getValue())) {
                    maxSlider->setValue(val);
                    gameParameters_->*maxField = newMin;
                }
            }
            if (onChangeCallback) {
                onChangeCallback();
            }
        });
    minSlider->setDisabled(locked);
    *minSliderWeakHolder = minSlider;

    auto maxSlider = std::make_shared<components::widgets::UncivSlider>(
        static_cast<float>(minValue),
        static_cast<float>(maxValue),
        1.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        /*initial=*/static_cast<float>(gameParameters_->*maxField),
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        nullptr,
        [this, minField, maxField, minSliderWeakHolder, onChangeCallback](float val) {
            const int newMax = static_cast<int>(val);
            gameParameters_->*maxField = newMax;
            if (auto minSliderLocked = minSliderWeakHolder->lock()) {
                if (newMax < static_cast<int>(minSliderLocked->getValue())) {
                    minSliderLocked->setValue(val);
                    gameParameters_->*minField = newMax;
                }
            }
            if (onChangeCallback) {
                onChangeCallback();
            }
        });
    maxSlider->setDisabled(locked);
    *maxSliderWeakHolder = maxSlider;

    target.add(components::extensions::toLabel(minText)).left().expandX();
    target.add(std::move(minSlider)).padTop(10.0f).row();
    target.add(components::extensions::toLabel(maxText)).left().expandX();
    target.add(std::move(maxSlider)).padTop(10.0f).row();
}

void GameOptionsTable::addMinMaxPlayersSliders(gdx::Table& target) {
    addLinkedMinMaxSliders(target,
                           2,
                           numberOfMajorCivs(),
                           "{Min number of Civilizations}:",
                           "{Max number of Civilizations}:",
                           &models::metadata::GameParameters::minNumberOfPlayers,
                           &models::metadata::GameParameters::maxNumberOfPlayers,
                           updatePlayerPickerRandomLabel_);
}

void GameOptionsTable::addMinMaxCityStatesSliders(gdx::Table& target) {
    addLinkedMinMaxSliders(target,
                           0,
                           numberOfCityStates(),
                           "{Min number of City-States}:",
                           "{Max number of City-States}:",
                           &models::metadata::GameParameters::minNumberOfCityStates,
                           &models::metadata::GameParameters::maxNumberOfCityStates);
}

void GameOptionsTable::addCityStatesSlider(gdx::Table& target) {
    const int cityStatesAvailable = numberOfCityStates();
    if (cityStatesAvailable == 0) {
        return;
    }

    target.add(components::extensions::toLabel("{City-States}:")).left().expandX();
    auto slider = std::make_shared<components::widgets::UncivSlider>(
        0.0f,
        static_cast<float>(cityStatesAvailable),
        1.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        /*initial=*/static_cast<float>(gameParameters_->numberOfCityStates),
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        nullptr,
        [this](float val) { gameParameters_->numberOfCityStates = static_cast<int>(val); });
    slider->setDisabled(locked);
    target.add(std::move(slider)).padTop(10.0f).row();
}

std::shared_ptr<components::widgets::UncivSlider> GameOptionsTable::addMaxTurnsSlider(
    gdx::Table& target) {
    bool anyEnablesMaxTurns = false;
    for (const std::string& victoryName : gameParameters_->victoryTypes) {
        if (const auto* victory = ruleset_->victories.getPtr(victoryName)) {
            if (victory->enablesMaxTurns()) {
                anyEnablesMaxTurns = true;
                break;
            }
        }
    }
    if (!anyEnablesMaxTurns) {
        return nullptr;
    }

    target.add(components::extensions::toLabel("{Max Turns}:")).left().expandX();
    auto slider = std::make_shared<components::widgets::UncivSlider>(
        100.0f,
        1500.0f,
        5.0f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        /*initial=*/static_cast<float>(gameParameters_->maxTurns),
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        nullptr,
        [this](float val) { gameParameters_->maxTurns = static_cast<int>(val); });
    slider->setDisabled(locked);
    const std::vector<float> snapValues = {
        100.0f, 150.0f, 200.0f, 250.0f, 300.0f, 350.0f, 400.0f, 450.0f, 500.0f, 550.0f,
        600.0f, 650.0f, 700.0f, 750.0f, 800.0f, 900.0f, 1000.0f, 1250.0f, 1500.0f
    };
    slider->setSnapToValues(125.0f, snapValues, std::string("{Max Turns}:"));
    return slider;
}

std::shared_ptr<components::widgets::TranslatedSelectBox> GameOptionsTable::addSelectBox(
    gdx::Table& target,
    const std::string& text,
    const std::vector<std::string>& values,
    const std::string& initialState,
    std::function<std::optional<std::string>(const std::string&)> onChange) {
    target.add(components::extensions::toLabel(
                   text, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left,
                   /*hideIcons=*/true))
        .left();
    auto selectBox =
        std::make_shared<components::widgets::TranslatedSelectBox>(values, initialState);
    selectBox->setTouchable(locked ? gdx::Touchable::disabled : gdx::Touchable::enabled);

    auto sharedOnChange =
        std::make_shared<std::function<std::optional<std::string>(const std::string&)>>(
            std::move(onChange));
    std::weak_ptr<components::widgets::TranslatedSelectBox> weakBox = selectBox;
    components::input::onChange(*selectBox, [weakBox, sharedOnChange](gdx::ChangeEvent*) {
        auto box = weakBox.lock();
        if (!box || !sharedOnChange || !(*sharedOnChange)) {
            return;
        }
        const auto sel = box->getSelected();
        if (!sel.has_value()) {
            return;
        }
        const std::optional<std::string> changedValue = (*sharedOnChange)(sel->value);
        if (changedValue.has_value()) {
            box->setSelected(*changedValue);
        }
    });

    if (sharedOnChange && *sharedOnChange) {
        if (const auto sel = selectBox->getSelected(); sel.has_value()) {
            (*sharedOnChange)(sel->value);
        }
    }
    target.add(selectBox).fillX().row();
    return selectBox;
}

void GameOptionsTable::addDifficultySelectBox(gdx::Table& target) {
    addSelectBox(target, "{Difficulty}:", ruleset_->difficulties.keys(),
                 gameParameters_->difficulty,
                 [this](const std::string& val) -> std::optional<std::string> {
                     gameParameters_->difficulty = val;
                     return std::nullopt;
                 });
}

void GameOptionsTable::addBaseRulesetSelectBox(gdx::Table& target) {
    auto onBaseRulesetSelected = [this](const std::string& newBaseRuleset)
        -> std::optional<std::string> {
        const std::string previousSelection = gameParameters_->baseRuleset;
        if (newBaseRuleset == previousSelection) {
            return std::nullopt;
        }

        // Check if this mod is well-defined
        const auto* cachedBase = models::ruleset::RulesetCache::instance().get(newBaseRuleset);
        if (cachedBase == nullptr) {
            return previousSelection;
        }
        const auto baseRulesetErrors = cachedBase->getErrorList();
        if (baseRulesetErrors.isError()) {
            ModCheckboxTable::showWarnOrErrorToast(baseRulesetErrors, resolveBaseScreen());
            return previousSelection;
        }

        // If so, add it to the current ruleset
        gameParameters_->baseRuleset = newBaseRuleset;
        modCheckboxes->setBaseRuleset(newBaseRuleset); // Treats declared incompatibility
        onChooseMod(newBaseRuleset);

        // Check if the ruleset in its entirety is still well-defined
        const auto modLinkErrors = ruleset_->getErrorList();
        if (modLinkErrors.isError()) {
            modCheckboxes->disableAllCheckboxes(); // also clears gameParameters.mods
            reloadRuleset();
        }
        ModCheckboxTable::showWarnOrErrorToast(modLinkErrors, resolveBaseScreen());

        return std::nullopt;
    };

    const std::vector<std::string> sortedBaseRulesets =
        models::ruleset::RulesetCache::instance().getSortedBaseRulesets();
    if (sortedBaseRulesets.size() < 2) {
        return;
    }
    baseRulesetSelectBox_ = addSelectBox(
        target,
        "{Base Ruleset}:",
        sortedBaseRulesets,
        gameParameters_->baseRuleset,
        [onBaseRulesetSelected](const std::string& val) {
            return components::InputDisabling::withInputDisabled(
                [&]() { return onBaseRulesetSelected(val); });
        });
}

void GameOptionsTable::addGameSpeedSelectBox(gdx::Table& target) {
    std::vector<std::string> speedNames;
    speedNames.reserve(ruleset_->speeds.size());
    for (const auto& entry : ruleset_->speeds) {
        speedNames.push_back(entry.second.name);
    }
    addSelectBox(target, "{Game Speed}:", speedNames, gameParameters_->speed,
                 [this](const std::string& val) -> std::optional<std::string> {
                     gameParameters_->speed = val;
                     return std::nullopt;
                 });
}

void GameOptionsTable::addEraSelectBox(gdx::Table& target) {
    if (ruleset_->eras.empty()) {
        return; // mod with no techs
    }
    if (ruleset_->modOptions.hasUnique(
            models::ruleset::unique::UniqueType::CanOnlyStartFromStartingEra)) {
        gameParameters_->startingEra = ruleset_->eras.begin()->first;
        return;
    }
    const std::vector<std::string> eras = ruleset_->eras.keys();
    addSelectBox(target, "{Starting Era}:", eras, gameParameters_->startingEra,
                 [this](const std::string& val) -> std::optional<std::string> {
                     gameParameters_->startingEra = val;
                     return std::nullopt;
                 });
}

void GameOptionsTable::addDurationSelectBox(gdx::Table& target,
                                            const std::string& title,
                                            int models::metadata::GameParameters::* param,
                                            int defaultDayValue,
                                            int defaultHourValue,
                                            int defaultMinuteValue) {
    target
        .add(components::extensions::toLabel(
            title, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left,
            /*hideIcons=*/true))
        .colspan(3)
        .left()
        .row();

    auto selector = std::make_shared<DurationSelector>(
        gameParameters_, param, defaultDayValue, defaultHourValue, defaultMinuteValue);
    selector->attachListeners(selector);
    durationSelectors_.push_back(selector);

    target.add(selector->dayBox);
    target.add(selector->hourBox);
    target.add(selector->minuteBox).row();
}

void GameOptionsTable::addVictoryTypeCheckboxes() {
    add(components::extensions::toLabel("{Victory Conditions}:")).colspan(2).row();

    // Create a checkbox for each VictoryType existing
    auto victoryConditionsTable = std::make_shared<gdx::Table>();
    victoryConditionsTable->defaults().pad(5.0f);
    const std::vector<const models::ruleset::Victory*> victories = ruleset_->selectableVictories();
    for (std::size_t i = 0; i < victories.size(); ++i) {
        const models::ruleset::Victory* victoryType = victories[i];
        const std::string victoryName = victoryType->name;
        const bool enablesMaxTurns = victoryType->enablesMaxTurns();
        const bool isSelected =
            std::find(gameParameters_->victoryTypes.begin(),
                      gameParameters_->victoryTypes.end(),
                      victoryName) != gameParameters_->victoryTypes.end();

        auto victoryCheckbox = components::extensions::toCheckBox(
            victoryName, isSelected, [this, victoryName, enablesMaxTurns](bool checked) {
                auto& vt = gameParameters_->victoryTypes;
                if (checked) {
                    if (std::find(vt.begin(), vt.end(), victoryName) == vt.end()) {
                        vt.push_back(victoryName);
                    }
                } else {
                    vt.erase(std::remove(vt.begin(), vt.end(), victoryName), vt.end());
                }
                // Show or hide the max turns select box
                if (enablesMaxTurns) {
                    update();
                }
            });
        victoryCheckbox->setName(victoryName);
        victoryCheckbox->setDisabled(locked);
        victoryConditionsTable->add(std::move(victoryCheckbox)).left();
        if ((i + 1) % 2 == 0) {
            victoryConditionsTable->row();
        }
    }
    add(std::move(victoryConditionsTable)).colspan(2).row();
}

void GameOptionsTable::updateRuleset(models::ruleset::Ruleset& newRuleset) {
    ruleset_ = &newRuleset;
    gameParameters_->acceptedModCheckErrors.clear();
    modCheckboxes->updateSelection();
    modCheckboxes->setBaseRuleset(gameParameters_->baseRuleset);
}

void GameOptionsTable::reloadRuleset() {
    ruleset_->clear();
    const models::ruleset::Ruleset newRuleset =
        models::ruleset::RulesetCache::instance().getComplexRuleset(*gameParameters_);
    ruleset_->add(newRuleset);
    ruleset_->mods.insert(gameParameters_->baseRuleset);
    for (const std::string& modName : gameParameters_->mods) {
        ruleset_->mods.insert(modName);
    }
    ruleset_->modOptions = newRuleset.modOptions;
    gameParameters_->acceptedModCheckErrors.clear();

    images::ImageGetter::setNewRuleset(*ruleset_);
    if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController) {
        UncivGame::current().musicController->setModList(
            gameParameters_->getModsAndBaseRuleset());
    }

    // Remove victory types which are not in the new ruleset, then default to all if none remain
    auto& vt = gameParameters_->victoryTypes;
    vt.erase(
        std::remove_if(vt.begin(), vt.end(),
                       [this](const std::string& name) {
                           return !ruleset_->victories.contains(name);
                       }),
        vt.end());
    if (vt.empty()) {
        for (const models::ruleset::Victory* v : ruleset_->selectableVictories()) {
            vt.push_back(v->name);
        }
    }

    // Mod choices will change the number of available civs
    const int maxMajorCivs = numberOfMajorCivs();
    if (gameParameters_->maxNumberOfPlayers > maxMajorCivs) {
        gameParameters_->maxNumberOfPlayers = maxMajorCivs;
    }
    if (gameParameters_->minNumberOfPlayers > maxMajorCivs) {
        gameParameters_->minNumberOfPlayers = maxMajorCivs;
    }

    const int maxCityStates = numberOfCityStates();
    if (gameParameters_->maxNumberOfCityStates > maxCityStates) {
        gameParameters_->maxNumberOfCityStates = maxCityStates;
    }
    if (gameParameters_->minNumberOfCityStates > maxCityStates) {
        gameParameters_->minNumberOfCityStates = maxCityStates;
    }
    if (gameParameters_->numberOfCityStates > maxCityStates) {
        gameParameters_->numberOfCityStates = maxCityStates;
    }

    const RuntimeHooks hooks = currentGameOptionsHooks();
    if (hooks.refreshExampleMap) {
        hooks.refreshExampleMap(previousScreen_);
    }
    update();
}

std::shared_ptr<ModCheckboxTable> GameOptionsTable::getModCheckboxes(bool isPortrait) {
    return std::make_shared<ModCheckboxTable>(
        gameParameters_->mods,
        gameParameters_->baseRuleset,
        resolveBaseScreen(),
        isPortrait,
        [this](const std::string& mod) { onChooseMod(mod); });
}

void GameOptionsTable::onChooseMod(const std::string& mod) {
    const gdx::OrderedSet<std::string> activeMods = gameParameters_->getModsAndBaseRuleset();
    if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().translations.translationActiveMods = activeMods;
    }
    reloadRuleset();

    std::string desiredCiv;
    models::ruleset::unique::GameContext::Params ctxParams;
    ctxParams.gameInfo = UncivGame::getGameInfoOrNull().get();
    auto rng = models::ruleset::unique::GameContext(ctxParams).stateBasedRandom(
        "GameOptionsTable.onChooseMod",
        models::ruleset::unique::GameContext::javaStringHashCode(mod));

    if (gameParameters_->mods.contains(mod)) {
        if (const auto* cachedMod = models::ruleset::RulesetCache::instance().get(mod)) {
            std::vector<const models::ruleset::nation::Nation*> modNations;
            for (const auto& entry : cachedMod->nations) {
                if (entry.second.isMajorCiv()) {
                    modNations.push_back(&entry.second);
                }
            }
            if (!modNations.empty()) {
                desiredCiv = rng.random(modNations)->name;
            }
        }

        if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController) {
            auto& music = *UncivGame::current().musicController;
            if (!music.chooseTrack(
                    mod, audio::MusicMood::Theme,
                    audio::MusicTrackChooserFlagsUtil::setSelectNation()) &&
                !desiredCiv.empty()) {
                music.chooseTrack(
                    desiredCiv, audio::MusicMood::themeOrPeaceList(),
                    audio::MusicTrackChooserFlagsUtil::setSelectNation());
            }
        }
    }

    if (updatePlayerPickerTable_) {
        updatePlayerPickerTable_(desiredCiv);
    }
}

void GameOptionsTable::changeGameParameters(models::metadata::GameParameters& newGameParameters) {
    gameParameters_ = &newGameParameters;
    modCheckboxes->changeGameParameters(newGameParameters);
}

// --- RandomNationPickerPopup ---

gdx::Color RandomNationPickerPopup::buttonsBackColor() {
    gdx::Color c = images::ImageGetter::charcoal().cpy();
    c.a = 0.67f;
    return c;
}

RandomNationPickerPopup::RandomNationPickerPopup(
    IPreviousScreen& previousScreen,
    models::metadata::GameParameters& gameParameters,
    std::function<void()> onExit)
    : gdx::Table(),
      previousScreen_(&previousScreen),
      stageToShowOn_(&previousScreen.getStage()),
      gameParameters_(&gameParameters),
      onExit_(std::move(onExit)),
      availableNationsListTable_(std::make_shared<gdx::Table>()),
      availableNationsListScroll_(
          std::make_shared<components::widgets::AutoScrollPane>(availableNationsListTable_)),
      selectedNationsListTable_(std::make_shared<gdx::Table>()),
      selectedNationsListScroll_(
          std::make_shared<components::widgets::AutoScrollPane>(selectedNationsListTable_)) {
    const GameOptionsTable::RuntimeHooks hooks = currentGameOptionsHooks();
    if (hooks.isScreenPortrait) {
        if (const auto p = hooks.isScreenPortrait(previousScreen_); p.has_value()) {
            isPortrait_ = *p;
        }
    } else if (stageToShowOn_ != nullptr && stageToShowOn_->getViewport()) {
        isPortrait_ = stageToShowOn_->getViewport()->getScreenHeight() >
                      stageToShowOn_->getViewport()->getScreenWidth();
    }

    const float stageW = stageToShowOn_ ? stageToShowOn_->getWidth() : 1280.0f;
    const float stageH = stageToShowOn_ ? stageToShowOn_->getHeight() : 720.0f;
    civBlocksWidth_ = stageW / 3.0f - 5.0f;
    partHeight_ = stageH * (isPortrait_ ? 0.45f : 0.8f);
    maxPopupWidth_ = stageW * 0.9f;
    maxPopupHeight_ = stageH * 0.9f;

    buildPopupShell();

    // Collect and sort all choosable major civilizations
    std::vector<models::ruleset::nation::Nation> sortedNations;
    for (const auto& entry : previousScreen_->getRuleset().nations) {
        if (entry.second.isMajorCiv() &&
            !entry.second.hasUnique(
                models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            sortedNations.push_back(entry.second);
        }
    }
    const auto collator = resolveCollator();
    std::stable_sort(
        sortedNations.begin(), sortedNations.end(),
        [&collator](const models::ruleset::nation::Nation& lhs,
                    const models::ruleset::nation::Nation& rhs) {
            return collator(models::translations::tr(lhs.name, /*hideIcons=*/true),
                            models::translations::tr(rhs.name, /*hideIcons=*/true));
        });

    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);
    allNationTables_.reserve(sortedNations.size());
    for (const auto& nation : sortedNations) {
        std::shared_ptr<gdx::Table> nationTable;
        if (hooks.createNationTable) {
            nationTable = hooks.createNationTable(nation, civBlocksWidth_, 0.0f, nullptr);
        } else {
            nationTable = createFallbackNationTable(nation, civBlocksWidth_, 0.0f, skinStrings);
        }
        allNationTables_.push_back(NationTableEntry{nation, std::move(nationTable)});
        availableNations_.insert(nation.name);
    }

    // Intersect randomNationsPool with availableNations
    for (const std::string& pooled : gameParameters_->randomNationsPool) {
        if (availableNations_.contains(pooled)) {
            selectedNations_.insert(pooled);
        }
    }
    for (const std::string& selected : selectedNations_) {
        availableNations_.erase(selected);
    }

    availableNationsListScroll_->setOverscroll(false, false);
    // Size below uses civBlocksWidth + 10, because NationTable has a 5f pad, for a total of +10f
    topTable_->add(models::translations::tr("Banned nations"));
    if (isPortrait_) {
        topTable_->row();
        topTable_->add(availableNationsListScroll_).size(civBlocksWidth_ + 10.0f, partHeight_).row();
        components::extensions::addSeparator(*topTable_, gdx::Color::WHITE, 0, 2.0f);
        topTable_->add(models::translations::tr("Available nations")).row();
    } else {
        topTable_->add(models::translations::tr("Available nations")).row();
        topTable_->add(availableNationsListScroll_).size(civBlocksWidth_ + 10.0f, partHeight_);
    }
    selectedNationsListScroll_->setOverscroll(false, false);
    topTable_->add(selectedNationsListScroll_).size(civBlocksWidth_ + 10.0f, partHeight_);

    update();
    innerTable_->pack();
    pack();

    auto closeButton = components::extensions::getCloseButton(
        buttonsCircleSize, buttonsIconSize, buttonsBackColor(), gdx::Color::FIREBRICK,
        [this]() { close(); });
    closeButton->setPosition(buttonsOffsetFromEdge, buttonsOffsetFromEdge, gdx::Align::bottomLeft);
    innerTable_->addActor(std::move(closeButton));
    clickBehindToClose_ = true;

    auto okButton = makeImageButton("OtherIcons/Checkmark", gdx::Color::LIME);
    components::input::onClick(*okButton, [this]() { returnSelected(); });
    okButton->setPosition(
        innerTable_->getWidth() - buttonsOffsetFromEdge,
        buttonsOffsetFromEdge,
        gdx::Align::bottomRight);
    innerTable_->addActor(std::move(okButton));

    auto switchButton = makeImageButton("OtherIcons/NationSwap", gdx::Color::YELLOW);
    components::input::onClick(*switchButton, [this]() { switchAllNations(); });
    switchButton->setPosition(
        innerTable_->getWidth() / 2.0f,
        buttonsOffsetFromEdge + 35.0f,
        gdx::Align::center);
    innerTable_->addActor(std::move(switchButton));

    selectedNationsListTable_->setTouchable(gdx::Touchable::enabled);
}

void RandomNationPickerPopup::buildPopupShell() {
    setName("RandomNationPickerPopup");

    const GameOptionsTable::RuntimeHooks hooks = currentGameOptionsHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);

    gdx::Color overlayTint = gdx::Color::GRAY.cpy();
    overlayTint.a = 0.5f;
    setBackground(skinStrings.getUiBackground("General/Popup/Background", std::nullopt, overlayTint));

    innerTable_ = std::make_shared<gdx::Table>();
    innerTable_->setBackground(skinStrings.getUiBackground(
        "General/Popup/InnerTable",
        std::nullopt,
        components::extensions::darken(skinStrings.skinConfig.baseColor, 0.5f)));
    innerTable_->setTouchable(gdx::Touchable::enabled);

    topTable_ = std::make_shared<gdx::Table>();
    topTable_->pad(20.0f, 20.0f, 0.0f, 20.0f);
    topTable_->defaults().fillX().pad(5.0f);

    bottomTable_ = std::make_shared<gdx::Table>();
    bottomTable_->pad(20.0f);
    bottomTable_->defaults().pad(5.0f);

    popupScrollPane_ = std::make_shared<components::widgets::AutoScrollPane>(topTable_);
    popupScrollPane_->setOverscroll(false, false);

    innerTable_->add(popupScrollPane_).maxWidth(maxPopupWidth_).maxHeight(maxPopupHeight_);
    innerTable_->defaults().fillX();
    innerTable_->row();
    innerTable_->add(bottomTable_);
    gdx::Table::add(innerTable_);

    setVisible(false);
    setTouchable(gdx::Touchable::enabled);
    setFillParent(true);

    auto behindListener = std::make_shared<gdx::ClickListener>();
    behindListener->onClick = [this](gdx::InputEvent& ev, float, float) {
        const bool forbidBehind = UncivGame::isCurrentInitialized() &&
                                  GUI::getSettings().forbidPopupClickBehindToClose;
        if (!clickBehindToClose_ || forbidBehind) {
            return;
        }
        if (ev.target != this) {
            return;
        }
        close();
    };
    addListener(std::move(behindListener));
}

std::shared_ptr<gdx::Group> RandomNationPickerPopup::makeImageButton(
    const std::string& imagePath, const gdx::Color& overColor) {
    return components::extensions::toImageButton(
        imagePath, buttonsIconSize, buttonsCircleSize, buttonsBackColor(), overColor);
}

void RandomNationPickerPopup::update() {
    updateNationListTable(
        *availableNationsListTable_, availableNations_,
        [this](const models::ruleset::nation::Nation& nation) {
            return [this, nation]() { addNationToPool(nation); };
        });
    updateNationListTable(
        *selectedNationsListTable_, selectedNations_,
        [this](const models::ruleset::nation::Nation& nation) {
            return [this, nation]() { removeNationFromPool(nation); };
        });
}

void RandomNationPickerPopup::updateNationListTable(
    gdx::Table& table,
    const gdx::OrderedSet<std::string>& nations,
    const std::function<std::function<void()>(const models::ruleset::nation::Nation&)>&
        actionFactory) {
    for (const auto& child : table.getChildren()) {
        if (child) {
            child->clearListeners();
        }
    }
    table.clearChildren();

    for (const auto& entry : allNationTables_) {
        if (!nations.contains(entry.nation.name)) {
            continue;
        }
        components::input::onClick(*entry.table, actionFactory(entry.nation));
        table.add(entry.table).row();
    }
}

void RandomNationPickerPopup::addNationToPool(const models::ruleset::nation::Nation& nation) {
    availableNations_.erase(nation.name);
    selectedNations_.insert(nation.name);
    update();
}

void RandomNationPickerPopup::removeNationFromPool(const models::ruleset::nation::Nation& nation) {
    availableNations_.insert(nation.name);
    selectedNations_.erase(nation.name);
    update();
}

void RandomNationPickerPopup::returnSelected() {
    auto selfGuard = weak_from_this().lock();
    close();
    gameParameters_->randomNationsPool = selectedNations_.toVector();
    if (onExit_) {
        onExit_();
    }
}

void RandomNationPickerPopup::switchAllNations() {
    std::swap(availableNations_, selectedNations_);
    update();
}

void RandomNationPickerPopup::open(bool force) {
    auto selfPtr = weak_from_this().lock();
    if (stageToShowOn_ != nullptr && selfPtr && !attachedToStage_) {
        const GameOptionsTable::RuntimeHooks hooks = currentGameOptionsHooks();
        if (hooks.openPopupOnStage) {
            hooks.openPopupOnStage(*stageToShowOn_, selfPtr, force);
        } else {
            stageToShowOn_->addActor(selfPtr);
        }
        attachedToStage_ = true;
    }

    innerTable_->pack();
    pack();
    if (stageToShowOn_ != nullptr) {
        components::extensions::center(*this, *stageToShowOn_);
    }

    opened_ = true;
    if (force || !isVisible()) {
        show();
    }
}

void RandomNationPickerPopup::show() {
    setVisible(true);
    const auto listenersCopy = showListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
}

void RandomNationPickerPopup::close() {
    auto selfGuard = weak_from_this().lock();
    opened_ = false;
    attachedToStage_ = false;
    setVisible(false);
    const auto listenersCopy = closeListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
    remove();
}

} // namespace unciv::ui::screens::newgamescreen
