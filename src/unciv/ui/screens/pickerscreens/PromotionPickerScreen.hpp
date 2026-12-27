#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionButton.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionScreenColors.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionTree.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

/**
 * Displays unit promotions organized by dependency tree, allows picking single or chained
 * promotions, saving city default promotions, inspecting active unit statuses, and renaming
 * the unit.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PromotionPickerScreen : PickerScreen(),
 * RecreateOnResize` 1:1.
 */
class PromotionPickerScreen : public PickerScreen, public basescreen::RecreateOnResize {
public:
    /**
     * Runtime callback decoupling `PromotionPickerScreen` from `UnitRenamePopup` (which lives
     * in a later translation batch). A built-in fallback mirrors `UnitRenamePopup` 1:1 via
     * `AskTextPopup` when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `UnitRenamePopup(screen, unit, actionOnClose)`. */
        std::function<void(basescreen::BaseScreen& screen,
                           view::MapUnitView unit,
                           std::function<void()> actionOnClose)>
            openUnitRenamePopup;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    view::MapUnitView unit;

    /**
     * Show promotions organized by dependencies, allow picking new ones, allow unit rename.
     *
     * @param unitVal     The unit to work with.
     * @param closeOnPick Should picking a new promotion close the screen?
     * @param onChange    Optional callback called when a promotion is picked or during close
     *                    if the name was changed.
     */
    explicit PromotionPickerScreen(view::MapUnitView unitVal,
                                   bool closeOnPick = true,
                                   std::function<void()> onChange = nullptr);

    ~PromotionPickerScreen() override = default;

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    std::shared_ptr<basescreen::BaseScreen> recreate() override;
    std::shared_ptr<basescreen::BaseScreen> recreate(bool closeOnPickOverride);

private:
    PromotionPickerScreen(view::MapUnitView unitVal,
                          bool closeOnPick,
                          std::optional<std::string> originalName,
                          std::function<void()> onChange);

    void openUnitRenamePopup(basescreen::BaseScreen& screen,
                             view::MapUnitView targetUnit,
                             std::function<void()> actionOnClose);

    void acceptPromotion(PromotionButton* button);
    void fillTable();
    void saveUnitPromotionForCity();
    void checkSaveUnitPromotion();
    std::shared_ptr<PromotionButton> getButton(
        PromotionTree& treeRef,
        std::shared_ptr<PromotionTree::PromotionNode> node);
    void addStatuses();
    void addConnectingLines(
        const std::unordered_set<const models::ruleset::unit::Promotion*>& path);
    void setScrollY(float scrollY);
    void updateDescriptionLabel();
    void updateDescriptionLabel(
        bool isPickable,
        const PromotionTree& treeRef,
        const PromotionTree::PromotionNode& node,
        const std::vector<const models::ruleset::unit::Promotion*>& path);

    bool closeOnPick_ = true;
    std::optional<std::string> originalName_;
    std::function<void()> onChange_;

    // Style stuff
    PromotionScreenColors colors_;
    gdx::Label::LabelStyle promotedLabelStyle_;
    float buttonCellMaxWidth_ = 190.0f;
    float buttonCellMinWidth_ = 190.0f;

    // [acceptPromotion] will [recreate] the screen, so these are constant for this picker's lifetime.
    bool canChangeState_ = false;
    bool canPromoteNow_ = false;

    // Logic
    PromotionTree tree_;

    // Widgets
    std::shared_ptr<gdx::Table> promotionsTable_;
    gdx::OrderedMap<std::string, std::shared_ptr<PromotionButton>> promotionToButton_;
    PromotionButton* selectedPromotion_ = nullptr;
    std::vector<std::shared_ptr<gdx::Image>> lines_;

    // Whether we should save the unit promotions as defaults for the city.
    bool saveUnitPromotion_ = false;
};

} // namespace unciv::ui::screens::pickerscreens
