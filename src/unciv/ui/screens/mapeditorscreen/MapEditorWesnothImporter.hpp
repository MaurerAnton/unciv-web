#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {

class MapEditorScreen;

/**
 * Imports Battle for Wesnoth `.map` files into an Unciv `TileMap` using
 * `jsons/WesnothImportMappings.json` to map TerrainCodesWML tokens to Civ V G&K terrains,
 * features, improvements, and starting locations.
 *
 * Wesnoth maps include a non-playable 1-hex border and place the 2-neighbor corner at the top
 * instead of the bottom, so alternating columns are shifted vertically by one hex and the loaded
 * height is increased by 1 compared to Wesnoth's playable dimensions.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorWesnothImporter : DisposableHandle` 1:1.
 */
class MapEditorWesnothImporter {
public:
    /** Last directory visited by the Wesnoth `.map` file dialog. */
    static std::optional<gdx::FileHandle> lastFileFolder;

    explicit MapEditorWesnothImporter(MapEditorScreen& editorScreen);
    ~MapEditorWesnothImporter() = default;

    /** Cancels any in-flight import job (mirrors `DisposableHandle.dispose`). */
    void dispose();

    /** Prompts to discard unsaved changes if dirty, then opens the `.map` load dialog. */
    void onImportButtonClicked();

    /**
     * Parses a complete Wesnoth `.map` string into an Unciv `TileMap`.
     * Exposed for direct programmatic use and unit testing.
     */
    logic::map::TileMap parse(const std::string& mapData) const;

private:
    struct State;

    struct ParsedTerrainCode {
        std::optional<std::string> start;
        std::string base;
        std::optional<std::string> layer;
    };

    static void openFileDialog(const std::shared_ptr<State>& state);
    static void startImport(const std::shared_ptr<State>& state, const gdx::FileHandle& file);
    static logic::map::TileMap parseWithState(const std::shared_ptr<State>& state,
                                              const std::string& mapData);
    static void paintFromWesnothCode(const std::shared_ptr<State>& state,
                                     logic::map::tile::Tile& tile,
                                     const std::string& cellCode,
                                     logic::map::TileMap& map);
    static std::optional<ParsedTerrainCode> matchTerrainCode(std::string_view cellCode);
    static std::vector<std::string> translateTerrainWML(const std::shared_ptr<State>& state,
                                                        const std::optional<std::string>& code);

    std::shared_ptr<State> state_;
};

} // namespace unciv::ui::screens::mapeditorscreen
