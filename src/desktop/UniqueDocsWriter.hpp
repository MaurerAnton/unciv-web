#pragma once

#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace unciv::app::desktop {

/**
 * Generates modder documentation and schema examples directly from compiled Unciv metadata:
 * - `docs/Modders/uniques.md` (UniqueType reference + parameter abbreviations)
 * - `docs/Modders/Unique-parameters.md` (auto-generated Countables section)
 * - `docs/Modders/schemas/refs/Uniques.schema.json` (JSON schema `examples` array)
 *
 * Mirrors `com.unciv.app.desktop.UniqueDocsWriter` 1:1.
 */
class UniqueDocsWriter {
public:
    UniqueDocsWriter() = default;

    /** Create the anchor-navigation part to append to a link for a given header. */
    std::string toLink(const std::string& str) const;

    /** Regenerates all three documentation/schema targets at their default relative paths. */
    void write() const;

    /** Overload allowing custom output paths (useful for automated tests). */
    void write(const std::string& uniqueTypesPath,
               const std::string& countablesPath,
               const std::string& schemaPath) const;

    /** Registers `UniqueDocsWriter` callback into `DesktopLauncher::RuntimeHooks`. */
    static void registerDesktopLauncherHooks();

private:
    /** Where the UniqueType file is to be overwritten, relative to assets directory. */
    static constexpr const char* uniqueTypesFileName = "../../docs/Modders/uniques.md";

    /** Where the Countables documentation is to be inserted, relative to assets directory. */
    static constexpr const char* countablesFileName = "../../docs/Modders/Unique-parameters.md";

    /** Where the Uniques JSON schema is to be overwritten, relative to assets directory. */
    static constexpr const char* schemaFileName =
        "../../docs/Modders/schemas/refs/Uniques.schema.json";

    /** Start marker for auto-generated Countables documentation. */
    static constexpr const char* countablesBeginMarker =
        "[//]: # (Countables automatically generated BEGIN)";

    /** End marker for auto-generated Countables documentation (an empty line is inserted above it). */
    static constexpr const char* countablesEndMarker =
        "[//]: # (Countables automatically generated END)";

    /**
     * Switch from each Unique shown once under one UniqueTarget heading chosen from targetTypes (`true`)
     * to showing each Unique repeatedly under each UniqueTarget heading it applies to (`false`).
     */
    static constexpr bool showUniqueOnOneTarget = false;

    /** Switch on the display of inherited UniqueTargets in "Applicable to:". */
    static constexpr bool showInheritedTargets = false;

    static std::vector<models::ruleset::unique::UniqueTarget> allTargets(
        models::ruleset::unique::UniqueTarget target);
    static std::vector<models::ruleset::unique::UniqueTarget> allTargets(
        models::ruleset::unique::UniqueType uniqueType);
    static std::vector<models::ruleset::unique::UniqueType> allUniqueTypes(
        models::ruleset::unique::UniqueTarget target);

    /**
     * Escaping routine specifically for mkdocs input: `<>` are escaped unless within backticks,
     * `&` is escaped as `&amp;`, and newlines are doubled with optional tab indentation.
     */
    static std::string escapeHtml(std::string_view input, int indent = 0);

    static void writeUniqueTypes(const std::string& targetPath);
    static void writeCountables(const std::string& targetPath);
    static void writeSchema(const std::string& targetPath);
};

} // namespace unciv::app::desktop
