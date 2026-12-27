#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::multiplayerscreens {

class MultiplayerScreen;

/**
 * Picker screen for joining/adding an existing online multiplayer game by Game ID
 * and optional local game name.
 *
 * Mirrors `com.unciv.ui.screens.multiplayerscreens.AddMultiplayerGameScreen : PickerScreen()` 1:1.
 */
class AddMultiplayerGameScreen : public gdx::Screen {
public:
    /**
     * Runtime hooks decoupling screen pop from not-yet-translated `BaseScreen`.
     */
    struct RuntimeHooks {
        /** Invoked when popping this screen (`Back` / after adding a game). */
        std::function<void()> popScreen;
    };

    explicit AddMultiplayerGameScreen(MultiplayerScreen& multiplayerScreen);
    explicit AddMultiplayerGameScreen(MultiplayerScreen* multiplayerScreen);
    ~AddMultiplayerGameScreen() override;

    // PickerScreen / widget accessors
    gdx::Stage& getStage() noexcept { return *stage_; }
    const gdx::Stage& getStage() const noexcept { return *stage_; }
    std::shared_ptr<gdx::Stage> getStagePtr() const noexcept { return stage_; }

    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable_; }
    const std::shared_ptr<gdx::TextButton>& getCloseButton() const noexcept { return closeButton_; }
    const std::shared_ptr<gdx::TextButton>& getRightSideButton() const noexcept {
        return rightSideButton_;
    }
    const std::shared_ptr<components::widgets::UncivTextField>& getGameNameTextField()
        const noexcept {
        return gameNameTextField_;
    }
    const std::shared_ptr<components::widgets::UncivTextField>& getGameIDTextField()
        const noexcept {
        return gameIDTextField_;
    }
    const std::shared_ptr<gdx::TextButton>& getPasteGameIDButton() const noexcept {
        return pasteGameIDButton_;
    }

    // gdx::Screen overrides
    void show() override;
    void render(float delta) override;
    void resize(int width, int height) override;
    void pause() override {}
    void resume() override {}
    void hide() override {}
    void dispose() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void setDefaultCloseAction();
    static void popScreenImpl();

    MultiplayerScreen* multiplayerScreen_ = nullptr;

    std::shared_ptr<gdx::Stage> stage_;
    std::shared_ptr<gdx::Skin> skin_;
    models::skins::SkinStrings skinStrings_;
    components::input::KeyShortcutDispatcher globalShortcuts_;
    std::shared_ptr<gdx::InputProcessor> inputProcessor_;
    bool disposed_ = false;

    // PickerPane widgets
    std::shared_ptr<gdx::Table> pickerPane_;
    std::shared_ptr<gdx::Table> topTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane_;
    std::shared_ptr<gdx::Table> bottomTable_;
    std::shared_ptr<gdx::TextButton> closeButton_;
    std::shared_ptr<gdx::Label> descriptionLabel_;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll_;
    std::shared_ptr<gdx::Table> rightSideGroup_;
    std::shared_ptr<gdx::TextButton> rightSideButton_;

    // AddMultiplayerGameScreen widgets
    std::shared_ptr<components::widgets::UncivTextField> gameNameTextField_;
    std::shared_ptr<components::widgets::UncivTextField> gameIDTextField_;
    std::shared_ptr<gdx::TextButton> pasteGameIDButton_;
};

} // namespace unciv::ui::screens::multiplayerscreens
