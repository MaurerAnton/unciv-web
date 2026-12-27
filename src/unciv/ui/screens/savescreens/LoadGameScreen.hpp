#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/savescreens/LoadOrSaveScreen.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::savescreens {

/**
 * Screen for loading saved games from local storage, autosaves, clipboard data,
 * or platform custom locations, with automatic missing/outdated mod download support.
 *
 * Mirrors `com.unciv.ui.screens.savescreens.LoadGameScreen : LoadOrSaveScreen(searchable = true)` 1:1.
 */
class LoadGameScreen : public LoadOrSaveScreen {
public:
    // Re-expose Helpers companion functions directly on LoadGameScreen
    // (mirrors `companion object : Helpers` so WorldScreen, QuickSave, Multiplayer can call
    // `LoadGameScreen::getLoadExceptionMessage` and `LoadGameScreen::loadMissingMods`).
    using LoadOrSaveScreen::getLoadExceptionMessage;
    using LoadOrSaveScreen::loadMissingMods;

    static constexpr const char* downloadMissingMods = "Download missing mods";

    LoadGameScreen();
    ~LoadGameScreen() override = default;

    LoadGameScreen(const LoadGameScreen&) = delete;
    LoadGameScreen& operator=(const LoadGameScreen&) = delete;
    LoadGameScreen(LoadGameScreen&&) = delete;
    LoadGameScreen& operator=(LoadGameScreen&&) = delete;

    void resetWindowState() override;
    void onExistingSaveSelected(const gdx::FileHandle& saveGameFile) override;
    void doubleClickAction(const gdx::FileHandle& saveGameFile) override;

private:
    static constexpr const char* loadGame = "Load game";
    static constexpr const char* loadFromCustomLocation = "Load from custom location";
    static constexpr const char* loadFromClipboard = "Load copied data";
    static constexpr const char* copyExistingSaveToClipboard = "Copy saved game to clipboard";

    void initRightSideTable(gdx::Table& table);
    void onLoadGame(const std::optional<gdx::FileHandle>& saveGameFile);
    std::shared_ptr<gdx::TextButton> getLoadFromClipboardButton();
    void addLoadFromCustomLocationButton(gdx::Table& table);
    std::shared_ptr<gdx::TextButton> getCopyExistingSaveToClipboardButton();
    void copySaveToClipboard(utils::CoroutineScope& scope, const gdx::FileHandle& file);
    void handleLoadGameException(std::exception_ptr ex,
                                 const std::string& primaryText = "Could not load game!");
    void redownloadUnupdatedMods(const gdx::OrderedSet<std::string>& modNames);
    void loadMissingModsAsync(const std::vector<std::string>& missingMods);

    std::shared_ptr<gdx::TextButton> copySavedGameToClipboardButton_;
};

} // namespace unciv::ui::screens::savescreens
