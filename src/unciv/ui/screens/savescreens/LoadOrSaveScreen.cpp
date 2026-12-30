#include "unciv/ui/screens/savescreens/LoadOrSaveScreen.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/screenreader/ScreenReaderController.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <ios>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <typeinfo>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::savescreens {

namespace {

std::mutex& loadOrSaveHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

LoadOrSaveScreen::RuntimeHooks& loadOrSaveHooksSlot() {
    static LoadOrSaveScreen::RuntimeHooks hooks;
    return hooks;
}

bool isFileHandleReadOnly(const gdx::FileHandle& file) {
    try {
        std::error_code ec;
        const auto status = std::filesystem::status(file.resolvedPath(), ec);
        if (ec || status.type() == std::filesystem::file_type::not_found) {
            return false;
        }
        const auto perms = status.permissions();
        const bool anyWrite =
            ((perms & std::filesystem::perms::owner_write) != std::filesystem::perms::none) ||
            ((perms & std::filesystem::perms::group_write) != std::filesystem::perms::none) ||
            ((perms & std::filesystem::perms::others_write) != std::filesystem::perms::none);
        return !anyWrite;
    } catch (...) {
        return false;
    }
}

std::string formatExceptionChain(const std::exception& ex, int depth = 0) {
    std::ostringstream oss;
    if (depth > 0) {
        oss << "\nCaused by: ";
    }
    oss << typeid(ex).name() << ": " << (ex.what() ? ex.what() : "");
    if (depth < 16) {
        try {
            std::rethrow_if_nested(ex);
        } catch (const std::exception& nested) {
            oss << formatExceptionChain(nested, depth + 1);
        } catch (...) {
            oss << "\nCaused by: <unknown>";
        }
    }
    return oss.str();
}

std::exception_ptr unwrapNestedException(std::exception_ptr ex) {
    if (!ex) {
        return ex;
    }
    std::exception_ptr current = ex;
    for (int depth = 0; depth < 16; ++depth) {
        try {
            std::rethrow_exception(current);
        } catch (const logic::UncivShowableException&) {
            return current;
        } catch (const unciv::json::SerializationException&) {
            return current;
        } catch (const std::filesystem::filesystem_error&) {
            return current;
        } catch (const std::ios_base::failure&) {
            return current;
        } catch (const std::nested_exception& nested) {
            if (!nested.nested_ptr()) {
                return current;
            }
            current = nested.nested_ptr();
        } catch (...) {
            return current;
        }
    }
    return current;
}

bool isPermissionDeniedError(const std::error_code& code, const char* whatText) {
    if (code == std::errc::permission_denied || code == std::errc::operation_not_permitted) {
        return true;
    }
    if (whatText != nullptr) {
        const std::string msg(whatText);
        if (msg.find("Permission denied") != std::string::npos) {
            return true;
        }
        if (UncivGame::isCurrentInitialized()) {
            const auto localizedMsg = UncivGame::current().getSystemErrorMessage(5);
            if (localizedMsg.has_value() && !localizedMsg->empty() &&
                msg.find(*localizedMsg) != std::string::npos) {
                return true;
            }
        }
    }
    return false;
}

gdx::Instant instantFromMillis(std::int64_t millis) {
    return gdx::Instant(
        std::chrono::duration_cast<gdx::Instant::duration>(std::chrono::milliseconds(millis)));
}

} // namespace

// ============================================================================
// RuntimeHooks management
// ============================================================================

void LoadOrSaveScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(loadOrSaveHooksMutex());
    loadOrSaveHooksSlot() = std::move(hooks);
}

LoadOrSaveScreen::RuntimeHooks LoadOrSaveScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadOrSaveHooksMutex());
    return loadOrSaveHooksSlot();
}

void LoadOrSaveScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(loadOrSaveHooksMutex());
    loadOrSaveHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& LoadOrSaveScreen::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const auto* s = hooks.getSkinStrings()) {
            return *s;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* s = extHooks.getSkinStrings()) {
            return *s;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

// ============================================================================
// Helpers (shared companion functions)
// ============================================================================

std::pair<std::string, bool> LoadOrSaveScreen::Helpers::getLoadExceptionMessage(
    std::exception_ptr ex,
    const std::string& primaryText,
    const std::optional<gdx::FileHandle>& file) {
    std::string errorText = models::translations::tr(primaryText);
    errorText.push_back('\n');

    if (!ex) {
        errorText.append(models::translations::tr("Unhandled problem, [null]"));
        return {std::move(errorText), false};
    }

    std::exception_ptr cause = unwrapNestedException(ex);
    bool isUserFixable = false;

    try {
        std::rethrow_exception(cause);
    } catch (const logic::UncivShowableException& showable) {
        errorText.append(showable.getLocalizedMessage());
        isUserFixable = true;
    } catch (const unciv::json::SerializationException&) {
        errorText.append(models::translations::tr("The file data seems to be corrupted."));
        isUserFixable = false;
    } catch (const std::filesystem::filesystem_error& fsErr) {
        const bool isPermDenied = isPermissionDeniedError(fsErr.code(), fsErr.what());
        if (isPermDenied) {
            if (file.has_value() && isFileHandleReadOnly(*file)) {
                errorText.append(models::translations::tr("The file is marked read-only."));
            } else {
                errorText.append(models::translations::tr(
                    "You do not have sufficient permissions to access the file."));
            }
        }
        isUserFixable = isPermDenied;
    } catch (const std::ios_base::failure& ioErr) {
        const bool isPermDenied = isPermissionDeniedError(ioErr.code(), ioErr.what());
        if (isPermDenied) {
            if (file.has_value() && isFileHandleReadOnly(*file)) {
                errorText.append(models::translations::tr("The file is marked read-only."));
            } else {
                errorText.append(models::translations::tr(
                    "You do not have sufficient permissions to access the file."));
            }
        }
        isUserFixable = isPermDenied;
    } catch (const std::system_error& sysErr) {
        const bool isPermDenied = isPermissionDeniedError(sysErr.code(), sysErr.what());
        if (isPermDenied) {
            if (file.has_value() && isFileHandleReadOnly(*file)) {
                errorText.append(models::translations::tr("The file is marked read-only."));
            } else {
                errorText.append(models::translations::tr(
                    "You do not have sufficient permissions to access the file."));
            }
        } else {
            errorText.append(models::translations::tr(
                std::string("Unhandled problem, [") + typeid(sysErr).name() + " " +
                formatExceptionChain(sysErr) + "]"));
        }
        isUserFixable = isPermDenied;
    } catch (const std::exception& genericEx) {
        errorText.append(models::translations::tr(
            std::string("Unhandled problem, [") + typeid(genericEx).name() + " " +
            formatExceptionChain(genericEx) + "]"));
        isUserFixable = false;
    } catch (...) {
        errorText.append(models::translations::tr("Unhandled problem, [unknown]"));
        isUserFixable = false;
    }

    return {std::move(errorText), isUserFixable};
}

std::pair<std::string, bool> LoadOrSaveScreen::Helpers::getLoadExceptionMessage(
    const std::exception& ex,
    const std::string& primaryText,
    const std::optional<gdx::FileHandle>& file) {
    std::string errorText = models::translations::tr(primaryText);
    errorText.push_back('\n');

    if (const auto* showable = dynamic_cast<const logic::UncivShowableException*>(&ex)) {
        errorText.append(showable->getLocalizedMessage());
        return {std::move(errorText), true};
    }
    if (dynamic_cast<const unciv::json::SerializationException*>(&ex) != nullptr) {
        errorText.append(models::translations::tr("The file data seems to be corrupted."));
        return {std::move(errorText), false};
    }
    if (const auto* fsErr = dynamic_cast<const std::filesystem::filesystem_error*>(&ex)) {
        const bool isPermDenied = isPermissionDeniedError(fsErr->code(), fsErr->what());
        if (isPermDenied) {
            if (file.has_value() && isFileHandleReadOnly(*file)) {
                errorText.append(models::translations::tr("The file is marked read-only."));
            } else {
                errorText.append(models::translations::tr(
                    "You do not have sufficient permissions to access the file."));
            }
        }
        return {std::move(errorText), isPermDenied};
    }
    if (const auto* ioErr = dynamic_cast<const std::ios_base::failure*>(&ex)) {
        const bool isPermDenied = isPermissionDeniedError(ioErr->code(), ioErr->what());
        if (isPermDenied) {
            if (file.has_value() && isFileHandleReadOnly(*file)) {
                errorText.append(models::translations::tr("The file is marked read-only."));
            } else {
                errorText.append(models::translations::tr(
                    "You do not have sufficient permissions to access the file."));
            }
        }
        return {std::move(errorText), isPermDenied};
    }

    errorText.append(models::translations::tr(
        std::string("Unhandled problem, [") + typeid(ex).name() + " " +
        formatExceptionChain(ex) + "]"));
    return {std::move(errorText), false};
}

void LoadOrSaveScreen::Helpers::loadMissingMods(
    const std::vector<std::string>& missingMods,
    const std::function<void(const std::string&)>& onModDownloaded,
    const std::function<void()>& onCompleted) {
    // Load mod cache to check for repo information before querying GitHub
    std::unordered_map<std::string, logic::github::GithubAPI::Repo> cachedReposByName;
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files) {
        const nlohmann::json rawCache = UncivGame::current().files->loadModCacheRaw();
        if (rawCache.is_array()) {
            for (const auto& entry : rawCache) {
                if (entry.is_object() && entry.contains("repo") && entry["repo"].is_object()) {
                    try {
                        auto repo = logic::github::GithubAPI::Repo::fromJson(entry["repo"]);
                        if (!repo.name.empty()) {
                            std::string repoKey = repo.name;
                            cachedReposByName[std::move(repoKey)] = std::move(repo);
                        }
                    } catch (...) {
                        // Ignore malformed cache entries
                    }
                }
            }
        }
    }

    auto getRepo = [&cachedReposByName](const std::string& repoName)
        -> logic::github::GithubAPI::Repo {
        const auto cachedIt = cachedReposByName.find(repoName);
        if (cachedIt != cachedReposByName.end()) {
            return cachedIt->second;
        }

        const auto reposFromGithub =
            logic::github::Github::tryGetGithubReposWithTopic(1, 10, repoName);
        if (!reposFromGithub.has_value()) {
            throw logic::UncivShowableException("Could not download mod list.");
        }
        for (const auto& candidate : reposFromGithub->items) {
            if (gdx::str::toLower(candidate.name) == repoName) {
                return candidate;
            }
        }
        throw logic::UncivShowableException(
            "Could not find a mod named \"[" + repoName + "]\".");
    };

    std::vector<std::string> exceptions;
    for (const std::string& rawModName : missingMods) {
        try {
            const std::string repoName =
                gdx::str::toLower(logic::github::Github::folderNameToRepoName(rawModName));
            logic::github::GithubAPI::Repo repo = getRepo(repoName);
            const auto extracted = repo.downloadAndExtract();
            if (!extracted.has_value()) {
                // downloadAndExtract returns nullopt for 404 errors and the like
                throw std::runtime_error("Unexpected 404 error");
            }
            if (onModDownloaded) {
                onModDownloaded(repo.name);
            }
        } catch (const std::exception& e) {
            if (e.what() != nullptr && e.what()[0] != '\0') {
                exceptions.emplace_back(e.what());
            }
        }
    }

    if (!exceptions.empty()) {
        throw logic::UncivShowableException(gdx::str::join(exceptions, "\n"));
    }
    if (onCompleted) {
        onCompleted();
    }
}

void LoadOrSaveScreen::Helpers::loadMissingMods(
    const gdx::OrderedSet<std::string>& missingMods,
    const std::function<void(const std::string&)>& onModDownloaded,
    const std::function<void()>& onCompleted) {
    loadMissingMods(missingMods.toVector(), onModDownloaded, onCompleted);
}

// ============================================================================
// LoadOrSaveScreen construction & layout
// ============================================================================

LoadOrSaveScreen::LoadOrSaveScreen(std::optional<std::string> fileListHeaderText, bool searchable)
    : game(UncivGame::currentOrNull()),
      rightSideTable(std::make_shared<gdx::Table>()),
      savesScrollPane_(std::make_shared<VerticalFileListScrollPane>()),
      searchSavesTextField_(std::make_shared<components::widgets::UncivTextField>("Search saves")) {
    initStageAndPickerPane();

    const RuntimeHooks hooks = getRuntimeHooks();
    std::optional<gdx::TextButton::TextButtonStyle> negativeStyle;
    if (hooks.getNegativeTextButtonStyle) {
        negativeStyle = hooks.getNegativeTextButtonStyle();
    }
    deleteSaveButton = components::extensions::toTextButton("Delete save", negativeStyle);

    const bool initialShowAutosaves =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.showAutosaves : false;
    showAutosavesCheckbox = std::make_shared<gdx::CheckBox>(
        models::translations::tr("Show autosaves"), initialShowAutosaves);

    errorLabel = components::extensions::toLabel(
        "", gdx::Color::RED, Constants::defaultFontSize, gdx::Align::center);

    savesScrollPane_->onChange([this](const gdx::FileHandle& file) { selectExistingSave(file); });
    savesScrollPane_->onDoubleClick([this](const gdx::FileHandle& file) { doubleClickAction(file); });

    rightSideTable->defaults().pad(5.0f, 10.0f, 5.0f, 10.0f);

    showAutosavesCheckbox->setChecked(initialShowAutosaves);
    auto toggleAutosaves = [this]() {
        const bool nextState = !showAutosavesCheckbox->isChecked();
        showAutosavesCheckbox->setChecked(nextState);
        gdx::ChangeEvent ev;
        showAutosavesCheckbox->fire(ev);
    };
    components::input::onClick(*showAutosavesCheckbox, toggleAutosaves);
    components::input::onChange(*showAutosavesCheckbox, [this](gdx::ChangeEvent*) {
        const bool checked = showAutosavesCheckbox->isChecked();
        updateShownSaves(checked);
        if (UncivGame::isCurrentInitialized()) {
            UncivGame::current().settings.showAutosaves = checked;
        }
    });
    const auto ctrlA = components::input::KeyCharAndCode::ctrl('a');
    components::input::keyShortcuts(*showAutosavesCheckbox).add(ctrlA, toggleAutosaves);
    components::addTooltip(*showAutosavesCheckbox, ctrlA);

    components::extensions::disable(*deleteSaveButton);
    components::input::onActivation(*deleteSaveButton, [this]() { onDeleteClicked(); });
    components::input::keyShortcuts(*deleteSaveButton).add(components::input::KeyCharAndCode::DEL);
    components::addTooltip(*deleteSaveButton, components::input::KeyCharAndCode::DEL);

    if (fileListHeaderText.has_value()) {
        topTable->add(components::extensions::toLabel(*fileListHeaderText)).pad(10.0f).row();
    }

    updateShownSaves(showAutosavesCheckbox->isChecked());

    // Always-visible scrollbar as position indicator
    savesScrollPane_->setFadeScrollBars(false);
    savesScrollPane_->setScrollbarsVisible(true);

    // The pane cell grows to fill the column and the column is top-aligned,
    // so the search field stays put when filtering shrinks the list
    auto savesColumn = std::make_shared<gdx::Table>();
    savesColumn->top();
    savesColumn->add(savesScrollPane_).grow();
    if (searchable) {
        components::input::onChange(*searchSavesTextField_, [this](gdx::ChangeEvent*) {
            savesScrollPane_->setNameFilter(searchSavesTextField_->getText());
        });
        savesScrollPane_->onFilesLoaded = [this, savesColumn](int count) {
            const bool show = count > searchMinSaves;
            const bool newlyShown = show && (searchSavesTextField_->getParent() == nullptr);
            savesColumn->clearChildren();
            if (show) {
                savesColumn->add(searchSavesTextField_).growX().pad(5.0f).row();
            } else if (!searchSavesTextField_->getText().empty()) {
                searchSavesTextField_->setText("");
            }
            savesColumn->add(savesScrollPane_).grow();

            if (newlyShown && gdx::Gdx::isInitialized() &&
                gdx::Gdx::app().getType() == gdx::ApplicationType::Desktop && stage_) {
                // Don't set focus on phones since it pops up the keyboard
                stage_->setKeyboardFocus(searchSavesTextField_.get());
            }
        };
    }

    topTable->add(savesColumn).growY();
    topTable->add(rightSideTable);
    topTable->pack();
}

LoadOrSaveScreen::~LoadOrSaveScreen() {
    alive_->store(false);
    if (!disposed_) {
        dispose();
    }
}

void LoadOrSaveScreen::initStageAndPickerPane() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkin) {
        skin_ = hooks.getSkin();
    }
    if (!skin_) {
        skin_ = std::make_shared<gdx::Skin>();
        skin_->defaultFont = std::make_shared<gdx::BitmapFont>(
            models::metadata::GameSettings::kOriginalFontSize);
    }

    float virtualHeight = 600.0f;
    if (UncivGame::isCurrentInitialized()) {
        virtualHeight = models::metadata::GameSettings::screenSizeGetHeight(
            UncivGame::current().settings.screenSize);
    }
    if (virtualHeight <= 0.0f) {
        virtualHeight = 600.0f;
    }

    auto viewport = std::make_shared<gdx::ExtendViewport>(virtualHeight, virtualHeight);
    if (gdx::Gdx::isInitialized()) {
        const int screenW = std::max(1, gdx::Gdx::graphics().getWidth());
        const int screenH = std::max(1, gdx::Gdx::graphics().getHeight());
        viewport->update(screenW, screenH, true);
    }
    stage_ = std::make_shared<gdx::Stage>(std::move(viewport));
    components::input::installShortcutDispatcher(*stage_, &globalShortcuts);

    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);
    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();
    // disableScroll = true, matching PickerScreen(disableScroll = true)
    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    scrollPane->setScrollingDisabled(true, true);
    scrollPane->clearListeners();

    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("");
    descriptionLabel->setWrap(true);
    rightSideGroup = std::make_shared<gdx::Group>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->addActor(rightSideButton);

    auto descriptionWrapper = std::make_shared<gdx::Table>();
    descriptionWrapper->add(descriptionLabel).pad(10.0f).grow();
    auto descriptionScroll =
        std::make_shared<components::widgets::AutoScrollPane>(descriptionWrapper);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage_->addActor(pickerPane);
    pickerPane->validate();
}

// ============================================================================
// Save selection, deletion, and metadata display
// ============================================================================

void LoadOrSaveScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        if (game != nullptr) {
            game->popScreen();
        }
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
}

void LoadOrSaveScreen::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

void LoadOrSaveScreen::resetWindowState() {
    updateShownSaves(showAutosavesCheckbox->isChecked());
    components::extensions::disable(*deleteSaveButton);
    descriptionLabel->setText("");
}

void LoadOrSaveScreen::onDeleteClicked() {
    if (!selectedSave.has_value()) {
        return;
    }
    const gdx::FileHandle fileToDelete = *selectedSave;
    const std::string name = fileToDelete.name();

    openConfirmPopup(
        "Are you sure you want to delete this save?",
        "Delete save",
        [this, fileToDelete, name]() {
            std::string result;
            try {
                if (game != nullptr && game->files && game->files->deleteSave(fileToDelete)) {
                    resetWindowState();
                    result = "[" + name + "] deleted successfully.";
                } else {
                    result = "Failed to delete [" + name + "].";
                }
            } catch (const std::filesystem::filesystem_error& fsErr) {
                if (isPermissionDeniedError(fsErr.code(), fsErr.what())) {
                    result = "Insufficient permissions to delete [" + name + "].";
                } else {
                    result = "Failed to delete [" + name + "].";
                }
            } catch (...) {
                result = "Failed to delete [" + name + "].";
            }
            descriptionLabel->setText(models::translations::tr(result));
        });
}

void LoadOrSaveScreen::updateShownSaves(bool showAutosaves) {
    if (game != nullptr && game->files) {
        savesScrollPane_->updateSaveGames(*game->files, showAutosaves);
    }
}

void LoadOrSaveScreen::selectExistingSave(const gdx::FileHandle& saveGameFile) {
    errorLabel->setVisible(false);
    components::extensions::enable(*deleteSaveButton);

    selectedSave = saveGameFile;
    showSaveInfo(saveGameFile);
    rightSideButton->setVisible(true);
    onExistingSaveSelected(saveGameFile);
}

void LoadOrSaveScreen::showSaveInfo(const gdx::FileHandle& saveGameFile) {
    descriptionLabel->setText(models::translations::tr(Constants::loading));
    std::shared_ptr<std::atomic<bool>> alive = alive_;
    utils::Concurrency::run("LoadMetaData", [this, alive, saveGameFile](utils::CoroutineScope& scope) {
        if (!alive->load()) {
            return;
        }
        std::string textToSet;
        try {
            if (game == nullptr || !game->files) {
                throw std::runtime_error("UncivFiles is not initialized");
            }
            const gdx::Instant savedAt = instantFromMillis(saveGameFile.lastModified());
            const logic::GameInfoPreview preview = game->files->loadGamePreviewFromFile(saveGameFile);

            std::vector<std::string> playerCivNameList;
            for (const auto& civ : preview.civilizations) {
                if (civ.isPlayerCivilization()) {
                    playerCivNameList.push_back(models::translations::tr(civ.civName));
                }
            }
            const std::string playerCivNames = gdx::str::join(playerCivNameList, ", ");

            const std::string mods =
                preview.gameParameters.mods.empty()
                    ? std::string()
                    : ("\n{Mods:} " + gdx::str::join(preview.gameParameters.mods.toVector(), ", "));

            textToSet = saveGameFile.name() + "\n{Saved at}: " +
                        components::extensions::UncivDateFormat::formatDate(savedAt) + "\n" +
                        playerCivNames + ", " + models::translations::tr(preview.difficulty) +
                        ", " + components::fonts::Fonts::turnStr + std::to_string(preview.turns) +
                        "\n{Base ruleset:} " + preview.gameParameters.baseRuleset + mods;
        } catch (...) {
            textToSet = "Could not load game!";
        }

        utils::launchOnGLThread(scope, [this, alive, textToSet = std::move(textToSet)]() {
            if (!alive->load()) {
                return;
            }
            descriptionLabel->setText(models::translations::tr(textToSet));
        });
    });
}

bool LoadOrSaveScreen::handleException(std::exception_ptr ex,
                                       const std::string& primaryText,
                                       const std::optional<gdx::FileHandle>& file) {
    const auto [errorText, isUserFixable] = getLoadExceptionMessage(ex, primaryText, file);
    if (!isUserFixable) {
        utils::Log::error(primaryText, ex);
    }
    errorLabel->setText(errorText);
    errorLabel->setVisible(true);
    return isUserFixable;
}

bool LoadOrSaveScreen::handleException(const std::exception& ex,
                                       const std::string& primaryText,
                                       const std::optional<gdx::FileHandle>& file) {
    const auto [errorText, isUserFixable] = getLoadExceptionMessage(ex, primaryText, file);
    if (!isUserFixable) {
        utils::Log::error(primaryText, ex);
    }
    errorLabel->setText(errorText);
    errorLabel->setVisible(true);
    return isUserFixable;
}

// ============================================================================
// Popup & toast helpers
// ============================================================================

void LoadOrSaveScreen::showToast(const std::string& message, std::int64_t timeMs) {
    if (disposed_) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        hooks.showToast(message, *this, timeMs);
        return;
    }
    if (!stage_) {
        return;
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    toastTable->add(label).width(stage_->getWidth() * 0.5f);
    toastTable->pack();
    toastTable->setPosition(
        (stage_->getWidth() - toastTable->getWidth()) * 0.5f,
        stage_->getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(static_cast<float>(timeMs) / 1000.0f),
        gdx::Actions::removeActor()
    }));
    stage_->addActor(std::move(toastTable));
}

void LoadOrSaveScreen::openConfirmPopup(const std::string& question,
                                        const std::string& confirmText,
                                        std::function<void()> action) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showConfirmPopup) {
        hooks.showConfirmPopup(*this, question, confirmText, std::move(action));
        return;
    }
    if (!stage_) {
        return;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("ConfirmPopup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);

    auto prompt = components::extensions::toLabel(question);
    prompt->setAlignment(gdx::Align::center);
    inner->add(prompt).colspan(2).padBottom(15.0f).row();

    std::weak_ptr<gdx::Table> weakPopup = popup;
    auto cancelBtn = components::extensions::toTextButton(Constants::cancel);
    components::input::onActivation(*cancelBtn, [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    });
    auto confirmBtn = components::extensions::toTextButton(confirmText);
    components::input::onActivation(*confirmBtn, [weakPopup, action = std::move(action)]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
        if (action) {
            action();
        }
    });
    inner->add(cancelBtn).pad(5.0f);
    inner->add(confirmBtn).pad(5.0f);

    popup->add(inner);
    popup->pack();
    stage_->addActor(popup);
}

LoadOrSaveScreen::PopupHandle LoadOrSaveScreen::openLoadingPopup() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openLoadingPopup) {
        return hooks.openLoadingPopup(*this);
    }
    PopupHandle handle = openCustomPopup();
    if (handle.addGoodSizedLabelRow) {
        handle.addGoodSizedLabelRow(Constants::loading);
    }
    return handle;
}

LoadOrSaveScreen::PopupHandle LoadOrSaveScreen::openCustomPopup() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.openCustomPopup) {
        return hooks.openCustomPopup(*this);
    }

    PopupHandle handle;
    if (!stage_) {
        return handle;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("Popup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);
    popup->add(inner);
    popup->pack();
    stage_->addActor(popup);

    const float labelWidth = stage_->getWidth() * 0.6f;
    std::weak_ptr<gdx::Table> weakPopup = popup;

    auto addLabelRow = [inner, popup, labelWidth](const std::string& text) {
        auto lbl = std::make_shared<components::widgets::WrappableLabel>(text, labelWidth);
        lbl->setAlignment(gdx::Align::center);
        lbl->setWrap(true);
        inner->add(lbl).width(labelWidth).pad(5.0f).row();
        popup->pack();
    };

    auto addClose = [inner, popup, weakPopup]() {
        auto btn = components::extensions::toTextButton(Constants::close);
        components::input::onActivation(*btn, [weakPopup]() {
            if (auto locked = weakPopup.lock()) {
                locked->remove();
            }
        });
        components::input::keyShortcuts(*btn).add(components::input::KeyCharAndCode::BACK);
        inner->add(btn).pad(5.0f).row();
        popup->pack();
    };

    handle.reuseWith = [inner, addLabelRow, addClose](const std::string& text,
                                                      bool withCloseButton) {
        inner->clearChildren();
        addLabelRow(text);
        if (withCloseButton) {
            addClose();
        }
    };
    handle.addGoodSizedLabelRow = addLabelRow;
    handle.addCloseButton = addClose;
    handle.close = [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    };
    return handle;
}

// ============================================================================
// gdx::Screen lifecycle overrides
// ============================================================================

void LoadOrSaveScreen::show() {}

void LoadOrSaveScreen::render(float delta) {
    if (!stage_) {
        return;
    }
    stage_->act(delta);
    screenreader::ScreenReaderController::onRender(*stage_);
    stage_->draw();
}

void LoadOrSaveScreen::resize(int width, int height) {
    if (stage_ && stage_->getViewport()) {
        stage_->getViewport()->update(width, height, true);
    }
}

void LoadOrSaveScreen::pause() {}
void LoadOrSaveScreen::resume() {}
void LoadOrSaveScreen::hide() {}

void LoadOrSaveScreen::dispose() {
    if (disposed_) {
        return;
    }
    disposed_ = true;
    alive_->store(false);
    if (stage_) {
        stage_->dispose();
    }
}

} // namespace unciv::ui::screens::savescreens
