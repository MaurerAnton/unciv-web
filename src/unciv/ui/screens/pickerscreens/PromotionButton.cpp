#include "unciv/ui/screens/pickerscreens/PromotionButton.hpp"

#include "unciv/Constants.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"

#include <utility>

namespace unciv::ui::screens::pickerscreens {

PromotionButton::PromotionButton(std::shared_ptr<PromotionTree::PromotionNode> nodePtr,
                                 bool isPickableVal,
                                 const gdx::Label::LabelStyle& adoptedLabelStyle,
                                 float maxWidth)
    : components::widgets::BorderedTable(
          "PromotionScreen/PromotionButton",
          models::skins::SkinStrings::roundedEdgeRectangleMidShape,
          models::skins::SkinStrings::roundedEdgeRectangleMidBorderShape),
      node(*nodePtr),
      isPickable(isPickableVal),
      nodeOwner_(std::move(nodePtr)),
      adoptedLabelStyle_(adoptedLabelStyle),
      label_(components::extensions::toLabel(
          node.promotion.name,
          gdx::Color::WHITE,
          Constants::defaultFontSize,
          gdx::Align::left,
          true)),
      defaultLabelStyle_(label_->getStyle()),
      colors_(PromotionScreenColors::fromSkin()) {
    initialize(maxWidth);
}

PromotionButton::PromotionButton(PromotionTree::PromotionNode& nodeRef,
                                 bool isPickableVal,
                                 const gdx::Label::LabelStyle& adoptedLabelStyle,
                                 float maxWidth)
    : components::widgets::BorderedTable(
          "PromotionScreen/PromotionButton",
          models::skins::SkinStrings::roundedEdgeRectangleMidShape,
          models::skins::SkinStrings::roundedEdgeRectangleMidBorderShape),
      node(nodeRef),
      isPickable(isPickableVal),
      adoptedLabelStyle_(adoptedLabelStyle),
      label_(components::extensions::toLabel(
          node.promotion.name,
          gdx::Color::WHITE,
          Constants::defaultFontSize,
          gdx::Align::left,
          true)),
      defaultLabelStyle_(label_->getStyle()),
      colors_(PromotionScreenColors::fromSkin()) {
    initialize(maxWidth);
}

void PromotionButton::initialize(float maxWidth) {
    setTouchable(gdx::Touchable::enabled);
    borderSize = 5.0f;

    pad(5.0f);
    align(gdx::Align::left);
    add(images::ImageGetter::getPromotionPortrait(node.promotion.name)).padRight(10.0f);
    label_->setEllipsis(true);
    add(label_).left().maxWidth(maxWidth);

    updateColor(false, {}, {});
}

void PromotionButton::updateColor(
    bool isSelected,
    const std::unordered_set<const models::ruleset::unit::Promotion*>& pathToSelection,
    const std::unordered_set<PromotionTree::PromotionNode*>& prerequisites) {
    if (isSelected) {
        bgColor = colors_.selected;
    } else if (node.isAdopted) {
        bgColor = colors_.promoted;
    } else if (pathToSelection.find(&node.promotion) != pathToSelection.end()) {
        bgColor = colors_.pathToSelection;
    } else if (prerequisites.find(&node) != prerequisites.end()) {
        bgColor = colors_.prerequisite;
    } else if (isPickable) {
        bgColor = colors_.pickable;
    } else {
        bgColor = colors_.defaultColor;
    }

    label_->getStyle() = (!isSelected && node.isAdopted)
        ? adoptedLabelStyle_
        : defaultLabelStyle_;
}

} // namespace unciv::ui::screens::pickerscreens
