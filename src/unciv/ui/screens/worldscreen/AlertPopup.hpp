#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/PopupAlertView.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::audio {
class MusicController;
} // namespace unciv::ui::audio

namespace unciv::ui::screens::worldscreen {

/**
 * `Popup` communicating events other than trade offers to the player
 * (e.g. First Contact, Wonder built, Tech researched, Demands, Conquered Cities, Events).
 *
 * Opens itself at the end of instantiation (unless `autoOpen == false`, used by `create()`
 * so `std::shared_ptr<AlertPopup>` ownership is established before attaching to the Stage).
 * In rare cases it chooses not to open (e.g. defeated foreign civ or vanished recaptured civilian).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.AlertPopup` 1:1.
 */
class AlertPopup : public popups::Popup {
public:
    /**
     * Runtime callbacks decoupling `AlertPopup` from the not-yet-translated `WorldScreen`
     * definition (`stage`, `selectedGameView`, `game`, and `shouldUpdate`).
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.stage`. */
        std::function<gdx::Stage*(WorldScreen& worldScreen)> getWorldScreenStage;

        /** Mirrors `&worldScreen.selectedGameView`. */
        std::function<view::GameView*(WorldScreen& worldScreen)> getWorldScreenGameView;

        /** Mirrors `&worldScreen.game`. */
        std::function<UncivGame*(WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;
    };

    static constexpr float SEPARATOR_LINE_TO_TEXT_PADDING = 25.0f;
    static const gdx::Color LIGHTER_RED_COLOR;
    static const gdx::Color LIGHTER_GREEN_COLOR;
    static const gdx::Color LIGHTER_ORANGE_COLOR;

    /**
     * Constructs and populates this alert popup.
     * When `autoOpen` is `true` (default, matching Kotlin `init`), opens itself immediately if
     * content initialization succeeded, or dismisses the alert otherwise.
     */
    AlertPopup(WorldScreen& worldScreen,
               view::PopupAlertView popupAlertView,
               bool autoOpen = true);

    ~AlertPopup() override = default;

    /**
     * Heap factory creating a `std::shared_ptr<AlertPopup>` and opening (or dismissing) it
     * after construction so the Stage holds a real owning `shared_ptr`.
     */
    static std::shared_ptr<AlertPopup> create(WorldScreen& worldScreen,
                                              view::PopupAlertView popupAlertView);

    /** Returns whether content initialization decided this popup should open. */
    bool shouldOpen() const noexcept { return shouldOpen_; }

    /** Opens the popup if `shouldOpen()` is true, otherwise removes the underlying alert. */
    void openOrDismiss();

    void close() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveWorldScreenStage(WorldScreen& worldScreen);
    static UncivGame* resolveWorldScreenGame(WorldScreen& worldScreen);
    static void dispatchSetWorldScreenShouldUpdate(WorldScreen& worldScreen, bool value);

    audio::MusicController* music() const;
    view::GameView& gameView();
    view::CivView& civView();
    float stageWidth() const;
    float stageHeight() const;
    view::ForeignCivView& getCiv(const std::string& civName);
    view::CityView getCity(const std::string& cityId);

    /** Returns the button actions for this alert. Defaults to `CivView::activateAlertAction`, with UI-specific overrides. */
    gdx::OrderedMap<std::string, std::function<void()>> getButtonActions();

    void addActionButton(const std::string& text, std::function<void()> action);

    // AlertType content handlers
    bool addBorderConflictContent();
    bool addTilesStolenContent();
    bool addBulliedOrAttackedProtectedOrAlliedMinorContent();
    void addCityConqueredContent();
    bool addDemandViolationNoticedContent(logic::civilization::diplomacy::Demand demand);
    void addCityTradedContent();
    bool addDeclarationOfFriendshipContent();
    bool addDenouncementContent();
    void addDefeatedContent();
    bool addDemandContent(logic::civilization::diplomacy::Demand demand);
    bool addAcceptingDemandContent();
    bool addRejectingDemandContent();
    void addDiplomaticMarriageContent();
    void addFirstContactContent();
    void addGameHasBeenWonContent();
    void addGoldenAgeContent();
    bool addRecapturedCivilianContent();
    void addStartIntroContent();
    void addTechResearchedContent();
    bool addWarDeclarationContent();
    void addWonderBuiltContent();
    bool addEventContent();

    // Helpers
    void addLeaderName(view::ForeignCivView& civInfo);
    void addQuestionAboutTheCity(const std::string& cityName);
    void addTopicHeader(const std::string& text, const gdx::Color& color);

    /** Removes the underlying raw alert matching this view's type name from the civ's alert list. */
    void removeAlert();

    WorldScreen& worldScreen_;
    view::PopupAlertView popupAlertView_;
    std::shared_ptr<view::GameView> fallbackGameView_;
    bool shouldOpen_ = true;
    bool finalized_ = false;
};

} // namespace unciv::ui::screens::worldscreen
