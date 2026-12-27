#pragma once

#include "gdx/Scene2D.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::civilopediascreen {

/**
 * Helper renders a Category header Label flanked by two horizontal lines, which adjust their
 * width automatically to the total width assigned by the container's layout.
 *
 * Note this does ***not*** use `ImageGetter.getWhiteDot` - the `ImageWithCustomSize` additions
 * would ruin dynamic layout when resizing to smaller widths.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.SubCategoryTable` 1:1.
 */
class SubCategoryTable : public gdx::Table {
public:
    static constexpr float topPad = 10.0f;
    static constexpr float lineToTextPad = 6.0f;
    static constexpr float lineThickness = 2.0f;

    explicit SubCategoryTable(const std::string& subCategory);

    ~SubCategoryTable() override = default;

private:
    /** `Image(ImageGetter.getWhiteDotDrawable())` - NOT an `ImageWithCustomSize`. */
    static std::shared_ptr<gdx::Image> getImage();

    /** Adds a flexible line cell and returns it. */
    gdx::Cell& addLine();
};

} // namespace unciv::ui::screens::civilopediascreen
