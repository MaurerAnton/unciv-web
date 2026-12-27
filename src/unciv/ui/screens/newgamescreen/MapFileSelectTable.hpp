#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

class NewGameScreen;
class PlayerPickerTable;

/**
 * Widget for selecting saved or mod-bundled custom map files on `NewGameScreen`,
 * asynchronously loading map previews, syncing required ruleset mods, offering
 * "Select players from starting locations", and displaying map description + minimap.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.MapFileSelectTable` 1:1.
 */
class MapFileSelectTable : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `MapFileSelectTable` from not-yet-translated
     * `NewGameScreen`, `PlayerPickerTable`, and `victoryscreen::LoadMapPreview`.
     */
    struct RuntimeHooks {
        /** Mirrors `newGameScreen.getColumnWidth()`. */
        std::function<float(const NewGameScreen& screen)> getColumnWidth;

        /** Mirrors `&newGameScreen.gameSetupInfo`. */
        std::function<models::metadata::GameSetupInfo*(NewGameScreen& screen)> getGameSetupInfo;

        /** Mirrors `&newGameScreen.ruleset`. */
        std::function<models::ruleset::Ruleset*(NewGameScreen& screen)> getRuleset;

        /** Mirrors `newGameScreen.tryUpdateRuleset(updateUI)`. */
        std::function<bool(NewGameScreen& screen, bool updateUI)> tryUpdateRuleset;

        /** Mirrors `newGameScreen.updateTables()`. */
        std::function<void(NewGameScreen& screen)> updateTables;

        /** Mirrors `&newGameScreen.playerPickerTable.gameParameters.players`. */
        std::function<std::vector<models::metadata::Player>*(NewGameScreen& screen)>
            getPlayerPickerPlayers;

        /** Mirrors `newGameScreen.playerPickerTable.update()`. */
        std::function<void(NewGameScreen& screen)> updatePlayerPickerTable;

        /** Mirrors `LoadMapPreview(map, maxWidth, maxHeight)`. */
        std::function<std::shared_ptr<gdx::Group>(
            const logic::map::TileMap& map, float maxWidth, float maxHeight)>
            createLoadMapPreview;

        /** Mirrors `actor is LoadMapPreview`. */
        std::function<bool(const gdx::Actor* actor)> isLoadMapPreview;
    };

    /**
     * Wraps a map `FileHandle` and its parsed `TileMap::Preview` so `SelectBox` displays
     * the map filename rather than the full path.
     * Mirrors private `MapFileSelectTable.MapWrapper`.
     */
    struct MapWrapper {
        gdx::FileHandle fileHandle;
        logic::map::TileMap::Preview mapPreview;

        std::string toString() const { return fileHandle.name(); }
        std::string getCategoryName() const;

        bool operator==(const MapWrapper& other) const {
            return fileHandle.path() == other.fileHandle.path() &&
                   fileHandle.type() == other.fileHandle.type();
        }
        bool operator!=(const MapWrapper& other) const { return !(*this == other); }
    };

    MapFileSelectTable(NewGameScreen* newGameScreen, logic::map::MapParameters& mapParameters);
    MapFileSelectTable(NewGameScreen& newGameScreen, logic::map::MapParameters& mapParameters);
    ~MapFileSelectTable() override;

    /** Only lists files, no parsing - a folder holding only unreadable maps still counts as non-empty. */
    bool isNotEmpty() const;

    /** Activates custom map loading (runs async discovery once per screen lifetime). */
    void activateCustomMaps();

    /** Cancels any in-flight minimap preview job and pending wrapper animations. */
    void cancelBackgroundJobs();

    const std::shared_ptr<gdx::SelectBox<std::string>>& getMapCategorySelectBox() const noexcept {
        return mapCategorySelectBox_;
    }
    const std::shared_ptr<gdx::SelectBox<MapWrapper>>& getMapFileSelectBox() const noexcept {
        return mapFileSelectBox_;
    }
    const std::shared_ptr<gdx::TextButton>& getUseNationsFromMapButton() const noexcept {
        return useNationsFromMapButton_;
    }
    const std::shared_ptr<gdx::Label>& getDescriptionLabel() const noexcept {
        return descriptionLabel_;
    }
    const std::shared_ptr<gdx::Container>& getMiniMapWrapper() const noexcept {
        return miniMapWrapper_;
    }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::vector<gdx::FileHandle> getUnsortedMapFiles();
    static std::vector<gdx::FileHandle> getMapFilesSorted();
    static bool isRecentlyModified(const gdx::FileHandle& file);

    void addMapWrappersAsync();
    void addAsyncEntryToSelectBoxes(const MapWrapper& mapWrapper);
    void onCategorySelectBoxChange();
    void onFileSelectBoxChange();
    void startMapPreview(const gdx::FileHandle& mapFile);
    void showMinimap(std::shared_ptr<gdx::Group> miniMap);
    void showDescription(const std::string& text);
    void hideMiniMap();
    void onUseNationsFromMap();

    template <typename Fn>
    void withoutCategoryChangeEvents(Fn&& block) {
        const bool prev = suppressCategoryChangeEvents_;
        suppressCategoryChangeEvents_ = true;
        block();
        suppressCategoryChangeEvents_ = prev;
    }

    template <typename Fn>
    void withoutFileChangeEvents(Fn&& block) {
        const bool prev = suppressFileChangeEvents_;
        suppressFileChangeEvents_ = true;
        block();
        suppressFileChangeEvents_ = prev;
    }

    models::metadata::GameSetupInfo* resolveGameSetupInfo() const;
    models::ruleset::Ruleset* resolveRuleset() const;
    float resolveColumnWidth() const;

    NewGameScreen* newGameScreen_ = nullptr;
    logic::map::MapParameters* mapParameters_ = nullptr;

    std::shared_ptr<gdx::SelectBox<std::string>> mapCategorySelectBox_;
    std::shared_ptr<gdx::SelectBox<MapWrapper>> mapFileSelectBox_;
    std::shared_ptr<components::widgets::LoadingImage> loadingIcon_;
    std::shared_ptr<gdx::TextButton> useNationsFromMapButton_;
    gdx::Cell* useNationsButtonCell_ = nullptr;
    std::vector<models::ruleset::nation::Nation> mapNations_;
    std::optional<std::string> mapHumanPick_;
    std::shared_ptr<gdx::Container> miniMapWrapper_;
    std::weak_ptr<gdx::Group> activeMiniMap_;
    std::optional<utils::Job> mapPreviewJob_;
    std::string preselectedName_;
    std::shared_ptr<gdx::Label> descriptionLabel_;
    gdx::Cell* descriptionLabelCell_ = nullptr;

    mutable std::mutex mapWrappersMutex_;
    std::vector<MapWrapper> mapWrappers_;

    float columnWidth_ = 300.0f;
    models::metadata::LocaleCollator collator_;

    bool isActivated_ = false;
    bool suppressCategoryChangeEvents_ = false;
    bool suppressFileChangeEvents_ = false;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::newgamescreen
