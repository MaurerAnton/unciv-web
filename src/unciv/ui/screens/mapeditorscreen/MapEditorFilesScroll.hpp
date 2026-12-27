#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::mapeditorscreen {

/**
 * Scrollable vertical file list displaying local custom maps (sorted by descending
 * modification time) and optionally mod-provided maps grouped under mod headers.
 *
 * Mirrors `com.unciv.ui.screens.mapeditorscreen.MapEditorFilesScroll : VerticalFileListScrollPane()` 1:1.
 * Because `VerticalFileListScrollPane` lives in `ui::screens::savescreens` (translated in a
 * separate batch), this class inherits `AutoScrollPane` directly and implements the complete
 * `VerticalFileListScrollPane` contract (async population with `LoadingImage`, name filtering,
 * `beforeRowCallback`, selection highlighting, double-click, and keyboard Up/Down/Page/Home/End).
 */
class MapEditorFilesScroll : public components::widgets::AutoScrollPane {
public:
    /**
     * File entry carrying its owning mod name (empty for local user maps).
     * Mirrors `private class ListEntry(val mod: String, file: FileHandle) : FileHandle(file.file())`.
     */
    struct ListEntry {
        std::string mod;
        gdx::FileHandle file;

        ListEntry() = default;
        ListEntry(std::string modName, gdx::FileHandle fileHandle)
            : mod(std::move(modName)), file(std::move(fileHandle)) {}
    };

    /** Called on the GL thread after (re)loading, with the unfiltered number of files. */
    std::function<void(int)> onFilesLoaded;

    MapEditorFilesScroll(float initWidth,
                         bool includeMods = false,
                         std::function<void(const gdx::FileHandle&)> selectAction = nullptr,
                         std::function<void(const gdx::FileHandle&)> doubleClickAction = nullptr);
    ~MapEditorFilesScroll() override = default;

    void onChange(std::function<void(const gdx::FileHandle&)> action);
    void onDoubleClick(std::function<void(const gdx::FileHandle&)> action);

    /** Repopulates the list asynchronously from local maps and (if enabled) mod maps. */
    void updateMaps();

    /** Returns `true` if no local maps (and, if `includeMods`, no mod maps) exist. */
    bool noMapsAvailable() const;

    /**
     * Repopulates the scroll pane asynchronously from a lazy file producer with an optional
     * `beforeRowCallback` invoked before each button row is added.
     */
    void update(std::function<std::vector<ListEntry>()> entriesProducer,
                std::function<void(const ListEntry&)> beforeRowCallback = nullptr);

    /** Filters visible entries to those containing every space-delimited term (case-insensitive). */
    void setNameFilter(const std::string& text);

    const std::shared_ptr<gdx::Table>& getExistingSavesTable() const noexcept {
        return existingSavesTable_;
    }

    int getSelectedIndex() const noexcept { return selectedIndex_; }
    std::optional<gdx::FileHandle> getSelectedFile() const;

private:
    class FileHandleButton : public gdx::TextButton {
    public:
        ListEntry entry;
        int index = 0;

        FileHandleButton(ListEntry listEntry, int buttonIndex);
        ~FileHandleButton() override = default;
    };

    std::vector<ListEntry> getModMaps() const;
    void populate();
    void selectExistingSave(int index);
    void selectExistingSave(int index, const std::shared_ptr<FileHandleButton>& button);

    // Keyboard navigation mirroring VerticalFileListScrollPane
    std::pair<float, float> getButtonVerticalSpan(const FileHandleButton& button) const;
    std::pair<float, float> getViewportVerticalSpan() const;
    std::shared_ptr<FileHandleButton> getButtonAt(float y) const;
    void scrollToSelected();
    void onArrowKey(int direction);
    void onPageKey(int direction);
    void onHomeEndKey(int direction);

    bool includeMods_ = false;
    std::shared_ptr<gdx::Table> existingSavesTable_;
    std::vector<std::shared_ptr<FileHandleButton>> buttonIndex_;

    int selectedIndex_ = -1;
    std::shared_ptr<FileHandleButton> selectedButton_;

    std::function<void(const gdx::FileHandle&)> onChangeListener_;
    std::function<void(const gdx::FileHandle&)> onDoubleClickListener_;

    std::vector<ListEntry> allEntries_;
    std::vector<std::string> nameFilterTerms_;
    std::function<void(const ListEntry&)> beforeRowCallback_;
};

} // namespace unciv::ui::screens::mapeditorscreen
