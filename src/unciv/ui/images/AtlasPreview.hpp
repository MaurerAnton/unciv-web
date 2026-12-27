#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::images {

/**
 * Extracts all texture names from all atlases of a `Ruleset`.
 *
 * - For combined rulesets, loads assets for all component rulesets present in `RulesetCache`.
 * - Used by `RulesetValidator` to check texture names without relying on `ImageGetter`.
 * - Doubles as integrity checker and detects:
 *     - `Atlases.json` names an atlas that does not exist
 *     - Existing atlas is empty
 *     - If `Atlases.json` names an atlas that does not exist, but the corresponding Images folder exists:
 *         * Non-png files in the Images folders
 *         * Any png files in the Images folders that Gdx cannot load
 *
 * Mirrors `com.unciv.ui.images.AtlasPreview` 1:1.
 */
class AtlasPreview {
public:
    using iterator = gdx::OrderedSet<std::string>::const_iterator;
    using const_iterator = gdx::OrderedSet<std::string>::const_iterator;

    /**
     * Optional runtime callbacks allowing an image decoder backend (e.g., SDL_image / stb_image)
     * to validate raw PNG bytes in `logMissingAtlas` with full pixel decoding.
     */
    struct RuntimeHooks {
        /**
         * Decodes raw image bytes into a `gdx::Pixmap`. Should throw an exception on corrupted
         * image bytes, or return `std::nullopt` to signal decoding failure.
         */
        std::function<std::optional<gdx::Pixmap>(const std::vector<std::uint8_t>& bytes)>
            decodePixmapFromBytes;
    };

    AtlasPreview(const models::ruleset::Ruleset& ruleset,
                 models::ruleset::validation::RulesetErrorList& errorList);

    ~AtlasPreview() = default;

    /** Returns true if a texture region named `name` was found in any loaded atlas. */
    bool imageExists(const std::string& name) const;
    bool imageExists(std::string_view name) const;

    /** Number of discovered texture region names. */
    std::size_t size() const noexcept { return regionNames_.size(); }
    bool empty() const noexcept { return regionNames_.empty(); }

    /** Iteration over all discovered texture region names (mirrors `Iterable<String>`). */
    const_iterator begin() const noexcept { return regionNames_.begin(); }
    const_iterator end() const noexcept { return regionNames_.end(); }
    const_iterator cbegin() const noexcept { return regionNames_.begin(); }
    const_iterator cend() const noexcept { return regionNames_.end(); }

    const gdx::OrderedSet<std::string>& regionNames() const noexcept { return regionNames_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void loadComplexRuleset(const models::ruleset::Ruleset& ruleset,
                            models::ruleset::validation::RulesetErrorList& errorList);

    void loadSingleRuleset(const models::ruleset::Ruleset& ruleset,
                           models::ruleset::validation::RulesetErrorList& errorList);

    std::vector<std::string> getFileNames(
        bool controlFileExists,
        const std::optional<gdx::FileHandle>& controlFile,
        models::ruleset::validation::RulesetErrorList& errorList) const;

    void logMissingAtlas(const std::string& name,
                         const models::ruleset::Ruleset& ruleset,
                         models::ruleset::validation::RulesetErrorList& errorList) const;

    static gdx::FileHandle rulesetFolder(const models::ruleset::Ruleset& ruleset);
    static std::string relativePath(const std::filesystem::path& filePath,
                                    const models::ruleset::Ruleset& ruleset);

    gdx::OrderedSet<std::string> regionNames_;
};

} // namespace unciv::ui::images
