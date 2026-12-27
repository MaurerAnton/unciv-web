#include "unciv/ui/popups/options/OptionsPopup.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/GUI.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <exception>
#include <utility>

namespace unciv::ui::popups::options {

namespace {

class ClickBehindListener final : public gdx::InputListener {
public:
    explicit ClickBehindListener(OptionsPopup* popup) : popup_(popup) {}

    bool touchDown(gdx::InputEvent& event, float x, float y, int, int) override {
        if (popup_ == nullptr || !popup_->clickBehindToClose) {
            return false;
        }
        if (popup_->settings != nullptr && popup_->settings->forbidPopupClickBehindToClose) {
            return false;
        }
        if (popup_->innerTable != nullptr) {
            const float ix = popup_->innerTable->getX();
            const float iy = popup_->innerTable->getY();
            const float iw = popup_->innerTable->getWidth();
            const float ih = popup_->innerTable->getHeight();
            const bool inside = (x >= ix && x <= ix + iw && y >= iy && y <= iy + ih);
            if (!inside) {
                event.handle();
                popup_->close();
                return true;
            }
        }
        return false;
    }

private:
    OptionsPopup* popup_ = nullptr;
};

gdx::Stage* resolveStageForScreen(screens::basescreen::BaseScreen* screen) {
    if (screen == nullptr) {
        return nullptr;
    }
    const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
    if (hooks.getScreenStage) {
        if (gdx::Stage* stage = hooks.getScreenStage(*screen)) {
            return stage;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        return gameHooks.getScreenStage(*screen);
    }
    return nullptr;
}

UncivGame* resolveGameForScreen(screens::basescreen::BaseScreen* screen) {
    if (screen != nullptr) {
        const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
        if (hooks.getScreenGame) {
            if (UncivGame* gamePtr = hooks.getScreenGame(*screen)) {
                return gamePtr;
            }
        }
    }
    return UncivGame::currentOrNull();
}

bool resolvePortraitForScreen(screens::basescreen::BaseScreen* screen, gdx::Stage* stage) {
    if (screen != nullptr) {
        const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
        if (hooks.isScreenPortrait) {
            return hooks.isScreenPortrait(*screen);
        }
    }
    if (stage != nullptr) {
        return stage->getHeight() > stage->getWidth();
    }
    return false;
}

} // namespace

OptionsPopup::OptionsPopup(screens::basescreen::BaseScreen* screen,
                           OptionsPopupPages selectPage,
                           bool withDebug,
                           std::function<void()> onClose,
                           std::optional<std::string> subSelect)
    : stageToShowOn(resolveStageForScreen(screen)),
      game(resolveGameForScreen(screen)),
      settings(game != nullptr ? &game->settings : nullptr),
      innerTable(std::make_shared<gdx::Table>()),
      selectPage_(selectPage),
      onClose_(std::move(onClose)),
      subSelect_(std::move(subSelect)) {
    initialize(screen, resolvePortraitForScreen(screen, stageToShowOn), withDebug);
}

OptionsPopup::OptionsPopup(gdx::Stage* stage,
                           UncivGame* gameInstance,
                           bool isPortrait,
                           OptionsPopupPages selectPage,
                           bool withDebug,
                           std::function<void()> onClose,
                           std::optional<std::string> subSelect)
    : stageToShowOn(stage),
      game(gameInstance != nullptr ? gameInstance : UncivGame::currentOrNull()),
      settings(game != nullptr ? &game->settings : nullptr),
      innerTable(std::make_shared<gdx::Table>()),
      selectPage_(selectPage),
      onClose_(std::move(onClose)),
      subSelect_(std::move(subSelect)) {
    initialize(nullptr, isPortrait, withDebug);
}

void OptionsPopup::initialize(screens::basescreen::BaseScreen* screen,
                              bool isPortrait,
                              bool withDebug) {
    clickBehindToClose = true;
    setFillParent(true);
    setTouchable(gdx::Touchable::enabled);

    if (settings != nullptr && settings->addCompletedTutorialTask("Open the options table")) {
        const auto hooks = OptionsPopupHelpers::getRuntimeHooks();
        if (screen != nullptr && hooks.setWorldScreenShouldUpdate) {
            hooks.setWorldScreenShouldUpdate(*screen, true);
        } else {
            GUI::setUpdateWorldOnNextRender();
        }
    }

    innerTable->setBackground(OptionsPopupHelpers::resolveSkinStrings().getUiBackground(
        "General/PopupTable", models::skins::SkinStrings::roundedEdgeRectangleShape));
    innerTable->pad(0.0f);

    const float stageWidth = stageToShowOn != nullptr ? stageToShowOn->getWidth() : 1280.0f;
    const float stageHeight = stageToShowOn != nullptr ? stageToShowOn->getHeight() : 720.0f;

    rightWidgetMinWidth = (stageWidth < 600.0f) ? 200.0f : 240.0f;
    const float tabMaxWidth = isPortrait ? (stageWidth - 10.0f) : (0.8f * stageWidth);
    tabMinWidth = 0.6f * stageWidth;
    const float tabMaxHeight = 0.8f * stageHeight;

    // Since all pages initialize their content late on activation, use tabMaxHeight for tabMinHeight.
    tabs = std::make_shared<components::widgets::TabbedPager>(
        tabMinWidth,
        tabMaxWidth,
        tabMaxHeight,
        tabMaxHeight,
        /*headerFontSize=*/21,
        /*headerFontColor=*/gdx::Color::WHITE,
        /*highlightColor=*/gdx::Color::BLUE,
        /*backgroundColor=*/gdx::Color::CLEAR,
        /*headerPadding=*/10.0f,
        /*separatorColor=*/gdx::Color::CLEAR,
        /*shortcutScreen=*/screen,
        /*capacity=*/static_cast<int>(OPTIONS_POPUP_PAGES_COUNT));

    innerTable->add(tabs).pad(0.0f).grow().row();
    add(innerTable).center();

    const std::string activeLanguage =
        settings != nullptr ? settings->language : std::string(Constants::english);

    for (OptionsPopupPages page : OptionsPopupPagesUtil::entries()) {
        if (!OptionsPopupPagesUtil::visible(page, withDebug)) {
            continue;
        }
        auto content = OptionsPopupPagesUtil::getContent(page, *this);
        tabs->addPage(OptionsPopupPagesUtil::label(page),
                      content,
                      OptionsPopupPagesUtil::getIcon(page, activeLanguage),
                      24.0f);
        pageIndex_.insertOrAssign(page, content);
    }

    tabs->decorateHeader(components::extensions::getCloseButton(
        50.0f,
        std::nullopt,
        std::nullopt,
        gdx::Color::RED,
        [this]() { close(); }));

    addListener(std::make_shared<ClickBehindListener>(this));

    pack(); // Needed to show the background.
    if (stageToShowOn != nullptr) {
        components::extensions::center(*this, *stageToShowOn);
    }
}

OptionsPopupPages OptionsPopup::getActivePage() const {
    if (tabs != nullptr) {
        const int activeIdx = tabs->getActivePage();
        if (activeIdx >= 0 && activeIdx < static_cast<int>(OPTIONS_POPUP_PAGES_COUNT)) {
            return OptionsPopupPagesUtil::get(activeIdx);
        }
    }
    return selectPage_;
}

void OptionsPopup::open(bool force) {
    (void)force;
    if (stageToShowOn != nullptr) {
        try {
            auto self = shared_from_this();
            if (getParent() == nullptr) {
                stageToShowOn->addActor(self);
            }
        } catch (const std::bad_weak_ptr&) {
            // Standalone non-shared instance: still complete layout and visibility updates.
        }
    }
    pack();
    if (stageToShowOn != nullptr) {
        components::extensions::center(*this, *stageToShowOn);
    }
    isOpen_ = true;
    setVisible(true);
    for (const auto& listener : showListeners) {
        if (listener) {
            listener();
        }
    }
}

void OptionsPopup::close() {
    if (game != nullptr && game->musicController != nullptr) {
        game->musicController->onChange(nullptr);
    }
    if (stageToShowOn != nullptr) {
        components::extensions::center(*this, *stageToShowOn);
    }
    if (tabs != nullptr) {
        tabs->selectPage(-1, false);
    }
    if (settings != nullptr) {
        settings->save();
    }
    if (onClose_) {
        onClose_(); // activate the passed 'on close' callback
    }
    isOpen_ = false;
    for (const auto& listener : closeListeners) {
        if (listener) {
            listener();
        }
    }
    remove();
}

void OptionsPopup::setVisible(bool visible) {
    gdx::Table::setVisible(visible);
    if (!visible) {
        return;
    }
    if (tabs == nullptr || tabs->getActivePage() >= 0) {
        return;
    }
    if (auto* pagePtr = pageIndex_.getPtr(selectPage_); pagePtr != nullptr && *pagePtr != nullptr) {
        (*pagePtr)->subSelect(subSelect_);
    }

    const auto keys = pageIndex_.keys();
    int selectedIndex = -1;
    for (int i = 0; i < static_cast<int>(keys.size()); ++i) {
        if (keys[static_cast<std::size_t>(i)] == selectPage_) {
            selectedIndex = i;
            break;
        }
    }
    if (selectedIndex >= 0) {
        tabs->selectPage(selectedIndex);
    }
}

} // namespace unciv::ui::popups::options
