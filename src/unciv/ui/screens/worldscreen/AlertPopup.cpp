#include "unciv/ui/screens/worldscreen/AlertPopup.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Event.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"
#include "unciv/ui/screens/worldscreen/RenderEvent.hpp"
#include "unciv/view/DiplomacyManagerView.hpp"
#include "unciv/view/ForeignMapUnitView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <cstddef>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& alertPopupHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AlertPopup::RuntimeHooks& alertPopupHooksSlot() {
    static AlertPopup::RuntimeHooks hooks;
    return hooks;
}

AlertPopup::RuntimeHooks currentAlertPopupHooks() {
    std::lock_guard<std::mutex> lock(alertPopupHooksMutex());
    return alertPopupHooksSlot();
}

} // namespace

const gdx::Color AlertPopup::LIGHTER_RED_COLOR(1.0f, 1.0f / 3.0f, 1.0f / 3.0f, 1.0f);
const gdx::Color AlertPopup::LIGHTER_GREEN_COLOR(1.0f / 3.0f, 1.0f, 1.0f / 3.0f, 1.0f);
const gdx::Color AlertPopup::LIGHTER_ORANGE_COLOR(1.0f, 2.0f / 5.0f, 0.0f, 1.0f);

AlertPopup::AlertPopup(WorldScreen& worldScreen,
                       view::PopupAlertView popupAlertView,
                       bool autoOpen)
    : popups::Popup(resolveWorldScreenStage(worldScreen)),
      worldScreen_(worldScreen),
      popupAlertView_(std::move(popupAlertView)) {
    using logic::civilization::AlertType;
    using logic::civilization::diplomacy::Demand;

    // This makes the buttons fill up available width.
    bottomTable->defaults().growX();

    // Add content (text, images, music) based on alert type
    switch (popupAlertView_.type) {
        // Cities
        case AlertType::CityConquered:
            addCityConqueredContent();
            break;
        case AlertType::CityTraded:
            addCityTradedContent();
            break;
        case AlertType::DiplomaticMarriage:
            addDiplomaticMarriageContent();
            break;
        // Demands and diplomacy
        case AlertType::FirstContact:
            addFirstContactContent();
            break;
        case AlertType::WarDeclaration:
            shouldOpen_ = addWarDeclarationContent();
            break;
        case AlertType::BorderConflict:
            shouldOpen_ = addBorderConflictContent();
            break;
        case AlertType::TilesStolen:
            shouldOpen_ = addTilesStolenContent();
            break;
        case AlertType::Denounced:
            shouldOpen_ = addDenouncementContent();
            break;

        // Demands
        case AlertType::DemandToStopSettlingCitiesNear:
            shouldOpen_ = addDemandContent(Demand::DoNotSettleNearUs);
            break;
        case AlertType::CitySettledNearOtherCivDespiteOurPromise:
            shouldOpen_ = addDemandViolationNoticedContent(Demand::DoNotSettleNearUs);
            break;
        case AlertType::DemandToStopSpreadingReligion:
            shouldOpen_ = addDemandContent(Demand::DoNotSpreadReligion);
            break;
        case AlertType::ReligionSpreadDespiteOurPromise:
            shouldOpen_ = addDemandViolationNoticedContent(Demand::DoNotSpreadReligion);
            break;
        case AlertType::DemandToStopSpyingOnUs:
            shouldOpen_ = addDemandContent(Demand::DontSpyOnUs);
            break;
        case AlertType::SpyingOnUsDespiteOurPromise:
            shouldOpen_ = addDemandViolationNoticedContent(Demand::DontSpyOnUs);
            break;
        case AlertType::DemandToNotAttackUs:
            shouldOpen_ = addDemandContent(Demand::DoNotAttackUs);
            break;
        case AlertType::AttackedUsDespitePromise:
            shouldOpen_ = addDemandViolationNoticedContent(Demand::DoNotAttackUs);
            break;
        case AlertType::AcceptingDemand:
            shouldOpen_ = addAcceptingDemandContent();
            break;
        case AlertType::RejectingDemand:
            shouldOpen_ = addRejectingDemandContent();
            break;

        case AlertType::DeclarationOfFriendship:
            shouldOpen_ = addDeclarationOfFriendshipContent();
            break;
        case AlertType::BulliedProtectedMinor:
        case AlertType::AttackedProtectedMinor:
        case AlertType::AttackedAllyMinor:
            shouldOpen_ = addBulliedOrAttackedProtectedOrAlliedMinorContent();
            break;
        case AlertType::Defeated:
            addDefeatedContent();
            break;
        // We did stuff
        case AlertType::WonderBuilt:
            addWonderBuiltContent();
            break;
        case AlertType::TechResearched:
            addTechResearchedContent();
            break;
        case AlertType::GoldenAge:
            addGoldenAgeContent();
            break;
        case AlertType::StartIntro:
            addStartIntroContent();
            break;
        case AlertType::RecapturedCivilian:
            shouldOpen_ = addRecapturedCivilianContent();
            break;
        case AlertType::GameHasBeenWon:
            addGameHasBeenWonContent();
            break;
        case AlertType::Event:
            shouldOpen_ = addEventContent();
            break;
    }

    if (shouldOpen_) {
        if (popupAlertView_.noActionRequired) {
            clickBehindToClose = true;
            components::input::keyShortcuts(*this).add(
                components::input::KeyCharAndCode::BACK, [this]() { close(); });
        }
        // Add buttons from getButtonActions() - defaults to getActions, with UI-specific overrides
        auto buttonActions = getButtonActions();
        const std::size_t actionCount = buttonActions.size();
        for (auto& [text, action] : buttonActions) {
            addActionButton(text, std::move(action));
        }

        if (actionCount == 2) {
            equalizeLastTwoButtonWidths();
        }
    }

    if (autoOpen) {
        openOrDismiss();
    }
}

std::shared_ptr<AlertPopup> AlertPopup::create(WorldScreen& worldScreen,
                                               view::PopupAlertView popupAlertView) {
    auto popup = std::make_shared<AlertPopup>(worldScreen, std::move(popupAlertView), false);
    popup->openOrDismiss();
    return popup;
}

void AlertPopup::openOrDismiss() {
    if (finalized_) {
        return;
    }
    finalized_ = true;
    if (shouldOpen_) {
        open();
    } else {
        removeAlert();
    }
}

gdx::Stage& AlertPopup::resolveWorldScreenStage(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentAlertPopupHooks();
    if (hooks.getWorldScreenStage) {
        if (gdx::Stage* st = hooks.getWorldScreenStage(worldScreen)) {
            return *st;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.worldScreenToBaseScreen && gameHooks.getScreenStage) {
        if (UncivGame* currentGame = UncivGame::currentOrNull()) {
            if (auto activeWs = currentGame->worldScreen();
                activeWs && activeWs.get() == &worldScreen) {
                if (auto base = gameHooks.worldScreenToBaseScreen(activeWs)) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                        return *st;
                    }
                }
            }
        }
    }
    throw std::logic_error(
        "AlertPopup::resolveWorldScreenStage: no getWorldScreenStage hook registered");
}

UncivGame* AlertPopup::resolveWorldScreenGame(WorldScreen& worldScreen) {
    const RuntimeHooks hooks = currentAlertPopupHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* g = hooks.getWorldScreenGame(worldScreen)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

void AlertPopup::dispatchSetWorldScreenShouldUpdate(WorldScreen& worldScreen, bool value) {
    const RuntimeHooks hooks = currentAlertPopupHooks();
    if (hooks.setWorldScreenShouldUpdate) {
        hooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(worldScreen, value);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(worldScreen, value);
    }
}

audio::MusicController* AlertPopup::music() const {
    if (UncivGame* currentGame = UncivGame::currentOrNull()) {
        return currentGame->musicController.get();
    }
    return nullptr;
}

view::GameView& AlertPopup::gameView() {
    const RuntimeHooks hooks = currentAlertPopupHooks();
    if (hooks.getWorldScreenGameView) {
        if (view::GameView* gv = hooks.getWorldScreenGameView(worldScreen_)) {
            return *gv;
        }
    }
    if (!fallbackGameView_) {
        const auto gameHooks = UncivGame::getRuntimeHooks();
        std::shared_ptr<logic::GameInfo> info;
        if (gameHooks.getWorldScreenGameInfo) {
            info = gameHooks.getWorldScreenGameInfo(worldScreen_);
        }
        if (!info) {
            info = UncivGame::getGameInfoOrNull();
        }
        if (!info) {
            throw std::logic_error("AlertPopup::gameView: unable to resolve GameView or GameInfo");
        }
        logic::civilization::Civilization* viewer = nullptr;
        const auto guiHooks = GUI::getRuntimeHooks();
        if (guiHooks.getWorldScreenSelectedCiv) {
            viewer = guiHooks.getWorldScreenSelectedCiv(worldScreen_);
        }
        if (viewer == nullptr) {
            viewer = info->currentPlayerCiv;
        }
        if (viewer == nullptr && !info->civilizations.empty()) {
            viewer = info->civilizations.front().get();
        }
        if (viewer == nullptr) {
            throw std::logic_error("AlertPopup::gameView: no viewer Civilization available");
        }
        fallbackGameView_ = std::make_shared<view::GameView>(*info, *viewer);
    }
    return *fallbackGameView_;
}

view::CivView& AlertPopup::civView() {
    return gameView().civView;
}

float AlertPopup::stageWidth() const {
    return stageToShowOn.getWidth();
}

float AlertPopup::stageHeight() const {
    return stageToShowOn.getHeight();
}

view::ForeignCivView& AlertPopup::getCiv(const std::string& civName) {
    view::ForeignCivView* civ = gameView().getForeignCivView(civName);
    if (civ == nullptr) {
        throw std::out_of_range("AlertPopup::getCiv: unknown civilization '" + civName + "'");
    }
    return *civ;
}

view::CityView AlertPopup::getCity(const std::string& cityId) {
    const std::vector<view::CityView> cities = civView().cityViews();
    for (const view::CityView& city : cities) {
        if (city.id() == cityId) {
            return city;
        }
    }
    throw std::out_of_range("AlertPopup::getCity: city not found with id '" + cityId + "'");
}

gdx::OrderedMap<std::string, std::function<void()>> AlertPopup::getButtonActions() {
    gdx::OrderedMap<std::string, std::function<void()>> actions;
    for (const std::string& actionName : popupAlertView_.actionNames) {
        const std::string alertName = popupAlertView_.name;
        actions.insertOrAssign(actionName, [this, alertName, actionName]() {
            civView().activateAlertAction(alertName, actionName);
        });
    }
    if (popupAlertView_.type == logic::civilization::AlertType::GameHasBeenWon) {
        // Insert "Victory status" before "Close" so it reads naturally
        actions.erase("Victory status");
        std::function<void()> closeAction;
        bool hasCloseAction = false;
        if (auto* existingClose = actions.getPtr(Constants::close)) {
            closeAction = std::move(*existingClose);
            hasCloseAction = true;
            actions.erase(Constants::close);
        }
        WorldScreen* wsPtr = &worldScreen_;
        actions.insertOrAssign("Victory status", [wsPtr]() {
            if (UncivGame* currentGame = resolveWorldScreenGame(*wsPtr)) {
                currentGame->pushScreen([wsPtr]() {
                    return std::make_shared<victoryscreen::VictoryScreen>(*wsPtr);
                });
            }
        });
        if (hasCloseAction) {
            actions.insertOrAssign(Constants::close, std::move(closeAction));
        }
    }
    return actions;
}

void AlertPopup::addActionButton(const std::string& text, std::function<void()> action) {
    auto button = components::extensions::toTextButton(text);
    components::input::onActivation(*button, [this, action = std::move(action)]() {
        auto selfGuard = weak_from_this().lock();
        if (action) {
            action();
        }
        close();
    });
    bottomTable->add(std::move(button)).row();
}

// ============================================================================
// AlertType content handlers
// ============================================================================

bool AlertPopup::addBorderConflictContent() {
    view::ForeignCivView& civInfo = getCiv(popupAlertView_.value);
    if (civInfo.isDefeated()) {
        return false;
    }
    addLeaderName(civInfo);
    addGoodSizedLabel("Remove your troops in our border immediately!");
    return true;
}

bool AlertPopup::addTilesStolenContent() {
    view::ForeignCivView& civInfo = getCiv(popupAlertView_.value);
    if (civInfo.isDefeated()) {
        return false;
    }
    addLeaderName(civInfo);
    addGoodSizedLabel("Those lands were not yours to take. This has not gone unnoticed.");
    return true;
}

bool AlertPopup::addBulliedOrAttackedProtectedOrAlliedMinorContent() {
    const std::vector<std::string> involvedCivs = gdx::str::split(popupAlertView_.value, '@');
    if (involvedCivs.size() < 2) {
        return false;
    }
    view::ForeignCivView& bullyOrAttacker = getCiv(involvedCivs[0]);
    if (bullyOrAttacker.isDefeated()) {
        return false;
    }
    view::ForeignCivView& cityState = getCiv(involvedCivs[1]);
    addLeaderName(bullyOrAttacker);

    const auto diplo = bullyOrAttacker.getDiplomacyManagerWith(civView());
    const bool isAtLeastNeutral =
        diplo.has_value() &&
        diplo->isRelationshipLevelGE(logic::civilization::diplomacy::RelationshipLevel::Neutral);

    std::string text;
    if (popupAlertView_.type == logic::civilization::AlertType::BulliedProtectedMinor &&
        isAtLeastNeutral) {
        // Nice message
        text = "I've been informed that my armies have taken tribute from [" +
               cityState.civName() +
               "], a city-state under your protection.\n"
               "I assure you, this was quite unintentional, and I hope that this does not serve to drive us apart.";
    } else if (popupAlertView_.type == logic::civilization::AlertType::BulliedProtectedMinor) {
        // Nasty message
        text = "We asked [" + cityState.civName() +
               "] for a tribute recently and they gave in.\n"
               "You promised to protect them from such things, but we both know you cannot back that up.";
    } else if (isAtLeastNeutral) {
        // Nice message
        text = "It's come to my attention that I may have attacked [" + cityState.civName() +
               "].\n"
               "While it was not my goal to be at odds with your empire, this was deemed a necessary course of action.";
    } else {
        // Nasty message
        text = "I thought you might like to know that I've launched an invasion of one of your little pet states.\n"
               "The lands of [" + cityState.civName() + "] will make a fine addition to my own.";
    }
    addGoodSizedLabel(text).row();
    return true;
}

void AlertPopup::addCityConqueredContent() {
    const view::CityView city = getCity(popupAlertView_.value);
    addQuestionAboutTheCity(city.name());

    if (const view::ForeignCivView* foundingCiv = city.getFoundingCiv();
        foundingCiv != nullptr &&
        city.owningCiv() != *foundingCiv && // can't liberate if the city actually belongs to those guys
        civView() != *foundingCiv) {        // or belongs originally to us
        addGoodSizedLabel(
            "Liberating a city returns it to its original owner, giving you a massive relationship boost with them!")
            .row();
        addSeparator();
    }

    if (civView().isOneCityChallenger()) {
        addGoodSizedLabel("Destroying the city instantly razes the city to the ground.").row();
    } else {
        const bool mayAnnex =
            !civView().hasUnique(models::ruleset::unique::UniqueType::MayNotAnnexCities);
        if (mayAnnex) {
            addGoodSizedLabel("Annexed cities become part of your regular empire.").row();
            addGoodSizedLabel(
                "Their citizens generate 2x the unhappiness, unless you build a courthouse.")
                .row();
        }
        addSeparator();
        addGoodSizedLabel("Puppeted cities do not increase your tech or policy cost.").row();
        addGoodSizedLabel("You have no control over the the production of puppeted cities.").row();
        addGoodSizedLabel("Puppeted cities also generate 25% less Science and Culture.").row();
        if (mayAnnex) {
            addGoodSizedLabel("A puppeted city can be annexed at any time.").row();
        }
        addSeparator();
        if (city.canBeDestroyed(true)) {
            if (mayAnnex) {
                addGoodSizedLabel(
                    "Razing the city annexes it, and starts burning the city to the ground.")
                    .row();
            } else {
                addGoodSizedLabel(
                    "Razing the city puppets it, and starts burning the city to the ground.")
                    .row();
            }
            addGoodSizedLabel("The population will gradually dwindle until the city is destroyed.")
                .row();
        } else {
            addGoodSizedLabel("Original capitals and holy cities cannot be razed.").row();
        }
    }
}

bool AlertPopup::addDemandViolationNoticedContent(logic::civilization::diplomacy::Demand demand) {
    view::ForeignCivView& otherCiv = getCiv(popupAlertView_.value);
    if (otherCiv.isDefeated()) {
        return false;
    }
    addLeaderName(otherCiv);
    addGoodSizedLabel(
        logic::civilization::diplomacy::DemandUtil::metadata(demand).violationNoticedText)
        .row();
    return true;
}

void AlertPopup::addCityTradedContent() {
    const view::CityView city = getCity(popupAlertView_.value);
    addQuestionAboutTheCity(city.name());

    const view::ForeignCivView* foundingCiv = city.getFoundingCiv();
    if (foundingCiv != nullptr && !civView().isAtWarWith(*foundingCiv)) {
        addGoodSizedLabel(
            "Liberating a city returns it to its original owner, giving you a massive relationship boost with them!")
            .row();
        addSeparator();
    }
}

bool AlertPopup::addDeclarationOfFriendshipContent() {
    view::ForeignCivView& otherCiv = getCiv(popupAlertView_.value);
    const auto diplo = otherCiv.getDiplomacyManagerWith(civView());
    if (otherCiv.isDefeated() ||
        (diplo.has_value() &&
         diplo->diplomaticStatus() == logic::civilization::diplomacy::DiplomaticStatus::War)) {
        return false;
    }
    addLeaderName(otherCiv);
    addTopicHeader("DECLARATION OF FRIENDSHIP", LIGHTER_GREEN_COLOR);
    const models::ruleset::nation::Nation& nation = otherCiv.getNation();
    const std::string message = !nation.declaringFriendship.empty()
                                    ? nation.declaringFriendship
                                    : "My friend, shall we declare our friendship to the world?";
    addGoodSizedLabel(message).row();
    if (audio::MusicController* mc = music()) {
        mc->playVoice(nation.name + ".declaringFriendship");
    }
    return true;
}

bool AlertPopup::addDenouncementContent() {
    view::ForeignCivView& denouncer = getCiv(popupAlertView_.value);
    if (denouncer.isDefeated()) {
        return false;
    }
    addLeaderName(denouncer);
    addTopicHeader("DENOUNCEMENT", LIGHTER_ORANGE_COLOR);
    // Normal message unless we are enemies
    const auto diplo = denouncer.getDiplomacyManagerWith(civView());
    const models::ruleset::nation::Nation& nation = denouncer.getNation();
    std::string leaderMessage;
    if (diplo.has_value() &&
        diplo->isRelationshipLevelGE(
            logic::civilization::diplomacy::RelationshipLevel::Competitor)) {
        if (audio::MusicController* mc = music()) {
            mc->playVoice(nation.name + ".neutralDenouncing");
        }
        leaderMessage = !nation.neutralDenouncing.empty()
                            ? nation.neutralDenouncing
                            : "You have violated our bond of trust. This is intolerable!";
    } else {
        if (audio::MusicController* mc = music()) {
            mc->playVoice(nation.name + ".hateDenouncing");
        }
        leaderMessage = !nation.hateDenouncing.empty()
                            ? nation.hateDenouncing
                            : "You are a scourge upon this earth. I denounce you!";
    }
    addGoodSizedLabel(leaderMessage).row();
    return true;
}

void AlertPopup::addDefeatedContent() {
    view::ForeignCivView& civInfo = getCiv(popupAlertView_.value);
    addLeaderName(civInfo);
    addGoodSizedLabel(civInfo.getNation().defeated).row();
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(
            civInfo.civName(),
            audio::MusicMood::Defeat,
            audio::MusicTrackChooserFlagSet::of(audio::MusicTrackChooserFlags::SuffixMustMatch));
        mc->playVoice(civInfo.civName() + ".defeated");
    }
}

bool AlertPopup::addDemandContent(logic::civilization::diplomacy::Demand demand) {
    view::ForeignCivView& otherCiv = getCiv(popupAlertView_.value);
    if (otherCiv.isDefeated()) {
        return false;
    }
    addLeaderName(otherCiv);
    addGoodSizedLabel(logic::civilization::diplomacy::DemandUtil::metadata(demand).demandText)
        .row();
    return true;
}

bool AlertPopup::addAcceptingDemandContent() {
    view::ForeignCivView& otherCiv = getCiv(popupAlertView_.value);
    if (otherCiv.isDefeated()) {
        return false;
    }
    addLeaderName(otherCiv);
    addTopicHeader("ACCEPTING DEMAND", gdx::Color::YELLOW);
    const std::string& rawMessage = otherCiv.getNation().acceptingDemand;
    const std::string leaderMessage =
        !rawMessage.empty() ? rawMessage : "We will comply, but our consent is given grudgingly.";
    addGoodSizedLabel(leaderMessage).row();
    if (audio::MusicController* mc = music()) {
        mc->playVoice(otherCiv.civName() + ".acceptingDemand");
    }
    return true;
}

bool AlertPopup::addRejectingDemandContent() {
    view::ForeignCivView& otherCiv = getCiv(popupAlertView_.value);
    if (otherCiv.isDefeated()) {
        return false;
    }
    addLeaderName(otherCiv);
    addTopicHeader("REJECTING DEMAND", LIGHTER_ORANGE_COLOR);
    const auto theirDiplomacy = otherCiv.getDiplomacyManagerWith(civView());
    const models::ruleset::nation::Nation& nation = otherCiv.getNation();
    std::string leaderMessage;
    if (theirDiplomacy.has_value() &&
        theirDiplomacy->isRelationshipLevelGE(
            logic::civilization::diplomacy::RelationshipLevel::Competitor)) {
        if (audio::MusicController* mc = music()) {
            mc->playVoice(nation.name + ".neutralRejectingDemand");
        }
        leaderMessage =
            !nation.neutralRejectingDemand.empty()
                ? nation.neutralRejectingDemand
                : "Your demands are in poor taste. We shall decide this matter on our own.";
    } else {
        if (audio::MusicController* mc = music()) {
            mc->playVoice(nation.name + ".hateRejectingDemand");
        }
        leaderMessage = !nation.hateRejectingDemand.empty()
                            ? nation.hateRejectingDemand
                            : "Did you really expect us to bend to such brazen demands?";
    }
    addGoodSizedLabel(leaderMessage).row();
    return true;
}

void AlertPopup::addDiplomaticMarriageContent() {
    const view::CityView city = getCity(popupAlertView_.value);
    addGoodSizedLabel(
        models::translations::tr(city.name()) + ": " +
            models::translations::tr("What would you like to do with the city?"),
        Constants::headingFontSize)
        .padBottom(20.0f)
        .row();

    if (civView().isOneCityChallenger()) {
        addGoodSizedLabel("Destroying the city instantly razes the city to the ground.").row();
    } else {
        const bool mayAnnex =
            !civView().hasUnique(models::ruleset::unique::UniqueType::MayNotAnnexCities);
        if (mayAnnex) {
            addGoodSizedLabel("Annexed cities become part of your regular empire.").row();
            addGoodSizedLabel(
                "Their citizens generate 2x the unhappiness, unless you build a courthouse.")
                .row();
        } else {
            addGoodSizedLabel("Your civilization may not annex this city.").row();
        }
        addSeparator();
        addGoodSizedLabel("Puppeted cities do not increase your tech or policy cost.").row();
        addGoodSizedLabel("You have no control over the the production of puppeted cities.").row();
        addGoodSizedLabel("Puppeted cities also generate 25% less Science and Culture.").row();
        if (mayAnnex) {
            addGoodSizedLabel("A puppeted city can be annexed at any time.").row();
        }
    }
}

void AlertPopup::addFirstContactContent() {
    view::ForeignCivView& civInfo = getCiv(popupAlertView_.value);
    const models::ruleset::nation::Nation& nation = civInfo.getNation();
    addLeaderName(civInfo);
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(civInfo.civName(),
                        audio::MusicMood::themeOrPeaceList(),
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
        mc->playVoice(civInfo.civName() + ".introduction");
    }
    if (civInfo.isCityState()) {
        addGoodSizedLabel("We have encountered the City-State of [" + nation.name + "]!").row();
    } else {
        addGoodSizedLabel(nation.introduction).row();
    }
}

void AlertPopup::addGameHasBeenWonContent() {
    const auto victoryData = gameView().getVictoryData();
    if (!victoryData.has_value()) {
        return;
    }
    const std::string winningName = victoryData->winningCivObject != nullptr
                                        ? victoryData->winningCivObject->civName
                                        : victoryData->winningCiv;
    addGoodSizedLabel("[" + winningName + "] has won a [" + victoryData->victoryType + "] Victory!")
        .row();
}

void AlertPopup::addGoldenAgeContent() {
    addGoodSizedLabel("GOLDEN AGE");
    addSeparator().padBottom(SEPARATOR_LINE_TO_TEXT_PADDING);
    addGoodSizedLabel(
        "Your citizens have been happy with your rule for so long that the empire enters a Golden Age!")
        .row();
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(civView().civName(),
                        audio::MusicMood::Golden,
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
    }
}

bool AlertPopup::addRecapturedCivilianContent() {
    const logic::map::HexCoord position = logic::map::HexCoord::fromString(popupAlertView_.value);
    const view::TileView* tileView = gameView().tileMapView.getTile(position);
    if (tileView == nullptr) {
        return false;
    }
    const auto capturedUnit = tileView->civilianUnit(); // This has got to be it
    if (!capturedUnit.has_value()) {
        return false; // the unit disappeared somehow? maybe a modded action?
    }
    const auto originalOwner = capturedUnit->getOriginalOwningCiv();
    if (!originalOwner.has_value() || originalOwner->isDefeated()) {
        return false;
    }

    addGoodSizedLabel("Return [" + capturedUnit->name() + "] to [" + originalOwner->civName() +
                      "]?");
    addSeparator().padBottom(SEPARATOR_LINE_TO_TEXT_PADDING);
    addGoodSizedLabel("The [" + capturedUnit->name() +
                      "] we liberated originally belonged to [" + originalOwner->civName() +
                      "]. They will be grateful if we return it to them.")
        .row();

    // Small buttons, plenty of pad so we don't fat-finger it
    components::extensions::pad(bottomTable->defaults(), 0.0f, 30.0f);

    return true;
}

void AlertPopup::addStartIntroContent() {
    addLeaderName(civView());
    const models::ruleset::nation::Nation& nation = civView().getNation();
    addGoodSizedLabel(nation.startIntroPart1).row();
    addGoodSizedLabel(nation.startIntroPart2).row();

    // Since there's introduction text, play the startIntroPart1 voice hook with the nation's theme.
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(nation.name,
                        audio::MusicMood::themeOrPeaceList(),
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
        mc->playVoice(nation.name + ".startIntroPart1");
    }
}

void AlertPopup::addTechResearchedContent() {
    const auto& techPtr = civView().ruleset().technologies.at(popupAlertView_.value);
    if (!techPtr) {
        throw std::out_of_range("AlertPopup::addTechResearchedContent: null tech '" +
                                popupAlertView_.value + "'");
    }
    const models::ruleset::tech::Technology& tech = *techPtr;

    addGoodSizedLabel(tech.name);
    addSeparator().padBottom(SEPARATOR_LINE_TO_TEXT_PADDING);
    auto centerTable = std::make_shared<gdx::Table>();

    auto quoteLabel = components::extensions::toLabel(tech.quote);
    quoteLabel->setWrap(true);
    centerTable->add(std::move(quoteLabel)).width(stageWidth() / 3.0f);

    centerTable->add(images::ImageGetter::getTechIconPortrait(tech.name, 100.0f)).pad(20.0f);

    auto descLabel = components::extensions::toLabel(tech.getDescription(civView().getCiv()));
    descLabel->setWrap(true);
    auto descriptionScroll = std::make_shared<gdx::ScrollPane>(std::move(descLabel));
    centerTable->add(std::move(descriptionScroll))
        .width(stageWidth() / 3.0f)
        .maxHeight(stageHeight() / 2.0f);

    add(std::move(centerTable)).row();
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(tech.name,
                        audio::MusicMood::Researched,
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
    }
}

bool AlertPopup::addWarDeclarationContent() {
    view::ForeignCivView& civInfo = getCiv(popupAlertView_.value);
    // Technically they already declared war, but if they're dead it'll be strange that they talk to us
    if (civInfo.isDefeated()) {
        return false;
    }
    addLeaderName(civInfo);
    addTopicHeader("DECLARATION OF WAR", LIGHTER_RED_COLOR);
    const std::string& leaderMessage = civInfo.getNation().declaringWar;
    if (!leaderMessage.empty()) {
        addGoodSizedLabel(leaderMessage).row();
    }
    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(civInfo.civName(),
                        audio::MusicMood::War,
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
        mc->playVoice(civInfo.civName() + ".declaringWar");
    }
    return true;
}

void AlertPopup::addWonderBuiltContent() {
    const models::ruleset::Building& wonder = civView().ruleset().buildings.at(popupAlertView_.value);
    addGoodSizedLabel(wonder.name);
    addSeparator().padBottom(10.0f);
    if (images::ImageGetter::wonderImageExists(wonder.name)) { // Wonder Graphic exists
        if (stageHeight() * 3.0f > stageWidth() * 4.0f) { // Portrait
            add(images::ImageGetter::getWonderImage(wonder.name))
                .width(stageWidth() / 1.5f)
                .height(stageWidth() / 3.0f)
                .row();
        } else { // Landscape (or squareish)
            add(images::ImageGetter::getWonderImage(wonder.name))
                .width(stageWidth() / 2.5f)
                .height(stageWidth() / 5.0f)
                .row();
        }
    } else { // Fallback
        add(images::ImageGetter::getConstructionPortrait(wonder.name, 100.0f)).pad(20.0f).row();
    }

    auto centerTable = std::make_shared<gdx::Table>();
    const float centerTableColumnWidth = stageWidth() / (wonder.quote.empty() ? 2.0f : 3.0f);
    if (!wonder.quote.empty()) {
        auto quoteLabel = components::extensions::toLabel(wonder.quote);
        quoteLabel->setWrap(true);
        centerTable->add(std::move(quoteLabel)).width(centerTableColumnWidth).pad(10.0f);
    }
    auto shortDescLabel = components::extensions::toLabel(wonder.getShortDescription());
    shortDescLabel->setWrap(true);
    centerTable->add(std::move(shortDescLabel)).width(centerTableColumnWidth).pad(10.0f);
    add(std::move(centerTable)).row();

    if (audio::MusicController* mc = music()) {
        mc->chooseTrack(wonder.name,
                        audio::MusicMood::Wonder,
                        audio::MusicTrackChooserFlagsUtil::setSpecific());
    }
}

bool AlertPopup::addEventContent() {
    // The event string is in the format "eventName" + (Constants.stringSplitCharacter + "unitId=1234")?
    // We explicitly specify that this is a unitId, to enable us to add other context info in the future.
    const std::vector<std::string> splitString =
        gdx::str::split(popupAlertView_.value, std::string_view(Constants::stringSplitCharacter));
    const std::string eventName = splitString.empty() ? std::string{} : splitString[0];
    logic::map::mapunit::MapUnit* unit = nullptr;
    for (std::size_t i = 1; i < splitString.size(); ++i) {
        if (gdx::str::startsWith(splitString[i], "unitId=")) {
            const int unitId = std::stoi(gdx::str::substringAfter(splitString[i], "unitId="));
            unit = civView().getCiv().units.getUnitById(unitId);
        }
    }

    const models::ruleset::Event* event = civView().ruleset().events.getPtr(eventName);
    if (event == nullptr) {
        return false;
    }

    auto render = std::make_shared<RenderEvent>(
        *event,
        worldScreen_,
        unit,
        [this](const models::ruleset::EventChoice&) { close(); });
    if (!render->isValid) {
        return false;
    }
    add(std::move(render)).pad(0.0f).row();
    if (gdx::ScrollPane* scrollPane = getScrollPane()) {
        scrollPane->setFadeScrollBars(false);
    }
    return true;
}

// ============================================================================
// Helpers
// ============================================================================

void AlertPopup::addLeaderName(view::ForeignCivView& civInfo) {
    add(std::make_shared<diplomacyscreen::LeaderIntroTable>(civInfo.getCiv()));
    addSeparator().padBottom(SEPARATOR_LINE_TO_TEXT_PADDING);
}

void AlertPopup::addQuestionAboutTheCity(const std::string& cityName) {
    addGoodSizedLabel("What would you like to do with the city of [" + cityName + "]?",
                      Constants::headingFontSize,
                      true)
        .padBottom(20.0f)
        .row();
}

void AlertPopup::addTopicHeader(const std::string& text, const gdx::Color& color) {
    addGoodSizedLabel(text, Constants::smallerHeadingFontSize, false, color)
        .padBottom(20.0f)
        .row();
}

void AlertPopup::removeAlert() {
    civView().dismissAlert(popupAlertView_.name);
}

void AlertPopup::close() {
    removeAlert();
    dispatchSetWorldScreenShouldUpdate(worldScreen_, true);
    popups::Popup::close();
}

void AlertPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(alertPopupHooksMutex());
    alertPopupHooksSlot() = std::move(hooks);
}

AlertPopup::RuntimeHooks AlertPopup::getRuntimeHooks() {
    return currentAlertPopupHooks();
}

void AlertPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(alertPopupHooksMutex());
    alertPopupHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen
