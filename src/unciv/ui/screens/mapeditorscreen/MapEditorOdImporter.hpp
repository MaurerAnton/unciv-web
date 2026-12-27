#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <memory>
#include <optional>

namespace unciv::ui::screens::mapeditorscreen {

class MapEditorScreen;

/**
 * The map editor's two Open Doctrines buttons: import and export.
 *
 * The reading and writing themselves are handled by `OdMapImport` and `OdMapExport`;
 * this class manages the file chooser dialog, background coroutine job, and result/error toasts,
 * shaped after `MapEditorWesnothImporter`.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorOdImporter : DisposableHandle` 1:1.
 */
class MapEditorOdImporter {
public:
    /** Last directory visited by the Open Doctrines load/save file dialog. */
    static std::optional<gdx::FileHandle> lastFileFolder;

    explicit MapEditorOdImporter(MapEditorScreen& editorScreen);
    ~MapEditorOdImporter() = default;

    /** Cancels any in-flight import/export job (mirrors `DisposableHandle.dispose`). */
    void dispose();

    /** Prompts to discard unsaved changes if dirty, then opens the `.odmap` load dialog. */
    void onImportButtonClicked();

    /** Opens the `.odmap` save dialog and exports the current map in the background. */
    void onExportButtonClicked();

private:
    struct State;

    static void openFileDialog(const std::shared_ptr<State>& state);
    static void startImport(const std::shared_ptr<State>& state, const gdx::FileHandle& file);
    static void startExport(const std::shared_ptr<State>& state, const gdx::FileHandle& file);

    std::shared_ptr<State> state_;
};

} // namespace unciv::ui::screens::mapeditorscreen
