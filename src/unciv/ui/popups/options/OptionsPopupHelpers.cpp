#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>
#include <utility>

namespace unciv::ui::popups::options {

namespace {

std::mutex& optionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

OptionsPopupHelpers::RuntimeHooks& optionsHooksSlot() {
    static OptionsPopupHelpers::RuntimeHooks hooks;
    return hooks;
}

std::atomic<int>& fallbackSceneDebugModeSlot() {
    static std::atomic<int> mode{static_cast<int>(SceneDebugModeOption::None)};
    return mode;
}

const gdx::Skin& fallbackSkinInstance() {
    static const gdx::Skin skin;
    return skin;
}

const models::skins::SkinStrings& fallbackSkinStringsInstance() {
    static const models::skins::SkinStrings skinStrings;
    return skinStrings;
}

bool isExternalUrl(std::string_view link) {
    return gdx::str::startsWith(link, "http://") ||
           gdx::str::startsWith(link, "https://") ||
           gdx::str::startsWith(link, "mailto:");
}

gdx::Color parseFormattedLineColor(const std::string& colorSpec, bool hasLink) {
    if (colorSpec.empty()) {
        return hasLink ? gdx::Color::valueOf("#82B1FF") : gdx::Color::WHITE;
    }
    const std::string upper = gdx::str::toUpper(colorSpec);
    if (upper == "WHITE") return gdx::Color::WHITE;
    if (upper == "BLACK") return gdx::Color::BLACK;
    if (upper == "RED") return gdx::Color::RED;
    if (upper == "GREEN") return gdx::Color::GREEN;
    if (upper == "BLUE") return gdx::Color::BLUE;
    if (upper == "YELLOW") return gdx::Color::YELLOW;
    if (upper == "GOLD") return gdx::Color::GOLD;
    if (upper == "ORANGE") return gdx::Color::ORANGE;
    if (upper == "GRAY" || upper == "GREY") return gdx::Color::GRAY;
    if (upper == "LIGHT_GRAY") return gdx::Color::LIGHT_GRAY;
    if (upper == "DARK_GRAY") return gdx::Color::DARK_GRAY;
    if (upper == "FIREBRICK") return gdx::Color::FIREBRICK;
    if (upper == "SCARLET") return gdx::Color::SCARLET;
    if (upper == "LIME") return gdx::Color::LIME;
    if (upper == "CYAN") return gdx::Color::CYAN;
    if (upper == "SKY") return gdx::Color::SKY;
    if (upper == "SALMON") return gdx::Color::SALMON;
    if (upper == "CORAL") return gdx::Color::CORAL;
    if (upper == "PINK") return gdx::Color::PINK;
    if (upper == "MAGENTA") return gdx::Color::MAGENTA;
    if (upper == "PURPLE") return gdx::Color::PURPLE;
    if (upper == "VIOLET") return gdx::Color::VIOLET;
    if (upper == "MAROON") return gdx::Color::MAROON;
    if (upper == "BROWN") return gdx::Color::BROWN;
    if (upper == "TAN") return gdx::Color::TAN;
    if (upper == "TEAL") return gdx::Color::TEAL;
    if (upper == "NAVY") return gdx::Color::NAVY;
    if (upper == "ROYAL") return gdx::Color::ROYAL;
    if (upper == "SLATE") return gdx::Color::SLATE;
    if (upper == "OLIVE") return gdx::Color::OLIVE;
    if (upper == "FOREST") return gdx::Color::FOREST;
    if (upper == "CHARTREUSE") return gdx::Color::CHARTREUSE;
    if (upper == "GOLDENROD") return gdx::Color::GOLDENROD;
    if (upper == "CLEAR") return gdx::Color::CLEAR;
    return gdx::Color::valueOf(colorSpec);
}

/**
 * Standalone Scene2D modal popup table implementing [ModalPopupHandle] when the
 * parent `unciv::ui::popups::Popup` hook is not installed.
 */
class StandaloneModalPopup final : public ModalPopupHandle {
public:
    StandaloneModalPopup(gdx::Stage* stage,
                         const std::string& message,
                         const gdx::Color& color,
                         bool withCloseButton)
        : stage_(stage), table_(std::make_shared<gdx::Table>()) {
        table_->setBackground(OptionsPopupHelpers::resolveSkinStrings().getUiBackground(
            "General/PopupTable", models::skins::SkinStrings::roundedEdgeRectangleShape));
        table_->pad(20.0f);
        table_->defaults().pad(5.0f);
        populate(message, color, withCloseButton);
    }

    void reuseWith(const std::string& text, bool withCloseButton) override {
        table_->clearChildren();
        populate(text, gdx::Color::WHITE, withCloseButton);
        table_->pack();
        if (stage_ != nullptr) {
            components::extensions::center(*table_, *stage_);
        }
    }

    void close() override {
        if (table_) {
            table_->remove();
        }
    }

    void open(bool force) override {
        (void)force;
        if (stage_ == nullptr || !table_) {
            return;
        }
        table_->pack();
        components::extensions::center(*table_, *stage_);
        if (table_->getParent() == nullptr) {
            stage_->addActor(table_);
        }
        table_->setVisible(true);
    }

private:
    void populate(const std::string& message, const gdx::Color& color, bool withCloseButton) {
        const float maxW = (stage_ != nullptr ? stage_->getWidth() * 0.7f : 400.0f);
        auto label = std::make_shared<components::widgets::WrappableLabel>(message, maxW, color);
        label->setWrap(true);
        label->setAlignment(gdx::Align::center);
        table_->add(label).row();
        if (withCloseButton) {
            auto closeBtn = components::extensions::toTextButton(Constants::close);
            std::weak_ptr<gdx::Table> weakTable = table_;
            components::input::onClick(*closeBtn, [weakTable]() {
                if (auto locked = weakTable.lock()) {
                    locked->remove();
                }
            });
            table_->add(closeBtn).padTop(10.0f).row();
        }
    }

    gdx::Stage* stage_ = nullptr;
    std::shared_ptr<gdx::Table> table_;
};

void renderMarkupFallbackTo(gdx::Table& table,
                            const std::vector<objectdescriptions::FormattedLineData>& lines,
                            float labelWidth,
                            std::function<void(const std::string&)> linkAction) {
    constexpr float kEmptyLineHeight = 10.0f;
    constexpr float kSeparatorTopPadding = 10.0f;
    constexpr float kSeparatorBottomPadding = 10.0f;

    for (const auto& line : lines) {
        if (line.isEmpty()) {
            table.add().padTop(kEmptyLineHeight).row();
            continue;
        }
        if (line.separator) {
            const float sepHeight =
                (line.size == objectdescriptions::FormattedLineData::kDefaultSize)
                    ? 2.0f
                    : static_cast<float>(line.size);
            components::extensions::addSeparator(
                table, parseFormattedLineColor(line.color, false), 1, sepHeight)
                .pad(kSeparatorTopPadding, 0.0f, kSeparatorBottomPadding, 0.0f);
            continue;
        }

        std::shared_ptr<gdx::Actor> actor;
        if (!line.extraImage.empty()) {
            std::shared_ptr<gdx::Image> img;
            if (auto found = images::ImageGetter::findExternalImage(line.extraImage)) {
                img = images::ImageGetter::getExternalImage(*found);
            } else {
                img = images::ImageGetter::getExternalImage(line.extraImage);
            }
            if (!std::isnan(line.imageSize) && line.imageSize > 0.0f) {
                const float prefW = img->getPrefWidth();
                const float prefH = img->getPrefHeight();
                if (prefW > 0.0f && prefH > 0.0f) {
                    const float aspect = prefH / prefW;
                    img->setSize(line.imageSize, line.imageSize * aspect);
                } else {
                    img->setSize(line.imageSize, line.imageSize);
                }
            }
            actor = img;
        } else {
            const bool hasLink = !line.link.empty();
            const gdx::Color displayColor = parseFormattedLineColor(line.color, hasLink);
            const int fontSize =
                (line.size != objectdescriptions::FormattedLineData::kDefaultSize)
                    ? line.size
                    : Constants::defaultFontSize;
            const int alignment = line.centered ? gdx::Align::center : gdx::Align::left;
            if (labelWidth > 0.0f) {
                auto wl = std::make_shared<components::widgets::WrappableLabel>(
                    line.text, labelWidth, displayColor, fontSize);
                wl->setWrap(true);
                wl->setAlignment(alignment);
                actor = wl;
            } else {
                actor = components::extensions::toLabel(line.text, displayColor, fontSize, alignment);
            }
        }

        if (!line.link.empty()) {
            if (isExternalUrl(line.link)) {
                const std::string linkCopy = line.link;
                components::input::onClick(*actor, [linkCopy]() {
                    if (gdx::Gdx::isInitialized()) {
                        gdx::Gdx::net().openURI(linkCopy);
                    }
                });
                components::input::onRightClick(*actor, [linkCopy]() {
                    if (gdx::Gdx::isInitialized()) {
                        gdx::Gdx::app().getClipboard().setContents(linkCopy);
                    }
                });
            } else if (linkAction) {
                const std::string linkCopy = line.link;
                auto actionCopy = linkAction;
                components::input::onClick(*actor, [actionCopy, linkCopy]() {
                    actionCopy(linkCopy);
                });
            }
        }

        const int cellAlign = line.centered ? gdx::Align::center : gdx::Align::left;
        if (labelWidth == 0.0f) {
            table.add(actor).align(cellAlign).row();
        } else {
            table.add(actor).width(labelWidth).align(cellAlign).row();
        }
    }
    table.pack();
}

} // namespace

// --- SceneDebugModeOption helpers ---

const std::array<SceneDebugModeOption, SCENE_DEBUG_MODE_OPTION_COUNT>& sceneDebugModeEntries() {
    static constexpr std::array<SceneDebugModeOption, SCENE_DEBUG_MODE_OPTION_COUNT> kEntries = {
        SceneDebugModeOption::None,
        SceneDebugModeOption::Tables,
        SceneDebugModeOption::All,
        SceneDebugModeOption::VisibleActors
    };
    return kEntries;
}

const std::string& sceneDebugModeLabel(SceneDebugModeOption mode) {
    static const std::string kOff = "Off";
    static const std::string kTables = "Tables";
    static const std::string kAll = "All actors";
    static const std::string kVisible = "Visible actors";
    switch (mode) {
        case SceneDebugModeOption::None: return kOff;
        case SceneDebugModeOption::Tables: return kTables;
        case SceneDebugModeOption::All: return kAll;
        case SceneDebugModeOption::VisibleActors: return kVisible;
    }
    return kOff;
}

std::string sceneDebugModeToString(SceneDebugModeOption mode) {
    return models::translations::tr(sceneDebugModeLabel(mode));
}

// --- NotificationScrollSetting helpers ---

const std::array<NotificationScrollSetting, NOTIFICATION_SCROLL_SETTING_COUNT>&
notificationScrollSettingEntries() {
    static constexpr std::array<NotificationScrollSetting, NOTIFICATION_SCROLL_SETTING_COUNT>
        kEntries = {
            NotificationScrollSetting::Disabled,
            NotificationScrollSetting::Hidden,
            NotificationScrollSetting::Visible,
            NotificationScrollSetting::Permanent
        };
    return kEntries;
}

const std::string& notificationScrollSettingName(NotificationScrollSetting setting) {
    static const std::string kDisabled = "Disabled";
    static const std::string kHidden = "Hidden";
    static const std::string kVisible = "Visible";
    static const std::string kPermanent = "Permanent";
    switch (setting) {
        case NotificationScrollSetting::Disabled: return kDisabled;
        case NotificationScrollSetting::Hidden: return kHidden;
        case NotificationScrollSetting::Visible: return kVisible;
        case NotificationScrollSetting::Permanent: return kPermanent;
    }
    return kVisible;
}

// --- OptionsPopupHelpers hook management ---

void OptionsPopupHelpers::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(optionsHooksMutex());
    optionsHooksSlot() = std::move(hooks);
}

OptionsPopupHelpers::RuntimeHooks OptionsPopupHelpers::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(optionsHooksMutex());
    return optionsHooksSlot();
}

void OptionsPopupHelpers::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(optionsHooksMutex());
    optionsHooksSlot() = RuntimeHooks{};
}

// --- OptionsPopupHelpers content helpers ---

gdx::Cell& OptionsPopupHelpers::addHeader(gdx::Table& table, const std::string& text) const {
    if (!table.getChildren().empty()) {
        components::extensions::addSeparator(table);
    }
    gdx::Cell& cell =
        table.add(components::extensions::toLabel(text, gdx::Color::WHITE, Constants::headingFontSize));
    cell.colspan(2);
    cell.spaceTop_ = 10.0f;
    cell.row();
    return cell;
}

void OptionsPopupHelpers::addCheckboxInitial(gdx::Table& table,
                                             const std::string& text,
                                             bool initialState,
                                             bool updateWorld,
                                             bool newRow,
                                             std::function<void(bool)> action) const {
    auto checkbox = components::extensions::toCheckBox(
        text,
        initialState,
        [updateWorld, cb = std::move(action)](bool checked) {
            if (cb) {
                cb(checked);
            }
            if (updateWorld && GUI::getWorldScreenIfActive() != nullptr) {
                GUI::setUpdateWorldOnNextRender();
            }
        });
    if (newRow) {
        table.add(checkbox).colspan(2).left().row();
    } else {
        table.add(checkbox).left();
    }
}

void OptionsPopupHelpers::addCheckbox(gdx::Table& table,
                                      const std::string& text,
                                      MutableProperty<bool> settingsProperty,
                                      bool updateWorld,
                                      std::function<void(bool)> action) const {
    const bool initial = settingsProperty.get();
    addCheckboxInitial(
        table,
        text,
        initial,
        updateWorld,
        /*newRow=*/true,
        [prop = std::move(settingsProperty), cb = std::move(action)](bool checked) {
            prop.set(checked);
            if (cb) {
                cb(checked);
            }
        });
}

void OptionsPopupHelpers::addTranslatedSelectBox(
    gdx::Table& table,
    const std::string& text,
    MutableProperty<std::string> property,
    const std::vector<std::string>& items,
    std::function<void(const std::string&)> action) const {
    table.add(components::extensions::toLabel(text)).left().fillX();
    auto select = std::make_shared<components::widgets::TranslatedSelectBox>(items, property.get());
    table.add(select).pad(10.0f).minWidth(getRightWidgetMinWidth()).right().row();

    std::weak_ptr<components::widgets::TranslatedSelectBox> weakSelect = select;
    components::input::onChange(
        *select,
        [weakSelect, prop = std::move(property), cb = std::move(action)](gdx::ChangeEvent*) {
            auto locked = weakSelect.lock();
            if (!locked) {
                return;
            }
            const auto selectedOpt = locked->getSelected();
            if (!selectedOpt.has_value()) {
                return;
            }
            const std::string& newValue = selectedOpt->value;
            prop.set(newValue);
            if (cb) {
                cb(newValue);
            }
        });
}

gdx::Cell& OptionsPopupHelpers::addSlider(gdx::Table& table,
                                          const std::string& text,
                                          MutableProperty<float> property,
                                          float minVal,
                                          float maxVal,
                                          float step,
                                          std::function<std::string(float)> getTipText,
                                          std::function<void(float)> action) const {
    return addSlider<float>(
        table,
        text,
        property.get(),
        minVal,
        maxVal,
        step,
        std::move(getTipText),
        [prop = std::move(property), cb = std::move(action)](float value, bool dragging) {
            if (!dragging && cb) {
                cb(value);
            }
            prop.set(value);
        });
}

gdx::Cell& OptionsPopupHelpers::addWrapped(gdx::Table& table,
                                           bool newRow,
                                           const std::function<void(gdx::Table&)>& block) const {
    auto wrapper = std::make_shared<gdx::Table>();
    if (block) {
        block(*wrapper);
    }
    gdx::Cell& cell = table.add(wrapper);
    if (newRow) {
        cell.fillX().colspan(2).row();
    }
    return cell;
}

void OptionsPopupHelpers::reloadWorldAndOptions() const {
    const OptionsPopupPages pageToReopen = getActivePage();
    utils::Concurrency::run("Reload from options", [pageToReopen]() {
        const RuntimeHooks hooks = getRuntimeHooks();
        const auto gameHooks = UncivGame::getRuntimeHooks();

        utils::withGLContext([&hooks, &gameHooks]() {
            // We have to run setSkin before the screen is rebuilt else changing skins
            // would only load the new SkinConfig after the next rebuild.
            if (hooks.setBaseScreenSkin) {
                hooks.setBaseScreenSkin();
            } else if (gameHooks.setBaseScreenSkin) {
                gameHooks.setBaseScreenSkin();
            }
        });

        // Rendering type may have changed - screens rebuilt below pick up the new shared batch.
        utils::withGLContext([&hooks, &gameHooks]() {
            if (hooks.recreateBaseScreenBatch) {
                hooks.recreateBaseScreenBatch();
            } else if (gameHooks.recreateBaseScreenBatch) {
                gameHooks.recreateBaseScreenBatch();
            }
        });

        if (!UncivGame::isCurrentInitialized()) {
            return;
        }
        UncivGame& game = UncivGame::current();
        const auto screen = game.getScreen();
        if (screen != nullptr) {
            const bool isWorld =
                hooks.isWorldScreen
                    ? hooks.isWorldScreen(*screen)
                    : (gameHooks.asWorldScreen && gameHooks.asWorldScreen(screen) != nullptr);
            const bool isMainMenu =
                hooks.isMainMenuScreen
                    ? hooks.isMainMenuScreen(*screen)
                    : (gameHooks.asMainMenuScreen && gameHooks.asMainMenuScreen(screen) != nullptr);

            if (isWorld) {
                game.reloadWorldscreen();
            } else if (isMainMenu) {
                utils::withGLContext([&game, &hooks, &gameHooks]() {
                    if (hooks.createMainMenuScreen) {
                        game.replaceCurrentScreen(hooks.createMainMenuScreen);
                    } else if (gameHooks.createMainMenuScreen) {
                        game.replaceCurrentScreen(gameHooks.createMainMenuScreen);
                    }
                });
            }
        }

        utils::withGLContext([pageToReopen, &hooks]() {
            if (!UncivGame::isCurrentInitialized()) {
                return;
            }
            const auto currentScreen = UncivGame::current().getScreen();
            if (currentScreen != nullptr && hooks.openOptionsPopup) {
                hooks.openOptionsPopup(*currentScreen, pageToReopen);
            }
        });
    });
}

void OptionsPopupHelpers::reopenOptions(bool force) const {
    const OptionsPopupPages page = getActivePage();
    utils::Concurrency::run("Reload from options", [force, page]() {
        if (!force && !utils::Concurrency::isSingleThreadedPlatform()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        utils::withGLContext([force, page]() {
            if (!UncivGame::isCurrentInitialized()) {
                return;
            }
            const auto screen = UncivGame::current().getScreen();
            if (screen == nullptr) {
                return;
            }
            const RuntimeHooks hooks = getRuntimeHooks();
            if (force && hooks.closeActiveOptionsPopup) {
                hooks.closeActiveOptionsPopup(*screen);
            }
            if (hooks.hasOpenPopups && hooks.hasOpenPopups(*screen)) {
                return;
            }
            if (hooks.openOptionsPopup) {
                hooks.openOptionsPopup(*screen, page);
            }
        });
    });
}

// --- Static utilities ---

void OptionsPopupHelpers::setTableCellActor(gdx::Table& table,
                                            gdx::Cell& cell,
                                            std::shared_ptr<gdx::Actor> newActor) {
    if (cell.actor) {
        table.removeActor(cell.actor.get());
    }
    cell.setActor(newActor);
    if (newActor) {
        table.addActor(std::move(newActor));
    }
    table.invalidateHierarchy();
}

const gdx::Skin& OptionsPopupHelpers::resolveSkin() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        if (const gdx::Skin* skin = hooks.getSkin()) {
            return *skin;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkin) {
        if (const gdx::Skin* skin = extHooks.getSkin()) {
            return *skin;
        }
    }
    return fallbackSkinInstance();
}

const models::skins::SkinStrings& OptionsPopupHelpers::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const models::skins::SkinStrings* skinStrings = hooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const models::skins::SkinStrings* skinStrings = extHooks.getSkinStrings()) {
            return *skinStrings;
        }
    }
    return fallbackSkinStringsInstance();
}

std::optional<gdx::TextButton::TextButtonStyle>
OptionsPopupHelpers::resolveNegativeTextButtonStyle() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getNegativeTextButtonStyle) {
        return hooks.getNegativeTextButtonStyle();
    }
    gdx::TextButton::TextButtonStyle style;
    const gdx::Skin& skin = resolveSkin();
    if (skin.defaultFont) {
        style.font = skin.defaultFont;
    }
    style.fontColor = gdx::Color::WHITE;
    style.up = std::make_shared<gdx::ColorDrawable>(gdx::Color::FIREBRICK);
    return style;
}

int OptionsPopupHelpers::resolveAndroidApiVersion() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getAndroidApiVersion) {
        return hooks.getAndroidApiVersion();
    }
    return 0;
}

std::string OptionsPopupHelpers::resolveGpuRendererString() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGpuRendererString) {
        return hooks.getGpuRendererString();
    }
    return "OpenGL";
}

SceneDebugModeOption OptionsPopupHelpers::getSceneDebugMode() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getEnableSceneDebug) {
        return hooks.getEnableSceneDebug();
    }
    return static_cast<SceneDebugModeOption>(fallbackSceneDebugModeSlot().load());
}

void OptionsPopupHelpers::setSceneDebugMode(SceneDebugModeOption mode) {
    fallbackSceneDebugModeSlot().store(static_cast<int>(mode));
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setEnableSceneDebug) {
        hooks.setEnableSceneDebug(mode);
    }
}

void OptionsPopupHelpers::applyStageSceneDebugMode(gdx::Stage* stage, SceneDebugModeOption mode) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.applyStageSceneDebugMode) {
        hooks.applyStageSceneDebugMode(stage, mode);
    }
}

void OptionsPopupHelpers::renderMarkupLinesTo(
    gdx::Table& table,
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth,
    std::function<void(const std::string&)> linkAction) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.renderMarkupTo) {
        hooks.renderMarkupTo(table, lines, labelWidth, std::move(linkAction));
        return;
    }
    renderMarkupFallbackTo(table, lines, labelWidth, std::move(linkAction));
}

std::shared_ptr<gdx::Table> OptionsPopupHelpers::renderMarkupLines(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth,
    float padding,
    std::function<void(const std::string&)> linkAction) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(padding).align(gdx::Align::left);
    renderMarkupLinesTo(*table, lines, labelWidth, std::move(linkAction));
    return table;
}

std::shared_ptr<ModalPopupHandle> OptionsPopupHelpers::openMessagePopup(
    gdx::Stage* stage,
    const std::string& message,
    const gdx::Color& color,
    bool withCloseButton,
    bool force) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showMessagePopup) {
        if (auto handle = hooks.showMessagePopup(stage, message, color, withCloseButton, force)) {
            return handle;
        }
    }
    auto popup = std::make_shared<StandaloneModalPopup>(stage, message, color, withCloseButton);
    popup->open(force);
    return popup;
}

void OptionsPopupHelpers::openConfirmPopup(gdx::Stage* stage,
                                           const std::string& question,
                                           const std::string& confirmText,
                                           std::function<void()> onConfirm,
                                           bool force) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup) {
        hooks.showConfirmPopup(stage, question, confirmText, std::move(onConfirm), force);
        return;
    }
    if (stage == nullptr) {
        return;
    }

    auto table = std::make_shared<gdx::Table>();
    table->setBackground(resolveSkinStrings().getUiBackground(
        "General/PopupTable", models::skins::SkinStrings::roundedEdgeRectangleShape));
    table->pad(20.0f);
    table->defaults().pad(5.0f);

    auto promptLabel = components::extensions::toLabel(question);
    promptLabel->setAlignment(gdx::Align::center);
    table->add(promptLabel).colspan(2).row();

    std::weak_ptr<gdx::Table> weakTable = table;
    auto cancelBtn = components::extensions::toTextButton(Constants::cancel);
    components::input::onClick(*cancelBtn, [weakTable]() {
        if (auto locked = weakTable.lock()) {
            locked->remove();
        }
    });

    auto confirmBtn =
        components::extensions::toTextButton(confirmText, resolveNegativeTextButtonStyle());
    components::input::onClick(*confirmBtn, [weakTable, cb = std::move(onConfirm)]() {
        if (auto locked = weakTable.lock()) {
            locked->remove();
        }
        if (cb) {
            cb();
        }
    });

    table->add(cancelBtn).padRight(8.0f);
    table->add(confirmBtn).padLeft(8.0f).row();
    table->pack();
    components::extensions::center(*table, *stage);
    stage->addActor(table);
}

void OptionsPopupHelpers::openToastPopup(const std::string& message,
                                         gdx::Stage* stage,
                                         screens::basescreen::BaseScreen* screen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToastPopup) {
        hooks.showToastPopup(message, stage, screen);
        return;
    }
    gdx::Stage* targetStage = stage;
    if (targetStage == nullptr && screen != nullptr && hooks.getScreenStage) {
        targetStage = hooks.getScreenStage(*screen);
    }
    if (targetStage == nullptr) {
        return;
    }

    auto toast = std::make_shared<gdx::Table>();
    toast->setBackground(resolveSkinStrings().getUiBackground(
        "General/PopupTable", models::skins::SkinStrings::roundedEdgeRectangleShape));
    toast->pad(12.0f);
    auto label = std::make_shared<components::widgets::WrappableLabel>(
        message, targetStage->getWidth() / 2.0f);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    toast->add(label).width(targetStage->getWidth() / 2.0f);
    toast->pack();
    components::extensions::center(*toast, *targetStage);
    toast->setY(targetStage->getHeight() - (toast->getHeight() + 20.0f));

    std::weak_ptr<gdx::Table> weakToast = toast;
    components::input::onClick(*toast, [weakToast]() {
        if (auto locked = weakToast.lock()) {
            locked->remove();
        }
    });
    toast->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(2.0f),
        gdx::Actions::removeActor()
    }));
    targetStage->addActor(toast);
}

void OptionsPopupHelpers::openAuthPopup(gdx::Stage* stage,
                                        std::function<void(bool)> onAuthComplete,
                                        bool force) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showAuthPopup) {
        hooks.showAuthPopup(stage, std::move(onAuthComplete), force);
        return;
    }
    if (stage == nullptr) {
        if (onAuthComplete) {
            onAuthComplete(false);
        }
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setBackground(resolveSkinStrings().getUiBackground(
        "General/PopupTable", models::skins::SkinStrings::roundedEdgeRectangleShape));
    popup->pad(20.0f);
    popup->defaults().pad(5.0f);

    auto passwordField = std::make_shared<components::widgets::UncivTextField>("Password");
    passwordField->setPasswordMode(true);
    auto authButton = components::extensions::toTextButton("Authenticate");
    auto headerLabel = components::extensions::toLabel("Please enter your server password");
    headerLabel->setAlignment(gdx::Align::center);

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto sharedCb = std::make_shared<std::function<void(bool)>>(std::move(onAuthComplete));

    components::input::onClick(*authButton, [weakPopup, passwordField, headerLabel, sharedCb]() {
        const std::string enteredPassword = passwordField->getText();
        utils::Concurrency::run([weakPopup, headerLabel, sharedCb, enteredPassword]() {
            bool ok = false;
            try {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().onlineMultiplayer) {
                    ok = UncivGame::current().onlineMultiplayer->multiplayerServer.authenticate(
                        enteredPassword);
                }
            } catch (const std::exception&) {
                ok = false;
            }
            utils::Concurrency::runOnGLThread([weakPopup, headerLabel, sharedCb, ok]() {
                if (ok) {
                    if (*sharedCb) {
                        (*sharedCb)(true);
                    }
                    if (auto locked = weakPopup.lock()) {
                        locked->remove();
                    }
                } else {
                    headerLabel->setText(models::translations::tr("Authentication failed"));
                }
            });
        });
    });

    auto closeBtn = components::extensions::toTextButton(
        Constants::close, resolveNegativeTextButtonStyle());
    components::input::onClick(*closeBtn, [weakPopup, sharedCb]() {
        if (*sharedCb) {
            (*sharedCb)(false);
        }
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    });

    popup->add(headerLabel).colspan(2).row();
    popup->add(passwordField).colspan(2).growX().pad(16.0f, 0.0f, 16.0f, 0.0f).row();
    popup->add(closeBtn).growX().padRight(8.0f);
    popup->add(authButton).growX().padLeft(8.0f).row();
    popup->pack();
    components::extensions::center(*popup, *stage);
    stage->addActor(popup);
}

} // namespace unciv::ui::popups::options
