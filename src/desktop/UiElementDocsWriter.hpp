#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::app::desktop {

/**
 * Scans Unciv source files for `getUiBackground(...)`, `getUIColor(...)`, and
 * `BorderedTable(...)` usages and regenerates the UI element table region in
 * `docs/Modders/Creating-a-UI-skin.md`.
 *
 * Mirrors `com.unciv.app.desktop.UiElementDocsWriter` 1:1.
 */
class UiElementDocsWriter {
public:
    UiElementDocsWriter() = default;

    /** Regenerates the UI element table in the default documentation file from the default source root. */
    void write() const;

    /** Overload allowing explicit documentation and source paths (useful for tests). */
    void write(const std::string& targetDocPath, const std::string& sourceRootPath) const;

    /** Registers `UiElementDocsWriter` callback into `DesktopLauncher::RuntimeHooks`. */
    static void registerDesktopLauncherHooks();

private:
    static constexpr const char* docPath = "../../docs/Modders/Creating-a-UI-skin.md";
    static constexpr const char* startMarker =
        "<!--- DO NOT REMOVE OR MODIFY THIS LINE UI_ELEMENT_TABLE_REGION -->";
    static constexpr const char* endMarker =
        "<!--- DO NOT REMOVE OR MODIFY THIS LINE UI_ELEMENT_TABLE_REGION_END -->";
    static constexpr const char* srcPath = "../../core/src/com/unciv/";

    using ElementEntry = std::pair<std::optional<std::string>, std::optional<std::string>>;

    static std::vector<ElementEntry> extractElementsFromSource(std::string_view sourceText);
};

} // namespace unciv::app::desktop
