#include "unciv/ui/screens/modmanager/ModInfoAndActionPane.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/modmanager/ModManagementScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <ios>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::screens::modmanager {

namespace {

std::mutex& paneHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

ModInfoAndActionPane::RuntimeHooks& paneHooksSlot() {
    static ModInfoAndActionPane::RuntimeHooks hooks;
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

std::int32_t readLe32(const std::uint8_t* p) noexcept {
    const std::uint32_t v = static_cast<std::uint32_t>(p[0]) |
                            (static_cast<std::uint32_t>(p[1]) << 8U) |
                            (static_cast<std::uint32_t>(p[2]) << 16U) |
                            (static_cast<std::uint32_t>(p[3]) << 24U);
    return static_cast<std::int32_t>(v);
}

std::optional<std::pair<int, int>> parseImageHeaderDimensions(
    const std::vector<std::uint8_t>& bytes) {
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

    // JPEG: SOI (FF D8), scan segments for SOF markers.
    if (bytes.size() >= 4U && bytes[0] == 0xFFU && bytes[1] == 0xD8U) {
        std::size_t pos = 2U;
        while (pos + 4U <= bytes.size()) {
            while (pos < bytes.size() && bytes[pos] != 0xFFU) ++pos;
            while (pos < bytes.size() && bytes[pos] == 0xFFU) ++pos;
            if (pos >= bytes.size()) break;
            const std::uint8_t marker = bytes[pos++];
            if (marker == 0xD9U || marker == 0xDAU) break;
            if (marker >= 0xD0U && marker <= 0xD7U) continue;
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

    // GIF: "GIF87a" or "GIF89a".
    if (bytes.size() >= 10U && bytes[0] == 'G' && bytes[1] == 'I' && bytes[2] == 'F' &&
        bytes[3] == '8' && (bytes[4] == '7' || bytes[4] == '9') && bytes[5] == 'a') {
        const int w = static_cast<int>(readLe16(bytes.data() + 6U));
        const int h = static_cast<int>(readLe16(bytes.data() + 8U));
        if (w > 0 && h > 0) {
            return std::pair<int, int>{w, h};
        }
        return std::nullopt;
    }

    // BMP: "BM" header, width at offset 18, signed height at offset 22.
    if (bytes.size() >= 26U && bytes[0] == 'B' && bytes[1] == 'M') {
        const int w = readLe32(bytes.data() + 18U);
        int h = readLe32(bytes.data() + 22U);
        if (h < 0) {
            h = -h;
        }
        if (w > 0 && h > 0 && w <= 32768 && h <= 32768) {
            return std::pair<int, int>{w, h};
        }
        return std::nullopt;
    }

    return std::nullopt;
}

bool hasNestedIoFailure(const std::exception& ex) {
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::ios_base::failure&) {
        return true;
    } catch (const std::exception& nested) {
        return hasNestedIoFailure(nested);
    } catch (...) {
        return false;
    }
    return false;
}

constexpr float kDefaultToastDurationSeconds = 2.0f;

} // namespace

ModInfoAndActionPane::ModInfoAndActionPane()
    : imageHolder_(std::make_shared<gdx::Table>()),
      sizeLabel_(components::extensions::toLabel("")) {
    defaults().pad(10.0f);
}

ModInfoAndActionPane::~ModInfoAndActionPane() {
    alive_->store(false, std::memory_order_release);
}

void ModInfoAndActionPane::update(const logic::github::GithubAPI::Repo& repo) {
    isBuiltin_ = false;
    enableVisualCheckBox_ = false;
    update(/*isLocal=*/false,
           repo.name,
           repo.html_url,
           repo.default_branch,
           repo.pushed_at,
           repo.owner.login,
           repo.size,
           repo.owner.avatar_url);
}

void ModInfoAndActionPane::update(const models::ruleset::Ruleset& mod) {
    const std::string& modName = mod.name;
    // The ModOptions as enriched by us with GitHub metadata when originally downloaded
    const auto& modOptions = mod.modOptions;
    isBuiltin_ = modOptions.modUrl.empty() &&
                 gdx::any(models::metadata::allBaseRulesets(),
                          [&modName](models::metadata::BaseRuleset baseRuleset) {
                              return models::metadata::fullName(baseRuleset) == modName;
                          });
    enableVisualCheckBox_ = models::ruleset::validation::ModCompatibility::isAudioVisualMod(mod);
    update(/*isLocal=*/true,
           modName,
           modOptions.modUrl,
           modOptions.defaultBranch,
           modOptions.lastUpdated,
           modOptions.author,
           modOptions.modSize,
           std::nullopt);
}

void ModInfoAndActionPane::update(bool isLocal,
                                  const std::string& modName,
                                  const std::string& repoUrl,
                                  const std::string& defaultBranch,
                                  const std::string& updatedAt,
                                  const std::string& author,
                                  int modSize,
                                  const std::optional<std::string>& avatarUrl) {
    // Display metadata
    clearChildren();
    currentRepoName_ = modName;

    imageHolder_->clearChildren();
    if (isBuiltin_) {
        addUncivLogo(modName);
    } else if (isLocal) {
        addLocalPreviewImage(modName);
    } else {
        addPreviewImage(modName, repoUrl, defaultBranch, avatarUrl);
    }
    add(imageHolder_).row();

    if (!author.empty()) {
        add(components::extensions::toLabel("Author: [" + author + "]")).row();
    }

    updateSize(modSize);
    add(sizeLabel_).padBottom(15.0f).row();

    // Offer link to open the repo itself in a browser
    if (!repoUrl.empty()) {
        auto githubButton = components::extensions::toTextButton("Open Github page");
        components::input::onClick(*githubButton, [repoUrl]() {
            gdx::Gdx::net().openURI(repoUrl);
        });
        components::input::onRightClick(*githubButton, [this, alive = alive_, repoUrl]() {
            if (!alive->load(std::memory_order_acquire)) {
                return;
            }
            gdx::Gdx::app().getClipboard().setContents(repoUrl);
            showToast("Link copied to clipboard", getStage());
        });
        add(std::move(githubButton)).row();
    }

    // Display "updated" date
    if (!updatedAt.empty()) {
        const gdx::Instant date = components::extensions::UncivDateFormat::parseDate(updatedAt);
        const std::string updateString =
            "{Updated}: " + components::extensions::UncivDateFormat::formatDate(date);
        add(components::extensions::toLabel(updateString)).row();
    }
}

void ModInfoAndActionPane::updateSize(int size) {
    std::string text;
    if (size <= 0) {
        text = "";
    } else if (size < 2048) {
        text = "Size: [" + std::to_string(size) + "] kB";
    } else {
        text = "Size: [" + std::to_string((size + 512) / 1024) + "] MB";
    }
    sizeLabel_->setText(models::translations::tr(text));
}

void ModInfoAndActionPane::addVisualCheckBox(bool startsOutChecked,
                                             std::function<void(bool)> changeAction) {
    if (enableVisualCheckBox_) {
        add(components::extensions::toCheckBox(
                "Permanent audiovisual mod", startsOutChecked, std::move(changeAction)))
            .row();
    }
}

std::shared_ptr<gdx::TextButton> ModInfoAndActionPane::addUpdateModButton(
    const ModUIData& modInfo) {
    if (!modInfo.hasUpdate) {
        return nullptr;
    }
    auto updateModTextButton = components::extensions::toTextButton(
        "Update [" + ModManagementScreen::cleanModName(modInfo.name) + "]");
    add(updateModTextButton).row();
    return updateModTextButton;
}

void ModInfoAndActionPane::clear() {
    clearChildren();
}

void ModInfoAndActionPane::addPreviewImage(const std::string& modName,
                                           const std::string& repoUrl,
                                           const std::string& defaultBranch,
                                           const std::optional<std::string>& avatarUrl) {
    if (!gdx::str::startsWith(repoUrl, "http")) {
        return; // invalid url
    }

    {
        std::lock_guard<std::mutex> lock(previewCacheMutex_);
        const auto it = repoUrlToPreviewImage_.find(repoUrl);
        if (it != repoUrlToPreviewImage_.end()) {
            std::shared_ptr<gdx::Texture> cached = it->second;
            if (cached != nullptr) {
                setTextureAsPreview(std::move(cached), modName);
            }
            return;
        }
    }

    auto alive = alive_;
    utils::Concurrency::run([this, alive, modName, repoUrl, defaultBranch, avatarUrl]() {
        std::optional<gdx::Pixmap> imagePixmap =
            logic::github::Github::getPreviewImageOrNull(repoUrl, defaultBranch, avatarUrl);

        if (!alive->load(std::memory_order_acquire)) {
            if (imagePixmap.has_value()) {
                imagePixmap->dispose();
            }
            return;
        }

        if (!imagePixmap.has_value()) {
            std::lock_guard<std::mutex> lock(previewCacheMutex_);
            repoUrlToPreviewImage_[repoUrl] = nullptr;
            return;
        }

        auto pixmapPtr = std::make_shared<gdx::Pixmap>(std::move(*imagePixmap));
        utils::Concurrency::runOnGLThread([this, alive, modName, repoUrl, pixmapPtr]() {
            if (!alive->load(std::memory_order_acquire)) {
                pixmapPtr->dispose();
                return;
            }
            auto texture = std::make_shared<gdx::Texture>(*pixmapPtr);
            pixmapPtr->dispose();
            {
                std::lock_guard<std::mutex> lock(previewCacheMutex_);
                repoUrlToPreviewImage_[repoUrl] = texture;
            }
            setTextureAsPreview(std::move(texture), modName);
        });
    });
}

void ModInfoAndActionPane::addLocalPreviewImage(const std::string& modName) {
    // No concurrency, order of magnitude 20ms
    gdx::FileHandle modFolder;
    if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
        modFolder = UncivGame::current().files->getModFolder(modName);
    } else {
        modFolder = gdx::Gdx::files().local("mods").child(modName);
    }

    gdx::FileHandle previewFile = modFolder.child("preview.jpg");
    if (!previewFile.exists()) {
        previewFile = modFolder.child("preview.png");
        if (!previewFile.exists()) {
            return;
        }
    }

    try {
        setTextureAsPreview(loadTextureFromFile(previewFile, /*validateContent=*/true), modName);
    } catch (const std::ios_base::failure& ex) {
        utils::Log::debug("Could not load local preview file %s: %s",
                          previewFile.path(),
                          ex.what());
        // File content invalid and not loadable as pixmap gives this
        previewFile.deleteFile();
    } catch (const std::exception& ex) {
        utils::Log::debug("Could not load local preview file %s: %s",
                          previewFile.path(),
                          ex.what());
        if (hasNestedIoFailure(ex)) {
            previewFile.deleteFile();
        }
    } catch (...) {
        utils::Log::debug("Could not load local preview file %s: unknown error",
                          previewFile.path());
    }
}

void ModInfoAndActionPane::addUncivLogo(const std::string& modName) {
    const gdx::FileHandle bannerFile = gdx::Gdx::files().internal("ExtraImages/banner.png");
    setTextureAsPreview(loadTextureFromFile(bannerFile, /*validateContent=*/false), modName);
}

void ModInfoAndActionPane::setTextureAsPreview(std::shared_ptr<gdx::Texture> texture,
                                               const std::string& modName) {
    if (texture == nullptr) {
        return;
    }
    auto image = std::make_shared<gdx::Image>(gdx::TextureRegion(texture));
    if (modName != currentRepoName_) {
        return; // user has selected another mod in the meantime
    }
    gdx::Cell& cell = imageHolder_->add(std::move(image));
    const int largestImageSize = (std::max)(texture->getWidth(), texture->getHeight());
    if (static_cast<float>(largestImageSize) > ModManagementScreen::maxAllowedPreviewImageSize) {
        const float resizeRatio =
            ModManagementScreen::maxAllowedPreviewImageSize / static_cast<float>(largestImageSize);
        cell.size(static_cast<float>(texture->getWidth()) * resizeRatio,
                  static_cast<float>(texture->getHeight()) * resizeRatio);
    }
}

std::shared_ptr<gdx::Texture> ModInfoAndActionPane::loadTextureFromFile(
    const gdx::FileHandle& file,
    bool validateContent) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.loadTextureFromFile) {
        return hooks.loadTextureFromFile(file);
    }

    const auto imageGetterHooks = images::ImageGetter::getRuntimeHooks();
    if (imageGetterHooks.loadExternalTexture) {
        return imageGetterHooks.loadExternalTexture(file);
    }

    const std::vector<std::uint8_t> bytes = file.readBytes();
    if (bytes.empty()) {
        if (validateContent) {
            throw std::ios_base::failure("Could not decode empty preview image: " + file.path());
        }
        return std::make_shared<gdx::Texture>(1, 1, file.path());
    }

    const auto githubHooks = logic::github::Github::getRuntimeHooks();
    if (githubHooks.decodePixmapFromBytes) {
        std::optional<gdx::Pixmap> pixmap = githubHooks.decodePixmapFromBytes(bytes);
        if (pixmap.has_value()) {
            auto texture = std::make_shared<gdx::Texture>(*pixmap);
            pixmap->dispose();
            return texture;
        }
        if (validateContent) {
            throw std::ios_base::failure("Could not decode preview image pixmap: " + file.path());
        }
        return std::make_shared<gdx::Texture>(1, 1, file.path());
    }

    if (const auto dims = parseImageHeaderDimensions(bytes); dims.has_value()) {
        return std::make_shared<gdx::Texture>(dims->first, dims->second, file.path());
    }

    if (validateContent) {
        throw std::ios_base::failure("Invalid image file content: " + file.path());
    }
    return std::make_shared<gdx::Texture>(1, 1, file.path());
}

void ModInfoAndActionPane::showToast(const std::string& message, gdx::Stage* stage) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.showToast) {
        hooks.showToast(message, stage);
        return;
    }
    if (stage == nullptr) {
        return;
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto toastLabel = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    toastLabel->setWrap(true);
    toastLabel->setAlignment(gdx::Align::center);
    toastTable->add(std::move(toastLabel)).width(stage->getWidth() / 2.0f);
    toastTable->pack();
    toastTable->setPosition(
        (stage->getWidth() - toastTable->getWidth()) * 0.5f,
        stage->getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(kDefaultToastDurationSeconds),
        gdx::Actions::removeActor()
    }));
    stage->addActor(std::move(toastTable));
}

void ModInfoAndActionPane::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(paneHooksMutex());
    paneHooksSlot() = std::move(hooks);
}

ModInfoAndActionPane::RuntimeHooks ModInfoAndActionPane::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(paneHooksMutex());
    return paneHooksSlot();
}

void ModInfoAndActionPane::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(paneHooksMutex());
    paneHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::modmanager
