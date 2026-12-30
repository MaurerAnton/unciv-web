#include "unciv/logic/github/Github.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/BackwardCompatibility.hpp"
#include "unciv/logic/UncivKtor.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <future>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>

namespace unciv::logic::github {

namespace {

std::mutex& githubHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Github::RuntimeHooks& githubHooksSlot() {
    static Github::RuntimeHooks hooks;
    return hooks;
}

std::uint16_t readBe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8U) |
                                      static_cast<std::uint16_t>(p[1]));
}

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24U) |
           (static_cast<std::uint32_t>(p[1]) << 16U) |
           (static_cast<std::uint32_t>(p[2]) << 8U) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint16_t readLe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                      (static_cast<std::uint16_t>(p[1]) << 8U));
}

// Parses image dimensions from PNG, JPEG, GIF, or BMP headers without external codecs.
std::optional<std::pair<int, int>> parseImageDimensions(const std::vector<std::uint8_t>& bytes) {
    // PNG: 8-byte signature + IHDR chunk (width at offset 16, height at offset 20).
    if (bytes.size() >= 24U && bytes[0] == 0x89U && bytes[1] == 0x50U && bytes[2] == 0x4EU &&
        bytes[3] == 0x47U && bytes[4] == 0x0DU && bytes[5] == 0x0AU && bytes[6] == 0x1AU &&
        bytes[7] == 0x0AU) {
        const std::uint32_t w = readBe32(bytes.data() + 16U);
        const std::uint32_t h = readBe32(bytes.data() + 20U);
        if (w > 0U && h > 0U && w <= 32768U && h <= 32768U) {
            return std::pair<int, int>{static_cast<int>(w), static_cast<int>(h)};
        }
        return std::nullopt;
    }

    // JPEG: SOI (FF D8), scan segments for SOF0/SOF1/SOF2/SOF3 markers.
    if (bytes.size() >= 4U && bytes[0] == 0xFFU && bytes[1] == 0xD8U) {
        std::size_t pos = 2U;
        while (pos + 4U <= bytes.size()) {
            while (pos < bytes.size() && bytes[pos] != 0xFFU) ++pos;
            while (pos < bytes.size() && bytes[pos] == 0xFFU) ++pos;
            if (pos >= bytes.size()) break;
            const std::uint8_t marker = bytes[pos++];
            if (marker == 0xD9U || marker == 0xDAU) break; // EOI / SOS
            if (marker >= 0xD0U && marker <= 0xD7U) continue; // RSTn
            if (pos + 2U > bytes.size()) break;
            const std::uint16_t segLen = readBe16(bytes.data() + pos);
            if (segLen < 2U || pos + segLen > bytes.size()) break;
            if ((marker >= 0xC0U && marker <= 0xC3U) || (marker >= 0xC5U && marker <= 0xC7U) ||
                (marker >= 0xC9U && marker <= 0xCBU) || (marker >= 0xCDU && marker <= 0xCFU)) {
                if (segLen >= 7U) {
                    const int h = static_cast<int>(readBe16(bytes.data() + pos + 3U));
                    const int w = static_cast<int>(readBe16(bytes.data() + pos + 5U));
                    if (w > 0 && h > 0) {
                        return std::pair<int, int>{w, h};
                    }
                }
                break;
            }
            pos += segLen;
        }
        return std::nullopt;
    }

    // GIF: "GIF87a" or "GIF89a", width/height little-endian at offset 6..9.
    if (bytes.size() >= 10U && bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' &&
        bytes[3] == '8' && (bytes[4] == '7' || bytes[4] == '9') && bytes[5] == 'a') {
        const int w = static_cast<int>(readLe16(bytes.data() + 6U));
        const int h = static_cast<int>(readLe16(bytes.data() + 8U));
        if (w > 0 && h > 0) {
            return std::pair<int, int>{w, h};
        }
        return std::nullopt;
    }

    return std::nullopt;
}

std::string trimCharStart(std::string_view input, char ch) {
    std::size_t idx = 0;
    while (idx < input.size() && input[idx] == ch) {
        ++idx;
    }
    return std::string(input.substr(idx));
}

std::string trimCharEnd(std::string_view input, char ch) {
    std::size_t len = input.size();
    while (len > 0 && input[len - 1U] == ch) {
        --len;
    }
    return std::string(input.substr(0, len));
}

} // namespace

// ============================================================================
// Github::CountingInputStream
// ============================================================================

Github::CountingInputStream::CountingStreamBuf::CountingStreamBuf(
    std::shared_ptr<std::istream> wrapped,
    std::shared_ptr<SharedState> state)
    : wrapped_(std::move(wrapped)), state_(std::move(state)) {}

Github::CountingInputStream::CountingStreamBuf::int_type
Github::CountingInputStream::CountingStreamBuf::underflow() {
    if (gptr() < egptr()) {
        return traits_type::to_int_type(*gptr());
    }
    if (!wrapped_) {
        return traits_type::eof();
    }
    const int_type ch = wrapped_->get();
    if (traits_type::eq_int_type(ch, traits_type::eof())) {
        return traits_type::eof();
    }
    currentChar_ = traits_type::to_char_type(ch);
    state_->count.fetch_add(1, std::memory_order_relaxed);
    setg(&currentChar_, &currentChar_, &currentChar_ + 1);
    return ch;
}

std::shared_ptr<std::istream> Github::CountingInputStream::create(
    std::shared_ptr<std::istream> originalStream,
    int contentLength,
    std::function<void(int)> updateProgressPercent) {
    if (!updateProgressPercent || contentLength <= 0 || !originalStream) {
        return originalStream;
    }
    auto stream = std::shared_ptr<CountingInputStream>(new CountingInputStream(
        std::move(originalStream), contentLength, std::move(updateProgressPercent)));
    stream->startTracking();
    return stream;
}

Github::CountingInputStream::CountingInputStream(
    std::shared_ptr<std::istream> wrapped,
    int contentLength,
    std::function<void(int)> updateProgressPercent)
    : std::istream(nullptr),
      state_(std::make_shared<SharedState>()),
      buf_(std::move(wrapped), state_) {
    state_->contentLength = contentLength;
    state_->updateProgressPercent = std::move(updateProgressPercent);
    rdbuf(&buf_);
}

Github::CountingInputStream::~CountingInputStream() {
    close();
}

int Github::CountingInputStream::readByte() {
    return get();
}

void Github::CountingInputStream::close() {
    stopTracking();
}

int Github::CountingInputStream::bytesRead() const noexcept {
    return state_->count.load(std::memory_order_relaxed);
}

void Github::CountingInputStream::startTracking() {
    std::shared_ptr<SharedState> shared = state_;
    state_->trackerJob = utils::Concurrency::run(
        std::optional<std::string_view>("Downloading mod progress"),
        [shared](utils::CoroutineScope& scope) {
            while (scope.isActive() && !shared->closed.load(std::memory_order_acquire)) {
                const std::int64_t bytes =
                    static_cast<std::int64_t>(shared->count.load(std::memory_order_relaxed));
                const int percentage =
                    static_cast<int>(bytes * 100LL / static_cast<std::int64_t>(shared->contentLength));
                if (shared->updateProgressPercent) {
                    shared->updateProgressPercent(std::clamp(percentage, 0, 100));
                }
                if (percentage >= 100) {
                    shared->closed.store(true, std::memory_order_release);
                    break;
                }
                if (utils::Concurrency::isSingleThreadedPlatform()) {
                    break;
                }
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
#else
                break;
#endif
            }
        });
}

void Github::CountingInputStream::stopTracking() {
    if (!state_) return;
    state_->closed.store(true, std::memory_order_release);
    if (state_->trackerJob.isValid()) {
        state_->trackerJob.cancel();
        state_->trackerJob = utils::Job();
    }
}

// ============================================================================
// Github static API
// ============================================================================

std::optional<GithubAPI::RepoSearch> Github::tryGetGithubReposWithTopic(
    int page,
    int amountPerPage,
    const std::string& searchRequest) {
    const HttpResponse resp =
        GithubAPI::fetchGithubReposWithTopic(searchRequest, page, amountPerPage);
    if (resp.status.isSuccess()) {
        const std::string text = resp.bodyAsText();
        try {
            return unciv::json::json().fromJson<GithubAPI::RepoSearch>(text);
        } catch (...) {
            throw std::runtime_error("Failed to parse Github response as json - " + text);
        }
    }
    return std::nullopt;
}

std::optional<gdx::Pixmap> Github::getPreviewImageOrNull(
    const std::string& modUrl,
    const std::string& defaultBranch,
    const std::optional<std::string>& avatarUrl) {
    try {
        std::optional<HttpResponse> jpgResp;
        std::optional<HttpResponse> pngResp;
        std::optional<HttpResponse> avatarResp;

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        jpgResp = GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "jpg");
        if (!jpgResp.has_value()) {
            pngResp = GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "png");
        }
        if (!jpgResp.has_value() && !pngResp.has_value() && avatarUrl.has_value()) {
            avatarResp = UncivKtor::getOrNull(*avatarUrl);
        }
#else
        if (utils::Concurrency::isSingleThreadedPlatform()) {
            jpgResp = GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "jpg");
            if (!jpgResp.has_value()) {
                pngResp = GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "png");
            }
            if (!jpgResp.has_value() && !pngResp.has_value() && avatarUrl.has_value()) {
                avatarResp = UncivKtor::getOrNull(*avatarUrl);
            }
        } else {
            auto futJpg = std::async(std::launch::async, [&]() {
                return GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "jpg");
            });
            auto futPng = std::async(std::launch::async, [&]() {
                return GithubAPI::fetchPreviewImageOrNull(modUrl, defaultBranch, "png");
            });
            auto futAvatar = std::async(std::launch::async, [&]() -> std::optional<HttpResponse> {
                if (!avatarUrl.has_value()) return std::nullopt;
                return UncivKtor::getOrNull(*avatarUrl);
            });
            jpgResp = futJpg.get();
            pngResp = futPng.get();
            avatarResp = futAvatar.get();
        }
#endif

        const HttpResponse* chosen = nullptr;
        if (jpgResp.has_value()) chosen = &(*jpgResp);
        else if (pngResp.has_value()) chosen = &(*pngResp);
        else if (avatarResp.has_value()) chosen = &(*avatarResp);

        if (chosen == nullptr) {
            return std::nullopt;
        }

        const std::vector<std::uint8_t>& byteArray = chosen->bodyAsBytes();
        if (byteArray.empty()) {
            return std::nullopt;
        }

        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.decodePixmapFromBytes) {
            return hooks.decodePixmapFromBytes(byteArray);
        }

        if (const auto dims = parseImageDimensions(byteArray); dims.has_value()) {
            return gdx::Pixmap(dims->first, dims->second);
        }
        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

int Github::getRepoSize(const GithubAPI::Repo& repo) {
    const HttpResponse resp = repo.fetchReleaseZip();
    if (resp.status.isSuccess()) {
        const GithubAPI::Tree tree =
            unciv::json::json().fromJson<GithubAPI::Tree>(resp.bodyAsText());
        if (tree.truncated) {
            return -1; // >100k blobs or blob > 7MB
        }

        std::int64_t totalSizeBytes = 0;
        for (const auto& file : tree.tree) {
            totalSizeBytes += file.size;
        }
        return static_cast<int>((totalSizeBytes + 512LL) / 1024LL);
    }
    return -1;
}

std::optional<GithubAPI::TopicSearchResponse> Github::tryGetGithubTopics() {
    const HttpResponse resp = GithubAPI::fetchGithubTopics();
    if (resp.status.isSuccess()) {
        return unciv::json::json().fromJson<GithubAPI::TopicSearchResponse>(resp.bodyAsText());
    }
    return std::nullopt;
}

void Github::rewriteModOptions(const GithubAPI::Repo& repo, const gdx::FileHandle& modFolder) {
    if (!modFolder.child("preview.jpg").exists() && !modFolder.child("preview.png").exists()) {
        trySaveAvatarAsPreview(modFolder, repo);
    }

    const gdx::FileHandle modOptionsFile = modFolder.child("jsons/ModOptions.json");
    models::ruleset::ModOptions modOptions =
        modOptionsFile.exists()
            ? unciv::json::json().fromJsonFile<models::ruleset::ModOptions>(modOptionsFile)
            : models::ruleset::ModOptions();

    // Defensive merge when GitHub API repo metadata was unavailable (direct zip URL download).
    const bool overwriteAlways = repo.direct_zip_url.empty();

    if (overwriteAlways || modOptions.modUrl.empty()) {
        modOptions.modUrl = repo.html_url;
    }
    if (overwriteAlways ||
        (modOptions.defaultBranch == "master" && !repo.default_branch.empty())) {
        modOptions.defaultBranch = repo.default_branch;
    }
    if (overwriteAlways || modOptions.lastUpdated.empty()) {
        modOptions.lastUpdated = repo.pushed_at;
    }
    if (overwriteAlways || modOptions.author.empty()) {
        modOptions.author = repo.owner.login;
    }
    if (overwriteAlways || modOptions.modSize == 0) {
        modOptions.modSize = repo.size;
    }
    if (overwriteAlways || modOptions.topics.empty()) {
        modOptions.topics = repo.topics;
    }

    BackwardCompatibility::updateDeprecations(modOptions);
    modOptionsFile.writeString(unciv::json::json().toJson(modOptions), false, "UTF-8");
}

std::string Github::repoNameToFolderName(std::string_view repoName, bool onlyOuterBlanks) {
    std::string result = onlyOuterBlanks ? std::string(repoName)
                                         : gdx::str::replaceAll(repoName, "-", " ");
    if (!result.empty() && result.back() == ' ') {
        result = gdx::str::trimEnd(result);
        result.push_back(kOuterBlankReplacement);
    }
    if (!result.empty() && result.front() == ' ') {
        result = std::string(1U, kOuterBlankReplacement) + gdx::str::trimStart(result);
    }
    return result;
}

std::string Github::folderNameToRepoName(std::string_view folderName) {
    std::string result = gdx::str::replaceAll(folderName, " ", "-");
    if (!result.empty() && result.back() == kOuterBlankReplacement) {
        result = trimCharEnd(result, kOuterBlankReplacement);
        result.push_back('-');
    }
    if (!result.empty() && result.front() == kOuterBlankReplacement) {
        result = "-" + trimCharStart(result, kOuterBlankReplacement);
    }
    return result;
}

std::optional<std::string> Github::tryGetMissingAvatar(const GithubAPI::Repo& repo) {
    if (repo.owner.avatar_url.has_value() && !repo.owner.avatar_url->empty()) {
        return repo.owner.avatar_url;
    }
    if (repo.owner.login.empty()) {
        return std::nullopt;
    }
    return "https://github.com/" + repo.owner.login + ".png";
}

void Github::trySaveAvatarAsPreview(const gdx::FileHandle& modFolder,
                                    const GithubAPI::Repo& repo) {
    const std::optional<std::string> avatarUrl = tryGetMissingAvatar(repo);
    if (!avatarUrl.has_value()) {
        return;
    }
    utils::Concurrency::run(
        std::optional<std::string_view>("Save avatar"),
        [modFolder, url = *avatarUrl]() {
            const std::optional<HttpResponse> response = UncivKtor::getOrNull(url);
            if (!response.has_value() || !response->status.isSuccess()) {
                return;
            }
            const std::optional<std::string> type = response->headers.get(HttpHeaders::ContentType);
            if (!type.has_value()) {
                return;
            }
            std::string extension;
            if (*type == "image/png") {
                extension = "png";
            } else if (*type == "image/jpeg") {
                extension = "jpg";
            } else {
                return;
            }
            const gdx::FileHandle fileHandle = modFolder.child("preview." + extension);
            fileHandle.writeBytes(response->bodyAsBytes(), false);
        });
}

void Github::registerModCategoriesHooks() {
    models::metadata::ModCategories::setTopicsFetcher(
        []() -> std::optional<models::metadata::GithubTopicSearchResponse> {
            auto resp = Github::tryGetGithubTopics();
            if (!resp.has_value()) {
                return std::nullopt;
            }
            return resp->toMetadataTopicSearchResponse();
        });

    auto hooks = Github::getRuntimeHooks();
    if (!hooks.decodePixmapFromBytes) {
        hooks.decodePixmapFromBytes =
            [](const std::vector<std::uint8_t>& bytes) -> std::optional<gdx::Pixmap> {
            if (const auto dims = parseImageDimensions(bytes); dims.has_value()) {
                return gdx::Pixmap(dims->first, dims->second);
            }
            return std::nullopt;
        };
    }
    Github::setRuntimeHooks(std::move(hooks));
}

void Github::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(githubHooksMutex());
    githubHooksSlot() = std::move(hooks);
}

Github::RuntimeHooks Github::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(githubHooksMutex());
    return githubHooksSlot();
}

void Github::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(githubHooksMutex());
    githubHooksSlot() = RuntimeHooks{};
}

std::string repoNameToFolderName(std::string_view repoName, bool onlyOuterBlanks) {
    return Github::repoNameToFolderName(repoName, onlyOuterBlanks);
}

std::string folderNameToRepoName(std::string_view folderName) {
    return Github::folderNameToRepoName(folderName);
}

} // namespace unciv::logic::github
