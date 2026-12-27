#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/ui/components/widgets/BorderedTable.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionScreenColors.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionTree.hpp"

#include <memory>
#include <unordered_set>

namespace unciv::ui::screens::pickerscreens {

/**
 * Interactive promotion node button displayed inside `PromotionPickerScreen`.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PromotionButton : BorderedTable` 1:1.
 */
class PromotionButton : public components::widgets::BorderedTable {
public:
    PromotionTree::PromotionNode& node;
    const bool isPickable;

    PromotionButton(std::shared_ptr<PromotionTree::PromotionNode> nodePtr,
                    bool isPickableVal,
                    const gdx::Label::LabelStyle& adoptedLabelStyle,
                    float maxWidth);

    PromotionButton(PromotionTree::PromotionNode& nodeRef,
                    bool isPickableVal,
                    const gdx::Label::LabelStyle& adoptedLabelStyle,
                    float maxWidth);

    ~PromotionButton() override = default;

    void updateColor(
        bool isSelected,
        const std::unordered_set<const models::ruleset::unit::Promotion*>& pathToSelection,
        const std::unordered_set<PromotionTree::PromotionNode*>& prerequisites);

private:
    void initialize(float maxWidth);

    std::shared_ptr<PromotionTree::PromotionNode> nodeOwner_;
    gdx::Label::LabelStyle adoptedLabelStyle_;
    std::shared_ptr<gdx::Label> label_;
    gdx::Label::LabelStyle defaultLabelStyle_;
    PromotionScreenColors colors_;
};

} // namespace unciv::ui::screens::pickerscreens
