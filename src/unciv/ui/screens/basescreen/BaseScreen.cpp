#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/crashhandling/CrashScreen.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/FontLodBiasBatch.hpp"
#include "unciv/ui/screens/mainmenuscreen/MainMenuScreen.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <exception>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <typeindex>
#include <typeinfo>
#include <utility>

namespace unciv::ui::screens::basescreen {

namespace {

std::mutex& baseScreenHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

BaseScreen::RuntimeHooks& baseScreenHooksSlot() {
    static BaseScreen::RuntimeHooks hooks;
    return hooks;
}

BaseScreen::RuntimeHooks currentBaseScreenHooks() {
    std::lock_guard<std::mutex> lock(baseScreenHooksMutex());
    return baseScreenHooksSlot();
}

std::mutex& batchMutex() {
    static std::mutex mtx;
    return mtx;
}

std::shared_ptr<gdx::SpriteBatch>& sharedBatchSlot() {
    static std::shared_ptr<gdx::SpriteBatch> batch;
    return batch;
}

gdx::Color parseColorFromJson(const nlohmann::json& j, const gdx::Color& fallback) {
    if (j.is_string()) {
        return gdx::Color::valueOf(j.get<std::string>());
    }
    if (j.is_object()) {
        if (j.contains("hex") && j["hex"].is_string()) {
            return gdx::Color::valueOf(j["hex"].get<std::string>());
        }
        const float r = j.value("r", fallback.r);
        const float g = j.value("g", fallback.g);
        const float b = j.value("b", fallback.b);
        const float a = j.value("a", 1.0f);
        return gdx::Color(r, g, b, a);
    }
    return fallback;
}

void loadSkinJsonIntoSkin(gdx::Skin& targetSkin, const gdx::FileHandle& file) {
    if (!file.exists()) {
        return;
    }
    try {
        const nlohmann::json root = gdx::JsonParser::parseFile(file);
        if (!root.is_object()) {
            return;
        }
        const auto colorIt = root.find("com.badlogic.gdx.graphics.Color");
        if (colorIt != root.end() && colorIt->is_object()) {
            for (const auto& [name, val] : colorIt->items()) {
                targetSkin.add(name, parseColorFromJson(val, gdx::Color::WHITE));
            }
        }
    } catch (...) {
        // Skin.json may be absent or minimal in headless/test runs; keep programmatic defaults.
    }
}

} // namespace

// ============================================================================
// Static members
// ============================================================================

SceneDebugMode BaseScreen::enableSceneDebug = SceneDebugMode::None;
gdx::Color BaseScreen::clearColor(0.0f, 0.0f, 0.2f, 1.0f);
std::shared_ptr<gdx::Skin> BaseScreen::skin;
models::skins::SkinStrings BaseScreen::skinStrings;
gdx::TextButton::TextButtonStyle BaseScreen::defaultTextButtonStyle{
    gdx::Button::ButtonStyle{},
    std::make_shared<gdx::BitmapFont>(18.0f),
    gdx::Color(1.0f, 1.0f, 1.0f, 1.0f),
    gdx::Color(0.5f, 0.5f, 0.5f, 1.0f)};
gdx::TextButton::TextButtonStyle BaseScreen::disabledTextButtonStyle{
    gdx::Button::ButtonStyle{},
    std::make_shared<gdx::BitmapFont>(18.0f),
    gdx::Color(0.5f, 0.5f, 0.5f, 1.0f),
    gdx::Color(0.5f, 0.5f, 0.5f, 1.0f)};
gdx::Button::ButtonStyle BaseScreen::defaultButtonStyle{};
gdx::Label::LabelStyle BaseScreen::defaultLabelStyle{
    std::make_shared<gdx::BitmapFont>(18.0f),
    gdx::Color(1.0f, 1.0f, 1.0f, 1.0f),
    nullptr};
gdx::TextButton::TextButtonStyle BaseScreen::defaultCheckBoxStyle{
    gdx::Button::ButtonStyle{},
    std::make_shared<gdx::BitmapFont>(18.0f),
    gdx::Color(1.0f, 1.0f, 1.0f, 1.0f),
    gdx::Color(0.5f, 0.5f, 0.5f, 1.0f)};

// ============================================================================
// GLProfiler
// ============================================================================

void BaseScreen::GLProfiler::enable() {
    enabled_ = true;
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.setGlProfilerEnabled) {
        hooks.setGlProfilerEnabled(true);
    }
}

void BaseScreen::GLProfiler::disable() {
    enabled_ = false;
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.setGlProfilerEnabled) {
        hooks.setGlProfilerEnabled(false);
    }
}

void BaseScreen::GLProfiler::reset() {
    drawCalls_ = 0;
    textureBindings_ = 0;
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.resetGlProfiler) {
        hooks.resetGlProfiler();
    }
}

int BaseScreen::GLProfiler::getDrawCalls() const {
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.getGlDrawCalls) {
        return hooks.getGlDrawCalls();
    }
    return drawCalls_;
}

int BaseScreen::GLProfiler::getTextureBindings() const {
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.getGlTextureBindings) {
        return hooks.getGlTextureBindings();
    }
    return textureBindings_;
}

BaseScreen::GLProfiler& BaseScreen::glProfiler() {
    static GLProfiler profiler;
    return profiler;
}

// ============================================================================
// Companion batch & skin management
// ============================================================================

std::shared_ptr<gdx::SpriteBatch> BaseScreen::getBatchPtr() {
    std::lock_guard<std::mutex> lock(batchMutex());
    return sharedBatchSlot();
}

gdx::SpriteBatch& BaseScreen::getBatch() {
    std::lock_guard<std::mutex> lock(batchMutex());
    auto& slot = sharedBatchSlot();
    if (!slot) {
        slot = UncivStage::getBatch();
    }
    return *slot;
}

bool BaseScreen::isBatchInitialized() noexcept {
    std::lock_guard<std::mutex> lock(batchMutex());
    return sharedBatchSlot() != nullptr;
}

std::shared_ptr<gdx::SpriteBatch> BaseScreen::recreateBatch() {
    std::shared_ptr<gdx::SpriteBatch> newBatch = UncivStage::getBatch();
    std::lock_guard<std::mutex> lock(batchMutex());
    std::shared_ptr<gdx::SpriteBatch> oldBatch = std::move(sharedBatchSlot());
    sharedBatchSlot() = std::move(newBatch);
    return oldBatch;
}

gdx::Skin& BaseScreen::getSkin() {
    if (!skin) {
        skin = std::make_shared<gdx::Skin>();
    }
    return *skin;
}

void BaseScreen::setSkin() {
    components::fonts::Fonts::resetFont();
    skinStrings = models::skins::SkinStrings();

    auto fontPtr = components::fonts::Fonts::isFontInitialized()
        ? components::fonts::Fonts::fontPtr()
        : std::make_shared<gdx::BitmapFont>(components::fonts::Fonts::ORIGINAL_FONT_SIZE);

    auto newSkin = std::make_shared<gdx::Skin>();
    newSkin->add("default-clear", clearColor);
    newSkin->defaultFont = fontPtr;

    auto roundedRect = skinStrings.getUiBackground(
        "", std::string(models::skins::SkinStrings::roundedEdgeRectangleShape));
    newSkin->add("RoundedEdgeRectangle", roundedRect);

    auto rectangle = images::ImageGetter::getDrawable("");
    newSkin->add("Rectangle", rectangle);

    auto circle = images::ImageGetter::getCircleDrawable();
    if (circle) {
        circle->setMinWidth(20.0f);
        circle->setMinHeight(20.0f);
    }
    newSkin->add("Circle", circle);

    auto scrollbar = images::ImageGetter::getDrawable("");
    if (scrollbar) {
        scrollbar->setMinWidth(10.0f);
        scrollbar->setMinHeight(10.0f);
    }
    newSkin->add("Scrollbar", scrollbar);

    newSkin->add(
        "RectangleWithOutline",
        skinStrings.getUiBackground(
            "", std::string(models::skins::SkinStrings::rectangleWithOutlineShape)));
    newSkin->add(
        "Select-box",
        skinStrings.getUiBackground(
            "", std::string(models::skins::SkinStrings::selectBoxShape)));
    newSkin->add(
        "Select-box-pressed",
        skinStrings.getUiBackground(
            "", std::string(models::skins::SkinStrings::selectBoxPressedShape)));
    newSkin->add(
        "Checkbox",
        skinStrings.getUiBackground(
            "", std::string(models::skins::SkinStrings::checkboxShape)));
    newSkin->add(
        "Checkbox-pressed",
        skinStrings.getUiBackground(
            "", std::string(models::skins::SkinStrings::checkboxPressedShape)));

    if (gdx::Gdx::isInitialized()) {
        loadSkinJsonIntoSkin(*newSkin, gdx::Gdx::files().internal("Skin.json"));
    }

    skin = std::move(newSkin);

    defaultButtonStyle = gdx::Button::ButtonStyle{};
    defaultButtonStyle.up = roundedRect;
    defaultButtonStyle.down = roundedRect;
    defaultButtonStyle.disabled = roundedRect;

    defaultTextButtonStyle = gdx::TextButton::TextButtonStyle{};
    defaultTextButtonStyle.up = roundedRect;
    defaultTextButtonStyle.down = roundedRect;
    defaultTextButtonStyle.disabled = roundedRect;
    defaultTextButtonStyle.font = fontPtr;
    defaultTextButtonStyle.fontColor = gdx::Color::WHITE;
    defaultTextButtonStyle.disabledFontColor = gdx::Color::GRAY;

    disabledTextButtonStyle = defaultTextButtonStyle;
    disabledTextButtonStyle.fontColor = gdx::Color::GRAY;

    defaultCheckBoxStyle = defaultTextButtonStyle;
    defaultCheckBoxStyle.font = fontPtr;
    defaultCheckBoxStyle.fontColor = gdx::Color::WHITE;

    defaultLabelStyle = gdx::Label::LabelStyle{};
    defaultLabelStyle.font = fontPtr;
    defaultLabelStyle.fontColor = gdx::Color::WHITE;

    clearColor = skinStrings.skinConfig.clearColor;
}

// ============================================================================
// BaseScreen construction and lifecycle
// ============================================================================

BaseScreen::BaseScreen(ConstructionOptions options)
    : game(UncivGame::currentOrNull()),
      isGameStartScreen_(options.isGameStartScreen),
      isCrashScreen_(options.isCrashScreen) {
    // GameStartScreen is constructed before BaseScreen::setSkin() runs, so it cannot use the skin yet.
    if (!isGameStartScreen_) {
        fpsLabel_ = components::extensions::toLabel("");
        if (fpsLabel_) {
            fpsLabelContainer_ = std::make_shared<gdx::Table>();
            try {
                if (auto whiteDot = images::ImageGetter::getWhiteDotDrawable()) {
                    fpsLabelContainer_->setBackground(
                        whiteDot->tint(gdx::Color(0.0f, 0.0f, 0.4f, 1.0f)));
                }
            } catch (const std::exception&) {
                // This can fail if the images aren't available; happens in CrashScreen.
            }
            fpsLabelContainer_->pad(4.0f);
            fpsLabelContainer_->add(fpsLabel_);
        }
    }

    float height = 600.0f;
    if (UncivGame* g = resolveGame()) {
        height = models::metadata::GameSettings::screenSizeGetHeight(g->settings.screenSize);
    }
    if (height <= 0.0f) {
        height = 600.0f;
    }

    // ExtendViewport sets the minimum world size - the actual world size is fitted to screen aspect ratio.
    auto viewport = std::make_shared<gdx::ExtendViewport>(height, height);
    if (gdx::Gdx::isInitialized()) {
        const int screenW = std::max(1, gdx::Gdx::graphics().getWidth());
        const int screenH = std::max(1, gdx::Gdx::graphics().getHeight());
        viewport->update(screenW, screenH, true);
    }

    if (!isBatchInitialized()) {
        (void)recreateBatch();
    }
    stage = std::make_shared<UncivStage>(std::move(viewport), getBatchPtr());

    if (isActive(enableSceneDebug) && !isCrashScreen_ && !isGameStartScreen_) {
        stage->setSceneDebugMode();
    }

    components::input::installShortcutDispatcher(
        *stage, &globalShortcuts, [this]() { return createDispatcherVetoer(); });

    if (fpsLabelContainer_) {
        fpsLabelContainer_->pack();
        fpsLabelContainer_->setPosition(0.0f, stage->getHeight(), gdx::Align::topLeft);
        stage->addActor(fpsLabelContainer_);
    }
}

UncivGame* BaseScreen::resolveGame() const noexcept {
    if (game != nullptr) {
        return game;
    }
    return UncivGame::currentOrNull();
}

UncivGame& BaseScreen::getGame() const {
    if (game != nullptr) {
        return *game;
    }
    return UncivGame::current();
}

UncivStage& BaseScreen::getStage() const {
    if (!stage) {
        throw std::logic_error("BaseScreen stage is not initialized");
    }
    return *stage;
}

TutorialController& BaseScreen::getTutorialController() {
    if (!tutorialController_) {
        tutorialController_ = std::make_unique<TutorialController>(*this);
    }
    return *tutorialController_;
}

components::input::DispatcherVetoer BaseScreen::getShortcutDispatcherVetoer() {
    return {};
}

gdx::Actor* BaseScreen::getActivePopup() const {
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.getActivePopup) {
        return hooks.getActivePopup(*this);
    }
    return nullptr;
}

components::input::DispatcherVetoer BaseScreen::createDispatcherVetoer() {
    if (gdx::Actor* activePopupActor = getActivePopup()) {
        return components::input::KeyShortcutDispatcherVeto::createPopupBasedDispatcherVetoer(
            activePopupActor);
    }
    return getShortcutDispatcherVetoer();
}

void BaseScreen::show() {}

void BaseScreen::render(float delta) {
    (void)delta;

    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.glClearColorAndBuffer) {
        hooks.glClearColorAndBuffer(clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    }

    if (fpsLabel_ && fpsLabelContainer_) {
        fpsLabelContainer_->setVisible(utils::DebugUtils::SHOW_FPS);
        if (utils::DebugUtils::SHOW_FPS) {
            GLProfiler& profiler = glProfiler();
            if (!profiler.isEnabled()) {
                profiler.enable();
            }
            const int fps = gdx::Gdx::isInitialized()
                ? gdx::Gdx::graphics().getFramesPerSecond()
                : 0;
            std::ostringstream oss;
            oss << "FPS: " << fps
                << "\nDraw calls: " << profiler.getDrawCalls()
                << "\nBinds: " << profiler.getTextureBindings();
            fpsLabel_->setText(oss.str());
            profiler.reset();
            fpsLabelContainer_->toFront();
            fpsLabelContainer_->pack();
            fpsLabelContainer_->setPosition(0.0f, stage->getHeight(), gdx::Align::topLeft);
        } else if (glProfiler().isEnabled()) {
            glProfiler().disable();
        }
    }

    if (stage) {
        stage->act();
        screenreader::ScreenReaderController::onRender(*stage);
        stage->draw();
    }
}

void BaseScreen::resize(int width, int height) {
    auto* recreatable = dynamic_cast<RecreateOnResize*>(this);
    if (recreatable == nullptr) {
        if (stage && stage->getViewport()) {
            stage->getViewport()->update(width, height, true);
            if (auto root = stage->getRoot()) {
                root->setSize(stage->getWidth(), stage->getHeight());
            }
        }
    } else if (stage && stage->getViewport() &&
               (stage->getViewport()->getScreenWidth() != width ||
                stage->getViewport()->getScreenHeight() != height)) {
        if (UncivGame* g = resolveGame()) {
            g->replaceCurrentScreen([recreatable]() {
                return recreatable->recreate();
            });
        }
    }
    if (fpsLabelContainer_ && stage) {
        fpsLabelContainer_->setPosition(0.0f, stage->getHeight(), gdx::Align::topLeft);
    }
}

void BaseScreen::pause() {}

void BaseScreen::resume() {}

void BaseScreen::hide() {}

void BaseScreen::dispose() {
    if (stage) {
        stage->dispose();
    }
}

bool BaseScreen::isWorldScreenAutoPlaying() const {
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.isWorldScreenAutoPlaying) {
        return hooks.isWorldScreenAutoPlaying(*this);
    }
    if (const UncivGame* g = resolveGame()) {
        if (auto ws = g->worldScreen()) {
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.worldScreenToBaseScreen) {
                if (auto wsBase = gameHooks.worldScreenToBaseScreen(ws); wsBase.get() == this) {
                    const auto gameInfoHooks = logic::GameInfo::getRuntimeHooks();
                    if (gameInfoHooks.isAutoPlaying) {
                        return gameInfoHooks.isAutoPlaying();
                    }
                }
            }
        }
    }
    return false;
}

void BaseScreen::displayTutorial(
    models::TutorialTrigger tutorial, std::function<bool()> test) {
    const UncivGame* g = resolveGame();
    if (g != nullptr) {
        if (!g->settings.showTutorials) {
            return;
        }
        const std::string tutName(models::tutorialTriggerName(tutorial));
        if (g->settings.tutorialsShown.contains(tutName)) {
            return;
        }
    }
    if (isWorldScreenAutoPlaying()) {
        return;
    }
    if (test && !test()) {
        return;
    }
    getTutorialController().showTutorial(tutorial);
}

bool BaseScreen::isPortrait() const {
    if (!stage || !stage->getViewport()) {
        return false;
    }
    return stage->getViewport()->getScreenHeight() > stage->getViewport()->getScreenWidth();
}

bool BaseScreen::isCrampedPortrait() const {
    if (!isPortrait()) {
        return false;
    }
    const UncivGame* g = resolveGame();
    const float virtualHeight = (g != nullptr)
        ? models::metadata::GameSettings::screenSizeGetHeight(g->settings.screenSize)
        : 600.0f;
    return virtualHeight <= 700.0f;
}

bool BaseScreen::isNarrowerThan4to3() const {
    if (!stage) {
        return false;
    }
    return components::extensions::isNarrowerThan4to3(*stage);
}

void BaseScreen::openOptionsPopup(
    std::optional<popups::options::OptionsPopupPages> startingPage,
    bool withDebug,
    std::function<void()> onClose) {
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (hooks.openOptionsPopup) {
        hooks.openOptionsPopup(*this, startingPage, withDebug, std::move(onClose));
    }
}

void BaseScreen::openOptionsPopup(
    popups::options::OptionsPopupPages startingPage,
    bool withDebug,
    std::function<void()> onClose) {
    openOptionsPopup(std::optional<popups::options::OptionsPopupPages>(startingPage),
                     withDebug,
                     std::move(onClose));
}

models::ruleset::Ruleset BaseScreen::getCivilopediaRuleset() {
    if (const UncivGame* g = resolveGame()) {
        if (auto ws = g->worldScreen()) {
            const RuntimeHooks hooks = currentBaseScreenHooks();
            if (hooks.getWorldScreenRuleset) {
                if (auto rs = hooks.getWorldScreenRuleset(*ws); rs.has_value()) {
                    return *rs;
                }
            }
            const auto gameHooks = UncivGame::getRuntimeHooks();
            if (gameHooks.getWorldScreenGameInfo) {
                if (auto gi = gameHooks.getWorldScreenGameInfo(*ws)) {
                    return gi->ruleset;
                }
            }
            if (g->gameInfo) {
                return g->gameInfo->ruleset;
            }
        }

        const auto mainMenuScreens = g->getScreensOfType<mainmenuscreen::MainMenuScreen>();
        for (const auto& screenPtr : mainMenuScreens) {
            if (auto* menu = dynamic_cast<mainmenuscreen::MainMenuScreen*>(screenPtr.get())) {
                return menu->getCivilopediaRuleset();
            }
        }
    }

    const std::string& gnkName =
        models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_GnK);
    if (const auto* rs = models::ruleset::RulesetCache::instance().get(gnkName)) {
        return *rs;
    }
    throw std::runtime_error("Default ruleset '" + gnkName + "' not found in RulesetCache");
}

void BaseScreen::openCivilopedia(const std::string& link) {
    openCivilopedia(getCivilopediaRuleset(), link);
}

void BaseScreen::openCivilopedia(const models::ruleset::Ruleset& ruleset, const std::string& link) {
    UncivGame* g = resolveGame();
    if (g == nullptr) {
        return;
    }
    const RuntimeHooks hooks = currentBaseScreenHooks();
    if (!hooks.createCivilopediaScreen) {
        return;
    }
    g->pushScreen([factory = hooks.createCivilopediaScreen, ruleset, link]() {
        return factory(ruleset, link);
    });
}

// ============================================================================
// Cross-module runtime hook registration
// ============================================================================

void BaseScreen::registerRuntimeHooks() {
    // 1. UncivGame::RuntimeHooks
    {
        auto hooks = UncivGame::getRuntimeHooks();
        if (!hooks.recreateBaseScreenBatch) {
            hooks.recreateBaseScreenBatch = []() {
                (void)BaseScreen::recreateBatch();
            };
        }
        if (!hooks.setBaseScreenSkin) {
            hooks.setBaseScreenSkin = []() {
                BaseScreen::setSkin();
            };
        }
        if (!hooks.baseScreenToGdxScreen) {
            hooks.baseScreenToGdxScreen = [](const std::shared_ptr<BaseScreen>& screen) {
                return std::static_pointer_cast<gdx::Screen>(screen);
            };
        }
        if (!hooks.gdxScreenToBaseScreen) {
            hooks.gdxScreenToBaseScreen = [](const std::shared_ptr<gdx::Screen>& screen) {
                return std::dynamic_pointer_cast<BaseScreen>(screen);
            };
        }
        if (!hooks.isGameStartScreen) {
            hooks.isGameStartScreen = [](const BaseScreen& screen) {
                return screen.isGameStartScreenFlag();
            };
        }
        if (!hooks.getScreenStage) {
            hooks.getScreenStage = [](BaseScreen& screen) -> gdx::Stage* {
                return screen.getStagePtr().get();
            };
        }
        if (!hooks.disposeBaseScreen) {
            hooks.disposeBaseScreen = [](BaseScreen& screen) {
                screen.dispose();
            };
        }
        if (!hooks.resumeBaseScreen) {
            hooks.resumeBaseScreen = [](BaseScreen& screen) {
                screen.resume();
            };
        }
        if (!hooks.resizeBaseScreen) {
            hooks.resizeBaseScreen = [](BaseScreen& screen, int width, int height) {
                screen.resize(width, height);
            };
        }
        if (!hooks.getScreenTypeIndex) {
            hooks.getScreenTypeIndex = [](const BaseScreen& screen) {
                return std::type_index(typeid(screen));
            };
        }
        if (!hooks.describeBaseScreen) {
            hooks.describeBaseScreen = [](const BaseScreen& screen) {
                return std::string(typeid(screen).name());
            };
        }
        UncivGame::setRuntimeHooks(std::move(hooks));
    }

    // 2. GUI::RuntimeHooks
    {
        auto hooks = GUI::getRuntimeHooks();
        if (!hooks.openScreenCivilopedia) {
            hooks.openScreenCivilopedia = [](BaseScreen& screen, const std::string& link) {
                screen.openCivilopedia(link);
            };
        }
        GUI::setRuntimeHooks(std::move(hooks));
    }

    // 3. ImageGetter::RuntimeHooks
    {
        auto hooks = images::ImageGetter::getRuntimeHooks();
        if (!hooks.setBaseScreenSkin) {
            hooks.setBaseScreenSkin = []() {
                BaseScreen::setSkin();
            };
        }
        if (!hooks.getUiBackground) {
            hooks.getUiBackground = [](const std::string& path,
                                       const std::optional<std::string>& defaultShape,
                                       const std::optional<gdx::Color>& tintColor) {
                return BaseScreen::skinStrings.getUiBackground(path, defaultShape, tintColor);
            };
        }
        images::ImageGetter::setRuntimeHooks(std::move(hooks));
    }

    // 4. Scene2dExtensionsHooks
    {
        auto hooks = components::extensions::getScene2dExtensionsHooks();
        if (!hooks.getSkin) {
            hooks.getSkin = []() -> gdx::Skin* {
                return BaseScreen::skin.get();
            };
        }
        if (!hooks.getSkinStrings) {
            hooks.getSkinStrings = []() -> models::skins::SkinStrings* {
                return &BaseScreen::skinStrings;
            };
        }
        if (!hooks.getClearColor) {
            hooks.getClearColor = []() {
                return BaseScreen::clearColor;
            };
        }
        if (!hooks.getDefaultLabelStyle) {
            hooks.getDefaultLabelStyle = []() {
                return BaseScreen::defaultLabelStyle;
            };
        }
        if (!hooks.getDefaultTextButtonStyle) {
            hooks.getDefaultTextButtonStyle = []() {
                return BaseScreen::defaultTextButtonStyle;
            };
        }
        if (!hooks.getDisabledTextButtonStyle) {
            hooks.getDisabledTextButtonStyle = []() {
                return BaseScreen::disabledTextButtonStyle;
            };
        }
        components::extensions::setScene2dExtensionsHooks(std::move(hooks));
    }

    // 5. IconTextButton::RuntimeHooks
    {
        auto hooks = images::IconTextButton::getRuntimeHooks();
        if (!hooks.getButtonStyle) {
            hooks.getButtonStyle = []() {
                return BaseScreen::defaultButtonStyle;
            };
        }
        images::IconTextButton::setRuntimeHooks(std::move(hooks));
    }

    // 6. CrashScreen::RuntimeHooks
    {
        auto hooks = crashhandling::CrashScreen::getRuntimeHooks();
        if (!hooks.getSkin) {
            hooks.getSkin = []() {
                return BaseScreen::skin;
            };
        }
        if (!hooks.getBorderDrawable) {
            hooks.getBorderDrawable = [](const std::string& path, const gdx::Color& tintColor)
                -> std::shared_ptr<gdx::Drawable> {
                return BaseScreen::skinStrings.getUiBackground(path, std::nullopt, tintColor);
            };
        }
        crashhandling::CrashScreen::setRuntimeHooks(std::move(hooks));
    }

    // 7. MipmappedFontTexture::RuntimeHooks
    TextureArraySpriteBatch::registerMipmappedFontTextureHook();
}

void BaseScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(baseScreenHooksMutex());
    baseScreenHooksSlot() = std::move(hooks);
}

BaseScreen::RuntimeHooks BaseScreen::getRuntimeHooks() {
    return currentBaseScreenHooks();
}

void BaseScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(baseScreenHooksMutex());
    baseScreenHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::basescreen
