#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"

#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::multiplayerscreens {

/**
 * Helper facade for loading online multiplayer games, building human-readable
 * multiplayer game descriptions, displaying the Dropbox default-server warning,
 * and sharing popup / exception-formatting helpers across multiplayer screens.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.MultiplayerHelpers` 1:1.
 */
class MultiplayerHelpers {
public:
    /**
     * Lightweight Scene2D modal popup used by multiplayer screens when higher-layer
     * `ui::popups::Popup` hooks are not registered.
     */
    class ModalPopup : public gdx::Table {
    public:
        explicit ModalPopup(gdx::Stage& stageToShowOn);
        ~ModalPopup() override = default;

        gdx::Stage& getStageToShowOn() noexcept { return stageToShowOn_; }
        const gdx::Stage& getStageToShowOn() const noexcept { return stageToShowOn_; }

        gdx::Cell& addGoodSizedLabel(const std::string& text,
                                     int size = 18,
                                     bool hideIcons = false);
        gdx::Cell& addButton(const std::string& text,
                             std::function<void()> action,
                             const std::optional<gdx::TextButton::TextButtonStyle>& style =
                                 std::nullopt);
        gdx::Cell& addCloseButton(std::function<void()> action = nullptr,
                                  const std::optional<gdx::TextButton::TextButtonStyle>& style =
                                      std::nullopt);

        void open(bool force = false);
        void close();
        void reuseWith(const std::string& newText, bool withCloseButton = false);

        bool isOpen() const noexcept { return isOpen_; }

    private:
        gdx::Stage& stageToShowOn_;
        bool isOpen_ = false;
    };

    /**
     * Runtime callbacks decoupling `multiplayerscreens` from not-yet-translated
     * higher-layer UI modules (`BaseScreen`, `LoadGameScreen`, `Popup`, `ConfirmPopup`,
     * `ToastPopup`, `AuthPopup`). All hooks have full standalone Scene2D/engine defaults.
     */
    struct RuntimeHooks {
        /** Mirrors `LoadGameScreen.getLoadExceptionMessage(ex, primaryText)`. */
        std::function<std::pair<std::string, bool>(std::exception_ptr ex,
                                                   const std::string& primaryText)>
            getLoadExceptionMessage;

        /** Mirrors `LoadGameScreen.loadMissingMods(missingMods, onModDownloaded, onCompleted)`. */
        std::function<void(const std::vector<std::string>& missingMods,
                           std::function<void(const std::string&)> onModDownloaded,
                           std::function<void()> onCompleted)>
            loadMissingMods;

        /** Resolves the `gdx::Stage*` owned by a `BaseScreen` (falls back to `UncivGame` hooks). */
        std::function<gdx::Stage*(screens::basescreen::BaseScreen& screen)> getBaseScreenStage;

        /** Mirrors `ToastPopup(message, stage, time)`. */
        std::function<void(gdx::Stage& stage, const std::string& message, std::int64_t timeMs)>
            showToast;

        /** Mirrors `ConfirmPopup(stage, question, confirmText, isConfirmPositive, action).open()`. */
        std::function<void(gdx::Stage& stage,
                           const std::string& question,
                           const std::string& confirmText,
                           bool isConfirmPositive,
                           std::function<void()> action)>
            showConfirmPopup;

        /** Mirrors `AuthPopup(stage, authSuccessful).open(force)`. */
        std::function<void(gdx::Stage& stage,
                           std::function<void(bool)> authSuccessful,
                           bool force)>
            showAuthPopup;

        /** Mirrors `Popup(stage).apply { addGoodSizedLabel(message); open() }`. */
        std::function<std::shared_ptr<void>(gdx::Stage& stage, const std::string& message)>
            openMessagePopup;

        /** Mirrors `popup.close()`. */
        std::function<void(const std::shared_ptr<void>& popupHandle)> closePopup;

        /** Mirrors `popup.reuseWith(newText, withCloseButton)`. */
        std::function<void(const std::shared_ptr<void>& popupHandle,
                           const std::string& newText,
                           bool withCloseButton)>
            reusePopupWith;

        /** Optional override for `showDropboxWarning(stage)`. */
        std::function<void(gdx::Stage& stage)> showDropboxWarning;
    };

    MultiplayerHelpers() = delete;

    /**
     * Downloads and loads [selectedGame] asynchronously while showing a loading popup.
     * Mirrors `MultiplayerHelpers.loadMultiplayerGame(screen, selectedGame)`.
     */
    static void loadMultiplayerGame(
        screens::basescreen::BaseScreen* screen,
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame);

    static void loadMultiplayerGame(
        gdx::Stage* stage,
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame);

    static void loadMultiplayerGame(
        gdx::Stage& stage,
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& selectedGame);

    /**
     * Builds the localized multi-line status description for a multiplayer game preview,
     * including refresh errors, time since last refresh, current player and average turn time,
     * remaining turn timer, player civ / difficulty / turn, estimated wait time until the user's
     * turn, base ruleset, and active mods.
     *
     * Mirrors `MultiplayerHelpers.buildDescriptionText(multiplayerGamePreview)`.
     */
    static std::string buildDescriptionText(
        const logic::multiplayer::MultiplayerGamePreview& multiplayerGamePreview);

    static std::string buildDescriptionText(
        const std::shared_ptr<logic::multiplayer::MultiplayerGamePreview>& multiplayerGamePreview);

    /**
     * Displays a dismissible warning popup when the user is configured for the default
     * Dropbox multiplayer server and has not hidden the warning.
     *
     * Mirrors `MultiplayerHelpers.showDropboxWarning(screen)`.
     */
    static void showDropboxWarning(screens::basescreen::BaseScreen* screen);
    static void showDropboxWarning(gdx::Stage* stage);
    static void showDropboxWarning(gdx::Stage& stage);

    // --- Shared multiplayer screen UI & exception helpers ---

    /**
     * Formats an exception into `(translatedMessage, isUserFixable)`, delegating to
     * `RuntimeHooks::getLoadExceptionMessage` or `LoadGameScreen.getLoadExceptionMessage` fallback.
     */
    static std::pair<std::string, bool> getLoadExceptionMessage(
        std::exception_ptr ex,
        const std::string& primaryText = "Could not load game!");

    /**
     * Downloads missing mods via `RuntimeHooks::loadMissingMods` or the built-in GitHub
     * cache + API fallback mirroring `LoadGameScreen.loadMissingMods`.
     */
    static void loadMissingMods(
        const std::vector<std::string>& missingMods,
        std::function<void(const std::string&)> onModDownloaded,
        std::function<void()> onCompleted);

    /** Resolves a `BaseScreen*` to its `gdx::Stage*` via runtime hooks if available. */
    static gdx::Stage* resolveStage(screens::basescreen::BaseScreen* screen);

    /** Shows a transient toast notification on [stage] (via hook or built-in Scene2D toast). */
    static void showToast(gdx::Stage* stage,
                          const std::string& message,
                          std::int64_t timeMs = 2000);

    /** Shows a confirmation dialog on [stage] (via hook or built-in ModalPopup). */
    static void showConfirmPopup(gdx::Stage* stage,
                                 const std::string& question,
                                 const std::string& confirmText,
                                 bool isConfirmPositive,
                                 std::function<void()> action);

    /** Shows a server-authentication dialog on [stage] (via hook or built-in ModalPopup). */
    static void showAuthPopup(gdx::Stage* stage,
                              std::function<void(bool)> authSuccessful,
                              bool force = false);

    /** Creates the negative-styled `TextButtonStyle` matching `skin.get("negative", ...)`. */
    static gdx::TextButton::TextButtonStyle makeNegativeTextButtonStyle(
        const gdx::Skin* skin = nullptr);

    /** Shared helper constructing a standard Stage matching `BaseScreen`'s virtual height. */
    static std::shared_ptr<gdx::Stage> createScreenStage();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::screens::multiplayerscreens
