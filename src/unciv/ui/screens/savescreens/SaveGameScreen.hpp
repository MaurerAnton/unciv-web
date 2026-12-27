#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/savescreens/LoadOrSaveScreen.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::savescreens {

/**
 * Screen for saving an active [logic::GameInfo] to local save storage,
 * clipboard (gzip+base64), or a platform custom location.
 *
 * Mirrors `com.unciv.ui.screens.savescreens.SaveGameScreen(private val gameInfo: GameInfo) : LoadOrSaveScreen("Current saves")` 1:1.
 */
class SaveGameScreen : public LoadOrSaveScreen {
public:
    using LoadOrSaveScreen::getLoadExceptionMessage;
    using LoadOrSaveScreen::loadMissingMods;

    static constexpr const char* nameFieldLabelText = "Saved game name";
    static constexpr const char* saveButtonText = "Save game";
    static constexpr const char* savingText = "Saving...";
    static constexpr const char* saveToCustomText = "Save to custom location";

    explicit SaveGameScreen(logic::GameInfo& gameInfo);
    explicit SaveGameScreen(std::shared_ptr<logic::GameInfo> gameInfo);
    ~SaveGameScreen() override = default;

    SaveGameScreen(const SaveGameScreen&) = delete;
    SaveGameScreen& operator=(const SaveGameScreen&) = delete;
    SaveGameScreen(SaveGameScreen&&) = delete;
    SaveGameScreen& operator=(SaveGameScreen&&) = delete;

    void onExistingSaveSelected(const gdx::FileHandle& saveGameFile) override;
    void doubleClickAction(const gdx::FileHandle& saveGameFile) override;

private:
    void initScreen();
    void initRightSideTable(gdx::Table& table);
    void addGameNameField(gdx::Table& table);
    void enableSaveButton(const std::string& text);
    void copyToClipboardHandler();
    void addSaveToCustomLocation(gdx::Table& table);
    void saveGame(const gdx::FileHandle& saveGameFile);

    std::shared_ptr<logic::GameInfo> ownedGameInfo_;
    logic::GameInfo* gameInfo_ = nullptr;
    std::shared_ptr<components::widgets::UncivTextField> gameNameTextField_;
};

} // namespace unciv::ui::screens::savescreens
