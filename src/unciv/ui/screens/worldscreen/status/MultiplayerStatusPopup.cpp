#include "unciv/ui/screens/worldscreen/status/MultiplayerStatusPopup.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/MultiplayerFiles.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/multiplayerscreens/GameList.hpp"
#include "unciv/ui/screens/multiplayerscreens/MultiplayerHelpers.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::worldscreen::status {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MultiplayerStatusPopup::RuntimeHooks& hooksSlot() {
    static MultiplayerStatusPopup::RuntimeHooks hooks;
    return hooks;
}

/** Vertical button stack mirroring LibGDX `VerticalGroup` inside `PickerPane.rightSideGroup`. */
class VerticalButtonGroup : public gdx::WidgetGroup {
public:
    float getPrefWidth() const override {
        float maxW = 0.0f;
        for (const auto& child : children_) {
            if (child) {
                maxW = std::max(maxW, child->getPrefWidth());
            }
        }
        return maxW;
    }

    float getPrefHeight() const override {
        float totalH = 0.0f;
        for (const auto& child : children_) {
            if (child) {
                totalH += child->getPrefHeight();
            }
        }
        return totalH;
    }

    void layout() override {
        const float w = std::max(getWidth(), getPrefWidth());
        float curY = std::max(getHeight(), getPrefHeight());
        for (const auto& child : children_) {
            if (!child) {
                continue;
            }
            const float cw = child->getPrefWidth();
            const float ch = child->getPrefHeight();
            curY -= ch;
            child->setBounds((w - cw) * 0.5f, curY, cw, ch);
            child->validate();
        }
    }
};

/** Built-in Scene2D `PickerPane` layout mirroring `com.unciv.ui.screens.pickerscreens.PickerPane`. */
class DefaultPickerPaneTable : public gdx::Table {
public:
    static constexpr float screenSplit = 0.85f;
    static constexpr float maxBottomTableHeight = 150.0f;

    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::Table> bottomTable;
    gdx::Cell* scrollPaneCell = nullptr;
    gdx::Cell* bottomTableCell = nullptr;

    void layout() override {
        gdx::Table::layout();
        if (bottomTable && scrollPane) {
            const float clampedBottom = std::min(bottomTable->getHeight(), maxBottomTableHeight);
            bottomTable->setHeight(clampedBottom);
            const float totalHeight = scrollPane->getHeight() + clampedBottom;
            if (totalHeight > 0.0f) {
                const float split = std::max(scrollPane->getHeight() / totalHeight, screenSplit);
                const float topH = totalHeight * split;
                const float botH = std::min(totalHeight - topH, maxBottomTableHeight);
                scrollPane->setBounds(0.0f, botH, getWidth(), std::max(0.0f, totalHeight - botH));
                bottomTable->setBounds(0.0f, 0.0f, getWidth(), botH);
                scrollPane->validate();
                bottomTable->validate();
            }
        }
    }
};

} // namespace

void MultiplayerStatusPopup::PickerPaneHandle::setRightSideButtonEnabled(bool enabled) {
    if (setRightSideButtonEnabledFn) {
        setRightSideButtonEnabledFn(enabled);
    } else if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

MultiplayerStatusPopup::PickerPaneHandle MultiplayerStatusPopup::createDefaultPickerPane() {
    PickerPaneHandle handle;

    auto pane = std::make_shared<DefaultPickerPaneTable>();
    handle.actor = pane;
    handle.topTable = std::make_shared<gdx::Table>();
    handle.bottomTable = std::make_shared<gdx::Table>();
    handle.closeButton = components::extensions::toTextButton(Constants::close);
    handle.descriptionLabel = std::make_shared<gdx::Label>(
        "", basescreen::BaseScreen::defaultLabelStyle);
    handle.descriptionLabel->setWrap(true);
    handle.rightSideGroup = std::make_shared<VerticalButtonGroup>();
    handle.rightSideButton = components::extensions::toTextButton("");

    handle.bottomTable->add(handle.closeButton).pad(10.0f);

    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(handle.descriptionLabel).pad(10.0f).grow();
    handle.descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>(
        descriptionWithPad, basescreen::BaseScreen::getSkin());
    handle.bottomTable->add(handle.descriptionScroll).grow();

    components::extensions::disable(*handle.rightSideButton);
    handle.rightSideGroup->addActor(handle.rightSideButton);
    handle.bottomTable->add(handle.rightSideGroup).pad(10.0f).right();

    handle.scrollPane = std::make_shared<components::widgets::AutoScrollPane>(handle.topTable);

    pane->scrollPane = handle.scrollPane;
    pane->bottomTable = handle.bottomTable;
    pane->scrollPaneCell = &pane->add(handle.scrollPane).expand().fill();
    pane->row();
    pane->bottomTableCell = &pane->add(handle.bottomTable).growX();

    auto rightBtn = handle.rightSideButton;
    handle.setRightSideButtonEnabledFn = [rightBtn](bool enabled) {
        if (rightBtn) {
            components::extensions::setEnabled(*rightBtn, enabled);
        }
    };

    return handle;
}

MultiplayerStatusPopup::MultiplayerStatusPopup(basescreen::BaseScreen& screen)
    : popups::Popup(screen) {
    const auto hooks = getRuntimeHooks();
    pickerPane = hooks.createPickerPane ? hooks.createPickerPane() : createDefaultPickerPane();

    const float stageHeight = screen.getStage().getHeight();
    auto& pickerCell = add()
                           .width(700.0f)
                           .fillX()
                           .expandX()
                           .minHeight(stageHeight * 0.5f)
                           .maxHeight(stageHeight * 0.8f);

    auto gameList = std::make_shared<multiplayerscreens::GameList>(
        [this](const std::string& gameName) { gameSelected(gameName); });
    if (pickerPane.topTable) {
        pickerPane.topTable->add(gameList);
    }
    if (pickerPane.rightSideButton) {
        pickerPane.rightSideButton->setText(models::translations::tr("Load game"));
    }
    if (pickerPane.closeButton) {
        components::input::onClick(*pickerPane.closeButton, [this]() { close(); });
    }
    pickerCell.setActor(pickerPane.actor);

    basescreen::BaseScreen* screenPtr = &screen;
    if (pickerPane.rightSideButton) {
        components::input::onClick(*pickerPane.rightSideButton, [this, screenPtr]() {
            auto game = selectedGame;
            close();
            if (game != nullptr) {
                multiplayerscreens::MultiplayerHelpers::loadMultiplayerGame(screenPtr, game);
            }
        });
    }
}

void MultiplayerStatusPopup::gameSelected(const std::string& gameName) {
    auto& currentGame = UncivGame::current();
    if (!currentGame.onlineMultiplayer) {
        return;
    }
    auto multiplayerGame =
        currentGame.onlineMultiplayer->multiplayerFiles.getGameByName(gameName);
    if (!multiplayerGame) {
        return;
    }

    selectedGame = multiplayerGame;
    pickerPane.setRightSideButtonEnabled(true);
    if (pickerPane.rightSideButton) {
        pickerPane.rightSideButton->setText(
            models::translations::tr("Load [" + gameName + "]"));
    }
    if (pickerPane.descriptionLabel) {
        pickerPane.descriptionLabel->setText(
            multiplayerscreens::MultiplayerHelpers::buildDescriptionText(*multiplayerGame));
        if (pickerPane.descriptionScroll) {
            pickerPane.descriptionScroll->validate();
            const float desiredY = std::clamp(
                pickerPane.descriptionLabel->getPrefHeight() + 10.0f -
                    pickerPane.descriptionScroll->getHeight(),
                0.0f,
                8.0f);
            pickerPane.descriptionScroll->setScrollY(desiredY);
            pickerPane.descriptionScroll->updateVisualScroll();
        }
    }
}

void MultiplayerStatusPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

MultiplayerStatusPopup::RuntimeHooks MultiplayerStatusPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

void MultiplayerStatusPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen::status
