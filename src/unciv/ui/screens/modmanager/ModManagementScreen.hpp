#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/screens/modmanager/ModDecoratedButton.hpp"
#include "unciv/ui/screens/modmanager/ModInfoAndActionPane.hpp"
#include "unciv/ui/screens/modmanager/ModManagementOptions.hpp"
#include "unciv/ui/screens/modmanager/ModUIData.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace unciv::ui::screens::modmanager {

/**
 * The Mod Management Screen.
 *
 * Displays installed mods, downloadable GitHub mods, mod info/action pane, search/filter/sort
 * controls, URL download popup, and mod installation/update/deletion workflows.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModManagementScreen : PickerScreen(disableScroll = true),
 * RecreateOnResize` 1:1, inheriting `gdx::Screen` directly until `BaseScreen` and `PickerScreen`
 * are translated and integrating with higher-layer UI popups/screens via `RuntimeHooks`.
 */
class ModManagementScreen : public gdx::Screen {
public:
    /**
     * Runtime callbacks decoupling `ModManagementScreen` from not-yet-translated UI modules
     * (`BaseScreen`, `PickerScreen`, `Popup`, `ConfirmPopup`, `ToastPopup`, `OptionsPopup`,
     * `MainMenuScreen`). All hooks have built-in standalone fallbacks.
     */
    struct RuntimeHooks {
        /** Optional override for `BaseScreen::skin`. */
        std::function<std::shared_ptr<gdx::Skin>()> getSkin;

        /** Optional override for `BaseScreen::skinStrings`. */
        std::function<models::skins::SkinStrings()> getSkinStrings;

        /**
         * Optional override for `ToastPopup(message, screen, durationMs)`.
         * Returns a callback that closes the toast when invoked (mirroring `toast.close()`).
         */
        std::function<std::function<void()>(const std::string& message,
                                            ModManagementScreen& screen,
                                            std::int64_t durationMs)>
            showToast;

        /**
         * Optional override for
         * `ConfirmPopup(screen, question, confirmText, isConfirmPositive, restoreDefault, action).open()`.
         */
        std::function<void(ModManagementScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           bool isConfirmPositive,
                           std::function<void()> restoreDefault,
                           std::function<void()> action)>
            showConfirmPopup;

        /**
         * Optional override for
         * `OptionsPopup(screen, OptionsPopupPages.ModCheck, subSelect = modName).open()`.
         */
        std::function<void(ModManagementScreen& screen,
                           const std::string& pageName,
                           const std::optional<std::string>& subSelect)>
            openOptionsPopup;

        /** Optional override for replacing the active `MainMenuScreen` after closing this screen. */
        std::function<void(UncivGame& game)> replaceWithNewMainMenuScreen;

        /** Optional override invoked by `resize` when `RecreateOnResize` recreates the screen. */
        std::function<void(std::shared_ptr<ModManagementScreen> recreated)> onResizeRecreate;
    };

    // Tweakable constants (mirrors companion object)
    /** For preview.png */
    static constexpr float maxAllowedPreviewImageSize = 200.0f;
    /** GitHub queries use this limit */
    static constexpr int amountPerPage = 100;

    static std::string cleanModName(std::string_view modName);

    /** The Mod Management Screen - called from MainMenuScreen. */
    ModManagementScreen();
    ~ModManagementScreen() override;

    ModManagementScreen(const ModManagementScreen&) = delete;
    ModManagementScreen& operator=(const ModManagementScreen&) = delete;
    ModManagementScreen(ModManagementScreen&&) = delete;
    ModManagementScreen& operator=(ModManagementScreen&&) = delete;

    // gdx::Screen lifecycle overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void hide() override;
    void dispose() override;

    /** Mirrors `RecreateOnResize::recreate()`. */
    std::shared_ptr<ModManagementScreen> recreate() const;

    /** Rebuild the left-hand column containing all installed mods. */
    void refreshInstalledModTable();

    /** Rebuild the center column containing all downloadable online mods. */
    void refreshOnlineModTable();

    // BaseScreen / PickerScreen accessors
    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    const std::shared_ptr<gdx::Skin>& getSkin() const noexcept { return skin_; }
    const models::skins::SkinStrings& getSkinStrings() const noexcept { return skinStrings_; }

    bool isPortraitMode() const noexcept { return isPortrait_; }
    bool isNarrowerThan4to3() const;

    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable_; }
    const std::shared_ptr<gdx::TextButton>& getCloseButton() const noexcept { return closeButton_; }
    const std::shared_ptr<gdx::TextButton>& getRightSideButton() const noexcept {
        return rightSideButton_;
    }
    const std::shared_ptr<components::widgets::WrappableLabel>& getModDescriptionLabel()
        const noexcept {
        return modDescriptionLabel_;
    }
    const std::shared_ptr<gdx::Table>& getInstalledModsTable() const noexcept {
        return installedModsTable_;
    }
    const std::shared_ptr<gdx::Table>& getOnlineModsTable() const noexcept {
        return onlineModsTable_;
    }
    const std::shared_ptr<ModInfoAndActionPane>& getModActionTable() const noexcept {
        return modActionTable_;
    }
    ModManagementOptions& getOptionsManager() noexcept { return *optionsManager_; }
    const ModManagementOptions& getOptionsManager() const noexcept { return *optionsManager_; }

    const std::unordered_map<std::string, ModUIData>& getInstalledModInfo() const noexcept {
        return installedModInfo_;
    }
    const std::unordered_map<std::string, ModUIData>& getOnlineModInfo() const noexcept {
        return onlineModInfo_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class ModsScrollPane : public components::widgets::AutoScrollPane {
    public:
        ModsScrollPane(std::shared_ptr<gdx::Actor> widget, const gdx::Skin& skin);
        ~ModsScrollPane() override = default;

        void setupFadeScrollBars(float fadeAlphaSeconds, float fadeDelaySeconds);
        float getFadeAlphaSeconds() const noexcept { return fadeAlphaSeconds_; }
        float getFadeDelaySeconds() const noexcept { return fadeDelaySeconds_; }

    private:
        float fadeAlphaSeconds_ = 1.0f;
        float fadeDelaySeconds_ = 1.0f;
    };

    /**
     * Internal constructor used by [recreate] on resize.
     * @param previousInstalledMods Cached installed mod list.
     * @param previousOnlineMods Cached online mod list.
     */
    ModManagementScreen(
        std::optional<std::unordered_map<std::string, ModUIData>> previousInstalledMods,
        std::optional<std::unordered_map<std::string, ModUIData>> previousOnlineMods);

    void initialize(
        std::optional<std::unordered_map<std::string, ModUIData>> previousInstalledMods,
        std::optional<std::unordered_map<std::string, ModUIData>> previousOnlineMods);

    void initPickerPane();
    void initPortrait();
    void initLandscape();
    void setOptionsCellActor(std::shared_ptr<gdx::Actor> actor);

    void showLoadingImage();
    void replaceLoadingWithOptions();

    void reloadOnlineMods();
    void tryDownloadPage(int pageNum);
    void addModInfoFromRepoSearch(logic::github::GithubAPI::RepoSearch repoSearch, int pageNum);
    void markOnlineQueryIncomplete();

    void syncOnlineSelected(const std::string& modName,
                            const std::shared_ptr<ModDecoratedButton>& button);
    void syncInstalledSelected(const std::string& modName,
                               const std::shared_ptr<ModDecoratedButton>& button);
    void syncSelected(const std::string& modName,
                      const std::shared_ptr<ModDecoratedButton>& button,
                      const std::unordered_map<std::string, ModUIData>& modNameToData,
                      gdx::ScrollPane& scroll);

    std::shared_ptr<gdx::TextButton> getDownloadFromUrlButton();
    void openDownloadFromUrlPopup();

    void onlineButtonAction(std::shared_ptr<logic::github::GithubAPI::Repo> repo,
                            const std::shared_ptr<ModDecoratedButton>& button);

    static void setStartingDownload(gdx::TextButton& button);
    static void setFinishedDownload(gdx::TextButton& button);

    void downloadMod(
        std::shared_ptr<logic::github::GithubAPI::Repo> repo,
        std::function<void(logic::github::DownloadAndExtractState, std::optional<int>)>
            updateProgressPercent = nullptr,
        std::function<void()> postAction = nullptr);

    void updateInstalledModUIData(const std::string& modName);
    void unMarkUpdatedMod(const std::string& name);
    void refreshInstalledModActions(const models::ruleset::Ruleset& mod);
    void refreshInstalledModInfo();

    std::shared_ptr<ModDecoratedButton> getCachedModButton(const ModUIData& mod);
    void setModButtonOnClick(const std::shared_ptr<ModDecoratedButton>& button,
                             const ModUIData& mod);

    void installedButtonAction(const ModUIData& mod,
                               const std::shared_ptr<ModDecoratedButton>& button);
    void deleteMod(const models::ruleset::Ruleset& mod);
    void reloadCachesAfterModChange(bool isDelete,
                                    const std::string& modName,
                                    std::function<void()> onError = nullptr);

    void showModDescription(const std::string& modName);

    std::function<void()> showToast(const std::string& message, std::int64_t durationMs = 2000);
    void showConfirmPopup(const std::string& question,
                          const std::string& confirmText,
                          bool isConfirmPositive,
                          std::function<void()> restoreDefault,
                          std::function<void()> action);
    void openModCheckOptionsPopup(const std::string& modName);

    // BaseScreen / PickerScreen infrastructure
    UncivGame* game_ = nullptr;
    std::shared_ptr<gdx::Skin> skin_;
    models::skins::SkinStrings skinStrings_;
    std::shared_ptr<gdx::Stage> stage_;
    components::input::KeyShortcutDispatcher globalShortcuts_;

    std::shared_ptr<gdx::Table> pickerPane_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<gdx::TextButton> closeButton_;
    std::shared_ptr<gdx::Label> descriptionLabel_;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll_;
    std::shared_ptr<gdx::Table> rightSideGroup_;
    std::shared_ptr<gdx::TextButton> rightSideButton_;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane_;

    // Since we're RecreateOnResize, preserve the portrait/landscape mode for our lifetime
    bool isPortrait_ = false;

    // Will hold a LoadingImage until the online query is done, then it is freed/nulled
    std::shared_ptr<components::widgets::LoadingImage> loading_;
    // Holds the Cell in portrait mode which initially gets the loading image and later the options widget
    gdx::Cell* optionsCell_ = nullptr;

    // Left column (in landscape; portrait stacks them within expanders)
    std::shared_ptr<gdx::Table> installedModsTable_;
    std::shared_ptr<ModsScrollPane> scrollInstalledMods_;
    // Center column
    std::shared_ptr<gdx::Table> onlineModsTable_;
    std::shared_ptr<ModsScrollPane> scrollOnlineMods_;
    // Right column
    std::shared_ptr<ModInfoAndActionPane> modActionTable_;
    std::shared_ptr<ModsScrollPane> scrollActionTable_;
    // Manager providing the widget floating top right in landscape mode, stacked expander in portrait
    std::unique_ptr<ModManagementOptions> optionsManager_;

    std::shared_ptr<ModDecoratedButton> lastSelectedButton_;
    std::shared_ptr<ModDecoratedButton> lastSyncMarkedButton_;
    std::shared_ptr<logic::github::GithubAPI::Repo> selectedMod_;

    std::shared_ptr<components::widgets::WrappableLabel> modDescriptionLabel_;

    std::shared_ptr<gdx::Label> installedHeaderLabel_;
    std::shared_ptr<gdx::Label> onlineHeaderLabel_;
    std::shared_ptr<components::widgets::ExpanderTab> installedExpanderTab_;
    std::shared_ptr<components::widgets::ExpanderTab> onlineExpanderTab_;

    // Enable re-sorting and syncing entries in 'installed' and 'repo search' ScrollPanes.
    // Keep metadata and buttons in separate pools.
    std::unordered_map<std::string, ModUIData> installedModInfo_;
    std::unordered_map<std::string, ModUIData> onlineModInfo_;
    std::vector<std::string> excludedModAuthors_;
    std::unordered_map<ModUIData, std::shared_ptr<ModDecoratedButton>> modButtons_;

    // Cleanup - background processing needs to be stopped on exit and memory freed
    mutable std::mutex searchJobMutex_;
    utils::Job runningSearchJob_;
    // Only set for cleanup, not when the user stops the query (by clicking the loading icon).
    // Finding !runningSearchJob.isActive() && !stopBackgroundTasks_ means stopped by user.
    std::atomic<bool> stopBackgroundTasks_{false};
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
    bool disposed_ = false;
};

} // namespace unciv::ui::screens::modmanager
