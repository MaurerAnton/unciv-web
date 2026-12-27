#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace unciv::ui::screens::pickerscreens {

/**
 * Interactive Social Policies picker screen displaying all policy branches, prerequisite
 * lines, adoption progress headers, and adoptable policies.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.PolicyPickerScreen : PickerScreen(),
 * RecreateOnResize` 1:1.
 */
class PolicyPickerScreen : public PickerScreen, public basescreen::RecreateOnResize {
public:
    /** Layout dimension constants mirroring `PolicyPickerScreen.Sizes`. */
    struct Sizes {
        static constexpr float paddingVertical = 10.0f;
        static constexpr float paddingHorizontal = 20.0f;
        static constexpr float paddingBetweenHor = 10.0f;
        static constexpr float paddingBetweenVer = 20.0f;
        static constexpr float iconSize = 50.0f;
    };

    logic::civilization::Civilization& viewingCiv;
    bool canChangeState = false;

    PolicyPickerScreen(logic::civilization::Civilization& viewingCivRef,
                       bool canChangeStateVal,
                       const std::optional<std::string>& select = std::nullopt);
    ~PolicyPickerScreen() override;

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    std::shared_ptr<basescreen::BaseScreen> recreate() override;

private:
    class PolicyButton;
    class BranchGroup;

    void pickPolicy(const std::shared_ptr<PolicyButton>& button);
    void drawLines(const models::ruleset::PolicyBranch& branch);
    void drawLine(gdx::Group& group, float policyX, float policyY, float prereqX, float prereqY);

    std::shared_ptr<gdx::Table> getBranchHeader(const models::ruleset::PolicyBranch& branch);
    std::shared_ptr<gdx::Table> getTopButton(const models::ruleset::PolicyBranch& branch);
    std::shared_ptr<PolicyButton> getPolicyButton(const models::ruleset::Policy& policy);
    void confirmAction();

    std::unordered_map<std::string, std::shared_ptr<PolicyButton>> policyNameToButton_;
    std::shared_ptr<PolicyButton> selectedPolicyButton_;
};

} // namespace unciv::ui::screens::pickerscreens
