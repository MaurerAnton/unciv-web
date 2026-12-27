#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "unciv/logic/github/GithubAPI.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::github {

/**
 * Utility managing GitHub mod search, preview image loading, repo size queries,
 * topic fetching, ModOptions metadata rewriting, and repo/folder name mapping.
 *
 * Mirrors `com.unciv.logic.github.Github` 1:1.
 */
class Github {
public:
    /**
     * Optional runtime callbacks decoupling `Github` from image-codec libraries (e.g. SDL_image).
     */
    struct RuntimeHooks {
        /** Decodes raw PNG/JPEG image bytes into a populated `gdx::Pixmap`. */
        std::function<std::optional<gdx::Pixmap>(const std::vector<std::uint8_t>& bytes)>
            decodePixmapFromBytes;
    };

    /**
     * Stream wrapper counting bytes read while periodically notifying a progress percentage
     * callback (every 100ms) until 100% is reported or the stream is closed.
     *
     * Mirrors `Github.CountingInputStream` 1:1.
     */
    class CountingInputStream : public std::istream {
    public:
        static std::shared_ptr<std::istream> create(
            std::shared_ptr<std::istream> originalStream,
            int contentLength,
            std::function<void(int)> updateProgressPercent);

        ~CountingInputStream() override;

        int readByte();
        void close();
        int bytesRead() const noexcept;

    private:
        struct SharedState {
            std::atomic<int> count{0};
            std::atomic<bool> closed{false};
            int contentLength = 0;
            std::function<void(int)> updateProgressPercent;
            utils::Job trackerJob;
        };

        class CountingStreamBuf : public std::streambuf {
        public:
            CountingStreamBuf(std::shared_ptr<std::istream> wrapped,
                              std::shared_ptr<SharedState> state);

        protected:
            int_type underflow() override;

        private:
            std::shared_ptr<std::istream> wrapped_;
            std::shared_ptr<SharedState> state_;
            char currentChar_ = 0;
        };

        CountingInputStream(std::shared_ptr<std::istream> wrapped,
                            int contentLength,
                            std::function<void(int)> updateProgressPercent);

        void startTracking();
        void stopTracking();

        std::shared_ptr<SharedState> state_;
        CountingStreamBuf buf_;
    };

    /**
     * Queries GitHub for repositories tagged `unciv-mod`.
     * @param page 1-based page number.
     * @param amountPerPage Number of results per page.
     * @param searchRequest Optional search terms.
     * @return Parsed [GithubAPI::RepoSearch] on success, `std::nullopt` on HTTP failure.
     */
    static std::optional<GithubAPI::RepoSearch> tryGetGithubReposWithTopic(
        int page,
        int amountPerPage,
        const std::string& searchRequest = "");

    /**
     * Fetches a preview image (`preview.jpg` or `preview.png` at repo root via
     * `raw.githubusercontent.com`), falling back to [avatarUrl].
     */
    static std::optional<gdx::Pixmap> getPreviewImageOrNull(
        const std::string& modUrl,
        const std::string& defaultBranch,
        const std::optional<std::string>& avatarUrl = std::nullopt);

    /**
     * Queries GitHub for a repository tree and calculates the sum of blob sizes rounded to kB.
     * @return -1 on failure or truncated tree, else rounded size in kB.
     */
    static int getRepoSize(const GithubAPI::Repo& repo);

    /**
     * Queries GitHub for topics matching `unciv-mod*`.
     */
    static std::optional<GithubAPI::TopicSearchResponse> tryGetGithubTopics();

    /**
     * Rewrites `jsons/ModOptions.json` inside [modFolder] with metadata from [repo] and
     * downloads the owner's avatar as `preview.png`/`preview.jpg` when no preview exists.
     */
    static void rewriteModOptions(const GithubAPI::Repo& repo, const gdx::FileHandle& modFolder);

    /**
     * Converts a GitHub repo name to a local display/folder name, replacing '-' with spaces
     * and substituting outer blanks with '='.
     */
    static std::string repoNameToFolderName(std::string_view repoName,
                                            bool onlyOuterBlanks = false);

    /** Inverse of [repoNameToFolderName]. */
    static std::string folderNameToRepoName(std::string_view folderName);

    /** Registers `Github::tryGetGithubTopics` with `ModCategories`. */
    static void registerModCategoriesHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr char kOuterBlankReplacement = '=';

    static std::optional<std::string> tryGetMissingAvatar(const GithubAPI::Repo& repo);
    static void trySaveAvatarAsPreview(const gdx::FileHandle& modFolder,
                                       const GithubAPI::Repo& repo);
};

/** Free-function mirrors of Kotlin `String.repoNameToFolderName` / `String.folderNameToRepoName`. */
std::string repoNameToFolderName(std::string_view repoName, bool onlyOuterBlanks = false);
std::string folderNameToRepoName(std::string_view folderName);

} // namespace unciv::logic::github
