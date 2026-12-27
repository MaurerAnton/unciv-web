#pragma once

#include "gdx/FilesAndNet.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <cstdint>
#include <functional>
#include <istream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::github {

/**
 * Progress phases reported during `GithubAPI::Repo::downloadAndExtract`.
 *
 * Mirrors `com.unciv.logic.github.DownloadAndExtractState` 1:1.
 */
enum class DownloadAndExtractState {
    Downloading,
    Finishing
};

/** Formats the untranslated status message for [state] and optional [progress] (0-100). */
std::string downloadAndExtractStateMessage(DownloadAndExtractState state,
                                           std::optional<int> progress = std::nullopt);

/** Exception thrown on corrupt, unsupported, or unsafe ZIP archives (mirrors `java.util.zip.ZipException`). */
class ZipException : public std::runtime_error {
public:
    explicit ZipException(const std::string& message) : std::runtime_error(message) {}
};

/**
 * Namespace-class collecting all GitHub REST API schemas, query URL builders,
 * flexible mod URL parsing, rate-limit backoff, and mod archive extraction.
 *
 * Mirrors `com.unciv.logic.github.GithubAPI` 1:1.
 */
class GithubAPI {
public:
    static constexpr const char* baseUrl = "https://api.github.com";
    static constexpr const char* bearerToken = "";

    // --- Response schemas ---

    /** Part of [Repo] in GitHub API response. */
    class RepoOwner {
    public:
        std::string login;
        std::optional<std::string> avatar_url;

        /** Queries GitHub API for [owner]'s user metadata. */
        static std::optional<RepoOwner> query(const std::string& owner);

        bool operator==(const RepoOwner& other) const = default;
        bool operator!=(const RepoOwner& other) const = default;

        nlohmann::json toJson() const;
        static RepoOwner fromJson(const nlohmann::json& j);
    };

    /** One repository entry in [RepoSearch::items] or parsed from a direct mod URL. */
    class Repo {
    public:
        /** Local flag tracking whether `Github::getRepoSize` has succeeded for this repo. */
        bool hasUpdatedSize = false;

        /** Explicit final zip download URL for non-GitHub or release-tag downloads. */
        std::string direct_zip_url;

        /** Release tag name when downloaded from a tag URL or release page. */
        std::string release_tag;

        std::string name;
        std::string full_name;
        std::optional<std::string> description;
        RepoOwner owner;
        int stargazers_count = 0;
        std::string default_branch;
        std::string html_url;
        std::string pushed_at;
        int size = 0;
        std::vector<std::string> topics;

        /** String representation used for logging. */
        std::string toString() const { return name.empty() ? direct_zip_url : name; }

        /** Formats the archive URL for a release tag (`$html_url/archive/refs/tags/$release_tag.zip`). */
        std::string getUrlForReleaseZip() const;

        /** Queries the recursive Git tree for this repo's `default_branch` to calculate actual size. */
        HttpResponse fetchReleaseZip() const;

        /**
         * Downloads and extracts this mod archive into the local `mods/` directory,
         * replacing any previous installation atomically and updating `ModOptions.json`.
         */
        std::optional<gdx::FileHandle> downloadAndExtract(
            std::function<void(DownloadAndExtractState, std::optional<int>)> updateProgressPercent =
                {});

        /**
         * Parses flexible GitHub repo / branch / zip / release / commit / direct-zip URLs
         * into a [Repo] metadata instance (returning `std::nullopt` for invalid non-HTTP URLs).
         */
        static std::optional<Repo> parseUrl(const std::string& url);

        /** Queries GitHub REST API for [owner]/[repoName] repository metadata. */
        static std::optional<Repo> query(const std::string& owner, const std::string& repoName);

        bool operator==(const Repo& other) const = default;
        bool operator!=(const Repo& other) const = default;

        nlohmann::json toJson() const;
        static Repo fromJson(const nlohmann::json& j);

    private:
        std::optional<Repo> parseUrlInstance(const std::string& url);
    };

    /** Parsed GitHub repository search response (`/search/repositories`). */
    class RepoSearch {
    public:
        int total_count = 0;
        bool incomplete_results = false;
        std::vector<Repo> items;

        bool operator==(const RepoSearch& other) const = default;
        bool operator!=(const RepoSearch& other) const = default;

        nlohmann::json toJson() const;
        static RepoSearch fromJson(const nlohmann::json& j);
    };

    /** Topic search response (`/search/topics`). */
    class TopicSearchResponse {
    public:
        class Topic {
        public:
            std::string name;
            std::optional<std::string> display_name;
            std::string created_at;
            std::string updated_at;

            bool operator==(const Topic& other) const = default;
            bool operator!=(const Topic& other) const = default;

            nlohmann::json toJson() const;
            static Topic fromJson(const nlohmann::json& j);
        };

        std::vector<Topic> items;

        models::metadata::GithubTopicSearchResponse toMetadataTopicSearchResponse() const;

        bool operator==(const TopicSearchResponse& other) const = default;
        bool operator!=(const TopicSearchResponse& other) const = default;

        nlohmann::json toJson() const;
        static TopicSearchResponse fromJson(const nlohmann::json& j);
    };

    /** Parsed GitHub API "Get a tree" response (`/repos/.../git/trees/...`). */
    class Tree {
    public:
        class TreeFile {
        public:
            std::int64_t size = 0;

            bool operator==(const TreeFile& other) const = default;
            bool operator!=(const TreeFile& other) const = default;

            nlohmann::json toJson() const;
            static TreeFile fromJson(const nlohmann::json& j);
        };

        std::vector<TreeFile> tree;
        bool truncated = false;

        bool operator==(const Tree& other) const = default;
        bool operator!=(const Tree& other) const = default;

        nlohmann::json toJson() const;
        static Tree fromJson(const nlohmann::json& j);
    };

    // --- HTTP client & request builders ---

    static HttpClient& client();

    /** Makes a GitHub API request handling rate-limit retries automatically. */
    static HttpResponse request(int maxRateLimitedRetries,
                                const std::function<void(HttpRequestBuilder&)>& block);
    static HttpResponse request(const std::function<void(HttpRequestBuilder&)>& block);

    /**
     * Formats a download URL for a branch or 40-char commit-hash archive.
     */
    static std::string getUrlForBranchZip(const std::string& gitRepoUrl, const std::string& branch);

    /**
     * Rewrites `https://github.com/{owner}/{repo}/archive/{ref}.zip` directly to
     * `https://codeload.github.com/{owner}/{repo}/zip/{ref}` to avoid oversized CSP headers.
     */
    static std::string toCodeloadUrl(const std::string& url);

    static HttpResponse fetchReleaseZip(const Repo& repo);
    static HttpResponse fetchGithubReposWithTopic(const std::string& search,
                                                  int page,
                                                  int amountPerPage);
    static HttpResponse fetchGithubTopics();
    static HttpResponse fetchSingleRepo(const std::string& owner, const std::string& repoName);
    static HttpResponse fetchSingleRepoOwner(const std::string& owner);
    static std::optional<HttpResponse> fetchPreviewImageOrNull(const std::string& modUrl,
                                                               const std::string& branch,
                                                               const std::string& ext);

    static std::optional<gdx::FileHandle> downloadAndExtract(
        Repo& repo,
        std::function<void(DownloadAndExtractState, std::optional<int>)> updateProgressPercent = {});

    // --- ZIP extraction & archive inspection helpers ---

    /** Extracts a PKZIP byte buffer into [unzipDestination], checking for zip-slip paths. */
    static void extractZipBytes(const std::vector<std::uint8_t>& zipBytes,
                                const gdx::FileHandle& unzipDestination,
                                const utils::Job& job = utils::Job());

    /** Extracts a PKZIP input stream into [unzipDestination], checking for zip-slip paths. */
    static void extractZipStream(std::istream& stream,
                                 const gdx::FileHandle& unzipDestination,
                                 const utils::Job& job = utils::Job());

    /** Lexical zip-slip check: returns true if [name] could resolve outside the destination folder. */
    static bool isUnsafeZipEntryName(std::string_view name);

    /** Extracts a mod name from an HTTP `Content-Disposition` header or falls back to [defaultName]. */
    static std::string parseNameFromDisposition(const std::optional<std::string>& disposition,
                                                const std::string& defaultName);

    /** Checks whether [dir] contains a majority of recognized Unciv mod files/folders. */
    static bool isValidModFolder(const gdx::FileHandle& dir);

    /**
     * Resolves whether an unpacked archive places mod content at [dir] or inside a single subfolder.
     * Throws `UncivShowableException("Invalid Mod archive structure")` if invalid.
     */
    static std::pair<gdx::FileHandle, std::string> resolveZipStructure(
        const gdx::FileHandle& dir,
        const std::string& defaultModName);

    static std::string choosePrettierName(const std::string& folderName,
                                          const std::string& defaultModName);

private:
    static HttpResponse paginatedRequest(int page,
                                         int amountPerPage,
                                         const std::function<void(HttpRequestBuilder&)>& block);
    static bool consumeRateLimit(const HttpResponse& resp);
    static bool isHex(char ch) noexcept;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const GithubAPI::RepoOwner& owner);
void from_json(const nlohmann::json& j, GithubAPI::RepoOwner& owner);
void to_json(nlohmann::json& j, const GithubAPI::Repo& repo);
void from_json(const nlohmann::json& j, GithubAPI::Repo& repo);
void to_json(nlohmann::json& j, const GithubAPI::RepoSearch& search);
void from_json(const nlohmann::json& j, GithubAPI::RepoSearch& search);
void to_json(nlohmann::json& j, const GithubAPI::TopicSearchResponse::Topic& topic);
void from_json(const nlohmann::json& j, GithubAPI::TopicSearchResponse::Topic& topic);
void to_json(nlohmann::json& j, const GithubAPI::TopicSearchResponse& resp);
void from_json(const nlohmann::json& j, GithubAPI::TopicSearchResponse& resp);
void to_json(nlohmann::json& j, const GithubAPI::Tree::TreeFile& file);
void from_json(const nlohmann::json& j, GithubAPI::Tree::TreeFile& file);
void to_json(nlohmann::json& j, const GithubAPI::Tree& tree);
void from_json(const nlohmann::json& j, GithubAPI::Tree& tree);

} // namespace unciv::logic::github
