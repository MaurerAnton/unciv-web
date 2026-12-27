#include "unciv/ui/screens/savescreens/VerticalFileListScrollPane.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace unciv::ui::screens::savescreens {

VerticalFileListScrollPane::FileHandleButton::FileHandleButton(gdx::FileHandle fileHandle,
                                                               int buttonIndex)
    : gdx::TextButton(fileHandle.name()),
      file(std::move(fileHandle)),
      index(buttonIndex) {}

VerticalFileListScrollPane::VerticalFileListScrollPane(
    std::shared_ptr<gdx::Table> existingSavesTablePtr)
    : components::widgets::AutoScrollPane(
          existingSavesTablePtr ? existingSavesTablePtr : std::make_shared<gdx::Table>()),
      existingSavesTable(std::dynamic_pointer_cast<gdx::Table>(getActor())) {
    auto& shortcuts = components::input::keyShortcuts(*this);
    shortcuts.add(gdx::Input::Keys::UP, [this]() { onArrowKey(-1); });
    shortcuts.add(gdx::Input::Keys::DOWN, [this]() { onArrowKey(1); });
    shortcuts.add(gdx::Input::Keys::PAGE_UP, [this]() { onPageKey(-1); });
    shortcuts.add(gdx::Input::Keys::PAGE_DOWN, [this]() { onPageKey(1); });
    shortcuts.add(gdx::Input::Keys::HOME, [this]() { onHomeEndKey(0); });
    shortcuts.add(gdx::Input::Keys::END, [this]() { onHomeEndKey(1); });
}

VerticalFileListScrollPane::~VerticalFileListScrollPane() {
    alive_->store(false);
}

void VerticalFileListScrollPane::onChange(std::function<void(const gdx::FileHandle&)> action) {
    onChangeListener_ = std::move(action);
}

void VerticalFileListScrollPane::onDoubleClick(std::function<void(const gdx::FileHandle&)> action) {
    onDoubleClickListener_ = std::move(action);
}

void VerticalFileListScrollPane::updateSaveGames(const logic::files::UncivFiles& files,
                                                 bool showAutosaves) {
    logic::files::UncivFiles filesCopy(files);
    update([filesCopy = std::move(filesCopy), showAutosaves]() {
        std::vector<gdx::FileHandle> saves = filesCopy.getSaves(showAutosaves);
        std::stable_sort(saves.begin(),
                         saves.end(),
                         [](const gdx::FileHandle& lhs, const gdx::FileHandle& rhs) {
                             return lhs.lastModified() > rhs.lastModified();
                         });
        return saves;
    });
}

void VerticalFileListScrollPane::update(
    std::function<std::vector<gdx::FileHandle>()> filesSupplier,
    std::function<void(const gdx::FileHandle&)> beforeRowCallback) {
    existingSavesTable->clearChildren();
    buttonIndex_.clear();
    selectedIndex_ = -1;
    selectedButton_ = nullptr;

    components::widgets::LoadingImage::Style loadingStyle;
    loadingStyle.innerSizeFactor = 0.8f;
    auto loadingImage = std::make_shared<components::widgets::LoadingImage>(62.0f, loadingStyle);
    existingSavesTable->add(loadingImage);
    loadingImage->show();

    // Even getting the list of saves can take time on slow storage - materialize off the GL thread
    std::shared_ptr<std::atomic<bool>> alive = alive_;
    utils::Concurrency::run(
        "GetSaves",
        [this,
         alive,
         loadingImage,
         filesSupplier = std::move(filesSupplier),
         beforeRowCallback = std::move(beforeRowCallback)](utils::CoroutineScope& scope) {
            std::vector<gdx::FileHandle> saves =
                filesSupplier ? filesSupplier() : std::vector<gdx::FileHandle>{};
            utils::launchOnGLThread(
                scope,
                [this,
                 alive,
                 loadingImage,
                 saves = std::move(saves),
                 beforeRowCallback = std::move(beforeRowCallback)]() mutable {
                    if (!alive->load()) {
                        return;
                    }
                    loadingImage->hide();
                    allFiles_ = std::move(saves);
                    beforeRowCallback_ = std::move(beforeRowCallback);
                    populate();
                    if (onFilesLoaded) {
                        onFilesLoaded(static_cast<int>(allFiles_.size()));
                    }
                });
        });
}

void VerticalFileListScrollPane::update(
    std::vector<gdx::FileHandle> files,
    std::function<void(const gdx::FileHandle&)> beforeRowCallback) {
    auto sharedFiles = std::make_shared<std::vector<gdx::FileHandle>>(std::move(files));
    update([sharedFiles]() { return *sharedFiles; }, std::move(beforeRowCallback));
}

void VerticalFileListScrollPane::setNameFilter(const std::string& text) {
    const std::vector<std::string> rawParts = gdx::str::split(text, ' ');
    std::vector<std::string> terms;
    terms.reserve(rawParts.size());
    for (const std::string& part : rawParts) {
        if (!part.empty()) {
            terms.push_back(part);
        }
    }
    if (terms == nameFilterTerms_) {
        return;
    }
    nameFilterTerms_ = std::move(terms);
    populate();
    // A single match is the obvious choice - select it unless one is already selected
    if (!nameFilterTerms_.empty() && buttonIndex_.size() == 1 && selectedButton_ == nullptr) {
        selectExistingSave(0);
    }
}

bool VerticalFileListScrollPane::sameFile(const gdx::FileHandle& lhs, const gdx::FileHandle& rhs) {
    return lhs.type() == rhs.type() && lhs.path() == rhs.path();
}

void VerticalFileListScrollPane::populate() {
    std::optional<gdx::FileHandle> previouslySelected;
    if (selectedButton_ != nullptr) {
        previouslySelected = selectedButton_->file;
    }
    existingSavesTable->clearChildren();
    buttonIndex_.clear();
    selectedIndex_ = -1;
    selectedButton_ = nullptr;

    std::vector<gdx::FileHandle> shownFiles;
    if (nameFilterTerms_.empty()) {
        shownFiles = allFiles_;
    } else {
        for (const gdx::FileHandle& file : allFiles_) {
            const std::string fileName = file.name();
            const bool allMatch = std::all_of(
                nameFilterTerms_.begin(),
                nameFilterTerms_.end(),
                [&fileName](const std::string& term) {
                    return gdx::str::contains(fileName, term, /*ignoreCase=*/true);
                });
            if (allMatch) {
                shownFiles.push_back(file);
            }
        }
    }

    buttonIndex_.reserve(shownFiles.size());
    for (std::size_t i = 0; i < shownFiles.size(); ++i) {
        const int idx = static_cast<int>(i);
        const gdx::FileHandle& saveGameFile = shownFiles[i];
        auto button = std::make_shared<FileHandleButton>(saveGameFile, idx);
        buttonIndex_.push_back(button);

        components::input::onClick(*button, [this, idx]() { selectExistingSave(idx); });
        components::input::onDoubleClick(*button, [this, idx, saveGameFile]() {
            selectExistingSave(idx);
            if (onDoubleClickListener_) {
                onDoubleClickListener_(saveGameFile);
            }
        });

        if (beforeRowCallback_) {
            beforeRowCallback_(saveGameFile);
        }
        existingSavesTable->add(button).pad(5.0f).row();

        if (previouslySelected.has_value() && sameFile(saveGameFile, *previouslySelected)) {
            // Keep the highlight without re-firing onChange
            selectedIndex_ = idx;
            selectedButton_ = button.get();
            button->setColor(gdx::Color::GREEN);
        }
    }
}

void VerticalFileListScrollPane::selectExistingSave(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= buttonIndex_.size()) {
        return;
    }
    selectExistingSave(index, buttonIndex_[static_cast<std::size_t>(index)].get());
}

void VerticalFileListScrollPane::selectExistingSave(FileHandleButton* button) {
    if (button == nullptr) {
        return;
    }
    selectExistingSave(button->index, button);
}

void VerticalFileListScrollPane::selectExistingSave(int index, FileHandleButton* button) {
    if (button == nullptr) {
        return;
    }
    selectedIndex_ = index;
    if (selectedButton_ != nullptr) {
        selectedButton_->setColor(gdx::Color::WHITE);
    }
    button->setColor(gdx::Color::GREEN);
    selectedButton_ = button;

    if (onChangeListener_) {
        onChangeListener_(button->file);
    }
}

// ============================================================================
// Keyboard scrolling
// ============================================================================

std::pair<float, float> VerticalFileListScrollPane::getButtonVerticalSpan(
    const FileHandleButton& button) const {
    const float invertedY = existingSavesTable->getHeight() - button.getY();
    return {invertedY - button.getHeight(), invertedY};
}

std::pair<float, float> VerticalFileListScrollPane::getViewportVerticalSpan() const {
    const float y = getScrollY();
    return {y, y + getHeight()};
}

VerticalFileListScrollPane::FileHandleButton* VerticalFileListScrollPane::getButtonAt(
    float y) const {
    if (buttonIndex_.empty()) {
        return nullptr;
    }
    int l = 0;
    int h = static_cast<int>(buttonIndex_.size()) - 1;
    int bestIndex = 0;
    float bestDistance = 1e6f;
    while (l <= h) {
        const int index = (l + h) / 2;
        FileHandleButton* button = buttonIndex_[static_cast<std::size_t>(index)].get();
        const auto [spanStart, spanEnd] = getButtonVerticalSpan(*button);
        float distance = 0.0f;
        if (spanStart > y) {
            distance = y - spanStart; // go up
        } else if (spanEnd < y) {
            distance = y - spanEnd; // go down
        } else {
            return button; // hit
        }
        if (std::abs(distance) < bestDistance) {
            bestDistance = std::abs(distance);
            bestIndex = index;
        }
        if (distance < 0.0f) {
            h = index - 1;
        } else {
            l = index + 1;
        }
    }
    return buttonIndex_[static_cast<std::size_t>(bestIndex)].get();
}

void VerticalFileListScrollPane::scrollToSelected() {
    // Make ScrollPane follow the selection
    // Similar to ScrollPane.scrollTo, but avoids vertical offset issues
    if (selectedButton_ == nullptr) {
        return;
    }
    const auto [buttonStart, buttonEnd] = getButtonVerticalSpan(*selectedButton_);
    const auto [scrollStart, scrollEnd] = getViewportVerticalSpan();
    if (buttonStart < scrollStart) {
        setScrollY(gdx::MathUtils::clamp(buttonStart - 10.0f, 0.0f, getMaxY()));
    }
    if (buttonEnd > scrollEnd) {
        setScrollY(gdx::MathUtils::clamp(buttonEnd - getHeight() + 10.0f, 0.0f, getMaxY()));
    }
}

void VerticalFileListScrollPane::onArrowKey(int direction) {
    if (buttonIndex_.empty()) {
        return;
    }
    const int count = static_cast<int>(buttonIndex_.size());
    int newIndex = selectedIndex_ + direction;
    if (newIndex < 0) {
        newIndex = count - 1;
    } else if (newIndex >= count) {
        newIndex = 0;
    }
    selectExistingSave(newIndex);
    scrollToSelected();
}

void VerticalFileListScrollPane::onPageKey(int direction) {
    const float distance = (getHeight() - 60.0f) * static_cast<float>(direction);
    setScrollY(gdx::MathUtils::clamp(getScrollY() + distance, 0.0f, getMaxY()));
    if (selectedButton_ == nullptr || buttonIndex_.empty()) {
        return;
    }
    const auto [spanStart, spanEnd] = getButtonVerticalSpan(*selectedButton_);
    const float newButtonY = (spanStart + spanEnd) / 2.0f + distance;
    selectExistingSave(getButtonAt(newButtonY));
    // Mostly not needed, but some drift may end up selecting a button slightly outside the viewport
    scrollToSelected();
}

void VerticalFileListScrollPane::onHomeEndKey(int direction) {
    setScrollY(static_cast<float>(direction) * getMaxY());
    if (buttonIndex_.empty()) {
        return;
    }
    selectExistingSave((static_cast<int>(buttonIndex_.size()) - 1) * direction);
}

} // namespace unciv::ui::screens::savescreens
