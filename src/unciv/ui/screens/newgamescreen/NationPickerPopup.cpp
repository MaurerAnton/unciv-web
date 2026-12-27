#include "unciv/ui/screens/newgamescreen/NationPickerPopup.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/InputDisabling.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& nationPickerHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NationPickerPopup::RuntimeHooks& nationPickerHooksSlot() {
    static NationPickerPopup::RuntimeHooks hooks;
    return hooks;
}

NationPickerPopup::RuntimeHooks currentNationPickerHooks() {
    std::lock_guard<std::mutex> lock(nationPickerHooksMutex());
    return nationPickerHooksSlot();
}

const models::skins::SkinStrings& resolveSkinStrings(const NationPickerPopup::RuntimeHooks& hooks) {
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

models::metadata::LocaleCollator resolveCollator() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.getCollatorFromLocale();
    }
    return models::metadata::LocaleCollator(models::metadata::Locale::getDefault());
}

std::shared_ptr<gdx::Table> createFallbackNationTable(
    const models::ruleset::nation::Nation& nation,
    float width,
    float minHeight,
    const models::ruleset::Ruleset* ruleset,
    const models::skins::SkinStrings& skinStrings) {
    auto table = std::make_shared<gdx::Table>();
    auto innerTable = std::make_shared<gdx::Table>();

    const gdx::Color innerColor = nation.getInnerColor().cpy();
    const gdx::Color outerColor = nation.getOuterColor().cpy();
    const gdx::Color textBackgroundColor(0x002042FFu);
    constexpr float borderWidth = 5.0f;
    constexpr float totalPadding = 10.0f + 4.0f * borderWidth;
    const float internalWidth = width - totalPadding;

    auto titleTable = std::make_shared<gdx::Table>();
    titleTable->setBackground(
        skinStrings.getUiBackground("NewGameScreen/NationTable/Title", std::nullopt, outerColor));
    auto nationIndicator = images::ImageGetter::getNationPortrait(nation, 50.0f);
    titleTable->add(std::move(nationIndicator)).pad(10.0f).padLeft(0.0f);

    const std::string titleText =
        (ruleset == nullptr || nation.name == Constants::random ||
         nation.name == Constants::spectator)
            ? nation.name
            : nation.getLeaderDisplayName();
    const float leaderDisplayNameMaxWidth = internalWidth - 70.0f;
    auto leaderLabel = std::make_shared<components::widgets::WrappableLabel>(
        titleText, leaderDisplayNameMaxWidth, innerColor, Constants::headingFontSize,
        /*hideIcons=*/true);
    if (leaderLabel->getPrefWidth() > leaderDisplayNameMaxWidth - 2.0f) {
        leaderLabel->setWrap(true);
        titleTable->add(std::move(leaderLabel)).width(leaderDisplayNameMaxWidth);
    } else {
        components::extensions::pad(
            titleTable->add(std::move(leaderLabel)).align(gdx::Align::center), 10.0f, 0.0f);
    }

    innerTable->add(titleTable).growX().fillY().row();

    if (ruleset != nullptr) {
        titleTable->pad(0.0f, 0.0f, borderWidth, 0.0f);
        innerTable->setBackground(skinStrings.getUiBackground(
            "NewGameScreen/NationTable/RightInnerTable", std::nullopt, textBackgroundColor));
        if (!nation.uniqueName.empty() || !nation.uniqueText.empty()) {
            const std::string summary =
                nation.uniqueName.empty()
                    ? nation.uniqueText
                    : (nation.uniqueName + ": " + nation.uniqueText);
            auto summaryLabel = std::make_shared<components::widgets::WrappableLabel>(
                summary, internalWidth);
            summaryLabel->setWrap(true);
            innerTable->add(std::move(summaryLabel)).width(internalWidth).pad(10.0f).row();
        }
        auto borderTable = std::make_shared<gdx::Table>();
        borderTable->setBackground(skinStrings.getUiBackground(
            "NewGameScreen/NationTable/BorderTable", std::nullopt, outerColor));
        borderTable->add(innerTable).pad(borderWidth).grow();
        table->add(std::move(borderTable))
            .pad(borderWidth)
            .width(width)
            .minHeight(minHeight - totalPadding);
    } else {
        table->add(innerTable).width(width).minHeight(minHeight - totalPadding);
    }

    table->setTouchable(gdx::Touchable::enabled);
    table->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/NationTable/Background", std::nullopt, innerColor));
    return table;
}

} // namespace

// --- NationPickerPopup::NationIconContainer ---

NationPickerPopup::NationIconContainer::NationIconContainer(std::shared_ptr<gdx::Actor> actor)
    : gdx::Container(std::move(actor)) {}

void NationPickerPopup::NationIconContainer::setBackground(
    std::shared_ptr<gdx::Drawable> background) {
    background_ = std::move(background);
    invalidateHierarchy();
}

void NationPickerPopup::NationIconContainer::layout() {
    auto child = getActor();
    if (!child) {
        return;
    }
    const float childW = child->getPrefWidth();
    const float childH = child->getPrefHeight();
    float x = (getWidth() - childW) * 0.5f;
    float y = (getHeight() - childH) * 0.5f;
    if ((align_ & gdx::Align::left) != 0) {
        x = 0.0f;
    } else if ((align_ & gdx::Align::right) != 0) {
        x = getWidth() - childW;
    }
    if ((align_ & gdx::Align::bottom) != 0) {
        y = 0.0f;
    } else if ((align_ & gdx::Align::top) != 0) {
        y = getHeight() - childH;
    }
    if (round_) {
        x = std::round(x);
        y = std::round(y);
    }
    child->setBounds(x, y, childW, childH);
    child->validate();
}

void NationPickerPopup::NationIconContainer::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    validate();
    if (!isVisible()) {
        return;
    }
    if (background_) {
        gdx::Color tinted = getColor();
        tinted.a *= parentAlpha;
        if (auto trd = std::dynamic_pointer_cast<gdx::TextureRegionDrawable>(background_)) {
            auto tintedDrawable = trd->tint(tinted);
            tintedDrawable->draw(batch, getX(), getY(), getWidth(), getHeight());
        } else if (auto npd = std::dynamic_pointer_cast<gdx::NinePatchDrawable>(background_)) {
            auto tintedDrawable = npd->tint(tinted);
            tintedDrawable->draw(batch, getX(), getY(), getWidth(), getHeight());
        } else {
            batch.setColor(tinted);
            background_->draw(batch, getX(), getY(), getWidth(), getHeight());
        }
    }
    // Keep child drawn with parentAlpha without being tinted by the background highlight color
    if (auto child = getActor(); child && child->isVisible()) {
        child->draw(batch, parentAlpha);
    }
}

// --- NationPickerPopup::NationIterationElement ---

NationPickerPopup::NationIterationElement::NationIterationElement(
    models::ruleset::nation::Nation n)
    : nation(std::move(n)),
      translatedName(models::translations::tr(nation.name, /*hideIcons=*/true)) {}

// --- NationPickerPopup::HighlightAction ---

NationPickerPopup::HighlightAction::HighlightAction(const SelectInfo& selectInfo)
    : components::TemporalAction(1.5f),
      innerColor_(selectInfo.nation.getInnerColor().cpy()),
      outerColor_(selectInfo.nation.getOuterColor().cpy()),
      widget_(selectInfo.widget),
      tempColor_() {}

void NationPickerPopup::HighlightAction::begin() {
    auto circle = images::ImageGetter::getCircleDrawable();
    if (circle) {
        circle->setMinWidth(iconViewCellSize);
        circle->setMinHeight(iconViewCellSize);
    }
    if (widget_) {
        widget_->setBackground(std::move(circle));
    }
}

void NationPickerPopup::HighlightAction::update(float percent) {
    const double t =
        (1.0 - std::cos(static_cast<double>(percent) *
                        static_cast<double>(gdx::MathUtils::PI) * 2.0)) /
        2.0;
    tempColor_.set(outerColor_).lerp(innerColor_, static_cast<float>(t));
    if (widget_) {
        widget_->setColor(tempColor_); // Only affects background
    }
}

void NationPickerPopup::HighlightAction::end() {
    restart();
}

// --- NationPickerPopup static helpers ---

void NationPickerPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(nationPickerHooksMutex());
    nationPickerHooksSlot() = std::move(hooks);
}

NationPickerPopup::RuntimeHooks NationPickerPopup::getRuntimeHooks() {
    return currentNationPickerHooks();
}

void NationPickerPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nationPickerHooksMutex());
    nationPickerHooksSlot() = RuntimeHooks{};
}

gdx::Color NationPickerPopup::buttonsBackColor() {
    gdx::Color c = images::ImageGetter::charcoal().cpy();
    c.a = 0.67f;
    return c;
}

std::shared_ptr<gdx::Group> NationPickerPopup::makeImageButton(const std::string& imagePath,
                                                               const gdx::Color& overColor) {
    return components::extensions::toImageButton(
        imagePath, buttonsIconSize, buttonsCircleSize, buttonsBackColor(), overColor);
}

float NationPickerPopup::computeFirstRowHeight(const gdx::Table& table) {
    float rowH = 0.0f;
    for (const auto& cell : table.getCells()) {
        if (!cell) {
            continue;
        }
        const float ch = cell->height_.value_or(cell->actor ? cell->actor->getPrefHeight() : 0.0f);
        rowH = std::max(rowH, ch + cell->padTop_ + cell->padBottom_);
        if (cell->endRow_) {
            break;
        }
    }
    return rowH;
}

// --- NationPickerPopup constructors ---

NationPickerPopup::NationPickerPopup(PlayerPickerTable& playerPicker,
                                     models::metadata::Player& player,
                                     bool noRandom)
    : gdx::Table(),
      playerPicker_(&playerPicker),
      player_(&player),
      noRandom_(noRandom),
      nationListTable_(std::make_shared<gdx::Table>()),
      nationListScroll_(std::make_shared<components::widgets::AutoScrollPane>(nationListTable_)),
      nationDetailsTable_(std::make_shared<gdx::Table>()),
      nationDetailsScroll_(
          std::make_shared<components::widgets::AutoScrollPane>(nationDetailsTable_)) {
    const RuntimeHooks hooks = currentNationPickerHooks();
    if (hooks.getPreviousScreen) {
        previousScreen_ = hooks.getPreviousScreen(*playerPicker_);
    }
    if (previousScreen_ != nullptr) {
        ruleset_ = &previousScreen_->getRuleset();
        stageToShowOn_ = &previousScreen_->getStage();
    }
    if (hooks.getCivBlocksWidth) {
        civBlocksWidth_ = hooks.getCivBlocksWidth(*playerPicker_);
    } else if (stageToShowOn_ != nullptr) {
        civBlocksWidth_ = stageToShowOn_->getWidth() / 3.0f - 5.0f;
    } else {
        civBlocksWidth_ = 400.0f;
    }
    initialize();
}

NationPickerPopup::NationPickerPopup(
    IPreviousScreen& previousScreen,
    models::metadata::Player& player,
    bool noRandom,
    float civBlocksWidth,
    std::function<std::vector<models::ruleset::nation::Nation>(const std::optional<std::string>&)>
        availableCivsProvider,
    std::function<void()> onUpdatePlayerPicker)
    : gdx::Table(),
      previousScreen_(&previousScreen),
      ruleset_(&previousScreen.getRuleset()),
      player_(&player),
      noRandom_(noRandom),
      availableCivsProvider_(std::move(availableCivsProvider)),
      onUpdatePlayerPicker_(std::move(onUpdatePlayerPicker)),
      stageToShowOn_(&previousScreen.getStage()),
      civBlocksWidth_(civBlocksWidth),
      nationListTable_(std::make_shared<gdx::Table>()),
      nationListScroll_(std::make_shared<components::widgets::AutoScrollPane>(nationListTable_)),
      nationDetailsTable_(std::make_shared<gdx::Table>()),
      nationDetailsScroll_(
          std::make_shared<components::widgets::AutoScrollPane>(nationDetailsTable_)) {
    initialize();
}

std::shared_ptr<NationPickerPopup> NationPickerPopup::create(PlayerPickerTable& playerPicker,
                                                             models::metadata::Player& player,
                                                             bool noRandom) {
    return std::make_shared<NationPickerPopup>(playerPicker, player, noRandom);
}

void NationPickerPopup::initialize() {
    if (UncivGame::isCurrentInitialized()) {
        settings_ = &GUI::getSettings();
        listMode_ = settings_->nationPickerListMode;
    }

    const float stageW = (stageToShowOn_ != nullptr) ? stageToShowOn_->getWidth() : 1280.0f;
    const float stageH = (stageToShowOn_ != nullptr) ? stageToShowOn_->getHeight() : 720.0f;
    maxPopupWidth_ = stageW * 0.9f;
    maxPopupHeight_ = stageH * 0.9f;

    const bool narrower = (stageToShowOn_ != nullptr) &&
                          components::extensions::isNarrowerThan4to3(*stageToShowOn_);
    partHeight_ = stageH * (narrower ? 0.45f : 0.8f);

    buildPopupShell();

    nationListScroll_->setOverscroll(false, false);
    // +10, because the nation table has a 5f pad, for a total of +10f
    innerTable_->add(nationListScroll_).size(civBlocksWidth_ + 10.0f, partHeight_);
    if (narrower) {
        innerTable_->row();
    }
    nationDetailsScroll_->setOverscroll(false, false);
    innerTable_->add(nationDetailsScroll_).size(civBlocksWidth_ + 10.0f, partHeight_);

    updateNationListTable();

    clickBehindToClose_ = true;
    addActionIcons();

    nationDetailsTable_->setTouchable(gdx::Touchable::enabled);
    components::input::onClick(*nationDetailsTable_, [this]() { returnSelected(); });
}

void NationPickerPopup::buildPopupShell() {
    setName("NationPickerPopup");

    const RuntimeHooks hooks = currentNationPickerHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);

    gdx::Color overlayTint = gdx::Color::GRAY.cpy();
    overlayTint.a = 0.5f;
    setBackground(skinStrings.getUiBackground("General/Popup/Background", std::nullopt, overlayTint));

    // Scrollability::None layout: innerTable is both topTable and bottomTable
    innerTable_ = std::make_shared<gdx::Table>();
    innerTable_->setBackground(skinStrings.getUiBackground(
        "General/Popup/InnerTable",
        std::nullopt,
        components::extensions::darken(skinStrings.skinConfig.baseColor, 0.5f)));
    innerTable_->setTouchable(gdx::Touchable::enabled);
    innerTable_->pad(20.0f);
    innerTable_->defaults().pad(5.0f);

    gdx::Table::add(innerTable_).maxWidth(maxPopupWidth_).maxHeight(maxPopupHeight_);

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

void NationPickerPopup::toggleListMode(
    std::optional<models::metadata::GameSettings::NationPickerListMode> newMode) {
    using Mode = models::metadata::GameSettings::NationPickerListMode;
    if (newMode.has_value()) {
        listMode_ = *newMode;
    } else {
        listMode_ = (listMode_ == Mode::Icons) ? Mode::List : Mode::Icons;
    }
    if (settings_ != nullptr) {
        settings_->nationPickerListMode = listMode_;
    }
    updateNationListTable();
    nationListScroll_->updateVisualScroll();
}

void NationPickerPopup::addActionIcons() {
    // Despite being a Popup we use our own buttons - floating circular ones
    auto closeButton = components::extensions::getCloseButton(
        buttonsCircleSize, buttonsIconSize, buttonsBackColor(), gdx::Color::FIREBRICK,
        [this]() { close(); });
    closeButton->setPosition(buttonsOffsetFromEdge, buttonsOffsetFromEdge, gdx::Align::bottomLeft);
    innerTable_->addActor(std::move(closeButton));

    auto okButton = makeImageButton("OtherIcons/Checkmark", gdx::Color::LIME);
    components::input::onActivation(*okButton, [this]() { returnSelected(); });
    components::input::keyShortcuts(*okButton).add(components::input::KeyCharAndCode::RETURN);
    okButton->setPosition(
        innerTable_->getWidth() - buttonsOffsetFromEdge,
        buttonsOffsetFromEdge,
        gdx::Align::bottomRight);
    innerTable_->addActor(std::move(okButton));

    auto switchViewButton = makeImageButton("OtherIcons/NationSwap", gdx::Color::ROYAL);
    components::input::onActivation(*switchViewButton, [this]() { toggleListMode(); });
    // No keyboard support yet - file manager conventions: Ctrl-1 Icons, Ctrl-2 List
    switchViewButton->setPosition(
        2.0f * buttonsOffsetFromEdge + buttonsCircleSize,
        buttonsOffsetFromEdge,
        gdx::Align::bottomLeft);
    innerTable_->addActor(std::move(switchViewButton));
}

void NationPickerPopup::returnSelected() {
    auto selfGuard = weak_from_this().lock();
    if (!selection_) {
        return;
    }
    const models::ruleset::nation::Nation& selectedNation = selection_->nation;

    if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController) {
        UncivGame::current().musicController->chooseTrack(
            selectedNation.name,
            audio::MusicMood::themeOrPeaceList(),
            audio::MusicTrackChooserFlagsUtil::setSelectNation());
    }

    if (player_ != nullptr) {
        player_->chosenCiv = selectedNation.name;
        player_->chosenNation = std::make_shared<models::ruleset::nation::Nation>(selectedNation);
    }

    close();

    const RuntimeHooks hooks = currentNationPickerHooks();
    if (playerPicker_ != nullptr && hooks.updatePlayerPicker) {
        hooks.updatePlayerPicker(*playerPicker_);
    } else if (onUpdatePlayerPicker_) {
        onUpdatePlayerPicker_();
    }
}

void NationPickerPopup::updateNationListTable() {
    nationListTable_->clearChildren();
    nationListTable_->clearActions();
    nationListTable_->clearListeners();
    keySelectMap_.clear();
    components::input::keyShortcuts(*nationListTable_).clear();

    const RuntimeHooks hooks = currentNationPickerHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);

    using Mode = models::metadata::GameSettings::NationPickerListMode;
    // In List mode, NationTable blocks carry 5f horizontal padding; Icon mode uses tinted background
    if (listMode_ == Mode::List) {
        nationListTable_->setBackground(nullptr);
        nationListTable_->defaults().space(0.0f);
        nationListTable_->pad(0.0f);
    } else {
        gdx::Color bgTint = gdx::Color::DARK_GRAY.cpy();
        bgTint.a = 0.75f;
        nationListTable_->setBackground(skinStrings.getUiBackground(
            "NewGameScreen/NationTable/Background", std::nullopt, bgTint));
        nationListTable_->defaults().space(iconViewSpacing);
        nationListTable_->pad(iconViewPadTop, iconViewPadHorz, iconViewPadBottom, iconViewPadHorz);
    }

    float currentX = 0.0f;
    float currentY = 0.0f;

    auto getListModeNationActor = [&](const NationIterationElement& element)
        -> std::pair<std::shared_ptr<gdx::WidgetGroup>, std::shared_ptr<SelectInfo>> {
        auto currentSelectInfo = std::make_shared<SelectInfo>(SelectInfo{element.nation, currentY, nullptr});
        std::shared_ptr<gdx::Table> nationTable;
        if (hooks.createNationTable) {
            nationTable = hooks.createNationTable(element.nation, civBlocksWidth_, 0.0f, nullptr);
        } else {
            nationTable = createFallbackNationTable(
                element.nation, civBlocksWidth_, 0.0f, nullptr, skinStrings);
        }
        gdx::Cell& cell = nationListTable_->add(nationTable);
        const float cellPrefH =
            cell.height_.value_or(cell.actor ? cell.actor->getPrefHeight() : 0.0f);
        currentY += cell.padBottom_ + cellPrefH + cell.padTop_;
        cell.row();
        return {std::move(nationTable), std::move(currentSelectInfo)};
    };

    auto getIconsModeNationActor = [&](const NationIterationElement& element)
        -> std::pair<std::shared_ptr<gdx::WidgetGroup>, std::shared_ptr<SelectInfo>> {
        auto nationIcon = images::ImageGetter::getNationPortrait(element.nation, iconViewIconSize);
        components::UncivTooltipBase::addTooltip(
            *nationIcon,
            element.translatedName,
            26.0f,
            /*always=*/false,
            gdx::Align::topRight,
            gdx::Align::center,
            /*hideIcons=*/true);
        auto nationGroup = std::make_shared<NationIconContainer>(std::move(nationIcon));
        nationGroup->setTransform(false);
        nationGroup->setTouchable(gdx::Touchable::enabled);
        nationGroup->setRound(false);
        nationGroup->center();

        auto currentSelectInfo =
            std::make_shared<SelectInfo>(SelectInfo{element.nation, currentY, nationGroup});
        if (currentX + iconViewCellSize > civBlocksWidth_) {
            nationListTable_->row();
            currentX = 0.0f;
            currentY += iconViewCellSize;
        }
        nationListTable_->add(nationGroup).size(iconViewCellSize);
        currentX += iconViewCellSize + iconViewSpacing;
        return {std::move(nationGroup), std::move(currentSelectInfo)};
    };

    selection_.reset();
    std::shared_ptr<SelectInfo> initialSelectInfo;

    for (const NationIterationElement& element : getSortedNations()) {
        auto [nationActor, currentSelectInfo] =
            (listMode_ == Mode::Icons)
                ? getIconsModeNationActor(element)
                : getListModeNationActor(element);

        components::input::onClick(*nationActor, [this, currentSelectInfo]() {
            components::InputDisabling::withInputDisabled([this, &currentSelectInfo]() {
                highlightNation(currentSelectInfo);
            });
        });
        components::input::onDoubleClick(*nationActor, [this, currentSelectInfo]() {
            selection_ = currentSelectInfo;
            returnSelected();
        });

        if (player_ != nullptr && player_->chosenCiv == element.nation.name) {
            initialSelectInfo = currentSelectInfo;
        }

        // Keyboard: first letter of each word - "The Ottomans" gets T and O
        gdx::OrderedSet<char> keys;
        for (const std::string& word : gdx::str::split(element.translatedName, ' ')) {
            if (!word.empty()) {
                keys.insert(word[0]);
            }
        }
        for (char key : keys) {
            auto it = keySelectMap_.find(key);
            if (it != keySelectMap_.end()) {
                it->second.push_back(currentSelectInfo);
            } else {
                keySelectMap_[key] = {currentSelectInfo};
                components::input::keyShortcuts(*nationListTable_)
                    .add(key, [this, key]() { onKeyPress(key); });
            }
        }
    }

    nationListScroll_->layout();
    innerTable_->pack();
    pack();
    if (initialSelectInfo) {
        highlightNation(initialSelectInfo);
    }
}

std::vector<NationPickerPopup::NationIterationElement>
NationPickerPopup::getSortedNations() const {
    std::vector<NationIterationElement> result;

    // Random and Spectator come first, both optional
    if (!noRandom_) {
        models::ruleset::nation::Nation randomNation;
        randomNation.name = Constants::random;
        randomNation.innerColor = std::vector<int>{255, 255, 255};
        randomNation.outerColor = std::vector<int>{0, 0, 0};
        randomNation.setTransients();
        result.emplace_back(std::move(randomNation));
    }
    if (ruleset_ != nullptr) {
        const auto* spectator = ruleset_->nations.getPtr(Constants::spectator);
        const bool isAI =
            (player_ != nullptr && player_->playerType == models::metadata::PlayerType::AI);
        if (spectator != nullptr && !isAI) { // only humans can spectate
            result.emplace_back(*spectator);
        }
    }

    // Then what PlayerPickerTable says we should display
    const RuntimeHooks hooks = currentNationPickerHooks();
    const std::optional<std::string> dontSkip =
        (player_ != nullptr) ? std::optional<std::string>(player_->chosenCiv) : std::nullopt;

    std::vector<models::ruleset::nation::Nation> availableCivs;
    if (playerPicker_ != nullptr && hooks.getAvailablePlayerCivs) {
        availableCivs = hooks.getAvailablePlayerCivs(*playerPicker_, dontSkip);
    } else if (availableCivsProvider_) {
        availableCivs = availableCivsProvider_(dontSkip);
    } else if (ruleset_ != nullptr) {
        for (const auto& entry : ruleset_->nations) {
            if (entry.second.isMajorCiv() &&
                !entry.second.hasUnique(
                    models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
                availableCivs.push_back(entry.second);
            }
        }
    }

    std::vector<NationIterationElement> part2;
    part2.reserve(availableCivs.size());
    for (auto& nation : availableCivs) {
        part2.emplace_back(std::move(nation));
    }

    const auto collator = resolveCollator();
    std::stable_sort(
        part2.begin(), part2.end(),
        [&collator](const NationIterationElement& lhs, const NationIterationElement& rhs) {
            return collator(lhs.translatedName, rhs.translatedName);
        });

    result.reserve(result.size() + part2.size());
    for (auto& elem : part2) {
        result.push_back(std::move(elem));
    }
    return result;
}

void NationPickerPopup::onKeyPress(char key) {
    // Keyboard is handled for the entire Table, not per Nation Actor, to allow round-robin:
    // e.g. "Germany, Greece, Gremlins" -> press "G" repeatedly to cycle through them.
    const auto it = keySelectMap_.find(key);
    if (it == keySelectMap_.end() || it->second.empty()) {
        return;
    }
    const auto& entries = it->second;
    keyRoundRobin_ =
        (key != lastKeyPressed_) ? 0 : (keyRoundRobin_ + 1) % static_cast<int>(entries.size());
    lastKeyPressed_ = key;
    highlightNation(entries[static_cast<std::size_t>(keyRoundRobin_)]);
}

void NationPickerPopup::highlightNation(const std::shared_ptr<SelectInfo>& selectInfo) {
    if (!selectInfo) {
        return;
    }
    if (selection_ && selection_->widget) {
        selection_->widget->clearActions();
        selection_->widget->setBackground(nullptr);
    }

    nationDetailsTable_->clearChildren(); // .clear() would also clear listeners!
    const RuntimeHooks hooks = currentNationPickerHooks();
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings(hooks);
    std::shared_ptr<gdx::Table> detailTable;
    if (hooks.createNationTable) {
        detailTable =
            hooks.createNationTable(selectInfo->nation, civBlocksWidth_, partHeight_, ruleset_);
    } else {
        detailTable = createFallbackNationTable(
            selectInfo->nation, civBlocksWidth_, partHeight_, ruleset_, skinStrings);
    }
    nationDetailsTable_->add(std::move(detailTable));
    selection_ = selectInfo;

    const float firstRowHeight = computeFirstRowHeight(*nationListTable_);
    nationListScroll_->setScrollY(
        selectInfo->scrollY - (nationListScroll_->getHeight() - firstRowHeight) / 2.0f);

    // In Icons mode it is less clear where the selected Nation is in the grid,
    // so the selection gets a thin border oscillating between the Nation's colors.
    if (selectInfo->widget) {
        selectInfo->widget->addAction(std::make_shared<HighlightAction>(*selectInfo));
    }
}

std::optional<std::string> NationPickerPopup::getSelectedNationName() const {
    if (!selection_) {
        return std::nullopt;
    }
    return selection_->nation.name;
}

void NationPickerPopup::open(bool force) {
    auto selfPtr = weak_from_this().lock();
    if (stageToShowOn_ != nullptr && selfPtr && !attachedToStage_) {
        const RuntimeHooks hooks = currentNationPickerHooks();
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

void NationPickerPopup::show() {
    setVisible(true);
    const auto listenersCopy = showListeners;
    for (const auto& listener : listenersCopy) {
        if (listener) {
            listener();
        }
    }
}

void NationPickerPopup::close() {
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
