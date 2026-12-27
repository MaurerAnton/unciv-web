#include "unciv/ui/screens/civilopediascreen/SubCategoryTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <memory>

namespace unciv::ui::screens::civilopediascreen {

std::shared_ptr<gdx::Image> SubCategoryTable::getImage() {
    return std::make_shared<gdx::Image>(images::ImageGetter::getWhiteDotDrawable());
}

gdx::Cell& SubCategoryTable::addLine() {
    return add(getImage()).minWidth(lineToTextPad).height(lineThickness).growX();
}

SubCategoryTable::SubCategoryTable(const std::string& subCategory) {
    auto label = components::extensions::toLabel(subCategory, gdx::Color::WHITE,
                                                Constants::headingFontSize);
    // `Table` is the direct base, so `addLabel` is called on the base class explicitly.
    addLine();
    gdx::Cell& labelCell = gdx::Table::add(label);
    labelCell.pad(topPad, lineToTextPad, 0.0f, lineToTextPad);
    addLine();
}

} // namespace unciv::ui::screens::civilopediascreen
