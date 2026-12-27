#include "unciv/ui/screens/worldscreen/mainmenu/WorldScreenMusicPopup.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include <algorithm>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::worldscreen::mainmenu {

namespace {

std::mutex& musicPopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

WorldScreenMusicPopup::RuntimeHooks& musicPopupHooksSlot() {
    static WorldScreenMusicPopup::RuntimeHooks hooks;
    return hooks;
}

// U+2014 EM DASH encoded as UTF-8 (\xE2\x80\x94), split from adjacent letters to prevent hex-escape greediness.
constexpr const char* kDefaultModLabel = "\xE2\x80\x94" "Default" "\xE2\x80\x94";
constexpr const char* kHistoryLabel = "\xE2\x80\x94" "History" "\xE2\x80\x94";

void clearTableFully(gdx::Table& table) {
    table.clearChildren();
    table.clearActions();
    table.clearListeners();
}

} // namespace

// ============================================================================
// RuntimeHooks management
// ============================================================================

void WorldScreenMusicPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(musicPopupHooksMutex());
    musicPopupHooksSlot() = std::move(hooks);
}

WorldScreenMusicPopup::RuntimeHooks WorldScreenMusicPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(musicPopupHooksMutex());
    return musicPopupHooksSlot();
}

void WorldScreenMusicPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(musicPopupHooksMutex());
    musicPopupHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Static WorldScreen resolution & sizing helpers
// ============================================================================

float WorldScreenMusicPopup::calcSize(worldscreen::WorldScreen& worldScreen) {
    const models::metadata::GameSettings* settings = resolveWorldScreenSettings(worldScreen);
    const float height =
        settings != nullptr
            ? models::metadata::GameSettings::screenSizeGetHeight(settings->screenSize)
            : 600.0f;
    if (height <= 500.0f) {
        return 0.95f;
    }
    if (height <= 600.0f) {
        return 0.85f;
    }
    return 0.75f;
}

gdx::Stage& WorldScreenMusicPopup::resolveWorldScreenStage(
    worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage) {
        if (gdx::Stage* st = hooks.getStage(worldScreen)) {
            return *st;
        }
    }

    const auto consoleHooks = devconsole::DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.getStage) {
        if (gdx::Stage* st = consoleHooks.getStage(worldScreen)) {
            return *st;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (UncivGame::isCurrentInitialized()) {
        if (auto ws = UncivGame::current().worldScreen();
            ws && ws.get() == &worldScreen && gameHooks.worldScreenToBaseScreen) {
            if (auto base = gameHooks.worldScreenToBaseScreen(ws)) {
                if (gameHooks.getScreenStage) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                        return *st;
                    }
                }
                if (base->getStagePtr()) {
                    return base->getStage();
                }
            }
        }
        if (auto currentScreen = UncivGame::current().getScreen()) {
            if (gameHooks.getScreenStage) {
                if (gdx::Stage* st = gameHooks.getScreenStage(*currentScreen)) {
                    return *st;
                }
            }
            if (currentScreen->getStagePtr()) {
                return currentScreen->getStage();
            }
        }
    }

    throw std::logic_error(
        "WorldScreenMusicPopup::resolveWorldScreenStage: no stage hook registered for WorldScreen");
}

logic::GameInfo* WorldScreenMusicPopup::resolveWorldScreenGameInfo(
    worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGameInfo) {
        if (logic::GameInfo* gi = hooks.getGameInfo(worldScreen)) {
            return gi;
        }
    }

    const auto consoleHooks = devconsole::DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.getGameInfo) {
        if (logic::GameInfo* gi = consoleHooks.getGameInfo(worldScreen)) {
            return gi;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto gi = gameHooks.getWorldScreenGameInfo(worldScreen)) {
            return gi.get();
        }
    }

    if (UncivGame::isCurrentInitialized() && UncivGame::current().gameInfo) {
        return UncivGame::current().gameInfo.get();
    }

    return nullptr;
}

models::metadata::GameSettings* WorldScreenMusicPopup::resolveWorldScreenSettings(
    worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSettings) {
        if (models::metadata::GameSettings* settingsPtr = hooks.getSettings(worldScreen)) {
            return settingsPtr;
        }
    }

    const auto consoleHooks = devconsole::DevConsolePopup::getRuntimeHooks();
    if (consoleHooks.getSettings) {
        if (models::metadata::GameSettings* settingsPtr = consoleHooks.getSettings(worldScreen)) {
            return settingsPtr;
        }
    }

    if (UncivGame::isCurrentInitialized()) {
        return &UncivGame::current().settings;
    }

    return nullptr;
}

std::shared_ptr<audio::MusicController> WorldScreenMusicPopup::resolveMusicController(
    worldscreen::WorldScreen& worldScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getMusicController) {
        if (auto controller = hooks.getMusicController(worldScreen)) {
            return controller;
        }
    }

    if (UncivGame::isCurrentInitialized() && UncivGame::current().musicController) {
        return UncivGame::current().musicController;
    }

    return nullptr;
}

// ============================================================================
// Constructor & Destructor
// ============================================================================

WorldScreenMusicPopup::WorldScreenMusicPopup(worldscreen::WorldScreen& worldScreen)
    : popups::Popup(resolveWorldScreenStage(worldScreen),
                    popups::Popup::Scrollability::WithoutButtons,
                    calcSize(worldScreen)),
      musicController_(resolveMusicController(worldScreen)) {
    models::metadata::GameSettings fallbackSettings;
    models::metadata::GameSettings* settingsPtr = resolveWorldScreenSettings(worldScreen);
    models::metadata::GameSettings& settings =
        (settingsPtr != nullptr) ? *settingsPtr : fallbackSettings;

    visualMods_ = settings.visualMods;
    if (logic::GameInfo* gameInfo = resolveWorldScreenGameInfo(worldScreen)) {
        mods_ = gameInfo->gameParameters.mods;
    }

    if (gdx::ScrollPane* scrollPane = getScrollPane()) {
        if (auto* autoScroll = dynamic_cast<components::widgets::AutoScrollPane*>(scrollPane)) {
            autoScroll->setScrollingDisabled(true, false);
        } else {
            scrollPane->setScrollingDisabled(true, false);
        }
    }
    defaults().fillX();

    const models::skins::SkinStrings& sk = basescreen::BaseScreen::skinStrings;
    const gdx::Skin& skin = basescreen::BaseScreen::isSkinInitialized()
        ? basescreen::BaseScreen::getSkin()
        : popups::Popup::resolveSkin();

    // Make the list flat but with mouse-over highlighting and visual click-down feedback
    // by making them buttons instead of labels, but with a style that has no NinePatches
    // as backgrounds, just tinted whiteDot. As default, but skinnable.
    auto up = sk.getUiBackground(
        "WorldScreenMusicPopup/TrackList/Up", std::nullopt, skin.getColor("color"));
    auto down = sk.getUiBackground(
        "WorldScreenMusicPopup/TrackList/Down", std::nullopt, skin.getColor("positive"));
    auto over = sk.getUiBackground(
        "WorldScreenMusicPopup/TrackList/Over", std::nullopt, skin.getColor("highlight"));

    trackStyle_ = gdx::TextButton::TextButtonStyle{};
    trackStyle_.up = up;
    trackStyle_.down = down;
    trackStyle_.checked = nullptr;
    trackStyle_.over = over;
    trackStyle_.disabled = up;
    trackStyle_.font = components::fonts::Fonts::isFontInitialized()
        ? components::fonts::Fonts::fontPtr()
        : skin.defaultFont;
    trackStyle_.disabledFontColor = gdx::Color::LIGHT_GRAY;

    addMusicMods(settings);
    historyExpander_ = addHistory();
    if (musicController_ && bottomTable) {
        addMusicControls(*bottomTable, settings, *musicController_);
    }
    addCloseButton().colspan(2);

    if (musicController_) {
        std::shared_ptr<bool> alive = alive_;
        std::weak_ptr<components::widgets::ExpanderTab> weakHistory = historyExpander_;
        std::shared_ptr<audio::MusicController> controller = musicController_;
        musicController_->onChange(
            [this, alive, weakHistory, controller](
                const audio::MusicController::MusicTrackInfo& /*track*/) {
                if (!(*alive)) {
                    return;
                }
                auto historyTab = weakHistory.lock();
                if (!historyTab || !historyTab->innerTable || !controller) {
                    return;
                }
                clearTableFully(*historyTab->innerTable);
                updateTrackList(*historyTab->innerTable, controller->getHistory());
            });
    }
}

WorldScreenMusicPopup::~WorldScreenMusicPopup() {
    if (alive_) {
        *alive_ = false;
    }
}

// ============================================================================
// Track list builders
// ============================================================================

std::shared_ptr<gdx::TextButton> WorldScreenMusicPopup::toSmallUntranslatedButton(
    const std::string& text, bool rightSide) const {
    auto button = std::make_shared<gdx::TextButton>(text, trackStyle_);
    if (auto label = button->getLabel()) {
        label->setFontScale(14.0f / components::fonts::Fonts::ORIGINAL_FONT_SIZE);
        label->setAlignment(rightSide ? gdx::Align::right : gdx::Align::left);
        if (rightSide) {
            label->getStyle().fontColor = trackStyle_.disabledFontColor;
        }
        for (const auto& cell : button->getCells()) {
            if (cell && cell->actor == label) {
                cell->pad(5.0f);
                break;
            }
        }
    }
    button->setDisabled(rightSide);
    button->pack();
    return button;
}

void WorldScreenMusicPopup::addMusicMods(models::metadata::GameSettings& settings) {
    if (!musicController_) {
        return;
    }

    gdx::OrderedMap<std::string, std::vector<audio::MusicController::MusicTrackInfo>> modsToTracks;
    for (const auto& info : musicController_->getAllMusicFileInfo()) {
        modsToTracks[info.mod].push_back(info);
    }

    const models::metadata::LocaleCollator collator = settings.getCollatorFromLocale();

    std::vector<std::pair<std::string, std::vector<audio::MusicController::MusicTrackInfo>>>
        modsSorted;
    modsSorted.reserve(modsToTracks.size());
    for (auto& [modLabel, trackList] : modsToTracks) {
        modsSorted.emplace_back(modLabel, std::move(trackList));
    }

    std::stable_sort(modsSorted.begin(), modsSorted.end(), [&collator](const auto& a, const auto& b) {
        return collator.compare(a.first, b.first) < 0;
    });

    for (auto& [modLabel, trackList] : modsSorted) {
        std::stable_sort(trackList.begin(), trackList.end(),
                         [&collator](const audio::MusicController::MusicTrackInfo& a,
                                     const audio::MusicController::MusicTrackInfo& b) {
                             return collator.compare(a.track, b.track) < 0;
                         });
        const std::string displayTitle = modLabel.empty() ? std::string(kDefaultModLabel) : modLabel;
        (void)addTrackList(displayTitle, trackList);
    }
}

std::shared_ptr<components::widgets::ExpanderTab> WorldScreenMusicPopup::addHistory() {
    const std::vector<audio::MusicController::MusicTrackInfo> history =
        musicController_ ? musicController_->getHistory()
                         : std::vector<audio::MusicController::MusicTrackInfo>{};
    return addTrackList(kHistoryLabel, history);
}

std::shared_ptr<components::widgets::ExpanderTab> WorldScreenMusicPopup::addTrackList(
    const std::string& title,
    const std::vector<audio::MusicController::MusicTrackInfo>& tracks) {
    // Note title is either a mod name or something that cannot be a mod name (thanks to the em-dashes).
    std::shared_ptr<gdx::Actor> icon;
    std::optional<std::string> iconPath;
    if (mods_.contains(title)) {
        iconPath = "OtherIcons/Mods";
    } else if (visualMods_.contains(title)) {
        iconPath = "UnitPromotionIcons/Scouting";
    }
    if (iconPath.has_value()) {
        auto img = images::ImageGetter::getImage(*iconPath);
        if (img) {
            components::extensions::setSize(*img, 18.0f);
        }
        icon = std::move(img);
    }

    components::widgets::ExpanderTab::Config config;
    config.title = title;
    config.fontSize = Constants::defaultFontSize;
    config.icon = std::move(icon);
    config.startsOutOpened = false;
    config.defaultPad = 0.0f;
    config.headerPad = 5.0f;
    config.persistenceID = std::string("MusicPopup.") + title;
    config.initContent = [this, &tracks](gdx::Table& inner) { updateTrackList(inner, tracks); };

    auto expander = std::make_shared<components::widgets::ExpanderTab>(std::move(config));
    add(expander).colspan(2).growX().row();
    return expander;
}

void WorldScreenMusicPopup::updateTrackList(
    gdx::Table& table,
    const std::vector<audio::MusicController::MusicTrackInfo>& tracks) {
    for (const auto& entry : tracks) {
        auto trackLabel = toSmallUntranslatedButton(entry.track, false);
        std::shared_ptr<audio::MusicController> controller = musicController_;
        components::input::onClick(*trackLabel, [controller, entry]() {
            if (controller) {
                controller->startTrack(entry);
            }
        });
        table.add(std::move(trackLabel)).fillX();
        table.add(toSmallUntranslatedButton(entry.type, true)).right().row();
        // Note - displaying the file extension is meant as modder help, and could possibly
        // be extended to a modder tool - maybe display eligibility for known triggers?
        // Might also be gated by a setting so casual users won't see it?
    }
}

} // namespace unciv::ui::screens::worldscreen::mainmenu
