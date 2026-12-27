#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::espionage {

/**
 * Screen used for moving spies between cities.
 *
 * In this screen, possible locations of spies are a `City` or the Spy Hideout which we
 * represent as `nullptr`.
 *
 * Mirrors `com.unciv.ui.screens.espionage.EspionageScreen` 1:1.
 */
class EspionageScreen : public basescreen::BaseScreen {
public:
    /**
     * Optional runtime callbacks decoupling `EspionageScreen` from the not-yet-translated
     * `WorldScreen` and its sub-widgets (`mapHolder`, `bottomUnitTable`, `game`, `canChangeState`,
     * `shouldUpdate`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const worldscreen::WorldScreen& worldScreen)> canChangeState;

        /** Mirrors `worldScreen.game`. */
        std::function<UncivGame*(worldscreen::WorldScreen& worldScreen)> getWorldScreenGame;

        /** Mirrors `worldScreen.mapHolder.setCenterPosition(location.location.toHexCoord())`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           const logic::map::HexCoord& centerPosition)>
            setMapCenterPosition;

        /**
         * Mirrors `worldScreen.bottomUnitTable.selectSpy(worldScreen.selectedGameView.getSpyView(spy))`.
         */
        std::function<void(worldscreen::WorldScreen& worldScreen, models::Spy& spy)> selectSpy;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(worldscreen::WorldScreen& worldScreen, bool shouldUpdate)>
            setShouldUpdate;

        /** Mirrors `worldScreen.selectedCiv` (used when opening from `EspionageAction`). */
        std::function<logic::civilization::Civilization*(worldscreen::WorldScreen& worldScreen)>
            getWorldScreenSelectedCiv;
    };

    EspionageScreen(logic::civilization::Civilization& civInfo,
                    worldscreen::WorldScreen& worldScreen);
    ~EspionageScreen() override;

    void resize(int width, int height) override;

    /**
     * Registers `EspionageScreen`-backed callbacks (notably
     * `NotificationAction::RuntimeHooks::openEspionageScreen`) while preserving any
     * already-registered hooks (idempotent).
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    // Public upstream constructor properties (`val civInfo`, `val worldScreen`).
    logic::civilization::Civilization& civInfo;
    worldscreen::WorldScreen& worldScreen;

private:
    class SplitPane;
    class SpyLocationActionButton;
    class MoveToLocationButton;
    class CoupButton;

    float getPrefSplitAmount() const;
    void positionCloseButton();
    void initSpyHeader();
    void initLocationHeader();
    void update();
    void updateSpyList();
    void addSpyToSelectionTable(models::Spy& spy);
    void updateLocationList();
    void addLocationToSelectionTable(logic::city::City* location);
    std::shared_ptr<gdx::Table> getSpyIcon(models::Spy& spy);
    std::shared_ptr<gdx::Table> getSpyIcons(const std::vector<models::Spy*>& spies);
    std::string getLocationName(const logic::city::City* location) const;
    std::vector<models::Spy*> getSpies(const logic::city::City* location) const;
    std::shared_ptr<gdx::Actor> getIcon(const logic::city::City* location) const;

    void onSpyClicked(gdx::TextButton* moveSpyButton, models::Spy& spy);
    void onSpyRightClicked(models::Spy& spy);
    void resetSelection();

    bool canChangeState() const;
    UncivGame* getWorldScreenGame() const;
    void setMapCenterPosition(const logic::map::HexCoord& centerPosition);
    void selectSpyInWorldScreen(models::Spy& spy);
    void setWorldScreenShouldUpdate(bool shouldUpdate);

    models::metadata::LocaleCollator collator_;
    std::shared_ptr<gdx::Table> spySelectionTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> spyScrollPane_;
    std::shared_ptr<gdx::Table> locationSelectionTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> locationScrollPane_;
    std::shared_ptr<SplitPane> middlePanes_;
    std::shared_ptr<gdx::TextButton> selectedSpyButton_;
    models::Spy* selectedSpy_ = nullptr;

    // If the value is nullptr, this means the Spy Hideout.
    gdx::OrderedMap<SpyLocationActionButton*, logic::city::City*> spyActionButtons_;
    gdx::OrderedMap<models::Spy*, std::shared_ptr<gdx::TextButton>> moveSpyButtons_;

    std::map<std::optional<std::string>, gdx::Actor*> locationLabels_;
    std::shared_ptr<gdx::Group> closeButton_;

    // With dynamic button text, the layout "flutters" when selecting/deselecting a Spy - so
    // control the minWidth: which one is fatter is obvious in English, but in other languages
    // not so much.
    float moveButtonWidth_ = 0.0f;

    // To detect when a resize needs re-layout.
    bool isPortraitScreen_ = false;
};

} // namespace unciv::ui::screens::espionage
