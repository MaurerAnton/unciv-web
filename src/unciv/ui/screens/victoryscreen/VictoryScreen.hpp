#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreenCivGroup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

class VictoryScreenCharts;
class VictoryScreenCivRankings;
class VictoryScreenDemographics;
class VictoryScreenGlobalVictory;
class VictoryScreenIllustrations;
class VictoryScreenOurVictory;
class VictoryScreenReplay;

/**
 * Resolved game/viewing context extracted from an opaque `WorldScreen` reference.
 *
 * Allows `VictoryScreen` and its sub-tables to operate cleanly without depending on
 * the not-yet-translated `WorldScreen` header.
 */
struct VictoryScreenContext {
    worldscreen::WorldScreen* worldScreen = nullptr;
    std::shared_ptr<logic::GameInfo> gameInfo;
    logic::civilization::Civilization* selectedCiv = nullptr;
    logic::civilization::Civilization* viewingCiv = nullptr;
    float stageWidth = 1280.0f;
    float stageHeight = 720.0f;
    bool isPortrait = false;
};

/**
 * End-of-game victory/defeat overview screen with tabbed pages for our status, global
 * victory progress, illustrations, demographics, rankings, charts, and map replay.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreen : PickerScreen(), RecreateOnResize` 1:1.
 */
class VictoryScreen : public basescreen::BaseScreen,
                      public basescreen::RecreateOnResize {
public:
    using CivWithStat = victoryscreen::CivWithStat;

    /**
     * Runtime callbacks decoupling `VictoryScreen` from the not-yet-translated `WorldScreen`
     * and screen factories (`NewGameScreen`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.gameInfo`. */
        std::function<std::shared_ptr<logic::GameInfo>(const worldscreen::WorldScreen&)> getWorldScreenGameInfo;

        /** Mirrors `worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(const worldscreen::WorldScreen&)> getWorldScreenSelectedCiv;

        /** Mirrors `worldScreen.selectedGameView.civView.getCiv()`. */
        std::function<logic::civilization::Civilization*(const worldscreen::WorldScreen&)> getWorldScreenViewingCiv;

        /** Mirrors `worldScreen.autoPlay.stopAutoPlay()`. */
        std::function<void(worldscreen::WorldScreen&)> stopAutoPlay;

        /** Mirrors `worldScreen.stage.width`. */
        std::function<float(const worldscreen::WorldScreen&)> getWorldScreenStageWidth;

        /** Mirrors `worldScreen.stage.height`. */
        std::function<float(const worldscreen::WorldScreen&)> getWorldScreenStageHeight;

        /** Mirrors `worldScreen.isPortrait()`. */
        std::function<bool(const worldscreen::WorldScreen&)> getWorldScreenIsPortrait;

        /** Mirrors `NewGameScreen(newGameSetupInfo)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            const models::metadata::GameSetupInfo&)> createNewGameScreen;
    };

    /** Tabs displayed by `VictoryScreen`. Mirrors private `VictoryScreen.VictoryTabs`. */
    enum class VictoryTabs {
        OurStatus,
        Global,
        Illustration,
        Demographics,
        Rankings,
        Charts,
        Replay
    };

    explicit VictoryScreen(worldscreen::WorldScreen& worldScreen, int pageNumber = 0);
    ~VictoryScreen() override = default;

    VictoryScreen(const VictoryScreen&) = delete;
    VictoryScreen& operator=(const VictoryScreen&) = delete;
    VictoryScreen(VictoryScreen&&) = delete;
    VictoryScreen& operator=(VictoryScreen&&) = delete;

    // gdx::Screen / BaseScreen lifecycle
    void show() override;
    void dispose() override;

    // RecreateOnResize
    std::shared_ptr<basescreen::BaseScreen> recreate() override;

    // Public picker-pane widgets and getters
    worldscreen::WorldScreen* getWorldScreen() const noexcept { return worldScreen_; }
    const std::shared_ptr<logic::GameInfo>& getGameInfo() const noexcept { return gameInfo_; }
    logic::civilization::Civilization* getPlayerCiv() const noexcept { return playerCiv_; }
    const std::shared_ptr<components::widgets::TabbedPager>& getTabs() const noexcept {
        return tabs_;
    }

    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<gdx::Table> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::Table> splitPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<gdx::Label> descriptionLabel;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;
    std::shared_ptr<gdx::Group> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;

    /** Resolves a `VictoryScreenContext` from `WorldScreen` hooks and `UncivGame` fallbacks. */
    static VictoryScreenContext makeContext(worldscreen::WorldScreen& worldScreen);

    /** Mirrors `VictoryScreen.Companion.canViewCivStats`. */
    static bool canViewCivStats(const logic::GameInfo& gameInfo,
                                const logic::civilization::Civilization& viewingCiv,
                                const logic::civilization::Civilization& viewedCiv);

    static char getTabKey(VictoryTabs tab);
    static std::optional<std::string> getTabCaption(VictoryTabs tab);
    static bool getTabAllowAsSecret(VictoryTabs tab);
    static const std::string& getTabName(VictoryTabs tab);
    static const std::vector<VictoryTabs>& getTabEntries();
    static bool isTabHidden(VictoryTabs tab, logic::civilization::Civilization& playerCiv);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    std::shared_ptr<gdx::Table> getTabContent(VictoryTabs tab);
    void displayWinner(const logic::VictoryData& victoryData);
    void displayWonOrLost(const std::vector<std::string>& descriptions);
    void setDefaultCloseAction();
    void stopAutoPlay();
    std::shared_ptr<ui::audio::MusicController> resolveMusicController() const;
    UncivGame* resolveGamePtr() const noexcept;

    worldscreen::WorldScreen* worldScreen_ = nullptr;
    std::shared_ptr<logic::GameInfo> gameInfo_;
    logic::civilization::Civilization* playerCiv_ = nullptr;
    std::shared_ptr<components::widgets::TabbedPager> tabs_;
};

} // namespace unciv::ui::screens::victoryscreen
