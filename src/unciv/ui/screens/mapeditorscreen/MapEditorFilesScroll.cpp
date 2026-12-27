#include "unciv/ui/screens/mapeditorscreen/MapEditorFilesScroll.hpp"

#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/LoadingImage.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

gdx::TextButton::TextButtonStyle defaultFileButtonStyle() {
    gdx::TextButton::TextButtonStyle style;
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getDefaultTextButtonStyle) {
        style = extHooks.getDefaultTextButtonStyle();
    }
    return style;
}

bool sameFileHandle(const gdx::FileHandle& lhs, const gdx::FileHandle& rhs) {
    return lhs.type() == rhs.type() && lhs.path() == rhs.path();
}

} // namespace

// ============================================================================
// MapEditorFilesScroll::FileHandleButton
// ============================================================================

MapEditorFilesScroll::FileHandleButton::FileHandleButton(ListEntry listEntry, int buttonIndex)
    : gdx::TextButton(listEntry.file.name(), defaultFileButtonStyle()),
      entry(std::move(listEntry)),
      index(buttonIndex) {}

// ============================================================================
// MapEditorFilesScroll
// ============================================================================

MapEditorFilesScroll::MapEditorFilesScroll(
    float initWidth,
    bool includeMods,
    std::function<void(const gdx::FileHandle&)> selectAction,
    std::function<void(const gdx::FileHandle&)> doubleClickAction)
    : components::widgets::AutoScrollPane(std::make_shared<gdx::Table>()),
      includeMods_(includeMods),
      existingSavesTable_(std::dynamic_pointer_cast<gdx::Table>(getActor())) {
    setOverscroll(false, true);
    if (existingSavesTable_) {
        existingSavesTable_->defaults().pad(5.0f).maxWidth(initWidth);
    }

    onChange(std::move(selectAction));
    onDoubleClick(std::move(doubleClickAction));

    // Keyboard navigation shortcuts mirroring VerticalFileListScrollPane
    auto& shortcuts = components::input::keyShortcuts(*this);
    shortcuts.add(gdx::Input::Keys::UP, [this]() { onArrowKey(-1); });
    shortcuts.add(gdx::Input::Keys::DOWN, [this]() { onArrowKey(1); });
    shortcuts.add(gdx::Input::Keys::PAGE_UP, [this]() { onPageKey(-1); });
    shortcuts.add(gdx::Input::Keys::PAGE_DOWN, [this]() { onPageKey(1); });
    shortcuts.add(gdx::Input::Keys::HOME, [this]() { onHomeEndKey(0); });
    shortcuts.add(gdx::Input::Keys::END, [this]() { onHomeEndKey(1); });
}

void MapEditorFilesScroll::onChange(std::function<void(const gdx::FileHandle&)> action) {
    onChangeListener_ = std::move(action);
}

void MapEditorFilesScroll::onDoubleClick(std::function<void(const gdx::FileHandle&)> action) {
    onDoubleClickListener_ = std::move(action);
}

std::optional<gdx::FileHandle> MapEditorFilesScroll::getSelectedFile() const {
    if (!selectedButton_) {
        return std::nullopt;
    }
    return selectedButton_->entry.file;
}

std::vector<MapEditorFilesScroll::ListEntry> MapEditorFilesScroll::getModMaps() const {
    std::vector<ListEntry> entries;
    if (!includeMods_) {
        return entries;
    }

    for (const auto& [rulesetName, ruleset] : models::ruleset::RulesetCache::instance()) {
        (void)rulesetName;
        if (!ruleset.folderLocation.has_value()) {
            continue;
        }
        const gdx::FileHandle& modFolder = *ruleset.folderLocation;
        const gdx::FileHandle mapsFolder = modFolder.child(logic::files::MapSaver::mapsFolder);
        if (!mapsFolder.exists()) {
            continue;
        }
        std::vector<gdx::FileHandle> modFiles = mapsFolder.list();
        std::sort(modFiles.begin(), modFiles.end(),
                  [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                      return a.name() < b.name();
                  });
        const std::string modName = modFolder.name();
        for (auto& mapFile : modFiles) {
            entries.emplace_back(modName, std::move(mapFile));
        }
    }
    return entries;
}

void MapEditorFilesScroll::updateMaps() {
    const bool includeModsSnapshot = includeMods_;
    auto producer = [this, includeModsSnapshot]() -> std::vector<ListEntry> {
        std::vector<gdx::FileHandle> localMaps = logic::files::MapSaver::getMaps();
        std::sort(localMaps.begin(), localMaps.end(),
                  [](const gdx::FileHandle& a, const gdx::FileHandle& b) {
                      return a.lastModified() > b.lastModified();
                  });

        std::vector<ListEntry> sortedEntries;
        sortedEntries.reserve(localMaps.size());
        for (auto& localMap : localMaps) {
            sortedEntries.emplace_back("", std::move(localMap));
        }

        if (includeModsSnapshot) {
            auto modEntries = getModMaps();
            for (auto& entry : modEntries) {
                sortedEntries.push_back(std::move(entry));
            }
        }
        return sortedEntries;
    };

    auto lastMod = std::make_shared<std::string>();
    update(std::move(producer), [this, lastMod](const ListEntry& entry) {
        if (existingSavesTable_ && existingSavesTable_->getCells().empty()) {
            lastMod->clear();
        }
        const std::string& mod = entry.mod;
        if (mod != *lastMod) {
            // One header per Mod
            auto headerTable = std::make_shared<gdx::Table>();
            headerTable->add(images::ImageGetter::getDot(gdx::Color::LIGHT_GRAY))
                .minHeight(2.0f)
                .minWidth(15.0f);
            auto& labelCell =
                headerTable->add(components::extensions::toLabel(mod, gdx::Color::LIGHT_GRAY))
                    .left();
            components::extensions::pad(labelCell, 0.0f, 2.0f);
            headerTable->add(images::ImageGetter::getDot(gdx::Color::LIGHT_GRAY))
                .minHeight(2.0f)
                .growX()
                .row();
            existingSavesTable_->add(std::move(headerTable)).growX().row();
            *lastMod = mod;
        }
    });

    if (existingSavesTable_) {
        existingSavesTable_->layout();
    }
}

bool MapEditorFilesScroll::noMapsAvailable() const {
    if (!logic::files::MapSaver::getMaps().empty()) {
        return false;
    }
    if (!includeMods_) {
        return true;
    }
    for (const auto& [rulesetName, ruleset] : models::ruleset::RulesetCache::instance()) {
        (void)rulesetName;
        if (!ruleset.folderLocation.has_value()) {
            continue;
        }
        const gdx::FileHandle mapsFolder =
            ruleset.folderLocation->child(logic::files::MapSaver::mapsFolder);
        if (mapsFolder.exists() && !mapsFolder.list().empty()) {
            return false;
        }
    }
    return true;
}

void MapEditorFilesScroll::update(std::function<std::vector<ListEntry>()> entriesProducer,
                                  std::function<void(const ListEntry&)> beforeRowCallback) {
    if (!existingSavesTable_) {
        return;
    }
    existingSavesTable_->clearChildren();
    selectedIndex_ = -1;
    selectedButton_.reset();

    components::widgets::LoadingImage::Style style;
    style.innerSizeFactor = 0.8f;
    auto loadingImage = std::make_shared<components::widgets::LoadingImage>(62.0f, style);
    existingSavesTable_->add(loadingImage);
    loadingImage->show();

    utils::Concurrency::run(
        std::string_view("GetSaves"),
        [this, loadingImage, producer = std::move(entriesProducer),
         callback = std::move(beforeRowCallback)](utils::CoroutineScope& scope) mutable {
            std::vector<ListEntry> saves = producer ? producer() : std::vector<ListEntry>{};
            const int totalCount = static_cast<int>(saves.size());

            utils::launchOnGLThread(
                scope,
                [this, loadingImage, saves = std::move(saves), callback = std::move(callback),
                 totalCount]() mutable {
                    loadingImage->hide();
                    allEntries_ = std::move(saves);
                    beforeRowCallback_ = std::move(callback);
                    populate();
                    if (existingSavesTable_) {
                        existingSavesTable_->layout();
                    }
                    if (onFilesLoaded) {
                        onFilesLoaded(totalCount);
                    }
                });
        });
}

void MapEditorFilesScroll::setNameFilter(const std::string& text) {
    std::vector<std::string> terms;
    for (const std::string& part : gdx::str::split(text, ' ')) {
        if (!part.empty()) {
            terms.push_back(part);
        }
    }
    if (terms == nameFilterTerms_) {
        return;
    }
    nameFilterTerms_ = std::move(terms);
    populate();
    // A single match is the obvious choice - select it unless it already is
    if (!nameFilterTerms_.empty() && buttonIndex_.size() == 1 && !selectedButton_) {
        selectExistingSave(0);
    }
}

void MapEditorFilesScroll::populate() {
    if (!existingSavesTable_) {
        return;
    }
    std::optional<gdx::FileHandle> previouslySelected;
    if (selectedButton_) {
        previouslySelected = selectedButton_->entry.file;
    }

    existingSavesTable_->clearChildren();
    buttonIndex_.clear();
    selectedIndex_ = -1;
    selectedButton_.reset();

    std::vector<ListEntry> shownEntries;
    if (nameFilterTerms_.empty()) {
        shownEntries = allEntries_;
    } else {
        for (const auto& entry : allEntries_) {
            const std::string fileName = entry.file.name();
            bool matchesAll = true;
            for (const std::string& term : nameFilterTerms_) {
                if (!gdx::str::contains(fileName, term, true)) {
                    matchesAll = false;
                    break;
                }
            }
            if (matchesAll) {
                shownEntries.push_back(entry);
            }
        }
    }

    buttonIndex_.reserve(shownEntries.size());
    for (int index = 0; index < static_cast<int>(shownEntries.size()); ++index) {
        const ListEntry& entry = shownEntries[static_cast<std::size_t>(index)];
        auto button = std::make_shared<FileHandleButton>(entry, index);
        buttonIndex_.push_back(button);

        const gdx::FileHandle fileCopy = entry.file;
        components::input::onClick(*button, [this, index]() { selectExistingSave(index); });
        components::input::onDoubleClick(*button, [this, index, fileCopy]() {
            selectExistingSave(index);
            if (onDoubleClickListener_) {
                onDoubleClickListener_(fileCopy);
            }
        });

        if (beforeRowCallback_) {
            beforeRowCallback_(entry);
        }
        existingSavesTable_->add(button).pad(5.0f).row();

        if (previouslySelected.has_value() && sameFileHandle(entry.file, *previouslySelected)) {
            // Keep the highlight without re-firing onChange
            selectedIndex_ = index;
            selectedButton_ = button;
            button->setColor(gdx::Color::GREEN);
        }
    }
}

void MapEditorFilesScroll::selectExistingSave(int index) {
    if (index < 0 || index >= static_cast<int>(buttonIndex_.size())) {
        return;
    }
    selectExistingSave(index, buttonIndex_[static_cast<std::size_t>(index)]);
}

void MapEditorFilesScroll::selectExistingSave(int index,
                                              const std::shared_ptr<FileHandleButton>& button) {
    if (!button) {
        return;
    }
    selectedIndex_ = index;
    if (selectedButton_) {
        selectedButton_->setColor(gdx::Color::WHITE);
    }
    button->setColor(gdx::Color::GREEN);
    selectedButton_ = button;

    if (onChangeListener_) {
        onChangeListener_(button->entry.file);
    }
}

std::pair<float, float> MapEditorFilesScroll::getButtonVerticalSpan(
    const FileHandleButton& button) const {
    const float tableHeight = existingSavesTable_ ? existingSavesTable_->getHeight() : 0.0f;
    const float invertedY = tableHeight - button.getY();
    return {invertedY - button.getHeight(), invertedY};
}

std::pair<float, float> MapEditorFilesScroll::getViewportVerticalSpan() const {
    return {getScrollY(), getScrollY() + getHeight()};
}

std::shared_ptr<MapEditorFilesScroll::FileHandleButton> MapEditorFilesScroll::getButtonAt(
    float y) const {
    if (buttonIndex_.empty()) {
        return nullptr;
    }
    int low = 0;
    int high = static_cast<int>(buttonIndex_.size()) - 1;
    int bestIndex = 0;
    float bestDistance = 1e6f;
    while (low <= high) {
        const int idx = (low + high) / 2;
        const auto& button = buttonIndex_[static_cast<std::size_t>(idx)];
        const auto [spanStart, spanEnd] = getButtonVerticalSpan(*button);
        float distance = 0.0f;
        if (spanStart > y) {
            distance = y - spanStart; // go up
        } else if (spanEnd < y) {
            distance = y - spanEnd; // go down
        } else {
            return button; // hit
        }
        if (std::fabs(distance) < bestDistance) {
            bestDistance = std::fabs(distance);
            bestIndex = idx;
        }
        if (distance < 0.0f) {
            high = idx - 1;
        } else {
            low = idx + 1;
        }
    }
    return buttonIndex_[static_cast<std::size_t>(bestIndex)];
}

void MapEditorFilesScroll::scrollToSelected() {
    if (!selectedButton_) {
        return;
    }
    const auto [buttonStart, buttonEnd] = getButtonVerticalSpan(*selectedButton_);
    const auto [scrollStart, scrollEnd] = getViewportVerticalSpan();
    if (buttonStart < scrollStart) {
        setScrollY(buttonStart - 10.0f);
    }
    if (buttonEnd > scrollEnd) {
        setScrollY(buttonEnd - getHeight() + 10.0f);
    }
}

void MapEditorFilesScroll::onArrowKey(int direction) {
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

void MapEditorFilesScroll::onPageKey(int direction) {
    const float distance = (getHeight() - 60.0f) * static_cast<float>(direction);
    setScrollY(std::clamp(getScrollY() + distance, 0.0f, getMaxY()));
    if (!selectedButton_) {
        return;
    }
    const auto [buttonStart, buttonEnd] = getButtonVerticalSpan(*selectedButton_);
    const float newButtonY = (buttonStart + buttonEnd) * 0.5f + distance;
    const auto targetButton = getButtonAt(newButtonY);
    if (targetButton) {
        selectExistingSave(targetButton->index, targetButton);
        scrollToSelected();
    }
}

void MapEditorFilesScroll::onHomeEndKey(int direction) {
    setScrollY(static_cast<float>(direction) * getMaxY());
    if (buttonIndex_.empty()) {
        return;
    }
    selectExistingSave((static_cast<int>(buttonIndex_.size()) - 1) * direction);
}

} // namespace unciv::ui::screens::mapeditorscreen
