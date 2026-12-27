#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::savescreens {

/**
 * A widget holding TextButtons vertically in a Table contained in an AutoScrollPane,
 * with methods to hold file names and FileHandles in those buttons. Used to display
 * existing saves in the Load and Save game dialogs.
 *
 * Allows interspersing decorations between the buttons (see `update`'s `beforeRowCallback`).
 *
 * Mirrors `com.unciv.ui.screens.savescreens.VerticalFileListScrollPane` 1:1.
 */
class VerticalFileListScrollPane : public components::widgets::AutoScrollPane {
public:
    /** Called on the GL thread after (re)loading, with the unfiltered number of files. */
    std::function<void(int)> onFilesLoaded;

    explicit VerticalFileListScrollPane(
        std::shared_ptr<gdx::Table> existingSavesTablePtr = nullptr);
    ~VerticalFileListScrollPane() override;

    void onChange(std::function<void(const gdx::FileHandle&)> action);
    void onDoubleClick(std::function<void(const gdx::FileHandle&)> action);

    /** Repopulate with existing saved games, sorted by descending modification time. */
    void updateSaveGames(const logic::files::UncivFiles& files, bool showAutosaves);

    /**
     * Repopulate from a lazy FileHandle sequence supplier - evaluated on a background thread
     * so listing many saves does not block the GL thread.
     */
    void update(std::function<std::vector<gdx::FileHandle>()> filesSupplier,
                std::function<void(const gdx::FileHandle&)> beforeRowCallback = nullptr);

    /** Repopulate from an explicit list of FileHandles. */
    void update(std::vector<gdx::FileHandle> files,
                std::function<void(const gdx::FileHandle&)> beforeRowCallback = nullptr);

    /**
     * Only show files whose name contains every space-delimited term in [text] (case-insensitive),
     * without reloading from disk.
     */
    void setNameFilter(const std::string& text);

    void setScrollbarsVisible(bool visible) noexcept { scrollbarsVisible_ = visible; }
    bool isScrollbarsVisible() const noexcept { return scrollbarsVisible_; }

    const std::shared_ptr<gdx::Table>& getExistingSavesTable() const noexcept {
        return existingSavesTable;
    }

    int getSelectedIndex() const noexcept { return selectedIndex_; }

protected:
    std::shared_ptr<gdx::Table> existingSavesTable;

private:
    class FileHandleButton : public gdx::TextButton {
    public:
        gdx::FileHandle file;
        int index = 0;

        FileHandleButton(gdx::FileHandle fileHandle, int buttonIndex);
        ~FileHandleButton() override = default;
    };

    void populate();
    void selectExistingSave(int index);
    void selectExistingSave(FileHandleButton* button);
    void selectExistingSave(int index, FileHandleButton* button);

    // Keyboard scrolling helpers operating in scrollY coordinate space
    std::pair<float, float> getButtonVerticalSpan(const FileHandleButton& button) const;
    std::pair<float, float> getViewportVerticalSpan() const;
    FileHandleButton* getButtonAt(float y) const;
    void scrollToSelected();
    void onArrowKey(int direction);
    void onPageKey(int direction);
    void onHomeEndKey(int direction);

    static bool sameFile(const gdx::FileHandle& lhs, const gdx::FileHandle& rhs);

    std::vector<std::shared_ptr<FileHandleButton>> buttonIndex_;
    int selectedIndex_ = -1;
    FileHandleButton* selectedButton_ = nullptr;

    std::function<void(const gdx::FileHandle&)> onChangeListener_;
    std::function<void(const gdx::FileHandle&)> onDoubleClickListener_;

    std::vector<gdx::FileHandle> allFiles_;
    std::vector<std::string> nameFilterTerms_;
    std::function<void(const gdx::FileHandle&)> beforeRowCallback_;
    bool scrollbarsVisible_ = false;
    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::savescreens
