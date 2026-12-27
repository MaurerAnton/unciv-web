#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::civilopediascreen {

/**
 * Makes the civilopedia formatting renderer available outside `ICivilopediaText`.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.MarkupRenderer` 1:1.
 */
class MarkupRenderer {
public:
    /** Height of an empty line (`FormattedLine()`) - about half a normal text line. */
    static constexpr float emptyLineHeight = 10.0f;
    /** Default cell padding of non-empty lines. */
    static constexpr float defaultPadding = 2.5f;
    /** Padding above a separator line. */
    static constexpr float separatorTopPadding = 10.0f;
    /** Padding below a separator line. */
    static constexpr float separatorBottomPadding = 10.0f;

    MarkupRenderer() = delete;

    /**
     * Build a Gdx `Table` showing formatted content.
     *
     * @param lines       Formatted lines to render.
     * @param labelWidth  Available width needed for wrapping labels and the `centered` attribute.
     * @param padding     Default cell padding (default 2.5f) to control line spacing.
     * @param iconDisplay Flag to omit link or all images (but not linking itself if `linkAction`
     *                    is supplied).
     * @param linkAction  Delegate to call for internal links. Leave empty to suppress linking.
     */
    static std::shared_ptr<gdx::Table> render(const std::vector<FormattedLine>& lines,
                                             float labelWidth = 0.0f,
                                             float padding = defaultPadding,
                                             FormattedLine::IconDisplay iconDisplay =
                                                 FormattedLine::IconDisplay::All,
                                             std::function<void(const std::string&)> linkAction =
                                                 nullptr);

    /**
     * Render formatted content into an existing table.
     *
     * @param table       Target table.
     * @param lines       Formatted lines to render.
     * @param labelWidth  Available width needed for wrapping labels.
     * @param iconDisplay Flag to omit link or all images (but not linking itself if `linkAction`
     *                    is supplied).
     * @param linkAction  Delegate to call for internal links. Leave empty to suppress linking.
     */
    static void renderTo(gdx::Table& table,
                         const std::vector<FormattedLine>& lines,
                         float labelWidth = 0.0f,
                         FormattedLine::IconDisplay iconDisplay =
                             FormattedLine::IconDisplay::All,
                         std::function<void(const std::string&)> linkAction = nullptr);
};

} // namespace unciv::ui::screens::civilopediascreen
