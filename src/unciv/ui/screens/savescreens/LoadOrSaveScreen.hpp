#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/savescreens/VerticalFileListScrollPane.hpp"

#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::savescreens {

/**
 * Abstract base screen shared by [LoadGameScreen] and [SaveGameScreen].
 *
 * Manages the searchable save file list, save metadata preview loading, autosave filter toggle,
 * save deletion with confirmation, and shared exception formatting / missing-mod download helpers.
 *
 * Mirrors `com.unciv.ui.screens.savescreens.LoadOrSaveScreen : PickerScreen(disableScroll = true)` 1:1.
 */
class LoadOrSaveScreen : public gdx::Screen {
public:
    /**
     * Handle for modal popups (`LoadingPopup`, `Popup`) opened by load/save screens.
     */
    struct PopupHandle {
        std::function<void(const std::string& text, bool withCloseButton)> reuseWith;
        std::function<void(const std::string& text)> addGoodSizedLabelRow;
        std::function<void()> addCloseButton;
        std::function<void()> close;
    };

    /**
     * Runtime hooks decoupling `LoadOrSaveScreen` and its subclasses from not-yet-translated
     * UI modules (`BaseScreen`, `ConfirmPopup`, `ToastPopup`, `LoadingPopup`, `Popup`).
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin`. */
        std::function<std::shared_ptr<gdx::Skin>()> getSkin;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `BaseScreen.skin.get("negative", TextButtonStyle::class.java)`. */
        std::function<std::optional<gdx::TextButton::TextButtonStyle>()> getNegativeTextButtonStyle;

        /** Mirrors `ConfirmPopup(screen, question, confirmText, action = action).open()`. */
        std::function<void(LoadOrSaveScreen& screen,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> action)>
            showConfirmPopup;

        /** Mirrors `ToastPopup(message, screen, timeMs)`. */
        std::function<void(const std::string& message,
                           LoadOrSaveScreen& screen,
                           std::int64_t timeMs)>
            showToast;

        /** Mirrors `LoadingPopup(screen)`. */
        std::function<PopupHandle(LoadOrSaveScreen& screen)> openLoadingPopup;

        /** Mirrors `Popup(screen)` creation (empty modal popup opened via `addCloseButton` / `open`). */
        std::function<PopupHandle(LoadOrSaveScreen& screen)> openCustomPopup;
    };

    /**
     * Shared utility helpers mirroring `LoadOrSaveScreen.Helpers` (inherited by the companion
     * objects of `LoadOrSaveScreen`, `LoadGameScreen`, and `SaveGameScreen`).
     */
    struct Helpers {
        /**
         * Gets a translated exception message to show to the user.
         * @param ex Caught exception pointer.
         * @param primaryText Headline error text (untranslated).
         * @param file Optional file handle used for local read-only file detection.
         * @return `{translatedMessage, isUserFixable}`.
         */
        static std::pair<std::string, bool> getLoadExceptionMessage(
            std::exception_ptr ex,
            const std::string& primaryText = "Could not load game!",
            const std::optional<gdx::FileHandle>& file = std::nullopt);

        /** Overload accepting a `const std::exception&` directly. */
        static std::pair<std::string, bool> getLoadExceptionMessage(
            const std::exception& ex,
            const std::string& primaryText = "Could not load game!",
            const std::optional<gdx::FileHandle>& file = std::nullopt);

        /**
         * Downloads and extracts each mod in [missingMods] using the local mod cache
         * before querying GitHub. Invokes [onModDownloaded] per mod and [onCompleted] at end.
         * Throws `logic::UncivShowableException` if one or more downloads fail.
         */
        static void loadMissingMods(
            const std::vector<std::string>& missingMods,
            const std::function<void(const std::string&)>& onModDownloaded,
            const std::function<void()>& onCompleted);

        /** Convenience overload accepting `gdx::OrderedSet<std::string>`. */
        static void loadMissingMods(
            const gdx::OrderedSet<std::string>& missingMods,
            const std::function<void(const std::string&)>& onModDownloaded,
            const std::function<void()>& onCompleted);
    };

    static constexpr int searchMinSaves = 10;
    static constexpr const char* saveToClipboardErrorMessage =
        "Could not save game to clipboard!";

    // Companion forwarding aliases mirroring `companion object : Helpers`
    static std::pair<std::string, bool> getLoadExceptionMessage(
        std::exception_ptr ex,
        const std::string& primaryText = "Could not load game!",
        const std::optional<gdx::FileHandle>& file = std::nullopt) {
        return Helpers::getLoadExceptionMessage(std::move(ex), primaryText, file);
    }

    static std::pair<std::string, bool> getLoadExceptionMessage(
        const std::exception& ex,
        const std::string& primaryText = "Could not load game!",
        const std::optional<gdx::FileHandle>& file = std::nullopt) {
        return Helpers::getLoadExceptionMessage(ex, primaryText, file);
    }

    static void loadMissingMods(
        const std::vector<std::string>& missingMods,
        const std::function<void(const std::string&)>& onModDownloaded,
        const std::function<void()>& onCompleted) {
        Helpers::loadMissingMods(missingMods, onModDownloaded, onCompleted);
    }

    static void loadMissingMods(
        const gdx::OrderedSet<std::string>& missingMods,
        const std::function<void(const std::string&)>& onModDownloaded,
        const std::function<void()>& onCompleted) {
        Helpers::loadMissingMods(missingMods, onModDownloaded, onCompleted);
    }

    // Public screen & PickerPane members
    UncivGame* game = nullptr;
    components::input::KeyShortcutDispatcher globalShortcuts;

    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<gdx::Table> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<gdx::Label> descriptionLabel;
    std::shared_ptr<gdx::Group> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;

    explicit LoadOrSaveScreen(std::optional<std::string> fileListHeaderText = std::nullopt,
                              bool searchable = false);
    ~LoadOrSaveScreen() override;

    LoadOrSaveScreen(const LoadOrSaveScreen&) = delete;
    LoadOrSaveScreen& operator=(const LoadOrSaveScreen&) = delete;
    LoadOrSaveScreen(LoadOrSaveScreen&&) = delete;
    LoadOrSaveScreen& operator=(LoadOrSaveScreen&&) = delete;

    virtual void onExistingSaveSelected(const gdx::FileHandle& saveGameFile) = 0;
    virtual void doubleClickAction(const gdx::FileHandle& saveGameFile) = 0;

    virtual void resetWindowState();

    /** Wires `closeButton` and Back/ESC to `game->popScreen()` (mirrors `PickerScreen::setDefaultCloseAction`). */
    void setDefaultCloseAction();

    void setRightSideButtonEnabled(bool enabled);

    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    const std::optional<gdx::FileHandle>& getSelectedSave() const noexcept {
        return selectedSave;
    }

    // gdx::Screen lifecycle overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void hide() override;
    void dispose() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    /** Show appropriate message for an exception and log the severe cases. Returns `isUserFixable`. */
    bool handleException(std::exception_ptr ex,
                         const std::string& primaryText,
                         const std::optional<gdx::FileHandle>& file = std::nullopt);

    bool handleException(const std::exception& ex,
                         const std::string& primaryText,
                         const std::optional<gdx::FileHandle>& file = std::nullopt);

    void showToast(const std::string& message, std::int64_t timeMs = 2000);
    void openConfirmPopup(const std::string& question,
                          const std::string& confirmText,
                          std::function<void()> action);
    PopupHandle openLoadingPopup();
    PopupHandle openCustomPopup();

    static const models::skins::SkinStrings& resolveSkinStrings();

    std::optional<gdx::FileHandle> selectedSave = std::nullopt;
    std::shared_ptr<gdx::Table> rightSideTable;
    std::shared_ptr<gdx::TextButton> deleteSaveButton;
    std::shared_ptr<gdx::CheckBox> showAutosavesCheckbox;
    std::shared_ptr<gdx::Label> errorLabel;
    std::shared_ptr<gdx::Stage> stage_;
    std::shared_ptr<gdx::Skin> skin_;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);

private:
    void initStageAndPickerPane();
    void onDeleteClicked();
    void updateShownSaves(bool showAutosaves);
    void selectExistingSave(const gdx::FileHandle& saveGameFile);
    void showSaveInfo(const gdx::FileHandle& saveGameFile);

    std::shared_ptr<VerticalFileListScrollPane> savesScrollPane_;
    std::shared_ptr<components::widgets::UncivTextField> searchSavesTextField_;
    bool disposed_ = false;
};

} // namespace unciv::ui::screens::savescreens
