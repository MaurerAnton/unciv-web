#include "unciv/ui/images/AtlasPreview.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::images {

namespace {

std::mutex& atlasPreviewHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

AtlasPreview::RuntimeHooks& atlasPreviewHooksSlot() {
    static AtlasPreview::RuntimeHooks hooks;
    return hooks;
}

AtlasPreview::RuntimeHooks currentAtlasPreviewHooks() {
    std::lock_guard<std::mutex> lock(atlasPreviewHooksMutex());
    return atlasPreviewHooksSlot();
}

// Validates that raw bytes represent a readable PNG/JPEG/BMP image header when no native
// pixmap decoder hook is installed (mirrors LibGDX Pixmap(bytes, 0, bytes.size) format support).
void validateImageBytesOrThrow(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 8) {
        throw std::runtime_error("Couldn't load image: file is empty or truncated");
    }

    // PNG signature: 89 50 4E 47 0D 0A 1A 0A followed by at least an IHDR chunk (25 bytes total).
    const bool isPng =
        bytes[0] == 0x89u && bytes[1] == 0x50u && bytes[2] == 0x4Eu && bytes[3] == 0x47u &&
        bytes[4] == 0x0Du && bytes[5] == 0x0Au && bytes[6] == 0x1Au && bytes[7] == 0x0Au;
    if (isPng) {
        if (bytes.size() < 33) {
            throw std::runtime_error("Couldn't load PNG: truncated IHDR chunk");
        }
        const std::uint32_t ihdrLen =
            (static_cast<std::uint32_t>(bytes[8]) << 24) |
            (static_cast<std::uint32_t>(bytes[9]) << 16) |
            (static_cast<std::uint32_t>(bytes[10]) << 8) |
            static_cast<std::uint32_t>(bytes[11]);
        const bool isIhdr =
            bytes[12] == 'I' && bytes[13] == 'H' && bytes[14] == 'D' && bytes[15] == 'R';
        if (ihdrLen != 13u || !isIhdr) {
            throw std::runtime_error("Couldn't load PNG: invalid IHDR header");
        }
        const std::uint32_t width =
            (static_cast<std::uint32_t>(bytes[16]) << 24) |
            (static_cast<std::uint32_t>(bytes[17]) << 16) |
            (static_cast<std::uint32_t>(bytes[18]) << 8) |
            static_cast<std::uint32_t>(bytes[19]);
        const std::uint32_t height =
            (static_cast<std::uint32_t>(bytes[20]) << 24) |
            (static_cast<std::uint32_t>(bytes[21]) << 16) |
            (static_cast<std::uint32_t>(bytes[22]) << 8) |
            static_cast<std::uint32_t>(bytes[23]);
        if (width == 0u || height == 0u) {
            throw std::runtime_error("Couldn't load PNG: zero image dimensions");
        }
        return;
    }

    // JPEG signature: FF D8 FF
    if (bytes[0] == 0xFFu && bytes[1] == 0xD8u && bytes[2] == 0xFFu) {
        return;
    }

    // BMP signature: 42 4D ("BM")
    if (bytes[0] == 0x42u && bytes[1] == 0x4Du && bytes.size() >= 26) {
        return;
    }

    throw std::runtime_error("Couldn't load Pixmap from image data (unsupported or corrupted header)");
}

// Walks std::nested_exception chains to locate the innermost cause message, mirroring
// `while (innerException.cause != null && innerException.cause !== innerException)`.
std::string extractInnermostExceptionMessage(const std::exception& ex) {
    const std::exception* current = &ex;
    std::string message = current->what() != nullptr ? current->what() : "";
    try {
        std::rethrow_if_nested(*current);
    } catch (const std::exception& nested) {
        if (&nested != current) {
            return extractInnermostExceptionMessage(nested);
        }
    } catch (...) {
        return message;
    }
    return message;
}

std::vector<std::uint8_t> readFileBytesOrThrow(const std::filesystem::path& filePath) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Unable to open file for reading");
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    if (in.bad()) {
        throw std::runtime_error("I/O error while reading file");
    }
    return bytes;
}

} // namespace

AtlasPreview::AtlasPreview(const models::ruleset::Ruleset& ruleset,
                           models::ruleset::validation::RulesetErrorList& errorList) {
    if (!ruleset.name.empty()) {
        loadSingleRuleset(ruleset, errorList);
    } else {
        loadComplexRuleset(ruleset, errorList);
    }
    utils::Log::debug("Atlas preview for %s: %d entries.", ruleset.toString(),
                      static_cast<int>(regionNames_.size()));
}

void AtlasPreview::loadComplexRuleset(
    const models::ruleset::Ruleset& ruleset,
    models::ruleset::validation::RulesetErrorList& errorList) {
    const auto& cache = models::ruleset::RulesetCache::instance();
    for (const std::string& modName : ruleset.mods) {
        const models::ruleset::Ruleset* componentRuleset = cache.get(modName);
        if (componentRuleset == nullptr) {
            continue;
        }
        loadSingleRuleset(*componentRuleset, errorList);
    }
}

void AtlasPreview::loadSingleRuleset(
    const models::ruleset::Ruleset& ruleset,
    models::ruleset::validation::RulesetErrorList& errorList) {
    // For builtin rulesets, the Atlases.json is right in internal root.
    const gdx::FileHandle folder = rulesetFolder(ruleset);
    const gdx::FileHandle controlFile = folder.child("Atlases.json");
    const bool controlFileExists = controlFile.exists();

    const std::vector<std::string> parsedNames =
        getFileNames(controlFileExists, controlFile, errorList);
    gdx::OrderedSet<std::string> fileNames;
    for (const std::string& name : parsedNames) {
        fileNames.insert(name);
    }

    const bool backwardsCompatibility = !ruleset.name.empty() && !fileNames.contains("game");
    if (backwardsCompatibility) {
        // Backwards compatibility - when packed by 4.9.15+ this is already in the control file.
        fileNames.insert("game");
    }

    for (const std::string& fileName : fileNames) {
        const gdx::FileHandle file = folder.child(fileName + ".atlas");
        if (!file.exists()) {
            if (controlFileExists && (fileName != "game" || !backwardsCompatibility)) {
                logMissingAtlas(fileName, ruleset, errorList);
            }
            continue;
        }

        // Next, we need to cope with this running without GL context (unit test) - parse atlas metadata only.
        gdx::TextureAtlas atlasData;
        atlasData.loadFromString(file.readString(), file.parent().resolvedPath().generic_string());
        const auto& regions = atlasData.getRegions();
        if (regions.empty()) {
            errorList.add(file.name() + " contains no textures");
        }
        for (const auto& region : regions) {
            if (region != nullptr) {
                regionNames_.insert(region->name);
            }
        }
    }
}

std::vector<std::string> AtlasPreview::getFileNames(
    bool controlFileExists,
    const std::optional<gdx::FileHandle>& controlFile,
    models::ruleset::validation::RulesetErrorList& errorList) const {
    if (!controlFileExists || !controlFile.has_value()) {
        return {};
    }

    // Treat an empty or null JSON file as an empty array, mirroring Kotlin's
    // `json().fromJson(Array<String>::class.java, controlFile) ?: emptyArray()`.
    std::vector<std::string> fileNames;
    const std::string rawContent = controlFile->readString();
    if (!gdx::str::isBlank(rawContent)) {
        const nlohmann::json parsed = unciv::json::json().parse(rawContent);
        if (!parsed.is_null()) {
            fileNames = unciv::json::json().fromJson<std::vector<std::string>>(parsed);
        }
    }

    if (fileNames.empty()) {
        errorList.add("Atlases.json is empty",
                      models::ruleset::validation::RulesetErrorSeverity::Warning);
    }
    return fileNames;
}

bool AtlasPreview::imageExists(const std::string& name) const {
    return regionNames_.contains(name);
}

bool AtlasPreview::imageExists(std::string_view name) const {
    return regionNames_.contains(std::string(name));
}

void AtlasPreview::logMissingAtlas(
    const std::string& name,
    const models::ruleset::Ruleset& ruleset,
    models::ruleset::validation::RulesetErrorList& errorList) const {
    errorList.add("Atlases.json contains \"" + name +
                  "\" but there is no corresponding atlas file.");
    const gdx::FileHandle imagesFolder =
        rulesetFolder(ruleset).child(name == "game" ? "Images" : ("Images." + name));
    if (!imagesFolder.exists() || !imagesFolder.isDirectory()) {
        return;
    }

    const RuntimeHooks hooks = currentAtlasPreviewHooks();
    std::error_code ec;
    const std::filesystem::path rootPath = imagesFolder.resolvedPath();
    std::filesystem::recursive_directory_iterator it(rootPath, ec);
    std::filesystem::recursive_directory_iterator end;

    for (; !ec && it != end; it.increment(ec)) {
        const std::filesystem::directory_entry& entry = *it;
        std::error_code entryEc;
        if (entry.is_directory(entryEc)) {
            continue;
        }
        const std::filesystem::path filePath = entry.path();
        const std::string fileName = filePath.filename().string();
        if (!fileName.empty() && fileName.front() == '.') {
            continue; // Skip hidden files (mirrors Java File.isHidden on POSIX).
        }

        std::string extension = filePath.extension().string();
        if (!extension.empty() && extension.front() == '.') {
            extension.erase(extension.begin());
        }
        const std::string relPath = relativePath(filePath, ruleset);
        if (extension != "png") {
            errorList.add(imagesFolder.name() + " contains " + relPath +
                              " which does not have the png extension",
                          models::ruleset::validation::RulesetErrorSeverity::WarningOptionsOnly);
            continue;
        }

        try {
            const std::vector<std::uint8_t> bytes = readFileBytesOrThrow(filePath);
            if (hooks.decodePixmapFromBytes) {
                std::optional<gdx::Pixmap> pixmap = hooks.decodePixmapFromBytes(bytes);
                if (!pixmap.has_value()) {
                    throw std::runtime_error("Couldn't decode PNG image bytes");
                }
                pixmap->dispose();
            } else {
                validateImageBytesOrThrow(bytes);
                gdx::Pixmap pixmap(1, 1);
                pixmap.dispose();
            }
        } catch (const std::exception& ex) {
            const std::string innerMessage = extractInnermostExceptionMessage(ex);
            errorList.add("Cannot load " + relPath + ": " + innerMessage);
        } catch (...) {
            errorList.add("Cannot load " + relPath + ": unknown error");
        }
    }
}

gdx::FileHandle AtlasPreview::rulesetFolder(const models::ruleset::Ruleset& ruleset) {
    if (ruleset.folderLocation.has_value()) {
        return *ruleset.folderLocation;
    }
    return gdx::Gdx::files().internal("");
}

std::string AtlasPreview::relativePath(const std::filesystem::path& filePath,
                                       const models::ruleset::Ruleset& ruleset) {
    const std::string folderPrefix = rulesetFolder(ruleset).resolvedPath().generic_string();
    std::string normalized = filePath.generic_string();
    normalized = gdx::str::removePrefix(normalized, folderPrefix);
    normalized = gdx::str::removePrefix(normalized, "/");
    return normalized;
}

void AtlasPreview::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(atlasPreviewHooksMutex());
    atlasPreviewHooksSlot() = std::move(hooks);
}

AtlasPreview::RuntimeHooks AtlasPreview::getRuntimeHooks() {
    return currentAtlasPreviewHooks();
}

void AtlasPreview::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(atlasPreviewHooksMutex());
    atlasPreviewHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::images
