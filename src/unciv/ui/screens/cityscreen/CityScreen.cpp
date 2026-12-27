#include "unciv/ui/screens/cityscreen/CityScreen.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/city/ConstructionAutomation.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/CityAmbiencePlayer.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/ParticleEffectMapFireworks.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/extensions/ViewExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/ActorKeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/tilegroups/CityTileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileGroupMap.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/citybutton/CityButton.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayerMisc.hpp"
#include "unciv/ui/components/widgets/BasicTileInfo.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AskTextPopup.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/ui/screens/cityscreen/BuyButtonFactory.hpp"
#include "unciv/ui/screens/cityscreen/CityConstructionsTable.hpp"
#include "unciv/ui/screens/cityscreen/CityMapHolder.hpp"
#include "unciv/ui/screens/cityscreen/CityScreenCityPickerTable.hpp"
#include "unciv/ui/screens/cityscreen/CityScreenTileTable.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/view/CityConstructionsView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/TileMapView.hpp"

#include <algorithm>
#include <cstddef>
#include <mutex>
#include <unordered_set>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& cityScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityScreen::RuntimeHooks& cityScreenHooksSlot() {
    static CityScreen::RuntimeHooks hooks;
    return hooks;
}

CityScreen::RuntimeHooks currentCityScreenHooks() {
    std::lock_guard<std::mutex> lock(cityScreenHooksMutex());
    return cityScreenHooksSlot();
}

bool computeCanChangeState(bool isSpying) {
    if (isSpying) {
        return false;
    }
    if (!GUI::isWorldLoaded()) {
        return true;
    }
    return GUI::isAllowedChangeState();
}

} // namespace

void CityScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityScreenHooksMutex());
    cityScreenHooksSlot() = std::move(hooks);
}

CityScreen::RuntimeHooks CityScreen::getRuntimeHooks() {
    return currentCityScreenHooks();
}

void CityScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityScreenHooksMutex());
    cityScreenHooksSlot() = RuntimeHooks{};
}

void CityScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    {
        auto ambienceHooks = audio::CityAmbiencePlayer::getRuntimeHooks();
        if (!ambienceHooks.getCitySound) {
            ambienceHooks.getCitySound = [](const view::CityView& cv) -> std::string {
                return cv.owningCiv().getEra().citySound;
            };
            audio::CityAmbiencePlayer::setRuntimeHooks(std::move(ambienceHooks));
        }
    }

    {
        auto fireworksHooks = components::ParticleEffectMapFireworks::getRuntimeHooks();
        if (!fireworksHooks.cityMapHolderAsScrollPane) {
            fireworksHooks.cityMapHolderAsScrollPane =
                [](CityMapHolder& holder) -> components::widgets::ZoomableScrollPane* {
                    return &holder;
                };
            components::ParticleEffectMapFireworks::setRuntimeHooks(std::move(fireworksHooks));
        }
    }

    {
        auto cityButtonHooks = components::tilegroups::citybutton::CityButton::getRuntimeHooks();
        if (!cityButtonHooks.createCityScreen) {
            cityButtonHooks.createCityScreen =
                [](view::CityView& cv) -> std::shared_ptr<basescreen::BaseScreen> {
                    return std::make_shared<CityScreen>(cv);
                };
            components::tilegroups::citybutton::CityButton::setRuntimeHooks(
                std::move(cityButtonHooks));
        }
    }

    {
        auto automationHooks = logic::automation::city::ConstructionAutomation::getRuntimeHooks();
        if (!automationHooks.isCityScreenOpen) {
            automationHooks.isCityScreenOpen = [](const basescreen::BaseScreen* screen) -> bool {
                return dynamic_cast<const CityScreen*>(screen) != nullptr;
            };
            logic::automation::city::ConstructionAutomation::setRuntimeHooks(
                std::move(automationHooks));
        }
    }

    {
        auto viewExtHooks = components::extensions::getViewExtensionsHooks();
        bool changed = false;
        if (!viewExtHooks.getCityConstructions) {
            viewExtHooks.getCityConstructions =
                [](const view::CityConstructionsView& v) -> const logic::city::CityConstructions* {
                    return static_cast<const logic::city::CityConstructions*>(v.wrappedIdentity());
                };
            changed = true;
        }
        if (!viewExtHooks.getConstruction) {
            viewExtHooks.getConstruction =
                [](const view::CityConstructionsView& v,
                   const std::string& name) -> const models::ruleset::IConstruction* {
                    return &v.getConstruction(name);
                };
            changed = true;
        }
        if (!viewExtHooks.turnsToConstruction) {
            viewExtHooks.turnsToConstruction = [](const view::CityConstructionsView& v,
                                                  const std::string& name,
                                                  bool useStoredProduction) -> int {
                return v.turnsToConstruction(name, useStoredProduction);
            };
            changed = true;
        }
        if (!viewExtHooks.getWorkDone) {
            viewExtHooks.getWorkDone = [](const view::CityConstructionsView& v,
                                          const std::string& name) -> int {
                return v.getWorkDone(name);
            };
            changed = true;
        }
        if (changed) {
            components::extensions::setViewExtensionsHooks(std::move(viewExtHooks));
        }
    }

    {
        auto expanderHooks = components::widgets::ExpanderTab::getRuntimeHooks();
        bool changed = false;
        if (!expanderHooks.getSkinStrings) {
            expanderHooks.getSkinStrings = []() -> const models::skins::SkinStrings* {
                return &basescreen::BaseScreen::skinStrings;
            };
            changed = true;
        }
        if (!expanderHooks.getImage) {
            expanderHooks.getImage = [](const std::string& path) {
                return images::ImageGetter::getImage(path);
            };
            changed = true;
        }
        if (!expanderHooks.createLabel) {
            expanderHooks.createLabel = [](const std::string& text, int fontSize, bool hideIcons) {
                return components::extensions::toLabel(
                    text, gdx::Color::WHITE, fontSize, gdx::Align::left, hideIcons);
            };
            changed = true;
        }
        if (!expanderHooks.bindOnActivation) {
            expanderHooks.bindOnActivation = [](gdx::Actor& actor, std::function<void()> action) {
                components::input::onActivation(actor, std::move(action));
            };
            changed = true;
        }
        if (!expanderHooks.clearTapActivationActions) {
            expanderHooks.clearTapActivationActions = [](gdx::Actor& actor) {
                components::input::clearActivationActions(
                    actor, components::input::ActivationTypes::Tap);
            };
            changed = true;
        }
        if (!expanderHooks.addToggleKeyShortcut) {
            expanderHooks.addToggleKeyShortcut = [](gdx::Actor& actor,
                                                    const std::string& bindingName) {
                const auto parsed =
                    components::input::KeyboardBindingUtil::safeValueOf(bindingName);
                if (parsed.has_value() && *parsed != components::input::KeyboardBinding::None) {
                    components::input::keyShortcuts(actor).add(*parsed);
                }
            };
            changed = true;
        }
        if (changed) {
            components::widgets::ExpanderTab::setRuntimeHooks(std::move(expanderHooks));
        }
    }

    {
        auto tileInfoHooks = components::widgets::BasicTileInfo::getRuntimeHooks();
        bool changed = false;
        if (!tileInfoHooks.getSkinStrings) {
            tileInfoHooks.getSkinStrings = []() -> const models::skins::SkinStrings* {
                return &basescreen::BaseScreen::skinStrings;
            };
            changed = true;
        }
        if (!tileInfoHooks.getTileStats) {
            tileInfoHooks.getTileStats = [](const view::TileView& tv,
                                            const view::CivView* civ,
                                            const view::CityView* city) {
                return tv.getTileStats(civ, city);
            };
            changed = true;
        }
        if (!tileInfoHooks.getTileStatsBreakdown) {
            tileInfoHooks.getTileStatsBreakdown = [](const view::TileView& tv,
                                                     const view::CivView* civ,
                                                     const view::CityView* city) {
                return tv.getTileStatsBreakdown(civ, city);
            };
            changed = true;
        }
        if (!tileInfoHooks.openCivilopedia) {
            tileInfoHooks.openCivilopedia = [](basescreen::BaseScreen& screen,
                                               const std::string& link) {
                screen.openCivilopedia(link);
            };
            changed = true;
        }
        if (!tileInfoHooks.getScreenStage) {
            tileInfoHooks.getScreenStage = [](basescreen::BaseScreen& screen) -> gdx::Stage* {
                return screen.stage.get();
            };
            changed = true;
        }
        if (!tileInfoHooks.openStatBreakdownPopup) {
            tileInfoHooks.openStatBreakdownPopup =
                [](basescreen::BaseScreen& screen, const std::vector<std::string>& lines) {
                    auto popup = std::make_shared<popups::Popup>(screen);
                    for (const std::string& line : lines) {
                        popup->add(components::extensions::toLabel(line)).row();
                    }
                    popup->addCloseButton();
                    popup->open();
                };
            changed = true;
        }
        if (!tileInfoHooks.createLabel) {
            tileInfoHooks.createLabel = [](const std::string& text) {
                return components::extensions::toLabel(text);
            };
            changed = true;
        }
        if (!tileInfoHooks.bindOnClick) {
            tileInfoHooks.bindOnClick = [](gdx::Actor& actor, std::function<void()> action) {
                components::input::onClick(actor, std::move(action));
            };
            changed = true;
        }
        if (changed) {
            components::widgets::BasicTileInfo::setRuntimeHooks(std::move(tileInfoHooks));
        }
    }

    {
        auto tileGroupHooks = components::tilegroups::TileGroup::getRuntimeHooks();
        bool changed = false;
        if (!tileGroupHooks.tilePosition) {
            tileGroupHooks.tilePosition = [](const view::TileView& tv) { return tv.position(); };
            changed = true;
        }
        if (!tileGroupHooks.tileMap) {
            tileGroupHooks.tileMap = [](const view::TileView& tv) -> const logic::map::TileMap* {
                return static_cast<const logic::map::TileMap*>(tv.getTileMap().wrappedIdentity());
            };
            changed = true;
        }
        if (!tileGroupHooks.tileNeighbors) {
            tileGroupHooks.tileNeighbors = [](const view::TileView& tv) {
                return tv.getNeighbors();
            };
            changed = true;
        }
        if (!tileGroupHooks.tileIsForceVisible) {
            tileGroupHooks.tileIsForceVisible = [](const view::TileView& tv) {
                return tv.isForceVisible();
            };
            changed = true;
        }
        if (!tileGroupHooks.tileGetCivView) {
            tileGroupHooks.tileGetCivView = [](const view::TileView& tv) -> const view::CivView* {
                return tv.getCivView();
            };
            changed = true;
        }
        if (!tileGroupHooks.tileGetTileMapView) {
            tileGroupHooks.tileGetTileMapView =
                [](const view::TileView& tv) -> const view::TileMapView* {
                    return &tv.getTileMap();
                };
            changed = true;
        }
        if (!tileGroupHooks.civGetTileMapView) {
            tileGroupHooks.civGetTileMapView =
                [](const view::CivView& civ) -> const view::TileMapView* {
                    return &civ.gameView().tileMapView;
                };
            changed = true;
        }
        if (!tileGroupHooks.civGameViewGetTile) {
            tileGroupHooks.civGameViewGetTile =
                [](const view::CivView& civ, const view::TileView& tv) -> view::TileView* {
                    return &civ.gameView().getTile(tv);
                };
            changed = true;
        }
        if (!tileGroupHooks.civCanSeeTile) {
            tileGroupHooks.civCanSeeTile = [](const view::CivView& civ, const view::TileView& tv) {
                return civ.canSeeTile(tv);
            };
            changed = true;
        }
        if (!tileGroupHooks.civIsSpectator) {
            tileGroupHooks.civIsSpectator = [](const view::CivView& civ) {
                return civ.isSpectator();
            };
            changed = true;
        }
        if (!tileGroupHooks.civHasExplored) {
            tileGroupHooks.civHasExplored = [](const view::CivView& civ, const view::TileView& tv) {
                return civ.hasExplored(tv);
            };
            changed = true;
        }
        if (changed) {
            components::tilegroups::TileGroup::setRuntimeHooks(std::move(tileGroupHooks));
        }
    }

    {
        auto cityTileHooks = components::tilegroups::CityTileGroup::getCityHooks();
        bool changed = false;
        if (!cityTileHooks.cityViewingCiv) {
            cityTileHooks.cityViewingCiv = [](const view::CityView& cv) -> view::CivView* {
                return &cv.viewingCiv();
            };
            changed = true;
        }
        if (!cityTileHooks.tileOwnedBySameCivAsCity) {
            cityTileHooks.tileOwnedBySameCivAsCity =
                [](const view::TileView& tv, const view::CityView& cv) -> bool {
                    const auto owning = tv.owningCity();
                    return owning.has_value() && owning->owningCiv() == cv.owningCiv();
                };
            changed = true;
        }
        if (!cityTileHooks.cityCanBuyTile) {
            cityTileHooks.cityCanBuyTile = [](const view::CityView& cv, const view::TileView& tv) {
                return cv.canBuyTile(tv);
            };
            changed = true;
        }
        if (!cityTileHooks.cityGoldCostOfTile) {
            cityTileHooks.cityGoldCostOfTile = [](const view::CityView& cv,
                                                  const view::TileView& tv) {
                return cv.getGoldCostOfTile(tv);
            };
            changed = true;
        }
        if (!cityTileHooks.cityOwningCivHasStatToBuy) {
            cityTileHooks.cityOwningCivHasStatToBuy =
                [](const view::CityView& cv, models::stats::Stat stat, int price) {
                    return cv.owningCivView().hasStatToBuy(stat, price);
                };
            changed = true;
        }
        if (!cityTileHooks.cityIsInRange) {
            cityTileHooks.cityIsInRange = [](const view::CityView& cv, const view::TileView& tv) {
                return cv.isInRange(tv);
            };
            changed = true;
        }
        if (!cityTileHooks.tileIsWorked) {
            cityTileHooks.tileIsWorked = [](const view::TileView& tv) { return tv.isWorked(); };
            changed = true;
        }
        if (!cityTileHooks.tileWorkingCityEquals) {
            cityTileHooks.tileWorkingCityEquals =
                [](const view::TileView& tv, const view::CityView& cv) -> bool {
                    const auto working = tv.getWorkingCity();
                    return working.has_value() && *working == cv;
                };
            changed = true;
        }
        if (!cityTileHooks.tileIsCityCenter) {
            cityTileHooks.tileIsCityCenter = [](const view::TileView& tv) {
                return tv.isCityCenter();
            };
            changed = true;
        }
        if (!cityTileHooks.tileGetStats) {
            cityTileHooks.tileGetStats = [](const view::TileView& tv,
                                            const view::CivView* civ,
                                            const view::CityView& cv) {
                return tv.getTileStats(civ, &cv);
            };
            changed = true;
        }
        if (!cityTileHooks.tileIsBlockaded) {
            cityTileHooks.tileIsBlockaded = [](const view::TileView& tv) {
                return tv.isBlockaded();
            };
            changed = true;
        }
        if (!cityTileHooks.tileIsLocked) {
            cityTileHooks.tileIsLocked = [](const view::TileView& tv) { return tv.isLocked(); };
            changed = true;
        }
        if (!cityTileHooks.tileProvidesYield) {
            cityTileHooks.tileProvidesYield = [](const view::TileView& tv) {
                return tv.providesYield();
            };
            changed = true;
        }
        if (changed) {
            components::tilegroups::CityTileGroup::setCityHooks(std::move(cityTileHooks));
        }
    }
}

void CityScreen::openWorldScreenEmpireOverview(worldscreen::WorldScreen& worldScreen,
                                               models::metadata::OverviewCategory category,
                                               const std::string& select) {
    const auto hooks = currentCityScreenHooks();
    if (hooks.openEmpireOverview) {
        hooks.openEmpireOverview(worldScreen, category, select);
        return;
    }
    const auto notifHooks = logic::civilization::NotificationAction::getRuntimeHooks();
    if (notifHooks.openEmpireOverview) {
        notifHooks.openEmpireOverview(worldScreen, category, select);
    }
}

void CityScreen::openCityRenamePopup(basescreen::BaseScreen& screen,
                                     view::CityView cityViewVal,
                                     std::function<void()> actionOnClose) {
    const auto hooks = currentCityScreenHooks();
    if (hooks.openCityRenamePopup) {
        hooks.openCityRenamePopup(screen, std::move(cityViewVal), std::move(actionOnClose));
        return;
    }
    // Mirrors com.unciv.ui.screens.pickerscreens.CityRenamePopup 1:1.
    auto popup = std::make_shared<popups::AskTextPopup>(
        screen,
        "Please enter a new name for your city",
        nullptr,
        models::translations::tr(cityViewVal.name(), true),
        "Invalid input! Please enter a different string.",
        32,
        [](const std::string& text) { return !text.empty(); },
        [cityViewCopy = std::move(cityViewVal),
         onClose = std::move(actionOnClose)](const std::string& text) mutable {
            cityViewCopy.tryRenameCity(text);
            if (onClose) {
                onClose();
            }
        });
    popup->open();
}

CityScreen::CityScreen(view::CityView cityViewVal,
                       const models::ruleset::IConstruction* initSelectedConstruction,
                       std::optional<view::TileView> initSelectedTile,
                       std::shared_ptr<audio::CityAmbiencePlayer> ambiencePlayer)
    : basescreen::BaseScreen(),
      cityView(std::move(cityViewVal)),
      isSpying(cityView.isEspionageEnabled() && !cityView.isOwnedByViewer() &&
               !cityView.gameView().civView.isSpectator()),
      viewableCities(cityView.getViewableCities()),
      canChangeState(computeCanChangeState(isSpying)),
      viewingCiv_(cityView.gameView().civView),
      razeCityButtonHolder_(std::make_shared<gdx::Table>()),
      mapScrollPane_(std::make_shared<CityMapHolder>()),
      selectedConstruction_(initSelectedConstruction),
      selectedTile_(std::move(initSelectedTile)),
      nextTileToOwn_(cityView.chooseNewTileToOwn()),
      isWLTKday_(cityView.isWeLoveTheKingDayActive()),
      aliveToken_(std::make_shared<std::atomic<bool>>(true)) {
    registerRuntimeHooks();

    constructionsTable_ = std::make_unique<CityConstructionsTable>(*this);

    const auto hooks = currentCityScreenHooks();
    if (hooks.createCityStatsTable) {
        cityStatsTable_ = hooks.createCityStatsTable(*this);
    }
    if (!cityStatsTable_.widget) {
        cityStatsTable_.widget = std::make_shared<gdx::Table>();
    }
    if (!cityStatsTable_.update) {
        cityStatsTable_.update = [](float) {};
    }

    tileTable_ = std::make_shared<CityScreenTileTable>(*this);

    if (hooks.createConstructionInfoTable) {
        selectedConstructionTable_ = hooks.createConstructionInfoTable(*this);
    }
    if (!selectedConstructionTable_.widget) {
        auto fallbackWidget = std::make_shared<gdx::Table>();
        selectedConstructionTable_.widget = fallbackWidget;
        selectedConstructionTable_.update =
            [fallbackWidget](const models::ruleset::IConstruction* selected) {
                fallbackWidget->setVisible(selected != nullptr);
            };
    } else if (!selectedConstructionTable_.update) {
        selectedConstructionTable_.update = [](const models::ruleset::IConstruction*) {};
    }

    cityPickerTable_ = std::make_shared<CityScreenCityPickerTable>(*this);

    exitCityButton_ = components::extensions::toTextButton("Exit city");
    if (!exitCityButton_->getCells().empty() && exitCityButton_->getCells().front()) {
        exitCityButton_->getCells().front()->pad(10.0f);
    }
    components::input::keyShortcuts(*exitCityButton_).add(components::input::KeyCharAndCode::BACK);
    components::input::onActivation(*exitCityButton_, [this]() { exit(); });

    cityAmbiencePlayer_ =
        ambiencePlayer ? std::move(ambiencePlayer)
                       : std::make_shared<audio::CityAmbiencePlayer>(cityView.unwrap());

    if (isWLTKday_ && UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.citySoundsVolume > 0.0f) {
        audio::SoundPlayer::play(models::UncivSound("WLTK"));
    }
    if (isWLTKday_ && UncivGame::isCurrentInitialized()) {
        fireworks_ = components::ParticleEffectMapFireworks::create(
            getGame(), static_cast<components::widgets::ZoomableScrollPane&>(*mapScrollPane_));
    }

    if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().settings.addCompletedTutorialTask("Enter city screen");
    }

    addTiles();

    // If we are spying then we shouldn't be able to see their construction screen.
    constructionsTable_->addActorsToStage();
    stage->addActor(cityStatsTable_.widget);
    stage->addActor(selectedConstructionTable_.widget);
    stage->addActor(tileTable_);
    stage->addActor(cityPickerTable_); // add late so it's top in Z-order and doesn't get covered in cramped portrait
    stage->addActor(exitCityButton_);

    cityView.updateCityStats();
    updateSync(); // NOT async since that gives a "visual flash" when entering the city

    globalShortcuts.add(components::input::KeyboardBinding::PreviousCity, [this]() { page(-1); });
    globalShortcuts.add(components::input::KeyboardBinding::NextCity, [this]() { page(1); });

    if (isPortrait()) {
        // center scrolling so city center sits more to the bottom right
        mapScrollPane_->setScrollX(
            (mapScrollPane_->getMaxX() - constructionsTable_->getLowerWidth() - posFromEdge) /
            2.0f);
        mapScrollPane_->setScrollY(
            (mapScrollPane_->getMaxY() -
             components::extensions::packIfNeeded(*cityStatsTable_.widget).getHeight() -
             posFromEdge + cityPickerTable_->getTop()) /
            2.0f);
        mapScrollPane_->updateVisualScroll();
    }

    globalShortcuts.add(components::input::KeyboardBinding::Civilopedia,
                        [this]() { openCivilopedia(); });
}

CityScreen::~CityScreen() {
    if (aliveToken_) {
        aliveToken_->store(false);
    }
}

int CityScreen::selectedQueueEntry() const noexcept {
    return constructionsTable_ ? constructionsTable_->selectedQueueEntry : -1;
}

void CityScreen::setSelectedQueueEntry(int value) noexcept {
    if (constructionsTable_) {
        constructionsTable_->selectedQueueEntry = value;
    }
}

models::ruleset::Ruleset CityScreen::getCivilopediaRuleset() {
    return cityView.getRuleset();
}

void CityScreen::updateAsync() {
    const auto alive = aliveToken_;
    utils::Concurrency::run([this, alive]() {
        if (!alive || !alive->load()) {
            return;
        }
        // Recalculate Stats
        cityView.updateCityStats();
        utils::Concurrency::runOnGLThread([this, alive]() {
            if (!alive || !alive->load()) {
                return;
            }
            // This screen may have been replaced while we were computing stats - #15642
            if (UncivGame* activeGame = resolveGame()) {
                if (activeGame->getScreen().get() != this) {
                    return;
                }
            }
            updateSync();
        });
    });
}

void CityScreen::updateSync() {
    constructionsTable_->setVisible(!isSpying);
    constructionsTable_->update(selectedConstruction_);
    updateWithoutConstructionAndMap();

    // Rest of screen: Map of surroundings
    updateTileGroups();
}

void CityScreen::updateWithoutConstructionAndMap() {
    // Bottom right: Tile or selected construction info
    if (selectedTile_.has_value()) {
        const view::TileView& stableTile = cityView.gameView().getTile(*selectedTile_);
        tileTable_->update(&stableTile);
    } else {
        tileTable_->update(nullptr);
    }
    tileTable_->setPosition(stage->getWidth() - posFromEdge, posFromEdge, gdx::Align::bottomRight);

    selectedConstructionTable_.update(selectedConstruction_);
    selectedConstructionTable_.widget->setPosition(
        stage->getWidth() - posFromEdge, posFromEdge, gdx::Align::bottomRight);

    // In portrait mode only: calculate already occupied horizontal space
    float rightMargin = 0.0f;
    if (isPortrait() && !isCrampedPortrait()) {
        if (selectedTile_.has_value()) {
            rightMargin = components::extensions::packIfNeeded(*tileTable_).getWidth();
        } else if (selectedConstruction_ != nullptr) {
            rightMargin =
                components::extensions::packIfNeeded(*selectedConstructionTable_.widget).getWidth();
        } else {
            rightMargin = posFromEdge;
        }
    }
    const float leftMargin = isPortrait() ? constructionsTable_->getLowerWidth() : 0.0f;

    // Bottom center: Name, paging, exit city button
    const float centeredX = (stage->getWidth() - leftMargin - rightMargin) / 2.0f + leftMargin;
    exitCityButton_->setPosition(centeredX, 10.0f, gdx::Align::bottom);
    cityPickerTable_->update();
    cityPickerTable_->setPosition(centeredX, exitCityButton_->getTop() + 10.0f, gdx::Align::bottom);

    // Top right of screen: Stats / Specialists
    updateCityStats();

    // Top center: Annex/Raze button
    updateAnnexAndRazeCityButton();
}

void CityScreen::updateCityStats() {
    float statsHeight = stage->getHeight() - posFromEdge * 2.0f;
    if (selectedTile_.has_value()) {
        statsHeight -= tileTable_->getTop() + 10.0f;
    }
    if (selectedConstruction_ != nullptr) {
        statsHeight -= selectedConstructionTable_.widget->getTop() + 10.0f;
    }
    cityStatsTable_.update(statsHeight);
    cityStatsTable_.widget->setPosition(
        stage->getWidth() - posFromEdge, stage->getHeight() - posFromEdge, gdx::Align::topRight);
}

bool CityScreen::canCityBeChanged() const {
    return canChangeState && !cityView.isPuppet();
}

void CityScreen::updateTileGroups() {
    auto isExistingImprovementValuable = [this](const view::TileView& tv) -> bool {
        const auto& impName = tv.improvement();
        if (!impName.has_value()) {
            return false;
        }
        const auto* improvement = tv.getRuleset().tileImprovements.getPtr(*impName);
        if (improvement == nullptr) {
            return false;
        }
        const models::stats::Stats statDiffForNewImprovement =
            tv.getStatDiffForAlternative(std::nullopt, false, improvement);
        // If stat diff for new improvement is negative/zero utility, current improvement is valuable
        return logic::automation::Automation::rankStatsValue(
                   statDiffForNewImprovement, cityView.owningCivView().unwrap()) <= 0.0f;
    };

    auto getPickImprovementColor =
        [this, &isExistingImprovementValuable](
            const view::TileView& tv) -> std::pair<gdx::Color, float> {
        const auto* improvementToPlace = pickTileData->improvement;
        if (tv.isMarkedForCreatesOneImprovement()) {
            return {gdx::Color::BROWN, 0.7f};
        }
        if (improvementToPlace == nullptr ||
            !cityView.constructions().canPlaceCreateOneImprovementOn(*improvementToPlace, tv)) {
            return {gdx::Color::RED, 0.4f};
        }
        if (isExistingImprovementValuable(tv)) {
            return {gdx::Color::ORANGE, 0.5f};
        }
        if (tv.improvement().has_value()) {
            return {gdx::Color::YELLOW, 0.6f};
        }
        if (tv.turnsToImprovement() > 0) {
            return {gdx::Color::YELLOW, 0.6f};
        }
        return {gdx::Color::GREEN, 0.5f};
    };

    for (const auto& tileGroup : tileGroups_) {
        if (!tileGroup) {
            continue;
        }
        tileGroup->update(&cityView.viewingCiv());
        if (tileGroup->layerMisc) {
            tileGroup->layerMisc->removeHexOutline();
        }
        if (isSpying) {
            continue; // the rest is only for own cities
        }

        if (tileGroup->tileState == components::tilegroups::CityTileState::BLOCKADED) {
            displayTutorial(models::TutorialTrigger::CityTileBlockade);
        }

        const view::TileView* tv = tileGroup->tileView();
        if (tv != nullptr && tileGroup->layerMisc) {
            if (nextTileToOwn_.has_value() && *tv == *nextTileToOwn_) {
                tileGroup->layerMisc->addHexOutline(
                    components::extensions::colorFromRGB(200, 20, 220));
            } else if (selectedQueueEntryTargetTile_.has_value() &&
                       *tv == *selectedQueueEntryTargetTile_) {
                // Support for UniqueType::CreatesOneImprovement
                tileGroup->layerMisc->addHexOutline(gdx::Color::BROWN);
            } else if (pickTileData.has_value() && cityView.isOwnedTile(*tv) &&
                       cityView.isInRange(*tv)) {
                const auto [baseColor, alpha] = getPickImprovementColor(*tv);
                gdx::Color outlineColor = baseColor.cpy();
                outlineColor.a = alpha;
                tileGroup->layerMisc->addHexOutline(outlineColor);
            }
        }

        if (fireworks_ && tv != nullptr && tv->position() == view::location(cityView)) {
            fireworks_->setActorBounds(*tileGroup);
        }
    }
}

void CityScreen::updateAnnexAndRazeCityButton() {
    razeCityButtonHolder_->clearChildren();

    auto addWltkIcon = [this](const std::string& name,
                              const std::function<void(gdx::Image&)>& configure = nullptr)
        -> gdx::Cell& {
        auto img = images::ImageGetter::getImage(name);
        if (configure) {
            configure(*img);
        }
        return razeCityButtonHolder_->add(img).size(wltkIconSize);
    };

    if (isWLTKday_ && !fireworks_) {
        addWltkIcon("OtherIcons/WLTK LR", [](gdx::Image& img) { img.setColor(gdx::Color::GOLD); });
        addWltkIcon("OtherIcons/WLTK 1",
                    [](gdx::Image& img) { img.setColor(gdx::Color::FIREBRICK); })
            .padRight(10.0f);
    }

    const bool canAnnex =
        !cityView.viewingCiv().hasUnique(models::ruleset::unique::UniqueType::MayNotAnnexCities);
    if (cityView.isPuppet() && canAnnex) {
        auto annexCityButton = components::extensions::toTextButton("Annex city");
        if (!annexCityButton->getCells().empty() && annexCityButton->getCells().front()) {
            annexCityButton->getCells().front()->pad(10.0f);
        }
        components::input::onClick(*annexCityButton, [this]() {
            cityView.tryAnnexCity();
            updateAsync();
        });
        if (!canChangeState) {
            components::extensions::disable(*annexCityButton);
        }
        razeCityButtonHolder_->add(annexCityButton);
    } else if (!cityView.isBeingRazed()) {
        auto razeCityButton = components::extensions::toTextButton("Raze city");
        if (!razeCityButton->getCells().empty() && razeCityButton->getCells().front()) {
            razeCityButton->getCells().front()->pad(10.0f);
        }
        components::input::onClick(*razeCityButton, [this]() {
            cityView.trySetRazing(true);
            updateAsync();
        });
        if (!canChangeState || !cityView.canBeDestroyed() || !canAnnex) {
            components::extensions::disable(*razeCityButton);
        }
        razeCityButtonHolder_->add(razeCityButton);
    } else {
        auto stopRazingCityButton = components::extensions::toTextButton("Stop razing city");
        if (!stopRazingCityButton->getCells().empty() && stopRazingCityButton->getCells().front()) {
            stopRazingCityButton->getCells().front()->pad(10.0f);
        }
        components::input::onClick(*stopRazingCityButton, [this]() {
            cityView.trySetRazing(false);
            updateAsync();
        });
        if (!canChangeState) {
            components::extensions::disable(*stopRazingCityButton);
        }
        razeCityButtonHolder_->add(stopRazingCityButton);
    }

    if (isWLTKday_ && !fireworks_) {
        addWltkIcon("OtherIcons/WLTK 2",
                    [](gdx::Image& img) { img.setColor(gdx::Color::FIREBRICK); })
            .padLeft(10.0f);
        addWltkIcon("OtherIcons/WLTK LR", [](gdx::Image& img) {
            img.setColor(gdx::Color::GOLD);
            img.setScale(-img.getScaleX(), img.getScaleY());
            img.setOrigin(wltkIconSize * 0.5f, img.getOriginY());
        });
    }

    razeCityButtonHolder_->pack();
    if (isCrampedPortrait()) {
        // cramped portrait: move raze button down to city picker
        const float centerX = cityPickerTable_->getX() + cityPickerTable_->getWidth() / 2.0f -
                              razeCityButtonHolder_->getWidth() / 2.0f;
        razeCityButtonHolder_->setPosition(
            centerX, cityPickerTable_->getY() + cityPickerTable_->getHeight() + 10.0f);
        // and also re-position the tooltips, which would otherwise be covered
        tileTable_->setPosition(
            stage->getWidth() - posFromEdge,
            razeCityButtonHolder_->getTop() + 10.0f,
            gdx::Align::bottomRight);
        selectedConstructionTable_.widget->setPosition(
            stage->getWidth() - posFromEdge,
            razeCityButtonHolder_->getTop() + 10.0f,
            gdx::Align::bottomRight);
        updateCityStats(); // limit city stats height according to the tooltips
    } else {
        const float centerX =
            isPortrait()
                ? (constructionsTable_->getUpperWidth() +
                   (stage->getWidth() - cityStatsTable_.widget->getWidth() -
                    constructionsTable_->getUpperWidth()) /
                       2.0f)
                : (stage->getWidth() / 2.0f);
        razeCityButtonHolder_->setPosition(centerX, stage->getHeight() - 20.0f, gdx::Align::top);
    }
    stage->addActor(razeCityButtonHolder_);
}

void CityScreen::addTiles() {
    const int viewRange = std::max(cityView.getExpandRange(), cityView.getWorkRange());
    auto tileSetStrings = std::make_shared<components::tilegroups::TileSetStrings>(
        cityView.getRuleset(), getGame().settings);

    const std::vector<view::TileView> exploredTiles =
        cityView.getCenterTile().getExploredTilesInDistance(viewRange);
    for (const view::TileView& tv : exploredTiles) {
        if (!viewingCiv_.hasExplored(tv)) {
            continue;
        }
        view::TileView& stableTile = cityView.gameView().getTile(tv);
        auto tileGroup = std::make_shared<components::tilegroups::CityTileGroup>(
            &cityView, &stableTile, tileSetStrings, false, isSpying);

        components::input::onClick(*tileGroup, [this, tg = tileGroup.get()]() {
            tileGroupOnClick(*tg);
        });
        if (tileGroup->layerMisc) {
            tileGroup->layerMisc->onWorkedIconClick = [this, tg = tileGroup.get()]() {
                tileWorkedIconOnClick(*tg);
                tileGroupOnClick(*tg);
            };
            tileGroup->layerMisc->onWorkedIconDoubleClick = [this, tg = tileGroup.get()]() {
                tileWorkedIconDoubleClick(*tg);
            };
        }
        tileGroups_.push_back(std::move(tileGroup));
    }

    std::unordered_set<const components::tilegroups::CityTileGroup*> tilesToUnwrap;
    const logic::map::HexCoord centerPos = cityView.getCenterTile().position();
    for (const auto& tileGroup : tileGroups_) {
        if (!tileGroup || tileGroup->tileView() == nullptr) {
            continue;
        }
        const logic::map::HexCoord tilePos = tileGroup->tileView()->position();
        const int xDifference = centerPos.x - tilePos.x;
        const int yDifference = centerPos.y - tilePos.y;
        // If difference is bigger than the expansion range, the tileGroup we are looking for is on the other side of the map
        if (xDifference > viewRange || xDifference < -viewRange || yDifference > viewRange ||
            yDifference < -viewRange) {
            // So we want to unwrap its position
            tilesToUnwrap.insert(tileGroup.get());
        }
    }

    auto tileMapGroup = std::make_shared<
        components::tilegroups::TileGroupMap<components::tilegroups::CityTileGroup>>(
        static_cast<components::widgets::ZoomableScrollPane*>(mapScrollPane_.get()),
        tileGroups_,
        false,
        &tilesToUnwrap);
    mapScrollPane_->setActor(tileMapGroup);
    mapScrollPane_->setSize(stage->getWidth(), stage->getHeight());
    stage->addActor(mapScrollPane_);

    mapScrollPane_->layout(); // center scrolling
    mapScrollPane_->setScrollX(mapScrollPane_->getMaxX() * 0.5f);
    mapScrollPane_->setScrollY(mapScrollPane_->getMaxY() * 0.5f);
    mapScrollPane_->updateVisualScroll();
}

components::input::DispatcherVetoer CityScreen::getShortcutDispatcherVetoer() {
    return components::input::KeyShortcutDispatcherVeto::createTileGroupMapDispatcherVetoer();
}

void CityScreen::tileWorkedIconOnClick(components::tilegroups::CityTileGroup& tileGroup) {
    if (!canChangeState || cityView.isPuppet()) {
        return;
    }
    const view::TileView* tv = tileGroup.tileView();
    if (tv == nullptr) {
        return;
    }

    // Cycling as: Not-worked -> Worked -> Not-worked
    if (tileGroup.tileState == components::tilegroups::CityTileState::WORKABLE) {
        if (!tv->providesYield() && cityView.getFreePopulation() > 0) {
            cityView.tryWorkTile(*tv);
            getGame().settings.addCompletedTutorialTask("Reassign worked tiles");
        } else {
            cityView.tryStopWorkingTile(*tv);
        }
        cityView.updateCityStats();
        updateAsync();
    } else if (tileGroup.tileState == components::tilegroups::CityTileState::PURCHASABLE) {
        askToBuyTile(*tv);
    }
}

void CityScreen::askToBuyTile(const view::TileView& selectedTile) {
    // These checks are redundant for the onClick action, but not for the keyboard binding
    if (!canChangeState || !cityView.canBuyTile(selectedTile)) {
        return;
    }
    const int goldCostOfTile = cityView.getGoldCostOfTile(selectedTile);
    if (!cityView.viewingCiv().hasStatToBuy(models::stats::Stat::Gold, goldCostOfTile)) {
        return;
    }

    popups::closeAllPopups(*this);

    const std::string purchasePrompt =
        models::translations::tr("Currently you have [" +
                                 std::to_string(cityView.viewingCiv().gold()) + "] [Gold].") +
        "\n\n" +
        models::translations::tr("Would you like to purchase [Tile] for [" +
                                 std::to_string(goldCostOfTile) + "] [" +
                                 models::stats::StatUtil::character(models::stats::Stat::Gold) +
                                 "]?");

    const view::TileView tileCopy = selectedTile;
    const auto alive = aliveToken_;
    auto confirmPopup = std::make_shared<popups::ConfirmPopup>(
        *this,
        purchasePrompt,
        "Purchase",
        true,
        [this, alive]() {
            if (alive && alive->load()) {
                updateAsync();
            }
        },
        [this, alive, tileCopy]() {
            utils::Concurrency::run([this, alive, tileCopy]() {
                if (!alive || !alive->load()) {
                    return;
                }
                const bool success = cityView.tryBuyTile(tileCopy);
                if (!success) {
                    updateAsync();
                    return;
                }
                utils::Concurrency::runOnGLThread([this, alive]() {
                    if (!alive || !alive->load()) {
                        return;
                    }
                    audio::SoundPlayer::play(models::UncivSound::Coin);
                    // preselect the next tile on city screen rebuild so bulk buying can go faster
                    view::CityView refreshedCity = cityView;
                    std::optional<view::TileView> nextSelected = cityView.chooseNewTileToOwn();
                    getGame().replaceCurrentScreen(
                        [refreshedCity, nextSelected]() -> std::shared_ptr<basescreen::BaseScreen> {
                            return std::make_shared<CityScreen>(
                                refreshedCity, nullptr, nextSelected);
                        });
                });
            });
        });
    confirmPopup->open();
}

void CityScreen::tileWorkedIconDoubleClick(components::tilegroups::CityTileGroup& tileGroup) {
    if (!canChangeState || cityView.isPuppet() ||
        tileGroup.tileState != components::tilegroups::CityTileState::WORKABLE) {
        return;
    }
    const view::TileView* tv = tileGroup.tileView();
    if (tv == nullptr) {
        return;
    }

    // Double-click should lead to locked tiles - both for unworked AND worked tiles
    if (!tv->isWorked()) { // If not worked, try to work it first
        tileWorkedIconOnClick(tileGroup);
    }

    if (tv->isWorked()) {
        cityView.tryLockTile(*tv);
    }

    updateAsync();
}

void CityScreen::tileGroupOnClick(components::tilegroups::CityTileGroup& tileGroup) {
    if (cityView.isPuppet()) {
        return;
    }
    const view::TileView* tileInfo = tileGroup.tileView();
    if (tileInfo == nullptr) {
        return;
    }

    // UniqueType::CreatesOneImprovement support - select tile for improvement
    if (pickTileData.has_value()) {
        const PickTileForImprovementData data = *pickTileData;
        pickTileData.reset();
        if (data.improvement != nullptr && data.building != nullptr &&
            cityView.constructions().canPlaceCreateOneImprovementOn(*data.improvement, *tileInfo)) {
            if (data.isBuying) {
                BuyButtonFactory(*this).askToBuyConstruction(
                    *data.building, data.buyStat, *tileInfo);
            } else {
                cityView.tryAddToQueueWithTile(*data.building, *tileInfo);
            }
        }
        updateAsync();
        return;
    }

    selectTile(*tileInfo);
    updateAsync();
}

bool CityScreen::hasFreeBuilding(const models::ruleset::Building& building) const {
    return cityView.hasFreeBuilding(building);
}

void CityScreen::selectConstructionFromQueue(int index) {
    const std::vector<std::string> queue = cityView.constructions().constructionQueue();
    if (index < 0 || index >= static_cast<int>(queue.size())) {
        return;
    }
    selectConstruction(queue[static_cast<std::size_t>(index)]);
}

void CityScreen::selectConstruction(const std::string& name) {
    selectConstruction(cityView.constructions().getConstruction(name));
}

void CityScreen::selectConstruction(const models::ruleset::IConstruction& newConstruction) {
    selectedConstruction_ = &newConstruction;
    if (const auto* building = dynamic_cast<const models::ruleset::Building*>(&newConstruction);
        building != nullptr && building->hasCreateOneImprovementUnique()) {
        const auto* improvement = cityView.getImprovementToCreate(*building);
        if (improvement == nullptr) {
            selectedQueueEntryTargetTile_.reset();
        } else {
            selectedQueueEntryTargetTile_ =
                cityView.constructions().getTileForImprovement(improvement->name);
        }
    } else {
        selectedQueueEntryTargetTile_.reset();
        pickTileData.reset();
    }
    selectedTile_.reset();
}

void CityScreen::selectTile(std::optional<view::TileView> newTile) {
    selectedConstruction_ = nullptr;
    selectedQueueEntryTargetTile_.reset();
    pickTileData.reset();
    selectedTile_ = std::move(newTile);
}

void CityScreen::clearSelection() {
    selectTile(std::nullopt);
}

void CityScreen::startPickTileForCreatesOneImprovement(const models::ruleset::Building& construction,
                                                       models::stats::Stat stat,
                                                       bool isBuying) {
    const auto* improvement = cityView.getImprovementToCreate(construction);
    if (improvement == nullptr) {
        return;
    }
    pickTileData = PickTileForImprovementData{&construction, improvement, isBuying, stat};
    updateTileGroups();
    popups::ToastPopup::create(
        "Please select a tile for this building's [" + improvement->name + "]", *this);
}

void CityScreen::stopPickTileForCreatesOneImprovement() {
    if (!pickTileData.has_value()) {
        return;
    }
    pickTileData.reset();
    updateTileGroups();
}

void CityScreen::exit() {
    const auto newScreen = getGame().popScreen();
    if (!newScreen) {
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (!gameHooks.asWorldScreen) {
        return;
    }
    const auto worldScreen = gameHooks.asWorldScreen(newScreen);
    if (!worldScreen) {
        return;
    }

    const logic::map::HexCoord cityCoord = view::location(cityView).toHexCoord();
    const auto hooks = currentCityScreenHooks();
    if (hooks.setWorldScreenMapCenter) {
        hooks.setWorldScreenMapCenter(*worldScreen, cityCoord, true);
    } else {
        const auto notifHooks = logic::civilization::NotificationAction::getRuntimeHooks();
        if (notifHooks.setCenterPosition) {
            notifHooks.setCenterPosition(*worldScreen, cityCoord, false);
        }
    }
    if (hooks.selectWorldScreenBottomUnit) {
        hooks.selectWorldScreenBottomUnit(*worldScreen);
    }
}

std::shared_ptr<audio::CityAmbiencePlayer> CityScreen::passOnCityAmbiencePlayer() {
    auto player = std::move(cityAmbiencePlayer_);
    cityAmbiencePlayer_.reset();
    return player;
}

void CityScreen::page(int delta) {
    // Normal order is create new, then dispose old. But CityAmbiencePlayer delegates to a single
    // instance of MusicController, leading to one extra play followed by a stop for the city
    // ambience sounds. To avoid that, we pass our player on and relinquish control.
    const int numCities = static_cast<int>(viewableCities.size());
    if (numCities == 0) {
        return;
    }
    int indexOfCity = -1;
    for (int i = 0; i < numCities; ++i) {
        if (viewableCities[static_cast<std::size_t>(i)] == cityView) {
            indexOfCity = i;
            break;
        }
    }
    if (indexOfCity < 0) {
        indexOfCity = 0;
    }
    const int indexOfNextCity = ((indexOfCity + delta) % numCities + numCities) % numCities;
    const view::CityView nextCity = viewableCities[static_cast<std::size_t>(indexOfNextCity)];
    const float currentZoomScale = mapScrollPane_->getScaleX();
    const auto alive = aliveToken_;

    utils::Concurrency::runOnGLThread([this, alive, nextCity, currentZoomScale]() {
        // Allow touch event to return immediately, avoid ANR
        if (!alive || !alive->load()) {
            return;
        }
        auto passedAmbience = passOnCityAmbiencePlayer();
        getGame().replaceCurrentScreen(
            [nextCity, passedAmbience, currentZoomScale]() -> std::shared_ptr<basescreen::BaseScreen> {
                auto newCityScreen = std::make_shared<CityScreen>(
                    nextCity, nullptr, std::nullopt, passedAmbience);
                newCityScreen->getMapScrollPane().zoom(currentZoomScale); // Retain zoom
                newCityScreen->updateAsync();
                return newCityScreen;
            });
    });
}

std::shared_ptr<basescreen::BaseScreen> CityScreen::recreate() {
    return std::make_shared<CityScreen>(cityView, selectedConstruction_, selectedTile_);
}

void CityScreen::dispose() {
    if (cityAmbiencePlayer_) {
        cityAmbiencePlayer_->dispose();
    }
    if (fireworks_) {
        fireworks_->dispose();
    }
    basescreen::BaseScreen::dispose();
}

void CityScreen::render(float delta) {
    basescreen::BaseScreen::render(delta);
    if (pauseFireworks) {
        return;
    }
    if (fireworks_) {
        fireworks_->render(stage.get(), delta);
    }
}

} // namespace unciv::ui::screens::cityscreen
