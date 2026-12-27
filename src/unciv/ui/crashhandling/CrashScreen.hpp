#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"

#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::crashhandling {

/**
 * Screen to crash to when an otherwise unhandled exception or error is thrown.
 *
 * Displays a scrollable report containing platform, version, loaded rulesets,
 * active screen type, pathfinding configuration, system info, and exception
 * traceback, while lazily assembling the save mods and compressed save game
 * only when copying the full report to the clipboard.
 *
 * Mirrors `com.unciv.ui.crashhandling.CrashScreen : BaseScreen()` 1:1,
 * inheriting `gdx::Screen` directly until `BaseScreen` is translated and
 * integrating with higher-layer UI widgets (`ToastPopup`, `ImageGetter`,
 * `SkinStrings`, `SoundPlayer`, `BaseScreen`) via `RuntimeHooks`.
 */
class CrashScreen : public gdx::Screen {
public:
    /**
     * Runtime callbacks decoupling `CrashScreen` from not-yet-translated UI modules
     * (`BaseScreen`, `ToastPopup`, `ImageGetter`, `AutoScrollPane`, `IconTextButton`,
     * `SoundPlayer`, and platform stack-trace providers).
     */
    struct RuntimeHooks {
        /** Optional custom exception formatter (e.g. platform stack trace / demangler). */
        std::function<std::string(std::exception_ptr ex)> formatThrowable;

        /** Optional provider for the qualified class name of the previously active screen. */
        std::function<std::string()> getLastScreenType;

        /** Optional override for `ImageGetter.getImage(path)` (e.g. `"OtherIcons/Link"`). */
        std::function<std::shared_ptr<gdx::Actor>(const std::string& imagePath)> getImage;

        /** Optional override for `ToastPopup(message, crashScreen)`. */
        std::function<void(const std::string& message, CrashScreen& screen)> showToast;

        /** Optional override for `BaseScreen::skin`. */
        std::function<std::shared_ptr<gdx::Skin>()> getSkin;

        /** Optional override for `BaseScreen::skinStrings.getUiBackground("General/Border", tintColor)`. */
        std::function<std::shared_ptr<gdx::Drawable>(
            const std::string& path, const gdx::Color& tintColor)>
            getBorderDrawable;

        /** Optional override for `SoundPlayer.play(UncivSound.Click)` on button clicks. */
        std::function<void()> playClickSound;

        /** Optional hook invoked at screen construction (mirrors `System.gc()`). */
        std::function<void()> onBeforeLayout;
    };

    /**
     * Captured unhandled exception that triggered this crash screen.
     * Mirrors `val exception: Throwable`.
     */
    std::exception_ptr exception;

    /**
     * Text shown on screen. Deliberately excludes the save game/mods data (see `fullText()` / `getFullText()`) -
     * rendering that as part of a Label can itself OOM when we are already low on memory.
     * Mirrors `val displayedText`.
     */
    std::string displayedText;

    explicit CrashScreen(std::exception_ptr ex);
    explicit CrashScreen(const std::exception& ex);
    explicit CrashScreen(const std::string& message);
    ~CrashScreen() override;

    CrashScreen(const CrashScreen&) = delete;
    CrashScreen& operator=(const CrashScreen&) = delete;
    CrashScreen(CrashScreen&&) = delete;
    CrashScreen& operator=(CrashScreen&&) = delete;

    /**
     * Lazily computes and caches the full report including save mods and compressed save game.
     * Mirrors `private val fullText by lazy { displayedText + tryGetSaveMods() + tryGetSaveGame() }`.
     */
    const std::string& fullText() const;
    const std::string& getFullText() const { return fullText(); }

    /**
     * Whether the full report has been successfully copied to the clipboard.
     * Mirrors `var copied = false; private set`.
     */
    bool isCopied() const noexcept { return copied_; }

    /** Qualified class name of the screen active when this crash screen was constructed, or error note. */
    const std::string& lastScreenType() const noexcept { return lastScreenType_; }
    const std::string& getLastScreenType() const noexcept { return lastScreenType_; }

    /** Underlying Scene2D stage owning the crash screen layout and toast overlays. */
    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    /** Active UI skin used for labels and widgets on this screen. */
    const std::shared_ptr<gdx::Skin>& getSkin() const noexcept { return skin_; }

    /** Root layout table added to `stage_`. */
    const std::shared_ptr<gdx::Table>& getLayoutTable() const noexcept { return layoutTable_; }

    /** Action buttons exposed for programmatic interaction, accessibility, and unit tests. */
    const std::shared_ptr<gdx::Button>& getCopyButton() const noexcept { return copyButton_; }
    const std::shared_ptr<gdx::Button>& getReportButton() const noexcept { return reportButton_; }
    const std::shared_ptr<gdx::Button>& getCloseButton() const noexcept { return closeButton_; }

    /** Programmatic button triggers matching the click handlers wired in `makeActionButtonsTable()`. */
    void copyReportToClipboard();
    void openIssueTracker();
    void closeUnciv();
    void closeApplication() { closeUnciv(); }

    /** Mirrors `BaseScreen.isPortrait()` and `BaseScreen.isCrampedPortrait()`. */
    bool isPortrait() const;
    bool isCrampedPortrait() const;

    // gdx::Screen lifecycle overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void hide() override;
    void dispose() override;

    /** Formats an exception pointer into a printable trace string (mirrors `Throwable.stringify()`). */
    static std::string stringifyThrowable(std::exception_ptr ex);
    static std::string stringifyThrowable(const std::exception& ex);
    static std::string stringify(std::exception_ptr ex) { return stringifyThrowable(std::move(ex)); }
    static std::string stringify(const std::exception& ex) { return stringifyThrowable(ex); }

    /** Formats `gdx::ApplicationType` to its canonical Kotlin/LibGDX enum name. */
    static std::string applicationTypeName(gdx::ApplicationType type);

    /** Runtime hook registry management. */
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void initialize();

    /** @return The last active save game serialized as a compressed string if any, or an informational note otherwise. */
    std::string tryGetSaveGame() const;

    /** @return Mods from the last active save game (and permanent visual mods) if any, or an informational note otherwise. */
    std::string tryGetSaveMods() const;

    /**
     * @param message Error text (typically exception traceback).
     * @return Message with application, platform, and game state metadata.
     */
    std::string formatReport(std::string_view message) const;

    /** @return A Table containing the layout of the whole screen. */
    std::shared_ptr<gdx::Table> makeLayoutTable();

    /** @return Label for title at top of screen. */
    std::shared_ptr<gdx::Label> makeTitleLabel() const;

    /** @return Actor that displays a scrollable view of the error report text. */
    std::shared_ptr<gdx::Actor> makeErrorScroll();

    /** @return Label to give the user more information and context below the error report. */
    std::shared_ptr<gdx::Label> makeInstructionLabel() const;

    /** @return Table that displays decision buttons for the bottom of the screen. */
    std::shared_ptr<gdx::Table> makeActionButtonsTable();

    /** Displays a transient toast notification on this screen (via hook or built-in overlay). */
    void showToast(const std::string& message);

    /** Builds a translated Label with optional font size, color, and alignment (mirrors `String.toLabel`). */
    std::shared_ptr<gdx::Label> createLabel(const std::string& text,
                                            int fontSize,
                                            const gdx::Color& fontColor = gdx::Color::WHITE,
                                            int alignment = gdx::Align::left,
                                            bool hideIcons = false) const;

    /** Builds a button with optional left icon and translated label (mirrors `IconTextButton`). */
    std::shared_ptr<gdx::Button> createIconTextButton(const std::string& text,
                                                      std::shared_ptr<gdx::Actor> icon,
                                                      int fontSize,
                                                      const gdx::Color& fontColor = gdx::Color::WHITE) const;

    /** Wraps an actor inside a bordered Table (mirrors `Actor.addBorder`). */
    std::shared_ptr<gdx::Table> addBorder(std::shared_ptr<gdx::Actor> actor,
                                          float size,
                                          const gdx::Color& color,
                                          bool expandCell = false) const;

    /** Attaches a click listener that plays optional click sound and invokes `action`. */
    void attachOnClick(const std::shared_ptr<gdx::Actor>& actor, std::function<void()> action) const;

    std::string resolveLastScreenType() const;

    std::shared_ptr<gdx::Stage> stage_;
    std::shared_ptr<gdx::Skin> skin_;

    std::string lastScreenType_;
    mutable std::mutex fullTextMutex_;
    mutable std::optional<std::string> fullText_;
    bool copied_ = false;
    bool disposed_ = false;

    std::shared_ptr<gdx::Table> layoutTable_;
    std::shared_ptr<gdx::Label> errorLabel_;
    std::shared_ptr<gdx::ScrollPane> errorScrollPane_;
    std::shared_ptr<gdx::Button> copyButton_;
    std::shared_ptr<gdx::Button> reportButton_;
    std::shared_ptr<gdx::Button> closeButton_;
};

} // namespace unciv::ui::crashhandling
