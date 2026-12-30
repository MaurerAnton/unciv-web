#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/screens/basescreen/SceneDebugMode.hpp"
#include "unciv/ui/screens/basescreen/TutorialController.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

// Forward declarations for higher-layer popups and screens translated in other batches.
namespace unciv::ui::popups::options {
enum class OptionsPopupPages;
} // namespace unciv::ui::popups::options

namespace unciv::ui::screens {
namespace mainmenuscreen {
class MainMenuScreen;
} // namespace mainmenuscreen

namespace worldscreen {
class WorldScreen;
} // namespace worldscreen
} // namespace unciv::ui::screens

namespace unciv::ui::screens::basescreen {

class BaseScreen;

/**
 * Marker interface for screens that must be recreated when the window/viewport is resized.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.RecreateOnResize` 1:1.
 */
class RecreateOnResize {
public:
    virtual ~RecreateOnResize() = default;
    virtual std::shared_ptr<BaseScreen> recreate() = 0;
};

/**
 * Construction flags mirroring upstream constructor type checks (`this !is GameStartScreen`,
 * `this !is CrashScreen`), since C++ base constructors cannot inspect derived dynamic types.
 */
struct BaseScreenConstructionOptions {
    bool isGameStartScreen = false;
    bool isCrashScreen = false;
};

/**
 * Abstract base class for all Unciv screens, managing the `UncivStage`, global shortcut
 * dispatcher, FPS/GL profiler overlay, tutorial display, skin/batch statics, Options popup,
 * and Civilopedia navigation.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.BaseScreen : Screen` 1:1.
 */
class BaseScreen : public gdx::Screen, public std::enable_shared_from_this<BaseScreen> {
public:
    using ConstructionOptions = BaseScreenConstructionOptions;

    /**
     * Lightweight OpenGL profiler wrapper mirroring `com.badlogic.gdx.graphics.profiling.GLProfiler`
     * used for `DebugUtils::SHOW_FPS`.
     */
    class GLProfiler {
    public:
        bool isEnabled() const noexcept { return enabled_; }
        void enable();
        void disable();
        void reset();

        int getDrawCalls() const;
        int getTextureBindings() const;

        void recordDrawCall() noexcept { ++drawCalls_; }
        void recordTextureBinding() noexcept { ++textureBindings_; }

    private:
        bool enabled_ = false;
        int drawCalls_ = 0;
        int textureBindings_ = 0;
    };

    /**
     * Runtime callbacks decoupling `BaseScreen` from not-yet-translated popups and screens
     * (`Popup`, `OptionsPopup`, `CivilopediaScreen`, `WorldScreen`, `GameStartScreen`)
     * as well as optional platform GL clear / profiler bindings.
     */
    struct RuntimeHooks {
        /** Mirrors `this.activePopup` (`com.unciv.ui.popups.activePopup`). */
        std::function<gdx::Actor*(const BaseScreen& screen)> getActivePopup;

        /** Mirrors `this is GameStartScreen`. */
        std::function<bool(const BaseScreen& screen)> isGameStartScreen;

        /** Mirrors `this is WorldScreen && this.autoPlay.isAutoPlaying()`. */
        std::function<bool(const BaseScreen& screen)> isWorldScreenAutoPlaying;

        /**
         * Mirrors `OptionsPopup(this, startingPage, withDebug, onClose).open(force = true)`.
         * `startingPage == std::nullopt` corresponds to `OptionsPopup.defaultPage` (`Gameplay`).
         */
        std::function<void(
            BaseScreen& screen,
            std::optional<popups::options::OptionsPopupPages> startingPage,
            bool withDebug,
            std::function<void()> onClose)>
            openOptionsPopup;

        /** Mirrors `CivilopediaScreen(ruleset, link = link)`. */
        std::function<std::shared_ptr<BaseScreen>(
            const models::ruleset::Ruleset& ruleset, const std::string& link)>
            createCivilopediaScreen;

        /** Mirrors `worldScreen.gameInfo.ruleset`. */
        std::function<std::optional<models::ruleset::Ruleset>(
            const worldscreen::WorldScreen& worldScreen)>
            getWorldScreenRuleset;

        /** Mirrors `Gdx.gl.glClearColor(r, g, b, a); Gdx.gl.glClear(GL_COLOR_BUFFER_BIT);`. */
        std::function<void(float r, float g, float b, float a)> glClearColorAndBuffer;

        /** Optional GL backend draw-call / binding profiler hooks. */
        std::function<void(bool enabled)> setGlProfilerEnabled;
        std::function<void()> resetGlProfiler;
        std::function<int()> getGlDrawCalls;
        std::function<int()> getGlTextureBindings;
    };

    // --- Companion statics mirroring `BaseScreen.Companion` ---

    static SceneDebugMode enableSceneDebug;

    /**
     * Color to use for empty sections of the screen.
     * Gets overwritten by `SkinConfig::clearColor` after starting Unciv.
     */
    static gdx::Color clearColor;

    /** Shared UI skin populated by `setSkin()`. */
    static std::shared_ptr<gdx::Skin> skin;

    /** Active skin string resolver populated by `setSkin()`. */
    static models::skins::SkinStrings skinStrings;

    /** Default widget styles populated by `setSkin()` (mirroring `skin.get(*Style)`). */
    static gdx::TextButton::TextButtonStyle defaultTextButtonStyle;
    static gdx::TextButton::TextButtonStyle disabledTextButtonStyle;
    static gdx::Button::ButtonStyle defaultButtonStyle;
    static gdx::Label::LabelStyle defaultLabelStyle;
    static gdx::TextButton::TextButtonStyle defaultCheckBoxStyle;

    /** Shared across all screens. GL-context bound; recreated via `recreateBatch()`. */
    static std::shared_ptr<gdx::SpriteBatch> getBatchPtr();
    static gdx::SpriteBatch& getBatch();
    static bool isBatchInitialized() noexcept;

    /**
     * Creates a new shared batch according to current settings, replacing the old one.
     * The old one is NOT disposed - screens still showing may draw with it until replaced.
     * @return the previous batch, or `nullptr` if there was none.
     */
    static std::shared_ptr<gdx::SpriteBatch> recreateBatch();

    static bool isSkinInitialized() noexcept { return skin != nullptr; }
    static gdx::Skin& getSkin();
    static const std::shared_ptr<gdx::Skin>& getSkinPtr() noexcept { return skin; }

    /** Rebuilds `Fonts`, `skinStrings`, `skin`, default widget styles, and `clearColor`. */
    static void setSkin();

    /** Shared across all screens - wraps GL counters for `DebugUtils::SHOW_FPS`. */
    static GLProfiler& glProfiler();

    /**
     * Registers `BaseScreen` integration hooks on `UncivGame`, `GUI`, `ImageGetter`,
     * `Scene2dExtensions`, `IconTextButton`, and `CrashScreen` while preserving any
     * already-registered higher-layer callbacks.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    // --- Public instance fields mirroring `BaseScreen.kt` ---

    /** Pointer to active `UncivGame::Current` (may be null in standalone headless tests). */
    UncivGame* game = nullptr;

    /** Primary `UncivStage` for this screen. */
    std::shared_ptr<UncivStage> stage;

    /**
     * Keyboard shortcuts global to the screen. While public and modifiable, prefer
     * `keyShortcuts(actor)` on the appropriate `gdx::Actor` when possible.
     */
    components::input::KeyShortcutDispatcher globalShortcuts;

    ~BaseScreen() override = default;

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    UncivGame& getGame() const;
    UncivStage& getStage() const;
    const std::shared_ptr<UncivStage>& getStagePtr() const noexcept { return stage; }

    /**
     * Returns the active `gdx::Stage` for input/screen-reader/a11y integration hooks.
     * Derived adapters wrapping standalone `gdx::Screen` subclasses override this to expose
     * the wrapped screen's stage rather than the empty forwarding stage.
     */
    virtual gdx::Stage* getActiveStagePtr() const noexcept { return stage.get(); }

    /**
     * Hook allowing derived screens to supply a key shortcut vetoer that can exclude parts
     * of the Stage Actor hierarchy from the search. Only called if no `Popup` is active.
     */
    virtual components::input::DispatcherVetoer getShortcutDispatcherVetoer();

    // gdx::Screen lifecycle overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override;
    void resume() override;
    void hide() override;
    void dispose() override;

    void displayTutorial(models::TutorialTrigger tutorial,
                         std::function<bool()> test = nullptr);

    /** @return `true` if the screen is higher than it is wide. */
    bool isPortrait() const;

    /** @return `true` if the screen is higher than it is wide and virtual height is at most 700. */
    bool isCrampedPortrait() const;

    /** @return `true` if the screen is narrower than 4:3 landscape. */
    bool isNarrowerThan4to3() const;

    virtual void openOptionsPopup(
        std::optional<popups::options::OptionsPopupPages> startingPage = std::nullopt,
        bool withDebug = false,
        std::function<void()> onClose = {});

    void openOptionsPopup(
        popups::options::OptionsPopupPages startingPage,
        bool withDebug = false,
        std::function<void()> onClose = {});

    /**
     * Determine a `Ruleset` for Civilopedia to use (works without a running game loaded).
     * Searches `WorldScreen`, then any `MainMenuScreen` on `screenStack`, falling back to
     * `BaseRuleset::Civ_V_GnK`.
     */
    virtual models::ruleset::Ruleset getCivilopediaRuleset();

    /** Opens Civilopedia using `getCivilopediaRuleset()`. */
    virtual void openCivilopedia(const std::string& link = "");

    /** Helper overload opening `CivilopediaScreen` for an explicit `ruleset`. */
    void openCivilopedia(const models::ruleset::Ruleset& ruleset, const std::string& link = "");

    bool isGameStartScreenFlag() const noexcept { return isGameStartScreen_; }
    bool isCrashScreenFlag() const noexcept { return isCrashScreen_; }

protected:
    explicit BaseScreen(ConstructionOptions options = {});

    /** Lazily constructed `TutorialController(this)`. */
    TutorialController& getTutorialController();

    UncivGame* resolveGame() const noexcept;

private:
    components::input::DispatcherVetoer createDispatcherVetoer();
    gdx::Actor* getActivePopup() const;
    bool isWorldScreenAutoPlaying() const;

    bool isGameStartScreen_ = false;
    bool isCrashScreen_ = false;
    std::unique_ptr<TutorialController> tutorialController_;
    std::shared_ptr<gdx::Label> fpsLabel_;
    std::shared_ptr<gdx::Table> fpsLabelContainer_;
};

} // namespace unciv::ui::screens::basescreen
