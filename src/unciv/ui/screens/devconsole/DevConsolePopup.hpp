#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/devconsole/CliInput.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleCommand.hpp"
#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::devconsole {

/**
 * Interactive developer console popup overlaying the `WorldScreen`.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.DevConsolePopup` 1:1.
 */
class DevConsolePopup : public popups::Popup {
public:
    static constexpr int maxHistorySize = 42;

    /**
     * Descriptor exposed for unit testing without opening up all internal command interfaces.
     * Mirrors `DevConsolePopup.Companion.ConsoleCommandTestingDescriptor`.
     */
    struct ConsoleCommandTestingDescriptor {
        std::vector<std::string> nodes;
        std::string format;

        bool operator==(const ConsoleCommandTestingDescriptor& other) const = default;
        bool operator!=(const ConsoleCommandTestingDescriptor& other) const = default;
    };

    /**
     * Runtime callbacks decoupling `DevConsolePopup` and its commands from the not-yet-translated
     * `WorldScreen`, `WorldMapHolder`, `UnitTable`, `NotificationsScroll`, and `UniqueBuilderScreen`.
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(worldscreen::WorldScreen& screen)> getStage;

        /** Mirrors `worldScreen.gameInfo`. */
        std::function<logic::GameInfo*(worldscreen::WorldScreen& screen)> getGameInfo;

        /** Mirrors `&worldScreen.game.settings`. */
        std::function<models::metadata::GameSettings*(worldscreen::WorldScreen& screen)> getSettings;

        /** Mirrors `&worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(worldscreen::WorldScreen& screen)>
            getSelectedCiv;

        /** Mirrors `&worldScreen.viewingCiv`. */
        std::function<logic::civilization::Civilization*(worldscreen::WorldScreen& screen)>
            getViewingCiv;

        /** Mirrors `worldScreen.mapHolder.selectedTile?.position`. */
        std::function<std::optional<logic::map::HexCoord>(worldscreen::WorldScreen& screen)>
            getSelectedTilePosition;

        /** Mirrors `worldScreen.bottomUnitTable.selectedUnit?.id`. */
        std::function<std::optional<int>(worldscreen::WorldScreen& screen)> getSelectedUnitId;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(worldscreen::WorldScreen& screen, bool value)> setShouldUpdate;

        /** Mirrors `worldScreen.notificationsScroll.oneTimeNotification = notification`. */
        std::function<void(worldscreen::WorldScreen& screen,
                           const logic::civilization::Notification& notification)>
            setOneTimeNotification;

        /**
         * Mirrors `screen.game.pushScreen { UniqueBuilderScreen(ruleset, target, text, onChosen) }`.
         */
        std::function<void(worldscreen::WorldScreen& screen,
                           const models::ruleset::Ruleset& ruleset,
                           models::ruleset::unique::UniqueTarget target,
                           const std::string& initialText,
                           std::function<void(const std::string&)> onUniqueChosen)>
            openUniqueBuilderScreen;

        /** Mirrors `UncivGame.Current.removeScreensOfType(WorldScreen::class)`. */
        std::function<void(UncivGame& game)> removeWorldScreens;
    };

    /** Enumerates every registered leaf console action and its path for unit tests. */
    static std::vector<ConsoleCommandTestingDescriptor> enumerateCommands();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Mirrors `val screen: WorldScreen`. */
    worldscreen::WorldScreen* screen = nullptr;

    /** Mirrors `internal val textField = UncivTextField("")`. */
    std::shared_ptr<components::widgets::UncivTextField> textField;

    /** Mirrors `internal val gameInfo = screen.gameInfo`. */
    logic::GameInfo* gameInfo = nullptr;

    explicit DevConsolePopup(worldscreen::WorldScreen& screenRef);
    ~DevConsolePopup() override = default;

    void validate() override;

    // --- Internal/command helpers ---

    void showHistory();
    void showResponse(const std::optional<std::string>& message, const gdx::Color& color);
    void showUniqueBuilderButton();

    logic::civilization::Civilization& getCivByName(const CliInput& name);
    logic::civilization::Civilization& getCivByNameOrSelected(const CliInput* name);
    logic::civilization::Civilization* getCivByNameOrNull(const CliInput& name);
    logic::civilization::Civilization& getSelectedCiv();
    logic::civilization::Civilization* getViewingCiv();

    logic::map::tile::Tile& getSelectedTile();
    /** Gets city by selected tile. */
    logic::city::City& getSelectedCity();
    logic::city::City& getCity(const CliInput& cityName);
    logic::map::mapunit::MapUnit& getSelectedUnit();

    /** Updates `screen.shouldUpdate` via RuntimeHooks or `GUI`/`UncivGame` fallbacks. */
    static void setWorldScreenShouldUpdate(worldscreen::WorldScreen* screenPtr, bool value);
    void setShouldUpdate(bool value);

    /** Sets `screen.notificationsScroll.oneTimeNotification` via RuntimeHooks. */
    void setOneTimeNotification(const logic::civilization::Notification& notification);

private:
    class HistoryPopup;

    static gdx::Stage& resolveWorldScreenStage(worldscreen::WorldScreen& screenRef);
    static logic::GameInfo* resolveWorldScreenGameInfo(worldscreen::WorldScreen& screenRef);
    static models::metadata::GameSettings* resolveWorldScreenSettings(
        worldscreen::WorldScreen& screenRef);

    static void enumerateCommandsRecursive(
        int level,
        const ConsoleCommand& node,
        const std::vector<std::string>& nodes,
        std::vector<ConsoleCommandTestingDescriptor>& out);

    std::vector<std::string>& history();
    const std::vector<std::string>& history() const;
    bool keepOpen() const;
    void setKeepOpen(bool value);

    std::shared_ptr<gdx::Group> getAutocompleteButton();
    std::shared_ptr<gdx::Actor> getHistoryButtons();

    void onAutocomplete();
    void onAltDelete();
    void onAltRight();
    void onAltLeft();
    void navigateHistory(int delta);
    void onEnter();
    void addHistory();
    void hideUniqueBuilderButton();

    DevConsoleResponse handleCommand();
    std::optional<std::pair<int, std::string>> getAutocomplete();

    models::metadata::GameSettings* settings_ = nullptr;
    int currentHistoryEntry_ = 0;

    std::shared_ptr<gdx::Label> responseLabel_;
    std::shared_ptr<gdx::Table> inputWrapper_;
    std::shared_ptr<gdx::Group> uniqueBuilderButton_;
    std::unique_ptr<ConsoleCommandRoot> commandRoot_;
};

} // namespace unciv::ui::screens::devconsole
