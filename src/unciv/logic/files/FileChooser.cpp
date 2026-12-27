#include "unciv/logic/files/FileChooser.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <unordered_set>
#include <utility>

namespace unciv::logic::files {

namespace {

std::mutex& fileChooserHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

FileChooser::RuntimeHooks& fileChooserHooksSlot() {
    static FileChooser::RuntimeHooks hooks;
    return hooks;
}

std::string canonicalPathString(const gdx::FileHandle& handle) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path absPath = fs::absolute(handle.resolvedPath(), ec);
    if (ec) {
        return handle.path();
    }
    const fs::path canon = fs::weakly_canonical(absPath, ec);
    return ec ? absPath.generic_string() : canon.generic_string();
}

bool isExternalStorageAvailable() {
    return !gdx::Gdx::files().getExternalStoragePath().empty();
}

bool isHiddenFile(const gdx::FileHandle& handle) {
    const std::string name = handle.name();
    return !name.empty() && name[0] == '.' && name != "..";
}

bool hasParentDirectory(const gdx::FileHandle& directory) {
    namespace fs = std::filesystem;
    const fs::path p = directory.resolvedPath();
    return p.has_parent_path() && p.parent_path() != p;
}

std::string stripLeadingPathSeparator(std::string_view text) {
    if (!text.empty() && (text.front() == '/' || text.front() == '\\')) {
        text.remove_prefix(1);
    }
    return std::string(text);
}

gdx::FileHandle getLocalDataFolder() {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getDataFolder();
    }
    return gdx::Gdx::files().local("");
}

gdx::FileHandle getLocalFileHandle(const std::string& relativePath) {
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        return UncivGame::current().files->getLocalFile(relativePath);
    }
    return gdx::Gdx::files().local(relativePath);
}

std::shared_ptr<gdx::Label> makeLabel(const std::string& text,
                                      const gdx::Color& color = gdx::Color::WHITE,
                                      int alignment = gdx::Align::center) {
    gdx::Label::LabelStyle style;
    style.fontColor = color;
    auto label = std::make_shared<gdx::Label>(models::translations::tr(text), std::move(style));
    label->setAlignment(alignment);
    return label;
}

void playSoundIfHooked(const models::UncivSound& sound) {
    const FileChooser::RuntimeHooks hooks = FileChooser::getRuntimeHooks();
    if (hooks.playSound) {
        hooks.playSound(sound);
    }
}

} // namespace

// ============================================================================
// FileChooser::FileList
// ============================================================================

FileChooser::FileList::FileList(std::shared_ptr<gdx::Skin> skin)
    : skin_(skin ? std::move(skin) : std::make_shared<gdx::Skin>()) {}

void FileChooser::FileList::setItems(std::vector<FileListItem> newItems) {
    items_ = std::move(newItems);
    selectedIndex_ = -1;
    invalidateHierarchy();
}

const FileChooser::FileListItem* FileChooser::FileList::getSelected() const noexcept {
    if (selectedIndex_ >= 0 && static_cast<std::size_t>(selectedIndex_) < items_.size()) {
        return &items_[static_cast<std::size_t>(selectedIndex_)];
    }
    return nullptr;
}

void FileChooser::FileList::setSelected(const FileListItem* item) {
    if (item == nullptr) {
        clearSelection();
        return;
    }
    for (std::size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].file.path() == item->file.path() && items_[i].label == item->label) {
            setSelectedIndex(static_cast<int>(i));
            return;
        }
    }
    clearSelection();
}

void FileChooser::FileList::setSelectedIndex(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= items_.size()) {
        clearSelection();
        return;
    }
    const bool changed = (selectedIndex_ != index);
    selectedIndex_ = index;
    if (changed && programmaticChangeEvents_) {
        gdx::ChangeEvent ev;
        fire(ev);
    }
}

void FileChooser::FileList::clearSelection() {
    const bool changed = (selectedIndex_ != -1);
    selectedIndex_ = -1;
    if (changed && programmaticChangeEvents_) {
        gdx::ChangeEvent ev;
        fire(ev);
    }
}

void FileChooser::FileList::activateItemAt(int index, bool isDoubleClick) {
    if (index < 0 || static_cast<std::size_t>(index) >= items_.size()) {
        return;
    }
    selectedIndex_ = index;
    gdx::ChangeEvent ev;
    fire(ev);
    if (isDoubleClick && onDoubleClick_) {
        onDoubleClick_();
    }
}

gdx::GlyphLayout FileChooser::FileList::drawItem(gdx::SpriteBatch& batch,
                                                 gdx::BitmapFont& font,
                                                 int index,
                                                 const FileListItem& item,
                                                 float x,
                                                 float y,
                                                 float width) {
    (void)index;
    saveColor.set(font.getColor());
    font.setColor(item.isFolder ? folderColor : gdx::Color::WHITE);
    batch.drawText(font, item.toString(), x, y, font.getColor());
    gdx::GlyphLayout layout(font, item.toString(), width);
    font.setColor(saveColor);
    return layout;
}

float FileChooser::FileList::getPrefWidth() const {
    const auto font = skin_ && skin_->defaultFont ? skin_->defaultFont
                                                  : std::make_shared<gdx::BitmapFont>(18.0f);
    float maxW = 200.0f;
    for (const auto& item : items_) {
        maxW = std::max(maxW, font->measureTextWidth(item.toString()) + 16.0f);
    }
    return maxW;
}

float FileChooser::FileList::getPrefHeight() const {
    const auto font = skin_ && skin_->defaultFont ? skin_->defaultFont
                                                  : std::make_shared<gdx::BitmapFont>(18.0f);
    return static_cast<float>(items_.size()) * (font->getLineHeight() + 4.0f);
}

void FileChooser::FileList::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    (void)parentAlpha;
    const auto font = skin_ && skin_->defaultFont ? skin_->defaultFont
                                                  : std::make_shared<gdx::BitmapFont>(18.0f);
    const float itemHeight = font->getLineHeight() + 4.0f;
    float itemY = getY() + getHeight();
    for (std::size_t i = 0; i < items_.size(); ++i) {
        itemY -= itemHeight;
        if (static_cast<int>(i) == selectedIndex_) {
            batch.drawRect(getX(), itemY, getWidth(), itemHeight, gdx::Color::DARK_GRAY);
        }
        drawItem(batch, *font, static_cast<int>(i), items_[i], getX() + 4.0f, itemY, getWidth());
    }
}

// ============================================================================
// FileChooser
// ============================================================================

FileChooser::FileChooser(gdx::Stage& stageToShowOn,
                         std::optional<std::string> title,
                         std::optional<gdx::FileHandle> startFile,
                         ResultListener resultListener)
    : stageToShowOn_(&stageToShowOn),
      startFile_(std::move(startFile)),
      resultListener_(std::move(resultListener)),
      skin_(std::make_shared<gdx::Skin>()),
      filter_([](const gdx::FileHandle&) { return true; }),
      maxHeight_(stageToShowOn.getHeight() * 0.6f),
      absoluteLocalPath_(canonicalPathString(getLocalDataFolder())),
      absoluteExternalPath_(isExternalStorageAvailable()
                                ? canonicalPathString(gdx::Gdx::files().external(""))
                                : "/\\/\\/") {
    filterWithFolders_ = [this](const gdx::FileHandle& handle) -> bool {
        return (directoryBrowsingEnabled_ && handle.isDirectory()) ||
               (filter_ ? filter_(handle) : true);
    };

    // Popup outer wrapper holding innerTable (mirrors Popup Scrollability.None).
    setFillParent(true);
    setVisible(false);
    setTouchable(gdx::Touchable::enabled);

    innerTable_ = std::make_shared<gdx::Table>();
    innerTable_->top().left();
    innerTable_->setTouchable(gdx::Touchable::enabled);
    add(innerTable_);

    // Build components.
    fileNameInput_ = std::make_shared<gdx::TextField>("");
    fileNameInput_->setMessageText(models::translations::tr("Please enter a file name"));
    fileNameTextFieldFilter_ = UncivFiles::fileNameTextFieldFilter();
    fileNameInput_->setTextFieldListener([this](gdx::TextField& textField, char) {
        result_ = textField.getText();
        enableOKButton();
    });

    fileNameLabel_ = makeLabel("File name:");
    fileNameWrapper_ = std::make_shared<gdx::Table>();
    fileNameWrapper_->defaults().space(10.0f);
    fileNameWrapper_->add(fileNameLabel_).growX().row();
    fileNameWrapper_->add(fileNameInput_).growX().row();
    addSeparator(*fileNameWrapper_, gdx::Color::WHITE, 1.0f, 1);

    dirTypeLabel_ = makeLabel("", gdx::Color::GRAY);
    pathLabel_ = makeLabel("", gdx::Color::GRAY, gdx::Align::left);
    pathLabelWrapper_ = std::make_shared<gdx::Table>();
    pathLabelWrapper_->setTouchable(gdx::Touchable::enabled);
    pathLabelWrapper_->defaults().space(10.0f);
    pathLabelWrapper_->add(dirTypeLabel_).pad(2.0f);
    pathLabelWrapper_->add(pathLabel_).left().growX();

    fileList_ = std::make_shared<FileList>(skin_);
    fileList_->setProgrammaticChangeEvents(false);
    fileScroll_ = std::make_shared<gdx::ScrollPane>(fileList_);

    // Assemble innerTable layout matching FileChooser.kt init block.
    if (title.has_value()) {
        innerTable_->add(makeLabel(*title)).colspan(2).center().row();
        addSeparator(*innerTable_, gdx::Color::WHITE, 1.0f);
    }
    innerTable_->add(pathLabelWrapper_).colspan(2).fillX().row();
    addSeparator(*innerTable_, gdx::Color::GRAY, 1.0f);
    innerTable_->add(fileScroll_).colspan(2).fill().row();
    addSeparator(*innerTable_, gdx::Color::WHITE, 1.0f);
    fileNameCell_ = &innerTable_->add();
    fileNameCell_->colspan(2).growX();
    innerTable_->row();

    cancelButton_ = std::make_shared<gdx::TextButton>(models::translations::tr(Constants::cancel));
    cancelButton_->addListener(std::make_shared<gdx::ClickListener>([this]() {
        cancelSelection();
    }));

    okButton_ = std::make_shared<gdx::TextButton>(models::translations::tr(Constants::OK));
    okButton_->addListener(std::make_shared<gdx::ClickListener>([this]() {
        confirmSelection();
    }));

    const float equalWidth =
        std::max(cancelButton_->getPrefWidth(), okButton_->getPrefWidth());
    innerTable_->add(cancelButton_).minWidth(equalWidth).pad(5.0f);
    innerTable_->add(okButton_).minWidth(equalWidth).pad(5.0f);

    // Wire selection, double-click, and domain-switch interactions.
    fileList_->addListener(std::make_shared<gdx::ChangeListener>([this]() {
        const FileListItem* selected = fileList_->getSelected();
        if (selected == nullptr) return;
        if (!selected->file.isDirectory()) {
            result_ = selected->file.name();
            fileNameInput_->setText(*result_);
        }
        enableOKButton();
    }));

    fileList_->setOnDoubleClick([this]() {
        playSoundIfHooked(models::UncivSound::Silent);
        const FileListItem* selected = fileList_->getSelected();
        if (selected == nullptr) return;
        if (selected->file.isDirectory()) {
            changeDirectory(selected->file);
        } else {
            reportResult(true);
            close();
        }
    });

    pathLabelWrapper_->addListener(std::make_shared<gdx::ClickListener>([this]() {
        playSoundIfHooked(models::UncivSound::Swap);
        switchDomain();
    }));

    showListeners.push_back([this]() {
        if (!currentDir_.has_value()) {
            initialDirectory(startFile_);
        }
        if (stageToShowOn_ != nullptr) {
            stageToShowOn_->setScrollFocus(fileScroll_.get());
            stageToShowOn_->setKeyboardFocus(fileNameInput_.get());
        }
    });
}

void FileChooser::setFilter(FileFilter value) {
    filter_ = value ? std::move(value) : FileFilter([](const gdx::FileHandle&) { return true; });
    resetList();
}

void FileChooser::setDirectoryBrowsingEnabled(bool value) {
    directoryBrowsingEnabled_ = value;
    resetList();
}

void FileChooser::setAllowFolderSelect(bool value) {
    allowFolderSelect_ = value;
    resetList();
}

void FileChooser::setShowAbsolutePath(bool value) {
    showAbsolutePath_ = value;
    resetList();
}

bool FileChooser::isFileNameEnabled() const noexcept {
    return fileNameCell_ != nullptr && fileNameCell_->actor != nullptr;
}

void FileChooser::setFileNameEnabled(bool value) {
    if (fileNameCell_ == nullptr) return;
    if (value) {
        if (fileNameCell_->actor != fileNameWrapper_) {
            fileNameCell_->setActor(fileNameWrapper_);
            if (innerTable_ && fileNameWrapper_ &&
                fileNameWrapper_->getParent() != innerTable_.get()) {
                innerTable_->addActor(fileNameWrapper_);
            }
        }
    } else {
        if (innerTable_ && fileNameCell_->actor) {
            innerTable_->removeActor(fileNameCell_->actor.get());
        }
        fileNameCell_->clearActor();
    }
}

void FileChooser::setOkButtonText(const std::string& text) {
    if (okButton_) {
        okButton_->setText(models::translations::tr(text));
    }
}

void FileChooser::open(bool force) {
    (void)force;
    if (stageToShowOn_ != nullptr && getParent() == nullptr) {
        try {
            stageToShowOn_->addActor(shared_from_this());
        } catch (const std::bad_weak_ptr&) {
            // Standalone stack-allocated FileChooser: still run show listeners cleanly.
        }
    }
    setVisible(true);
    for (const auto& listener : showListeners) {
        if (listener) listener();
    }
}

void FileChooser::close() {
    setVisible(false);
    remove();
    for (const auto& listener : closeListeners) {
        if (listener) listener();
    }
}

void FileChooser::inputFileNameText(const std::string& text) {
    std::string filtered;
    filtered.reserve(text.size());
    for (char ch : text) {
        if (!fileNameTextFieldFilter_ || fileNameTextFieldFilter_(*fileNameInput_, ch)) {
            filtered.push_back(ch);
        }
    }
    fileNameInput_->setText(filtered);
    result_ = fileNameInput_->getText();
    enableOKButton();
}

void FileChooser::confirmSelection() {
    if (okButton_ && okButton_->isDisabled()) return;
    reportResult(true);
    close();
}

void FileChooser::cancelSelection() {
    reportResult(false);
    close();
}

void FileChooser::reportResult(bool success) {
    const gdx::FileHandle file = getResult();
    if (!(success && isFileNameEnabled() && file.exists())) {
        if (resultListener_) {
            resultListener_(success, file);
        }
        return;
    }

    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup && stageToShowOn_ != nullptr) {
        hooks.showConfirmPopup(
            *stageToShowOn_,
            "Do you want to overwrite " + file.name() + "?",
            "Overwrite",
            [listener = resultListener_, file]() {
                if (listener) listener(false, file);
            },
            [listener = resultListener_, file]() {
                if (listener) listener(true, file);
            },
            true);
    } else if (resultListener_) {
        // Without a UI ConfirmPopup hook, notify listener directly.
        resultListener_(true, file);
    }
}

gdx::FileHandle FileChooser::makeAbsolute(const gdx::FileHandle& file) const {
    if (file.type() == gdx::FileType::Absolute) {
        return file;
    }
    return gdx::Gdx::files().absolute(canonicalPathString(file));
}

gdx::FileHandle FileChooser::makeRelative(const gdx::FileHandle& file) const {
    if (file.type() != gdx::FileType::Absolute) {
        return file;
    }
    const std::string path = file.path();
    if (gdx::str::startsWith(path, absoluteLocalPath_)) {
        const std::string suffix =
            stripLeadingPathSeparator(gdx::str::removePrefix(path, absoluteLocalPath_));
        return getLocalFileHandle(suffix);
    }
    if (gdx::str::startsWith(path, absoluteExternalPath_)) {
        const std::string suffix =
            stripLeadingPathSeparator(gdx::str::removePrefix(path, absoluteExternalPath_));
        return gdx::Gdx::files().external(suffix);
    }
    return file;
}

void FileChooser::initialDirectory(const std::optional<gdx::FileHandle>& startFile) {
    gdx::FileHandle target;
    if (!startFile.has_value()) {
        if (isExternalStorageAvailable()) {
            target = gdx::Gdx::files().absolute(absoluteExternalPath_);
        } else {
            target = gdx::Gdx::files().absolute(absoluteLocalPath_);
        }
    } else if (startFile->isDirectory()) {
        target = *startFile;
    } else {
        fileNameInput_->setText(startFile->name());
        result_ = startFile->name();
        target = startFile->parent();
    }
    changeDirectory(makeAbsolute(target));
}

void FileChooser::switchDomain() {
    if (!currentDir_.has_value()) return;
    const std::string current = currentDir_->path();
    std::string targetPath;
    if (!isExternalStorageAvailable()) {
        targetPath = absoluteLocalPath_;
    } else if (gdx::str::startsWith(current, absoluteExternalPath_) &&
               !gdx::str::startsWith(current, absoluteLocalPath_)) {
        targetPath = absoluteLocalPath_;
    } else {
        targetPath = absoluteExternalPath_;
    }
    changeDirectory(gdx::Gdx::files().absolute(targetPath));
}

void FileChooser::changeDirectory(const gdx::FileHandle& directory) {
    currentDir_ = directory;

    const gdx::FileHandle relativeFile =
        showAbsolutePath_ ? directory : makeRelative(directory);
    std::string typeLabel;
    gdx::Color typeColor = gdx::Color::WHITE;
    switch (relativeFile.type()) {
        case gdx::FileType::External:
            // U+24BA CIRCLED LATIN CAPITAL LETTER E
            typeLabel = "\xE2\x92\xBA";
            typeColor = gdx::Color::CHARTREUSE;
            break;
        case gdx::FileType::Local:
            // U+24C1 CIRCLED LATIN CAPITAL LETTER L
            typeLabel = "\xE2\x93\x81";
            typeColor = gdx::Color::TAN;
            break;
        default:
            typeLabel.clear();
            typeColor = gdx::Color::WHITE;
            break;
    }

    dirTypeLabel_->setText(typeLabel);
    dirTypeLabel_->getColor().set(typeColor);
    pathLabel_->setText(relativeFile.path());

    const std::vector<gdx::FileHandle> rawList = directory.list();
    std::vector<FileListItem> items;
    items.reserve(rawList.size() + 1U);

    for (const auto& handle : rawList) {
        if (filterWithFolders_ && !filterWithFolders_(handle)) continue;
        if (!directoryBrowsingEnabled_ && handle.isDirectory()) continue;
        if (isHiddenFile(handle)) continue;
        items.emplace_back(handle);
    }

    std::sort(items.begin(), items.end(), &FileChooser::dirListComparator);

    if (directoryBrowsingEnabled_ && hasParentDirectory(directory)) {
        items.insert(items.begin(), FileListItem("  ..", directory.parent(), true));
    }

    fileList_->setSelected(nullptr);
    fileList_->setItems(std::move(items));
    enableOKButton();
}

gdx::FileHandle FileChooser::getResult() const {
    const gdx::FileHandle baseDir = currentDir_.value_or(gdx::Gdx::files().absolute(absoluteLocalPath_));
    if (!result_.has_value() || result_->empty()) {
        return makeRelative(baseDir);
    }
    return makeRelative(baseDir.child(*result_));
}

void FileChooser::resetList() {
    if (getParent() == nullptr || !currentDir_.has_value()) return;
    changeDirectory(*currentDir_);
}

void FileChooser::enableOKButton() {
    auto getLoadEnable = [this]() -> bool {
        const FileListItem* selected = fileList_->getSelected();
        if (selected == nullptr) return false;
        if (!selected->file.exists()) return false;
        return allowFolderSelect_ || !selected->file.isDirectory();
    };

    auto getSaveEnable = [this]() -> bool {
        if (!currentDir_.has_value() || !currentDir_->exists()) return false;
        if (allowFolderSelect_) return true;
        return result_.has_value() && UncivFiles::isValidFileName(*result_);
    };

    const bool enabled = isFileNameEnabled() ? getSaveEnable() : getLoadEnable();
    if (okButton_) {
        okButton_->setDisabled(!enabled);
    }
}

gdx::Cell& FileChooser::addSeparator(gdx::Table& table,
                                     const gdx::Color& color,
                                     float height,
                                     int colspan) {
    auto separator = std::make_shared<gdx::Image>(std::make_shared<gdx::ColorDrawable>(color));
    gdx::Cell& cell = table.add(separator).colspan(colspan).height(height).growX();
    table.row();
    return cell;
}

bool FileChooser::dirListComparator(const FileListItem& file1, const FileListItem& file2) {
    const bool dir1 = file1.file.isDirectory();
    const bool dir2 = file2.file.isDirectory();
    if (dir1 && !dir2) return true;
    if (!dir1 && dir2) return false;
    return file1.file.name() < file2.file.name();
}

std::shared_ptr<FileChooser> FileChooser::createSaveDialog(
    gdx::Stage& stage,
    std::optional<std::string> title,
    std::optional<gdx::FileHandle> path,
    ResultListener resultListener) {
    auto chooser = std::make_shared<FileChooser>(
        stage, std::move(title), std::move(path), std::move(resultListener));
    chooser->setFileNameEnabled(true);
    chooser->setOkButtonText("Save");
    return chooser;
}

std::shared_ptr<FileChooser> FileChooser::createLoadDialog(
    gdx::Stage& stage,
    std::optional<std::string> title,
    std::optional<gdx::FileHandle> path,
    ResultListener resultListener) {
    auto chooser = std::make_shared<FileChooser>(
        stage, std::move(title), std::move(path), std::move(resultListener));
    chooser->setFileNameEnabled(false);
    chooser->setOkButtonText("Load");
    return chooser;
}

FileFilter FileChooser::createExtensionFilter(const std::vector<std::string>& extensions) {
    std::unordered_set<std::string> allowed(extensions.begin(), extensions.end());
    return [allowed = std::move(allowed)](const gdx::FileHandle& handle) -> bool {
        return allowed.find(gdx::str::toLower(handle.extension())) != allowed.end();
    };
}

FileFilter FileChooser::createExtensionFilter(std::initializer_list<std::string> extensions) {
    return createExtensionFilter(std::vector<std::string>(extensions.begin(), extensions.end()));
}

void FileChooser::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(fileChooserHooksMutex());
    fileChooserHooksSlot() = std::move(hooks);
}

FileChooser::RuntimeHooks FileChooser::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(fileChooserHooksMutex());
    return fileChooserHooksSlot();
}

void FileChooser::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(fileChooserHooksMutex());
    fileChooserHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::files
