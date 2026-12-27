#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/UncivSound.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::logic::files {

using ResultListener = std::function<void(bool success, const gdx::FileHandle& file)>;
using FileFilter = std::function<bool(const gdx::FileHandle& file)>;

/**
 * A cross-platform Scene2D file picker dialog written in GDX.
 *
 * Inherits `gdx::Table` (matching `Popup : Table` in upstream) and integrates with higher-layer
 * UI popups and sound playback via `RuntimeHooks` so `logic::files` remains decoupled from `ui::*`.
 *
 * Mirrors `com.unciv.logic.files.FileChooser` 1:1.
 */
class FileChooser : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `FileChooser` from higher-layer UI types
     * (`ConfirmPopup`, `SoundPlayer`).
     */
    struct RuntimeHooks {
        /**
         * Mirrors:
         * `ConfirmPopup(stage, question, confirmText, restoreDefault, action).open(true)`.
         */
        std::function<void(gdx::Stage& stage,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> restoreDefault,
                           std::function<void()> action,
                           bool force)>
            showConfirmPopup;

        /** Mirrors `SoundPlayer.play(sound)`. */
        std::function<void(const models::UncivSound& sound)> playSound;
    };

    /** Entry displayed inside [FileList]. */
    struct FileListItem {
        std::string label;
        gdx::FileHandle file;
        bool isFolder = false;

        FileListItem() = default;
        FileListItem(std::string itemLabel, gdx::FileHandle itemFile, bool folderFlag)
            : label(std::move(itemLabel)), file(std::move(itemFile)), isFolder(folderFlag) {}
        explicit FileListItem(const gdx::FileHandle& itemFile)
            : label((itemFile.isDirectory() ? "  " : "") + itemFile.name()),
              file(itemFile),
              isFolder(itemFile.isDirectory()) {}

        const std::string& toString() const noexcept { return label; }
    };

    /** Scene2D list widget rendering folders in golden tint and files in white. */
    class FileList : public gdx::Widget {
    public:
        gdx::Color saveColor;
        // #ffdb80, same Hue as Goldenrod with S=50, V=100
        gdx::Color folderColor{1.0f, 0.86f, 0.5f, 1.0f};

        explicit FileList(std::shared_ptr<gdx::Skin> skin = nullptr);

        void setItems(std::vector<FileListItem> newItems);
        const std::vector<FileListItem>& getItems() const noexcept { return items_; }

        const FileListItem* getSelected() const noexcept;
        void setSelected(const FileListItem* item);
        void setSelectedIndex(int index);
        int getSelectedIndex() const noexcept { return selectedIndex_; }
        void clearSelection();

        void setProgrammaticChangeEvents(bool enabled) noexcept {
            programmaticChangeEvents_ = enabled;
        }
        bool getProgrammaticChangeEvents() const noexcept { return programmaticChangeEvents_; }

        void setOnDoubleClick(std::function<void()> callback) {
            onDoubleClick_ = std::move(callback);
        }

        /** Triggers selection and optional double-click action on [index]. */
        void activateItemAt(int index, bool isDoubleClick = false);

        gdx::GlyphLayout drawItem(gdx::SpriteBatch& batch,
                                  gdx::BitmapFont& font,
                                  int index,
                                  const FileListItem& item,
                                  float x,
                                  float y,
                                  float width);

        float getPrefWidth() const override;
        float getPrefHeight() const override;
        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    private:
        std::shared_ptr<gdx::Skin> skin_;
        std::vector<FileListItem> items_;
        int selectedIndex_ = -1;
        bool programmaticChangeEvents_ = true;
        std::function<void()> onDoubleClick_;
    };

    // --- Popup lifecycle callbacks ---
    std::vector<std::function<void()>> showListeners;
    std::vector<std::function<void()>> closeListeners;

    FileChooser(gdx::Stage& stageToShowOn,
                std::optional<std::string> title,
                std::optional<gdx::FileHandle> startFile = std::nullopt,
                ResultListener resultListener = {});
    ~FileChooser() override = default;

    // --- Config properties (mirroring Kotlin property setters calling resetList()) ---

    const FileFilter& getFilter() const noexcept { return filter_; }
    void setFilter(FileFilter value);

    bool isDirectoryBrowsingEnabled() const noexcept { return directoryBrowsingEnabled_; }
    void setDirectoryBrowsingEnabled(bool value);

    bool isAllowFolderSelect() const noexcept { return allowFolderSelect_; }
    void setAllowFolderSelect(bool value);

    bool isShowAbsolutePath() const noexcept { return showAbsolutePath_; }
    void setShowAbsolutePath(bool value);

    bool isFileNameEnabled() const noexcept;
    void setFileNameEnabled(bool value);

    // --- Popup & Dialog API ---

    float getMaxHeight() const noexcept { return maxHeight_; }

    void setOkButtonText(const std::string& text);

    /** Displays the chooser on its stage and triggers [showListeners]. */
    void open(bool force = false);

    /** Closes the chooser, removes it from its parent, and triggers [closeListeners]. */
    void close();

    /** Direct accessors for programmatic interaction and testing. */
    const std::optional<gdx::FileHandle>& getCurrentDirectory() const noexcept {
        return currentDir_;
    }
    const std::shared_ptr<FileList>& getFileList() const noexcept { return fileList_; }
    const std::shared_ptr<gdx::TextField>& getFileNameInput() const noexcept {
        return fileNameInput_;
    }
    const std::shared_ptr<gdx::TextButton>& getOkButton() const noexcept { return okButton_; }
    const std::shared_ptr<gdx::Label>& getPathLabel() const noexcept { return pathLabel_; }
    const std::shared_ptr<gdx::Label>& getDirTypeLabel() const noexcept { return dirTypeLabel_; }

    /** Applies the filename character filter and updates text/OK state programmatically. */
    void inputFileNameText(const std::string& text);

    /** Programmatically triggers the OK or Cancel button actions. */
    void confirmSelection();
    void cancelSelection();

    // --- Companion factories ---

    static std::shared_ptr<FileChooser> createSaveDialog(
        gdx::Stage& stage,
        std::optional<std::string> title,
        std::optional<gdx::FileHandle> path = std::nullopt,
        ResultListener resultListener = {});

    static std::shared_ptr<FileChooser> createLoadDialog(
        gdx::Stage& stage,
        std::optional<std::string> title,
        std::optional<gdx::FileHandle> path = std::nullopt,
        ResultListener resultListener = {});

    static FileFilter createExtensionFilter(const std::vector<std::string>& extensions);
    static FileFilter createExtensionFilter(std::initializer_list<std::string> extensions);

    // --- RuntimeHooks ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool dirListComparator(const FileListItem& file1, const FileListItem& file2);

    void reportResult(bool success);
    gdx::FileHandle makeAbsolute(const gdx::FileHandle& file) const;
    gdx::FileHandle makeRelative(const gdx::FileHandle& file) const;
    void initialDirectory(const std::optional<gdx::FileHandle>& startFile);
    void switchDomain();
    void changeDirectory(const gdx::FileHandle& directory);
    gdx::FileHandle getResult() const;
    void resetList();
    void enableOKButton();

    gdx::Cell& addSeparator(gdx::Table& table,
                            const gdx::Color& color = gdx::Color::WHITE,
                            float height = 1.0f,
                            int colspan = 2);

    gdx::Stage* stageToShowOn_ = nullptr;
    std::optional<gdx::FileHandle> startFile_;
    ResultListener resultListener_;
    std::shared_ptr<gdx::Skin> skin_;

    // Config
    FileFilter filter_;
    bool directoryBrowsingEnabled_ = true;
    bool allowFolderSelect_ = false;
    bool showAbsolutePath_ = false;

    // UI components
    std::shared_ptr<gdx::Table> innerTable_;
    std::shared_ptr<gdx::TextField> fileNameInput_;
    UncivFiles::TextFieldFilter fileNameTextFieldFilter_;
    std::shared_ptr<gdx::Label> fileNameLabel_;
    std::shared_ptr<gdx::Table> fileNameWrapper_;
    gdx::Cell* fileNameCell_ = nullptr;
    std::shared_ptr<gdx::Label> dirTypeLabel_;
    std::shared_ptr<gdx::Label> pathLabel_;
    std::shared_ptr<gdx::Table> pathLabelWrapper_;
    std::shared_ptr<FileList> fileList_;
    std::shared_ptr<gdx::ScrollPane> fileScroll_;
    std::shared_ptr<gdx::TextButton> cancelButton_;
    std::shared_ptr<gdx::TextButton> okButton_;

    // Operational
    float maxHeight_ = 0.0f;
    std::string absoluteLocalPath_;
    std::string absoluteExternalPath_;
    std::optional<gdx::FileHandle> currentDir_;
    std::optional<std::string> result_;
    FileFilter filterWithFolders_;
};

} // namespace unciv::logic::files
