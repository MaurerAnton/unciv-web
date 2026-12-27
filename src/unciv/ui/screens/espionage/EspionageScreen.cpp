#include "unciv/ui/screens/espionage/EspionageScreen.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/popups/AnimatedMenuPopup.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::espionage {

namespace {

std::mutex& espionageScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

EspionageScreen::RuntimeHooks& espionageScreenHooksSlot() {
    static EspionageScreen::RuntimeHooks hooks;
    return hooks;
}

gdx::Button::ButtonStyle makeSmallButtonStyle() {
    const components::SmallButtonStyle smallStyle;
    return static_cast<const gdx::Button::ButtonStyle&>(smallStyle);
}

logic::civilization::Civilization* resolveSelectedCivForWorldScreen(
    worldscreen::WorldScreen& ws, UncivGame& game) {
    const EspionageScreen::RuntimeHooks ourHooks = EspionageScreen::getRuntimeHooks();
    if (ourHooks.getWorldScreenSelectedCiv) {
        if (auto* civ = ourHooks.getWorldScreenSelectedCiv(ws)) {
            return civ;
        }
    }
    const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        if (auto* civ = guiHooks.getWorldScreenSelectedCiv(ws)) {
            return civ;
        }
    }
    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenViewingCivId && game.gameInfo) {
        const std::string civId = gameHooks.getWorldScreenViewingCivId(ws);
        if (!civId.empty()) {
            if (auto* civ = game.gameInfo->getCivilizationOrNull(civId)) {
                return civ;
            }
        }
    }
    return nullptr;
}

} // namespace

/**
 * Faithful replacement for LibGDX `SplitPane` (`com.badlogic.gdx.scenes.scene2d.ui.SplitPane`)
 * holding the spy list and location list side-by-side or stacked.
 */
class EspionageScreen::SplitPane : public gdx::Table {
public:
    struct SplitPaneStyle {
        std::shared_ptr<gdx::Drawable> handle;
    };

    SplitPane(std::shared_ptr<gdx::Actor> firstWidget,
              std::shared_ptr<gdx::Actor> secondWidget,
              bool vertical,
              const gdx::Skin& skin)
        : vertical_(vertical) {
        auto handleDrawable = skin.getDrawable("default-horizontal");
        if (!handleDrawable || handleDrawable->getMinWidth() <= 0.0f) {
            auto fallback = std::make_shared<gdx::ColorDrawable>(gdx::Color::DARK_GRAY);
            fallback->setMinWidth(4.0f);
            fallback->setMinHeight(4.0f);
            handleDrawable = fallback;
        } else if (handleDrawable->getMinHeight() <= 0.0f) {
            handleDrawable->setMinHeight(4.0f);
        }
        style_.handle = std::move(handleDrawable);

        handle_ = std::make_shared<gdx::Table>();
        handle_->setBackground(style_.handle);
        addActor(handle_);
        setFirstWidget(std::move(firstWidget));
        setSecondWidget(std::move(secondWidget));
    }

    ~SplitPane() override = default;

    const SplitPaneStyle& getStyle() const noexcept { return style_; }

    void setFirstWidget(std::shared_ptr<gdx::Actor> widget) {
        if (firstWidget_ && firstWidget_ != widget) {
            removeActor(firstWidget_.get());
        }
        firstWidget_ = std::move(widget);
        if (firstWidget_) {
            addActor(firstWidget_);
        }
        invalidate();
    }

    void setSecondWidget(std::shared_ptr<gdx::Actor> widget) {
        if (secondWidget_ && secondWidget_ != widget) {
            removeActor(secondWidget_.get());
        }
        secondWidget_ = std::move(widget);
        if (secondWidget_) {
            addActor(secondWidget_);
        }
        invalidate();
    }

    void setVertical(bool isVertical) {
        if (vertical_ == isVertical) {
            return;
        }
        vertical_ = isVertical;
        invalidate();
    }

    bool isVertical() const noexcept { return vertical_; }

    void setSplitAmount(float amount) {
        splitAmount_ = std::clamp(amount, minSplitAmount_, maxSplitAmount_);
        invalidate();
    }

    float getSplitAmount() const noexcept { return splitAmount_; }

    void setMinSplitAmount(float amount) {
        minSplitAmount_ = amount;
        splitAmount_ = std::clamp(splitAmount_, minSplitAmount_, maxSplitAmount_);
    }

    void setMaxSplitAmount(float amount) {
        maxSplitAmount_ = amount;
        splitAmount_ = std::clamp(splitAmount_, minSplitAmount_, maxSplitAmount_);
    }

    float getMinSplitAmount() const noexcept { return minSplitAmount_; }
    float getMaxSplitAmount() const noexcept { return maxSplitAmount_; }

    float getPrefWidth() const override {
        const float handleWidth = style_.handle ? style_.handle->getMinWidth() : 0.0f;
        const float firstWidth = firstWidget_ ? firstWidget_->getPrefWidth() : 0.0f;
        const float secondWidth = secondWidget_ ? secondWidget_->getPrefWidth() : 0.0f;
        if (vertical_) {
            return std::max(firstWidth, secondWidth);
        }
        return firstWidth + handleWidth + secondWidth;
    }

    float getPrefHeight() const override {
        const float handleHeight = style_.handle ? style_.handle->getMinHeight() : 0.0f;
        const float firstHeight = firstWidget_ ? firstWidget_->getPrefHeight() : 0.0f;
        const float secondHeight = secondWidget_ ? secondWidget_->getPrefHeight() : 0.0f;
        if (vertical_) {
            return firstHeight + handleHeight + secondHeight;
        }
        return std::max(firstHeight, secondHeight);
    }

    void layout() override {
        splitAmount_ = std::clamp(splitAmount_, minSplitAmount_, maxSplitAmount_);
        const float width = getWidth();
        const float height = getHeight();
        if (!vertical_) {
            const float handleWidth = style_.handle ? style_.handle->getMinWidth() : 0.0f;
            const float splitX = width * splitAmount_;
            const float firstWidth = std::max(0.0f, splitX - handleWidth * 0.5f);
            const float secondX = std::min(width, splitX + handleWidth * 0.5f);
            const float secondWidth = std::max(0.0f, width - secondX);
            if (firstWidget_) {
                firstWidget_->setBounds(0.0f, 0.0f, firstWidth, height);
            }
            if (handle_) {
                handle_->setBounds(splitX - handleWidth * 0.5f, 0.0f, handleWidth, height);
            }
            if (secondWidget_) {
                secondWidget_->setBounds(secondX, 0.0f, secondWidth, height);
            }
        } else {
            const float handleHeight = style_.handle ? style_.handle->getMinHeight() : 0.0f;
            const float splitY = height * splitAmount_;
            const float firstHeight = std::max(0.0f, splitY - handleHeight * 0.5f);
            const float secondY = std::min(height, splitY + handleHeight * 0.5f);
            const float secondHeight = std::max(0.0f, height - secondY);
            if (firstWidget_) {
                firstWidget_->setBounds(0.0f, 0.0f, width, firstHeight);
            }
            if (handle_) {
                handle_->setBounds(0.0f, splitY - handleHeight * 0.5f, width, handleHeight);
            }
            if (secondWidget_) {
                secondWidget_->setBounds(0.0f, secondY, width, secondHeight);
            }
        }
        if (firstWidget_) {
            firstWidget_->validate();
        }
        if (secondWidget_) {
            secondWidget_->validate();
        }
        if (handle_) {
            handle_->validate();
        }
    }

private:
    SplitPaneStyle style_;
    std::shared_ptr<gdx::Actor> firstWidget_;
    std::shared_ptr<gdx::Actor> secondWidget_;
    std::shared_ptr<gdx::Table> handle_;
    bool vertical_ = false;
    float splitAmount_ = 0.5f;
    float minSplitAmount_ = 0.0f;
    float maxSplitAmount_ = 1.0f;
};

/**
 * Base action button for moving a spy to a location or staging a coup.
 */
class EspionageScreen::SpyLocationActionButton : public gdx::Button {
public:
    SpyLocationActionButton(EspionageScreen* screen, logic::city::City* location)
        : gdx::Button(makeSmallButtonStyle()),
          screen_(screen),
          location_(location) {
        components::input::onClick(*this, [this]() { clickHandler(); });
        screen_->spyActionButtons_[this] = location_;
        setVisible(false);
    }

    ~SpyLocationActionButton() override = default;

    virtual void setDirection(int align) { (void)align; }

protected:
    virtual void clickHandler() = 0;

    EspionageScreen* screen_ = nullptr;
    logic::city::City* location_ = nullptr;
};

/**
 * Button that moves the currently selected spy to this location.
 */
class EspionageScreen::MoveToLocationButton : public EspionageScreen::SpyLocationActionButton {
public:
    MoveToLocationButton(EspionageScreen* screen, logic::city::City* location)
        : SpyLocationActionButton(screen, location),
          arrow_(images::ImageGetter::getArrowImage(gdx::Align::left)) {
        components::extensions::setSize(*arrow_, 24.0f);
        add(arrow_).size(24.0f);
        arrow_->setOrigin(gdx::Align::center);
        arrow_->setColor(gdx::Color::WHITE);
    }

    ~MoveToLocationButton() override = default;

    void setDirection(int align) override {
        arrow_->setRotation(align == gdx::Align::right ? 0.0f : 180.0f);
        setDisabled(align == gdx::Align::right);
    }

protected:
    void clickHandler() override {
        logic::civilization::diplomacy::DiplomacyManager* diplomacy =
            location_ != nullptr && location_->civ != nullptr
                ? location_->civ->getDiplomacyManager(screen_->civInfo)
                : nullptr;
        if (location_ != nullptr
            && location_->civ != nullptr
            && location_->civ->civName != screen_->civInfo.civName
            && location_->civ->isMajorCiv
            && location_->civ->knows(screen_->civInfo)
            && diplomacy != nullptr
            && diplomacy->hasFlag(
                logic::civilization::diplomacy::DiplomacyFlags::AgreedToNotSendSpies)) {
            // The promise isn't broken when you move the spy - only when they catch you stealing a tech.
            const std::string question = "This may result in breaking your promise to [" +
                                         location_->civ->civName + "]";
            auto popup = std::make_shared<popups::ConfirmPopup>(
                screen_->getStage(),
                question,
                "Move",
                [this]() { move(); });
            popup->open(/*force=*/true);
        } else {
            move();
        }
    }

private:
    void move() {
        if (screen_->selectedSpy_ != nullptr) {
            screen_->selectedSpy_->moveTo(location_);
        }
        screen_->resetSelection();
        screen_->update();
    }

    std::shared_ptr<gdx::Image> arrow_;
};

/**
 * Button that stages a coup (or switches back to counter-intelligence) in a city-state.
 */
class EspionageScreen::CoupButton : public EspionageScreen::SpyLocationActionButton {
public:
    CoupButton(EspionageScreen* screen, logic::city::City* city, bool isCurrentAction)
        : SpyLocationActionButton(screen, city),
          isCurrentAction_(isCurrentAction),
          fist_(images::ImageGetter::getStatIcon("Resistance")) {
        components::extensions::setSize(*fist_, 24.0f);
        add(fist_).size(24.0f);
        fist_->setOrigin(gdx::Align::center);
        fist_->setColor(isCurrentAction_ ? gdx::Color::WHITE : gdx::Color::DARK_GRAY);
    }

    ~CoupButton() override = default;

protected:
    void clickHandler() override {
        models::Spy* spy = screen_->selectedSpy_;
        if (spy == nullptr) {
            return;
        }
        if (!isCurrentAction_) {
            const int percentChance =
                static_cast<int>(spy->getCoupChanceOfSuccess(false) * 100.0f);
            const std::string civName =
                location_ != nullptr && location_->civ != nullptr
                    ? location_->civ->civName
                    : std::string{};
            const std::string question =
                "Do you want to stage a coup in [" + civName + "] with a [" +
                std::to_string(percentChance) + "]% chance of success?";
            auto popup = std::make_shared<popups::ConfirmPopup>(
                screen_->getStage(),
                question,
                "Stage Coup",
                [this, spy]() {
                    spy->setAction(models::SpyAction::Coup, 1);
                    fist_->setColor(gdx::Color::DARK_GRAY);
                    screen_->update();
                });
            popup->open();
        } else {
            spy->setAction(models::SpyAction::CounterIntelligence, 10);
            fist_->setColor(gdx::Color::WHITE);
            screen_->update();
        }
    }

private:
    bool isCurrentAction_ = false;
    std::shared_ptr<gdx::Image> fist_;
};

EspionageScreen::EspionageScreen(
    logic::civilization::Civilization& civInfoRef,
    worldscreen::WorldScreen& worldScreenRef)
    : BaseScreen(),
      civInfo(civInfoRef),
      worldScreen(worldScreenRef),
      spySelectionTable_(std::make_shared<gdx::Table>()),
      spyScrollPane_(std::make_shared<components::widgets::AutoScrollPane>(spySelectionTable_)),
      locationSelectionTable_(std::make_shared<gdx::Table>()),
      locationScrollPane_(
          std::make_shared<components::widgets::AutoScrollPane>(locationSelectionTable_)),
      middlePanes_(std::make_shared<SplitPane>(
          spyScrollPane_,
          locationScrollPane_,
          /*isVertical=*/false,
          BaseScreen::getSkin())) {
    if (UncivGame::isCurrentInitialized()) {
        collator_ = UncivGame::current().settings.getCollatorFromLocale();
    }
    moveButtonWidth_ = std::max(
        components::extensions::toTextButton("Move")->getPrefWidth(),
        components::extensions::toTextButton(Constants::cancel)->getPrefWidth());

    spySelectionTable_->defaults().space(10.0f);
    spySelectionTable_->pad(10.0f).top();
    locationSelectionTable_->defaults().space(5.0f);
    locationSelectionTable_->pad(10.0f).top();

    update();

    middlePanes_->setMinSplitAmount(0.25f);
    middlePanes_->setMaxSplitAmount(0.75f);
    if (BaseScreen::isPortrait()) {
        middlePanes_->setSplitAmount(0.33f);
        middlePanes_->setVertical(true);
        isPortraitScreen_ = true;
    } else {
        middlePanes_->setSplitAmount(getPrefSplitAmount());
        isPortraitScreen_ = false;
    }
    middlePanes_->setFillParent(true);
    stage->addActor(middlePanes_);

    closeButton_ = components::extensions::getCloseButton(
        50.0f,
        std::nullopt,
        std::nullopt,
        gdx::Color::RED,
        [this]() {
            civInfo.cache.updateViewableTiles();
            if (UncivGame* currentGame = resolveGame()) {
                currentGame->popScreen();
            }
        });
    components::input::keyShortcuts(*closeButton_).add(components::input::KeyCharAndCode::BACK);
    positionCloseButton();
    stage->addActor(closeButton_);
    globalShortcuts.add(
        components::input::KeyboardBinding::Civilopedia,
        [this]() { openCivilopedia("Tutorial/Espionage"); });
}

EspionageScreen::~EspionageScreen() = default;

float EspionageScreen::getPrefSplitAmount() const {
    const float handleWidth = middlePanes_ && middlePanes_->getStyle().handle
                                  ? middlePanes_->getStyle().handle->getMinWidth()
                                  : 0.0f;
    const float stageWidth = stage ? stage->getWidth() : 0.0f;
    if (stageWidth <= 0.0f) {
        return 0.5f;
    }
    const float spyWidth = spySelectionTable_ ? spySelectionTable_->getPrefWidth() : 0.0f;
    const float locationWidth =
        locationSelectionTable_ ? locationSelectionTable_->getPrefWidth() : 0.0f;
    const float freeSpace = stageWidth - handleWidth - spyWidth - locationWidth;
    const float x = spyWidth + std::max(freeSpace, handleWidth) / 2.0f;
    return std::clamp(x / stageWidth, 0.3f, 0.7f);
}

void EspionageScreen::positionCloseButton() {
    if (!closeButton_ || !stage) {
        return;
    }
    closeButton_->setPosition(
        stage->getWidth() - 10.0f,
        stage->getHeight() - 10.0f,
        gdx::Align::topRight);
}

// Not using `RecreateOnResize` because this one is fine with resizes, except we want to flip
// SplitPane arrangement for portrait.
void EspionageScreen::resize(int width, int height) {
    BaseScreen::resize(width, height);
    positionCloseButton();
    if (BaseScreen::isPortrait() == isPortraitScreen_) {
        return;
    }
    if (UncivGame* currentGame = resolveGame()) {
        currentGame->replaceCurrentScreen([this]() -> std::shared_ptr<basescreen::BaseScreen> {
            return std::make_shared<EspionageScreen>(civInfo, worldScreen);
        });
    }
}

void EspionageScreen::initSpyHeader() {
    spySelectionTable_->add(components::extensions::toLabel("Spy"));
    spySelectionTable_->add(components::extensions::toLabel("Spy rank"));
    spySelectionTable_->add(); // icon column
    spySelectionTable_->add(components::extensions::toLabel("Location")).left();
    spySelectionTable_->add(components::extensions::toLabel("Action"));
    // button column: No header cell.
    spySelectionTable_->row();
}

void EspionageScreen::initLocationHeader() {
    locationSelectionTable_->add(); // Empty column for location icon
    locationSelectionTable_->add(components::extensions::toLabel("City")).left();
    locationSelectionTable_->add(components::extensions::toLabel("Spy present"));
    // button column: no header cell.
    locationSelectionTable_->row();
}

void EspionageScreen::update() {
    updateSpyList();
    updateLocationList();
}

void EspionageScreen::updateSpyList() {
    spySelectionTable_->clearChildren();
    moveSpyButtons_.clear();
    initSpyHeader();
    // Show spies in insertion order = order of seniority.
    for (const auto& spy : civInfo.espionageManager.spyList) {
        if (spy) {
            addSpyToSelectionTable(*spy);
        }
    }
}

void EspionageScreen::addSpyToSelectionTable(models::Spy& spy) {
    // "Spy" column.
    spySelectionTable_->add(components::extensions::toLabel(
        spy.name(),
        gdx::Color::WHITE,
        Constants::defaultFontSize,
        gdx::Align::left,
        /*hideIcons=*/true));
    // "Rank" column - show effective rank (includes counter-intel building bonuses).
    spySelectionTable_->add(components::extensions::toLabel(spy.getEffectiveRank()));
    // icon column.
    logic::city::City* spyLocation = spy.getCityOrNull();
    spySelectionTable_->add(getIcon(spyLocation)).padRight(5.0f);
    // "Location" column.
    const std::optional<std::string> key =
        spyLocation != nullptr ? std::optional<std::string>(spyLocation->id) : std::nullopt;
    auto label = components::extensions::toLabel(
        spy.getLocationName(),
        gdx::Color::WHITE,
        Constants::defaultFontSize,
        gdx::Align::left,
        /*hideIcons=*/true);
    spySelectionTable_->add(label).left();
    components::input::onActivation(*label, [this, key]() {
        auto it = locationLabels_.find(key);
        if (it != locationLabels_.end() && it->second != nullptr) {
            components::extensions::scrollTo(*locationScrollPane_, *it->second, true);
        }
    });
    // "Action" column.
    const models::SpyAction spyAction = spy.action();
    std::string actionString;
    if (models::SpyActionUtil::showTurns(spyAction)) {
        actionString = "[" + models::SpyActionUtil::displayString(spyAction) + "] " +
                       std::to_string(spy.turnsRemainingForAction()) +
                       components::fonts::Fonts::turnStr;
    } else {
        actionString = models::SpyActionUtil::displayString(spyAction);
    }
    spySelectionTable_->add(components::extensions::toLabel(actionString));

    // Move button column.
    auto moveSpyButton = components::extensions::toTextButton("Move");
    models::Spy* spyPtr = &spy;
    gdx::TextButton* moveSpyButtonPtr = moveSpyButton.get();
    components::input::onClick(*moveSpyButton, [this, moveSpyButtonPtr, spyPtr]() {
        onSpyClicked(moveSpyButtonPtr, *spyPtr);
    });
    components::input::onRightClick(*moveSpyButton, [this, spyPtr]() {
        onSpyRightClicked(*spyPtr);
    });
    if (!canChangeState() || !spy.isAlive() || civInfo.isDefeated()) {
        // Spectators aren't allowed to move the spies of the Civs they are viewing.
        components::extensions::disable(*moveSpyButton);
    } else {
        popups::AnimatedMenuPopup::Helpers::addIndicator(*moveSpyButton, 0.5f);
    }
    spySelectionTable_->add(moveSpyButton).minWidth(moveButtonWidth_).row();
    moveSpyButtons_[spyPtr] = moveSpyButton;
}

void EspionageScreen::updateLocationList() {
    locationSelectionTable_->clearChildren();
    spyActionButtons_.clear();
    locationLabels_.clear();
    initLocationHeader();

    std::vector<logic::city::City*> cities;
    if (civInfo.gameInfo != nullptr) {
        for (logic::city::City* city : civInfo.gameInfo->getCities()) {
            if (city != nullptr && civInfo.hasExplored(city->getCenterTile())) {
                cities.push_back(city);
            }
        }
    }
    std::stable_sort(
        cities.begin(),
        cities.end(),
        [this](const logic::city::City* a, const logic::city::City* b) {
            if (a == b) {
                return false;
            }
            const bool aOther = a->civ != &civInfo;
            const bool bOther = b->civ != &civInfo;
            if (aOther != bOther) {
                return !aOther;
            }
            const bool aCityState = a->civ != nullptr && a->civ->isCityState;
            const bool bCityState = b->civ != nullptr && b->civ->isCityState;
            if (aCityState != bCityState) {
                return !aCityState;
            }
            const std::string aCivName =
                a->civ != nullptr ? models::translations::tr(a->civ->civName, /*hideIcons=*/true)
                                  : std::string{};
            const std::string bCivName =
                b->civ != nullptr ? models::translations::tr(b->civ->civName, /*hideIcons=*/true)
                                  : std::string{};
            const int civCompare = collator_.compare(aCivName, bCivName);
            if (civCompare != 0) {
                return civCompare < 0;
            }
            const std::string aName = models::translations::tr(a->name, /*hideIcons=*/true);
            const std::string bName = models::translations::tr(b->name, /*hideIcons=*/true);
            return collator_.compare(aName, bName) < 0;
        });

    // First add the hideout to the table, then all cities.
    addLocationToSelectionTable(nullptr);
    for (logic::city::City* city : cities) {
        addLocationToSelectionTable(city);
    }
}

void EspionageScreen::addLocationToSelectionTable(logic::city::City* location) {
    locationSelectionTable_->add(getIcon(location)).padLeft(20.0f).padRight(10.0f);
    const std::optional<std::string> key =
        location != nullptr ? std::optional<std::string>(location->id) : std::nullopt;
    auto label = components::extensions::toLabel(
        getLocationName(location),
        gdx::Color::WHITE,
        Constants::defaultFontSize,
        gdx::Align::left,
        /*hideIcons=*/true);
    locationLabels_[key] = label.get();
    if (location != nullptr) {
        components::input::onClick(*label, [this, location]() {
            // If a detour to this screen (i.e. not directly from worldScreen) is made possible,
            // use resetToWorldScreen instead.
            if (UncivGame* currentGame = getWorldScreenGame()) {
                currentGame->popScreen();
            }
            setMapCenterPosition(location->location.toHexCoord());
        });
    }
    locationSelectionTable_->add(label).left();
    const std::vector<models::Spy*> spies = getSpies(location);
    locationSelectionTable_->add(getSpyIcons(spies));

    models::Spy* firstSpy = spies.empty() ? nullptr : spies.front();
    if (location != nullptr
        && location->civ != nullptr
        && location->civ->isCityState
        && firstSpy != nullptr
        && firstSpy->canDoCoup()) {
        auto coupButton = std::make_shared<CoupButton>(
            this,
            location,
            firstSpy->action() == models::SpyAction::Coup);
        locationSelectionTable_->add(coupButton);
    } else {
        auto moveSpyHereButton = std::make_shared<MoveToLocationButton>(this, location);
        locationSelectionTable_->add(moveSpyHereButton);
    }
    locationSelectionTable_->row();
}

std::shared_ptr<gdx::Table> EspionageScreen::getSpyIcon(models::Spy& spy) {
    auto spyIconTable = std::make_shared<gdx::Table>();
    auto spyImage = images::ImageGetter::getImage("OtherIcons/Spy_White");
    spyImage->setColor(gdx::Color::WHITE);
    spyIconTable->add(spyImage).size(30.0f);

    const auto getColor = [](int rank) -> gdx::Color {
        if (rank == 1) {
            return gdx::Color::BROWN;
        }
        if (rank == 2) {
            return gdx::Color::LIGHT_GRAY;
        }
        return gdx::Color::GOLD;
    };

    const int displayRank = spy.getEffectiveRank();

    // If we have 10 or more ranks, display them with a bigger star.
    if (displayRank >= 10) {
        auto star = images::ImageGetter::getImage("OtherIcons/Star");
        star->setColor(getColor(displayRank / 10));
        spyIconTable->add(star).size(20.0f).pad(3.0f);
    }

    const gdx::Color color = getColor(displayRank);
    auto starTable = std::make_shared<gdx::Table>();
    // Create a grid of up to 9 stars.
    const int starCount = displayRank % 10;
    for (int i = 0; i < starCount; ++i) {
        auto star = images::ImageGetter::getImage("OtherIcons/Star");
        star->setColor(color);
        starTable->add(star).size(8.0f).pad(1.0f);
        if (i % 3 == 2) {
            starTable->row();
        }
    }
    spyIconTable->add(starTable).center().padLeft(-4.0f);

    // Spectators aren't allowed to move the spies of the Civs they are viewing.
    if (canChangeState() && spy.isAlive() && !civInfo.isDefeated()) {
        models::Spy* spyPtr = &spy;
        components::input::onClick(*spyIconTable, [this, spyPtr]() {
            auto it = moveSpyButtons_.find(spyPtr);
            if (it != moveSpyButtons_.end() && it->second) {
                onSpyClicked(it->second.get(), *spyPtr);
            }
        });
        components::input::onRightClick(*spyIconTable, [this, spyPtr]() {
            onSpyRightClicked(*spyPtr);
        });
    }
    return spyIconTable;
}

std::shared_ptr<gdx::Table> EspionageScreen::getSpyIcons(
    const std::vector<models::Spy*>& spies) {
    auto table = std::make_shared<gdx::Table>();
    gdx::Cell& defaults = table->defaults();
    defaults.spaceTop_ = 0.0f;
    defaults.spaceLeft_ = 2.0f;
    defaults.spaceBottom_ = 0.0f;
    defaults.spaceRight_ = 2.0f;
    for (models::Spy* spy : spies) {
        if (spy != nullptr) {
            table->add(getSpyIcon(*spy));
        }
    }
    return table;
}

std::string EspionageScreen::getLocationName(const logic::city::City* location) const {
    return location != nullptr ? location->name : std::string(Constants::spyHideout);
}

std::vector<models::Spy*> EspionageScreen::getSpies(
    const logic::city::City* location) const {
    if (location == nullptr) {
        return civInfo.espionageManager.getIdleSpies();
    }
    return civInfo.espionageManager.getSpiesInCity(*location);
}

std::shared_ptr<gdx::Actor> EspionageScreen::getIcon(
    const logic::city::City* location) const {
    if (location == nullptr) {
        auto hideout = images::ImageGetter::getImage("OtherIcons/Hideout");
        components::extensions::setSize(*hideout, 33.0f);
        return hideout;
    }
    auto icon = images::ImageGetter::getNationPortrait(location->civ->nation(), 30.0f);
    if (location->isCapital() && !location->civ->isCityState) {
        components::extensions::addCapitalIndicator(*icon);
    }
    return icon;
}

void EspionageScreen::onSpyClicked(gdx::TextButton* moveSpyButton, models::Spy& spy) {
    if (moveSpyButton == nullptr) {
        return;
    }
    if (selectedSpyButton_.get() == moveSpyButton) {
        resetSelection();
        return;
    }
    resetSelection();
    for (const auto& [spyKey, button] : moveSpyButtons_) {
        if (button && button.get() == moveSpyButton) {
            selectedSpyButton_ = button;
            break;
        }
    }
    selectedSpy_ = &spy;
    if (selectedSpyButton_) {
        selectedSpyButton_->getLabel()->setText(models::translations::tr(Constants::cancel));
    }
    const logic::city::City* spyLocation = spy.getCityOrNull();
    for (const auto& [button, location] : spyActionButtons_) {
        if (button == nullptr) {
            continue;
        }
        if (location == spyLocation) {
            button->setVisible(true);
            button->setDirection(gdx::Align::right);
        } else {
            button->setVisible(location == nullptr || !location->espionage.hasSpyOf(civInfo));
            button->setDirection(gdx::Align::left);
        }
    }
}

void EspionageScreen::onSpyRightClicked(models::Spy& spy) {
    selectSpyInWorldScreen(spy);
    if (UncivGame* currentGame = getWorldScreenGame()) {
        currentGame->popScreen();
    }
    setWorldScreenShouldUpdate(true);
}

void EspionageScreen::resetSelection() {
    selectedSpy_ = nullptr;
    if (selectedSpyButton_) {
        selectedSpyButton_->getLabel()->setText(models::translations::tr("Move"));
    }
    selectedSpyButton_.reset();
    for (const auto& [button, location] : spyActionButtons_) {
        (void)location;
        if (button != nullptr) {
            button->setVisible(false);
        }
    }
}

bool EspionageScreen::canChangeState() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.canChangeState) {
        return hooks.canChangeState(worldScreen);
    }
    const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return civInfo.isCurrentPlayer() && !civInfo.isSpectator;
}

UncivGame* EspionageScreen::getWorldScreenGame() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getWorldScreenGame) {
        return hooks.getWorldScreenGame(worldScreen);
    }
    if (UncivGame* currentGame = resolveGame()) {
        return currentGame;
    }
    return UncivGame::currentOrNull();
}

void EspionageScreen::setMapCenterPosition(const logic::map::HexCoord& centerPosition) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setMapCenterPosition) {
        hooks.setMapCenterPosition(worldScreen, centerPosition);
        return;
    }
    const logic::civilization::NotificationAction::RuntimeHooks notificationHooks =
        logic::civilization::NotificationAction::getRuntimeHooks();
    if (notificationHooks.setCenterPosition) {
        notificationHooks.setCenterPosition(worldScreen, centerPosition, /*selectUnit=*/true);
    }
}

void EspionageScreen::selectSpyInWorldScreen(models::Spy& spy) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.selectSpy) {
        hooks.selectSpy(worldScreen, spy);
    }
}

void EspionageScreen::setWorldScreenShouldUpdate(bool shouldUpdate) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(worldScreen, shouldUpdate);
        return;
    }
    const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, shouldUpdate);
        return;
    }
    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, shouldUpdate);
    }
}

void EspionageScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto notificationHooks = logic::civilization::NotificationAction::getRuntimeHooks();
    if (!notificationHooks.openEspionageScreen) {
        notificationHooks.openEspionageScreen = [](worldscreen::WorldScreen& ws) {
            UncivGame* currentGame = UncivGame::currentOrNull();
            if (currentGame == nullptr) {
                return;
            }
            logic::civilization::Civilization* selectedCiv =
                resolveSelectedCivForWorldScreen(ws, *currentGame);
            if (selectedCiv == nullptr) {
                return;
            }
            std::shared_ptr<worldscreen::WorldScreen> wsShared = currentGame->worldScreen();
            worldscreen::WorldScreen* wsPtr = wsShared ? wsShared.get() : &ws;
            currentGame->pushScreen(
                [selectedCiv, wsShared = std::move(wsShared), wsPtr]()
                    -> std::shared_ptr<basescreen::BaseScreen> {
                    return std::make_shared<EspionageScreen>(*selectedCiv, *wsPtr);
                });
        };
    }
    logic::civilization::NotificationAction::setRuntimeHooks(std::move(notificationHooks));
}

void EspionageScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(espionageScreenHooksMutex());
    espionageScreenHooksSlot() = std::move(hooks);
}

EspionageScreen::RuntimeHooks EspionageScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(espionageScreenHooksMutex());
    return espionageScreenHooksSlot();
}

void EspionageScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(espionageScreenHooksMutex());
    espionageScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::espionage
