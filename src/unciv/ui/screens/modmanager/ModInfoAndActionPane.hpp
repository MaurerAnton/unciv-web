#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/screens/modmanager/ModUIData.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace unciv::ui::screens::modmanager {

/**
 * Right-hand pane on `ModManagementScreen` displaying selected mod preview image, author,
 * size, GitHub page button, last-updated timestamp, permanent audiovisual checkbox, and
 * update action button.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModInfoAndActionPane` 1:1.
 */
class ModInfoAndActionPane : public gdx::Table {
public:
    /**
     * Optional runtime callbacks decoupling `ModInfoAndActionPane` from `ToastPopup` and
     * platform image codecs for local/internal preview files.
     */
    struct RuntimeHooks {
        /** Optional override for `ToastPopup(message, stage)`. */
        std::function<void(const std::string& message, gdx::Stage* stage)> showToast;

        /** Optional override for loading a `gdx::Texture` from a local or internal `FileHandle`. */
        std::function<std::shared_ptr<gdx::Texture>(const gdx::FileHandle& file)>
            loadTextureFromFile;
    };

    ModInfoAndActionPane();
    ~ModInfoAndActionPane() override;

    /**
     * Recreate the information part of the right-hand column.
     * @param repo The repository instance as received from the GitHub API.
     */
    void update(const logic::github::GithubAPI::Repo& repo);

    /**
     * Recreate the information part of the right-hand column.
     * @param mod The mod Ruleset (from RulesetCache).
     */
    void update(const models::ruleset::Ruleset& mod);

    void updateSize(int size);

    void addVisualCheckBox(bool startsOutChecked = false,
                           std::function<void(bool)> changeAction = nullptr);

    std::shared_ptr<gdx::TextButton> addUpdateModButton(const ModUIData& modInfo);

    /** Clears all child actors and table cells (mirrors LibGDX `Table.clear()`). */
    void clear();

    const std::shared_ptr<gdx::Table>& getImageHolder() const noexcept { return imageHolder_; }
    const std::shared_ptr<gdx::Label>& getSizeLabel() const noexcept { return sizeLabel_; }
    const std::string& getCurrentRepoName() const noexcept { return currentRepoName_; }
    bool isBuiltin() const noexcept { return isBuiltin_; }
    bool isVisualCheckBoxEnabled() const noexcept { return enableVisualCheckBox_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void update(bool isLocal,
                const std::string& modName,
                const std::string& repoUrl,
                const std::string& defaultBranch,
                const std::string& updatedAt,
                const std::string& author,
                int modSize,
                const std::optional<std::string>& avatarUrl = std::nullopt);

    void addPreviewImage(const std::string& modName,
                         const std::string& repoUrl,
                         const std::string& defaultBranch,
                         const std::optional<std::string>& avatarUrl);

    void addLocalPreviewImage(const std::string& modName);
    void addUncivLogo(const std::string& modName);
    void setTextureAsPreview(std::shared_ptr<gdx::Texture> texture, const std::string& modName);

    static std::shared_ptr<gdx::Texture> loadTextureFromFile(const gdx::FileHandle& file,
                                                             bool validateContent);
    static void showToast(const std::string& message, gdx::Stage* stage);

    mutable std::mutex previewCacheMutex_;
    std::unordered_map<std::string, std::shared_ptr<gdx::Texture>> repoUrlToPreviewImage_;
    std::shared_ptr<gdx::Table> imageHolder_;
    std::shared_ptr<gdx::Label> sizeLabel_;
    bool isBuiltin_ = false;
    std::string currentRepoName_;

    /** Controls "Permanent audiovisual mod" checkbox existence. */
    bool enableVisualCheckBox_ = false;

    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::modmanager
