#include "unciv/ui/screens/pickerscreens/PolicyPickerScreen.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/InputDisabling.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/BorderedTable.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

namespace {

enum class PolicyColors {
    ButtonBGPickable,
    ButtonBGPickableSelected,
    ButtonBGNotPickable,
    ButtonBGNotPickableSelected,
    ButtonBGAdopted,
    ButtonBGAdoptedSelected,

    ButtonIconPickable,
    ButtonIconPickableSelected,
    ButtonIconNotPickable,
    ButtonIconNotPickableSelected,
    ButtonIconAdopted,
    ButtonIconAdoptedSelected,

    BranchBGCompleted,
    BranchBGNotAdopted,
    BranchBGAdopted,

    BranchHeaderBG,

    BranchLabelAdopted,
    BranchLabelPickable,
    BranchLabelNotPickable
};

const char* policyColorName(PolicyColors colorEnum) {
    switch (colorEnum) {
        case PolicyColors::ButtonBGPickable: return "ButtonBGPickable";
        case PolicyColors::ButtonBGPickableSelected: return "ButtonBGPickableSelected";
        case PolicyColors::ButtonBGNotPickable: return "ButtonBGNotPickable";
        case PolicyColors::ButtonBGNotPickableSelected: return "ButtonBGNotPickableSelected";
        case PolicyColors::ButtonBGAdopted: return "ButtonBGAdopted";
        case PolicyColors::ButtonBGAdoptedSelected: return "ButtonBGAdoptedSelected";
        case PolicyColors::ButtonIconPickable: return "ButtonIconPickable";
        case PolicyColors::ButtonIconPickableSelected: return "ButtonIconPickableSelected";
        case PolicyColors::ButtonIconNotPickable: return "ButtonIconNotPickable";
        case PolicyColors::ButtonIconNotPickableSelected: return "ButtonIconNotPickableSelected";
        case PolicyColors::ButtonIconAdopted: return "ButtonIconAdopted";
        case PolicyColors::ButtonIconAdoptedSelected: return "ButtonIconAdoptedSelected";
        case PolicyColors::BranchBGCompleted: return "BranchBGCompleted";
        case PolicyColors::BranchBGNotAdopted: return "BranchBGNotAdopted";
        case PolicyColors::BranchBGAdopted: return "BranchBGAdopted";
        case PolicyColors::BranchHeaderBG: return "BranchHeaderBG";
        case PolicyColors::BranchLabelAdopted: return "BranchLabelAdopted";
        case PolicyColors::BranchLabelPickable: return "BranchLabelPickable";
        case PolicyColors::BranchLabelNotPickable: return "BranchLabelNotPickable";
    }
    return "";
}

gdx::Color policyColorDefault(PolicyColors colorEnum) {
    using components::extensions::colorFromRGB;
    switch (colorEnum) {
        case PolicyColors::ButtonBGPickable: return colorFromRGB(32, 46, 64);
        case PolicyColors::ButtonBGPickableSelected: return colorFromRGB(37, 87, 82);
        case PolicyColors::ButtonBGNotPickable: return colorFromRGB(20, 20, 20);
        case PolicyColors::ButtonBGNotPickableSelected: return colorFromRGB(20, 20, 20);
        case PolicyColors::ButtonBGAdopted: return colorFromRGB(1, 17, 19);
        case PolicyColors::ButtonBGAdoptedSelected: return colorFromRGB(1, 17, 19);
        case PolicyColors::ButtonIconPickable: return gdx::Color::WHITE;
        case PolicyColors::ButtonIconPickableSelected: return gdx::Color::WHITE;
        case PolicyColors::ButtonIconNotPickable: return gdx::Color::valueOf("ffffff33");
        case PolicyColors::ButtonIconNotPickableSelected: return gdx::Color::valueOf("ffffff33");
        case PolicyColors::ButtonIconAdopted: return gdx::Color::GOLD;
        case PolicyColors::ButtonIconAdoptedSelected: return gdx::Color::GOLD;
        case PolicyColors::BranchBGCompleted: return colorFromRGB(255, 205, 0);
        case PolicyColors::BranchBGNotAdopted: return colorFromRGB(5, 45, 65);
        case PolicyColors::BranchBGAdopted: return colorFromRGB(50, 45, 5);
        case PolicyColors::BranchHeaderBG: return colorFromRGB(47, 90, 92);
        case PolicyColors::BranchLabelAdopted: return colorFromRGB(150, 70, 40);
        case PolicyColors::BranchLabelPickable: return gdx::Color::WHITE;
        case PolicyColors::BranchLabelNotPickable: return gdx::Color::valueOf("ffffff7f");
    }
    return gdx::Color::WHITE;
}

gdx::Color policyColor(PolicyColors colorEnum) {
    return basescreen::BaseScreen::skinStrings.getUIColor(
        std::string("PolicyScreen/Colors/") + policyColorName(colorEnum),
        policyColorDefault(colorEnum));
}

bool isPolicyPickable(const models::ruleset::Policy& policy,
                      const logic::civilization::Civilization& viewingCiv,
                      bool canChangeState) {
    return viewingCiv.isCurrentPlayer() &&
           canChangeState &&
           !viewingCiv.isDefeated() &&
           !viewingCiv.policies.isAdopted(policy.name) &&
           policy.policyBranchType() != models::ruleset::Policy::PolicyBranchType::BranchComplete &&
           viewingCiv.policies.isAdoptable(policy) &&
           viewingCiv.policies.canAdoptPolicy();
}

void replaceCellActor(gdx::Table& table, gdx::Cell& cell, std::shared_ptr<gdx::Actor> newActor) {
    if (cell.actor) {
        table.removeActor(cell.actor.get());
    }
    cell.clearActor();
    if (newActor) {
        cell.setActor(newActor);
        table.addActor(std::move(newActor));
    }
    table.invalidateHierarchy();
}

/**
 * Progress-filled bordered table mirroring the anonymous `BorderedTable` subclass in
 * `PolicyPickerScreen.getTopButton`.
 */
class AdoptButtonTable : public components::widgets::BorderedTable {
public:
    AdoptButtonTable(bool isAdoptedBranch, float percentage)
        : components::widgets::BorderedTable(
              "PolicyScreen/PolicyBranchAdoptButton",
              models::skins::SkinStrings::roundedEdgeRectangleSmallShape,
              models::skins::SkinStrings::roundedEdgeRectangleSmallShape),
          percentage_(percentage) {
        if (isAdoptedBranch && percentage_ > 0.0f) {
            progress_ = std::make_shared<gdx::Image>(
                basescreen::BaseScreen::skinStrings.getUiBackground(
                    "",
                    std::string(models::skins::SkinStrings::roundedEdgeRectangleSmallShape),
                    policyColor(PolicyColors::BranchBGCompleted)));
            progress_->setSize(getWidth() * percentage_, getHeight());
            addActor(progress_);
            progress_->toBack();
        }
    }

    ~AdoptButtonTable() override = default;

    void setWidth(float w) override {
        components::widgets::BorderedTable::setWidth(w);
        updateProgressSize();
    }

    void setHeight(float h) override {
        components::widgets::BorderedTable::setHeight(h);
        updateProgressSize();
    }

    void setSize(float w, float h) override {
        components::widgets::BorderedTable::setSize(w, h);
        updateProgressSize();
    }

    void setBounds(float x, float y, float w, float h) override {
        components::widgets::BorderedTable::setBounds(x, y, w, h);
        updateProgressSize();
    }

    void layout() override {
        components::widgets::BorderedTable::layout();
        updateProgressSize();
    }

private:
    void updateProgressSize() {
        if (progress_) {
            progress_->setSize(getWidth() * percentage_, getHeight());
        }
    }

    std::shared_ptr<gdx::Image> progress_;
    float percentage_ = 0.0f;
};

} // namespace

// ============================================================================
// PolicyPickerScreen::PolicyButton
// ============================================================================

class PolicyPickerScreen::PolicyButton : public components::widgets::BorderedTable {
public:
    const models::ruleset::Policy& policy;
    std::shared_ptr<gdx::Image> icon;

    PolicyButton(const logic::civilization::Civilization& viewingCiv,
                 bool canChangeState,
                 const models::ruleset::Policy& policyRef,
                 float size = 30.0f)
        : components::widgets::BorderedTable(
              "PolicyScreen/PolicyButton",
              models::skins::SkinStrings::roundedEdgeRectangleSmallShape,
              models::skins::SkinStrings::roundedEdgeRectangleSmallShape),
          policy(policyRef),
          icon(images::ImageGetter::getImage(std::string("PolicyIcons/") + policyRef.name)),
          isPickable_(isPolicyPickable(policyRef, viewingCiv, canChangeState)),
          isAdopted_(viewingCiv.policies.isAdopted(policyRef.name)) {
        borderSize = 2.0f;
        icon->setSize(size * 0.7f, size * 0.7f);

        addActor(icon);

        updateState();
        pack();
        setWidth(size);
        setHeight(size);

        icon->toFront();
        components::extensions::center(*icon, *this);
    }

    ~PolicyButton() override = default;

    bool isSelected() const noexcept { return isSelected_; }

    void setSelected(bool value) {
        isSelected_ = value;
        updateState();
    }

    PolicyButton& onClick(std::function<void()> fn) {
        components::input::onClick(*this, [this, fn = std::move(fn)]() {
            if (fn) {
                fn();
            }
            updateState();
        });
        return *this;
    }

private:
    void updateState() {
        std::pair<PolicyColors, PolicyColors> colors{
            PolicyColors::ButtonBGNotPickable, PolicyColors::ButtonIconNotPickable};
        if (isSelected_ && isPickable_) {
            colors = {PolicyColors::ButtonBGPickableSelected,
                      PolicyColors::ButtonIconPickableSelected};
        } else if (isPickable_) {
            colors = {PolicyColors::ButtonBGPickable, PolicyColors::ButtonIconPickable};
        } else if (isSelected_ && isAdopted_) {
            colors = {PolicyColors::ButtonBGAdoptedSelected,
                      PolicyColors::ButtonIconAdoptedSelected};
        } else if (isAdopted_) {
            colors = {PolicyColors::ButtonBGAdopted, PolicyColors::ButtonIconAdopted};
        } else if (isSelected_) {
            colors = {PolicyColors::ButtonBGNotPickableSelected,
                      PolicyColors::ButtonIconNotPickableSelected};
        }

        bgColor = policyColor(colors.first);
        icon->setColor(policyColor(colors.second));
    }

    bool isPickable_ = false;
    bool isAdopted_ = false;
    bool isSelected_ = false;
};

// ============================================================================
// PolicyPickerScreen::BranchGroup
// ============================================================================

class PolicyPickerScreen::BranchGroup : public components::widgets::BorderedTable {
public:
    BranchGroup(PolicyPickerScreen& owner, const models::ruleset::PolicyBranch& branch)
        : components::widgets::BorderedTable("PolicyScreen/PolicyBranchBackground"),
          header_(owner.getBranchHeader(branch)),
          group_(std::make_shared<gdx::Group>()),
          topBtn_(owner.getTopButton(branch)),
          labelTable_(std::make_shared<gdx::Table>()) {
        // Calculate preferred size.
        int maxCol = 5;
        int maxRow = 1;
        for (const models::ruleset::Policy& policy : branch.policies) {
            maxCol = std::max(maxCol, policy.column);
            maxRow = std::max(maxRow, policy.row);
        }

        const float prefWidth =
            Sizes::paddingHorizontal * 2.0f +
            Sizes::iconSize * static_cast<float>(maxCol) -
            (Sizes::iconSize - Sizes::paddingBetweenHor) *
                static_cast<float>(maxCol - 1) / 2.0f;
        const float prefHeight =
            Sizes::paddingVertical * 2.0f +
            Sizes::iconSize * static_cast<float>(maxRow) +
            Sizes::paddingBetweenVer * static_cast<float>(maxRow - 1);

        // Main table background.
        bgColor = owner.viewingCiv.policies.isAdopted(branch.name)
            ? policyColor(PolicyColors::BranchBGAdopted)
            : policyColor(PolicyColors::BranchBGNotAdopted);

        // Header.
        add(header_).growX().row();

        // Description.
        const std::string onAdoption = branch.getDescription();
        const std::string onCompletion =
            branch.policies.empty() ? std::string() : branch.policies.back().getDescription();
        std::string text;
        const auto* branchEra = owner.viewingCiv.gameInfo->ruleset.eras.getPtr(branch.era);
        if (branchEra != nullptr && branchEra->eraNumber > owner.viewingCiv.getEraNumber()) {
            text += std::string("{Unlocked at} {") + branch.era + "}\n\n";
        }
        text += std::string("{On adoption}:\n\n") + onAdoption +
                "\n\n{On completion}:\n\n" + onCompletion;

        auto label = components::extensions::toLabel(text, gdx::Color::WHITE, 13);
        label->setFillParent(false);
        label->setAlignment(gdx::Align::topLeft);
        label->setWrap(true);
        labelTable_->add(std::move(label)).pad(7.0f, 20.0f, 10.0f, 20.0f).grow().row();

        const auto onlyAvailableUniques = branch.uniqueMap().getUniques(
            models::ruleset::unique::UniqueType::OnlyAvailable);
        if (!onlyAvailableUniques.empty()) {
            std::string warning = models::translations::tr(
                models::ruleset::unique::uniqueTypeText(
                    models::ruleset::unique::UniqueType::OnlyAvailable)) + ":\n";
            for (const models::ruleset::unique::Unique* unique : onlyAvailableUniques) {
                if (unique == nullptr) {
                    continue;
                }
                for (const models::ruleset::unique::Unique& conditional : unique->modifiers) {
                    warning += std::string("\xE2\x80\xA2 ") +
                               models::translations::tr(conditional.text) + "\n";
                }
            }
            auto warningLabel = std::make_shared<components::widgets::ColorMarkupLabel>(
                warning, gdx::Color::RED, gdx::Color::WHITE, 13);
            warningLabel->setAlignment(gdx::Align::topLeft);
            warningLabel->setWrap(true);
            labelTable_->add(std::move(warningLabel)).pad(0.0f, 20.0f, 17.0f, 20.0f).grow();
        }

        // Top button.
        topBtnCell_ = &add(topBtn_).growX().pad(10.0f, 10.0f, 0.0f, 10.0f);
        row();

        // Main grid.
        group_->setWidth(prefWidth);
        group_->setHeight(prefHeight);

        // Calculate grid point coordinates.
        const float startX = Sizes::paddingHorizontal;
        const float endX = prefWidth - Sizes::paddingHorizontal - Sizes::iconSize;
        const float deltaX = maxCol > 1 ? ((endX - startX) / static_cast<float>(maxCol - 1)) : 0.0f;

        const float startY = prefHeight - Sizes::paddingVertical - Sizes::iconSize;
        const float endY = Sizes::paddingVertical;
        const float deltaY = maxRow > 1 ? ((startY - endY) / static_cast<float>(maxRow - 1)) : 0.0f;

        std::vector<std::vector<std::pair<float, float>>> coords(
            static_cast<std::size_t>(maxRow + 1),
            std::vector<std::pair<float, float>>(
                static_cast<std::size_t>(maxCol + 1), {0.0f, 0.0f}));

        float posY = startY;
        for (int rowIdx = 1; rowIdx <= maxRow; ++rowIdx) {
            float posX = startX;
            for (int colIdx = 1; colIdx <= maxCol; ++colIdx) {
                coords[static_cast<std::size_t>(rowIdx)][static_cast<std::size_t>(colIdx)] =
                    {posX, posY};
                posX += deltaX;
            }
            posY -= deltaY;
        }

        // Create policy buttons at calculated coordinates.
        for (const models::ruleset::Policy& policy : branch.policies) {
            if (policy.policyBranchType() ==
                models::ruleset::Policy::PolicyBranchType::BranchComplete) {
                continue;
            }

            auto button = owner.getPolicyButton(policy);
            group_->addActor(button);

            if (policy.row >= 0 && policy.row <= maxRow &&
                policy.column >= 0 && policy.column <= maxCol) {
                const auto& pos = coords[static_cast<std::size_t>(policy.row)]
                                        [static_cast<std::size_t>(policy.column)];
                button->setX(pos.first);
                button->setY(pos.second);
            }

            owner.policyNameToButton_[policy.name] = std::move(button);
        }

        // Draw connecting lines.
        owner.drawLines(branch);

        groupCell_ = &add(group_).minWidth(prefWidth).expandY().top();
        row();

        // Setup header clicks.
        components::input::onClick(*header_, [this]() { toggle(); });

        // Ensure dimensions are calculated.
        pack();
    }

    ~BranchGroup() override = default;

    void toggle() {
        const bool showingGroup = (groupCell_ != nullptr && groupCell_->actor == group_);
        std::shared_ptr<gdx::Actor> newActor =
            showingGroup ? std::static_pointer_cast<gdx::Actor>(labelTable_)
                         : std::static_pointer_cast<gdx::Actor>(group_);
        const float rotate = showingGroup ? -90.0f : 90.0f;

        if (topBtnCell_ != nullptr) {
            if (showingGroup) {
                replaceCellActor(*this, *topBtnCell_, nullptr);
            } else {
                replaceCellActor(*this, *topBtnCell_, topBtn_);
            }
        }

        if (groupCell_ != nullptr) {
            replaceCellActor(*this, *groupCell_, std::move(newActor));
        }

        if (header_ && !header_->getCells().empty() && header_->getCells()[0]) {
            if (auto* innerTable = dynamic_cast<gdx::Table*>(header_->getCells()[0]->actor.get())) {
                if (!innerTable->getCells().empty() && innerTable->getCells()[0]) {
                    auto arrowImg = images::ImageGetter::getImage("OtherIcons/BackArrow");
                    arrowImg->setRotation(rotate);
                    auto arrowGroup = components::extensions::toGroup(std::move(arrowImg), 10.0f);
                    replaceCellActor(*innerTable, *innerTable->getCells()[0], std::move(arrowGroup));
                }
            }
        }
    }

private:
    std::shared_ptr<gdx::Table> header_;
    std::shared_ptr<gdx::Group> group_;
    gdx::Cell* groupCell_ = nullptr;
    std::shared_ptr<gdx::Table> topBtn_;
    gdx::Cell* topBtnCell_ = nullptr;
    std::shared_ptr<gdx::Table> labelTable_;
};

// ============================================================================
// PolicyPickerScreen
// ============================================================================

PolicyPickerScreen::~PolicyPickerScreen() = default;

PolicyPickerScreen::PolicyPickerScreen(logic::civilization::Civilization& viewingCivRef,
                                       bool canChangeStateVal,
                                       const std::optional<std::string>& select)
    : PickerScreen(),
      viewingCiv(viewingCivRef),
      canChangeState(canChangeStateVal) {
    std::unordered_map<std::string, std::shared_ptr<BranchGroup>> branchToGroup;

    const auto& policies = viewingCiv.policies;
    displayTutorial(models::TutorialTrigger::CultureAndPolicies);

    std::string rightButtonText;
    if (policies.allPoliciesAdopted(false)) {
        rightButtonText = "All policies adopted";
    } else if (policies.freePolicies > 0) {
        rightButtonText = "Adopt free policy";
    } else {
        rightButtonText = std::string("{Adopt policy}\n(") +
                          std::to_string(policies.storedCulture) + "/" +
                          std::to_string(policies.getCultureNeededForNextPolicy()) + ")";
    }
    rightSideButton->setText(models::translations::tr(rightButtonText));

    setDefaultCloseAction();

    components::input::onClick(*rightSideButton, models::UncivSound::Policy, [this]() {
        confirmAction();
    });

    if (!canChangeState) {
        components::extensions::disable(*rightSideButton);
    }

    topTable->row();

    const auto& branches = viewingCiv.gameInfo->ruleset.policyBranches;
    const int branchCount = static_cast<int>(branches.size());

    // Estimate how many branch boxes fit using average size (including pad).
    const float numBranchesY = scrollPane->getHeight() / 305.0f;
    // Landscape - arrange in as few rows as looks nice.
    int branchesPerRow = branchCount;
    if (numBranchesY > 1.5f) {
        const int numRows = (numBranchesY < 2.9f) ? 2 : static_cast<int>(numBranchesY + 0.1f);
        branchesPerRow = (branchCount + numRows - 1) / numRows;
    }
    if (branchesPerRow < 1) {
        branchesPerRow = 1;
    }

    // Actually create and distribute the policy branches.
    const int numberOfRows =
        branchCount == 0
            ? 0
            : static_cast<int>(
                  std::ceil(static_cast<float>(branchCount) / static_cast<float>(branchesPerRow)));

    std::unordered_map<std::string, std::shared_ptr<gdx::Table>> positionToTable;
    auto allPoliciesTable = std::make_shared<gdx::Table>();
    for (int rowNum = 0; rowNum < numberOfRows; ++rowNum) {
        auto rowTable = std::make_shared<gdx::Table>();
        for (int columnNum = 0; columnNum < branchesPerRow; ++columnNum) {
            auto branchTable = std::make_shared<gdx::Table>();
            rowTable->add(branchTable).grow();
            positionToTable[std::to_string(rowNum) + "-" + std::to_string(columnNum)] =
                std::move(branchTable);
        }
        components::extensions::pad(allPoliciesTable->add(std::move(rowTable)), 5.0f, 10.0f);
        if (rowNum != numberOfRows - 1) {
            components::extensions::pad(
                components::extensions::addSeparator(*allPoliciesTable), 0.0f, 10.0f);
        }
    }

    int index = 0;
    for (const auto& [branchName, branchPtr] : branches) {
        (void)branchName;
        if (!branchPtr) {
            ++index;
            continue;
        }
        auto branchGroup = std::make_shared<BranchGroup>(*this, *branchPtr);
        branchToGroup[branchPtr->name] = branchGroup;

        const int rowNumber = index / branchesPerRow;
        const bool isRowLeftToRight = (rowNumber % 2) == 0;
        const int numberInRow = index % branchesPerRow; // RTL alternating rows
        const int rowPosition =
            isRowLeftToRight ? numberInRow : (branchesPerRow - 1 - numberInRow);
        const std::string key = std::to_string(rowNumber) + "-" + std::to_string(rowPosition);
        auto it = positionToTable.find(key);
        if (it != positionToTable.end() && it->second) {
            it->second->add(std::move(branchGroup)).grow();
        }
        ++index;
    }
    topTable->add(std::move(allPoliciesTable));

    // If topTable is larger than available space, scroll in a little - up to top/left
    // total padding, or up to where the axis is centered, whichever is smaller.
    splitPane->pack(); // packs topTable and ensures scrollPane maxX/maxY is calculated
    if (topTable->getHeight() > scrollPane->getHeight()) {
        const float vScroll = std::min(0.0f, scrollPane->getMaxY() / 2.0f);
        scrollPane->setScrollY(vScroll);
    }
    if (topTable->getWidth() > scrollPane->getWidth()) {
        const float hScroll = std::min(20.0f, scrollPane->getMaxX() / 2.0f);
        scrollPane->setScrollX(hScroll);
    }
    scrollPane->updateVisualScroll();

    if (select.has_value()) {
        if (branches.contains(*select)) {
            auto it = branchToGroup.find(*select);
            if (it != branchToGroup.end() && it->second) {
                it->second->toggle();
            }
        } else {
            auto it = policyNameToButton_.find(*select);
            if (it != policyNameToButton_.end() && it->second) {
                pickPolicy(it->second);
            }
        }
    }
}

models::ruleset::Ruleset PolicyPickerScreen::getCivilopediaRuleset() {
    return viewingCiv.gameInfo->ruleset;
}

void PolicyPickerScreen::pickPolicy(const std::shared_ptr<PolicyButton>& button) {
    if (!button) {
        return;
    }
    const models::ruleset::Policy& policy = button->policy;

    rightSideButton->setVisible(!viewingCiv.policies.isAdopted(policy.name));
    if (!isPolicyPickable(policy, viewingCiv, canChangeState)) {
        components::extensions::disable(*rightSideButton);
    } else {
        components::extensions::enable(*rightSideButton);
    }

    if (selectedPolicyButton_) {
        selectedPolicyButton_->setSelected(false);
    }
    selectedPolicyButton_ = button;
    if (selectedPolicyButton_) {
        selectedPolicyButton_->setSelected(true);
    }

    descriptionLabel->setText(policy.getDescription());
    descriptionLabel->clearListeners();
    const std::string link = policy.makeLink();
    components::input::onActivation(*descriptionLabel, [this, link]() {
        openCivilopedia(link);
    });
    components::input::keyShortcuts(*descriptionLabel).add(
        components::input::KeyboardBinding::Civilopedia);
}

void PolicyPickerScreen::drawLines(const models::ruleset::PolicyBranch& branch) {
    for (const models::ruleset::Policy& policy : branch.policies) {
        if (policy.policyBranchType() ==
            models::ruleset::Policy::PolicyBranchType::BranchComplete) {
            continue;
        }
        if (!policy.requiredPolicies.has_value()) {
            continue;
        }

        auto policyIt = policyNameToButton_.find(policy.name);
        if (policyIt == policyNameToButton_.end() || !policyIt->second) {
            continue;
        }
        const auto& policyButton = policyIt->second;
        gdx::Group* const group = policyButton->getParent();
        if (group == nullptr) {
            continue;
        }

        for (const std::string& prereqName : *policy.requiredPolicies) {
            if (prereqName == branch.name) {
                continue;
            }
            auto prereqIt = policyNameToButton_.find(prereqName);
            if (prereqIt != policyNameToButton_.end() && prereqIt->second) {
                const auto& prereqButton = prereqIt->second;
                drawLine(
                    *group,
                    // Top center
                    policyButton->getX() + policyButton->getWidth() / 2.0f,
                    policyButton->getY() + policyButton->getHeight(),
                    // Bottom center
                    prereqButton->getX() + prereqButton->getWidth() / 2.0f,
                    prereqButton->getY());
            }
        }
    }
}

void PolicyPickerScreen::drawLine(gdx::Group& group,
                                  float policyX,
                                  float policyY,
                                  float prereqX,
                                  float prereqY) {
    const gdx::Color lineColor = gdx::Color::WHITE.cpy();
    const float lineSize = 2.0f;

    if (policyX != prereqX) {
        const float r = 3.0f;

        const float deltaX = policyX - prereqX; // can be > 0 or < 0
        const float deltaY = prereqY - policyY; // always > 0

        const float bendingY = Sizes::paddingBetweenVer / 2.0f;

        // Top line
        auto line = images::ImageGetter::getWhiteDot();
        line->setWidth(lineSize);
        line->setHeight(deltaY - bendingY - r);
        line->setX(prereqX - line->getWidth() / 2.0f);
        line->setY(prereqY - line->getHeight());

        // Bottom line
        auto line1 = images::ImageGetter::getWhiteDot();
        line1->setWidth(lineSize);
        line1->setHeight(bendingY - r);
        line1->setX(policyX - line1->getWidth() / 2.0f);
        line1->setY(policyY);

        // Middle line
        auto line2 = images::ImageGetter::getWhiteDot();
        line2->setWidth(std::abs(deltaX) - 2.0f * r);
        line2->setHeight(lineSize);
        line2->setX(policyX + (deltaX > 0.0f ? (-line2->getWidth() - r) : r));
        line2->setY(policyY + bendingY - lineSize / 2.0f);

        std::shared_ptr<gdx::Image> line3; // Top -> Middle
        std::shared_ptr<gdx::Image> line4; // Bottom -> Middle

        if (deltaX < 0.0f) {
            line3 = images::ImageGetter::getLine(
                line2->getX() + line2->getWidth() - lineSize / 2.0f,
                line2->getY() + lineSize / 2.0f,
                line->getX() + lineSize / 2.0f,
                line->getY() + lineSize / 2.0f,
                lineSize);
            line4 = images::ImageGetter::getLine(
                line2->getX(),
                line2->getY() + lineSize / 2.0f,
                line1->getX() + lineSize / 2.0f,
                line1->getY() + line1->getHeight(),
                lineSize);
        } else {
            line3 = images::ImageGetter::getLine(
                line2->getX(),
                line2->getY() + line2->getHeight() / 2.0f,
                line->getX() + lineSize / 2.0f,
                line->getY(),
                lineSize);
            line4 = images::ImageGetter::getLine(
                line2->getX() + line2->getWidth() - lineSize / 2.0f,
                line2->getY() + lineSize / 2.0f,
                line1->getX() + lineSize / 2.0f,
                line1->getY() + line1->getHeight() - lineSize / 2.0f,
                lineSize);
        }

        line->setColor(lineColor);
        line1->setColor(lineColor);
        line2->setColor(lineColor);
        line3->setColor(lineColor);
        line4->setColor(lineColor);

        group.addActor(std::move(line));
        group.addActor(std::move(line1));
        group.addActor(std::move(line2));
        group.addActor(std::move(line3));
        group.addActor(std::move(line4));
    } else {
        auto line = images::ImageGetter::getWhiteDot();
        line->setWidth(lineSize);
        line->setHeight(prereqY - policyY);
        line->setX(policyX - line->getWidth() / 2.0f);
        line->setY(policyY);
        line->setColor(lineColor);
        group.addActor(std::move(line));
    }
}

std::shared_ptr<gdx::Table> PolicyPickerScreen::getBranchHeader(
    const models::ruleset::PolicyBranch& branch) {
    auto header =
        std::make_shared<components::widgets::BorderedTable>("PolicyScreen/PolicyBranchHeader");
    header->bgColor = policyColor(PolicyColors::BranchHeaderBG);
    header->borderSize = 5.0f;
    header->pad(10.0f);

    auto table = std::make_shared<gdx::Table>();

    const std::string iconPath = std::string("PolicyBranchIcons/") + branch.name;
    std::shared_ptr<gdx::Actor> icon;
    if (images::ImageGetter::imageExists(iconPath)) {
        auto img = images::ImageGetter::getImage(iconPath);
        img->setOrigin(gdx::Align::center);
        img->setOrigin(25.0f, 25.0f);
        icon = components::extensions::toGroup(std::move(img), 15.0f);
    }

    auto backArrow = images::ImageGetter::getImage("OtherIcons/BackArrow");
    backArrow->setRotation(90.0f);
    auto expandIcon = components::extensions::toGroup(std::move(backArrow), 10.0f);

    table->add(std::move(expandIcon)).minWidth(15.0f).expandX().left();
    table->add(components::extensions::toLabel(
                   gdx::str::toUpper(models::translations::tr(branch.name, true)),
                   gdx::Color::WHITE,
                   14,
                   gdx::Align::center))
        .center();
    table->add(std::move(icon)).expandX().left().padLeft(5.0f);

    header->setTouchable(gdx::Touchable::enabled);

    header->add(std::move(table)).minWidth(150.0f).growX();
    header->pack();

    return header;
}

std::shared_ptr<gdx::Table> PolicyPickerScreen::getTopButton(
    const models::ruleset::PolicyBranch& branch) {
    std::string text;
    const bool isPickable = isPolicyPickable(branch, viewingCiv, canChangeState);
    bool isAdoptedBranch = false;
    float percentage = 0.0f;

    auto lockImage = images::ImageGetter::getImage("OtherIcons/LockSmall");
    lockImage->setColor(gdx::Color::WHITE);
    auto lockIcon = components::extensions::toGroup(std::move(lockImage), 15.0f);

    if (viewingCiv.policies.isAdopted(branch.name)) {
        const int amountToDo = std::max(0, static_cast<int>(branch.policies.size()) - 1);
        int amountDone = 0;
        if (!branch.policies.empty() &&
            viewingCiv.policies.isAdopted(branch.policies.back().name)) {
            amountDone = amountToDo;
        } else {
            for (const models::ruleset::Policy& policy : branch.policies) {
                if (viewingCiv.policies.isAdopted(policy.name)) {
                    ++amountDone;
                }
            }
        }
        percentage = amountToDo > 0
            ? (static_cast<float>(amountDone) / static_cast<float>(amountToDo))
            : 1.0f;
        text = std::string("{Completed} (") + std::to_string(amountDone) + "/" +
               std::to_string(amountToDo) + ")";
        lockIcon->setVisible(false);
        isAdoptedBranch = true;
    } else {
        const auto* branchEra = viewingCiv.gameInfo->ruleset.eras.getPtr(branch.era);
        if (branchEra != nullptr && branchEra->eraNumber > viewingCiv.getEraNumber()) {
            text = branch.era;
        } else {
            text = "Adopt";
        }
    }

    auto label = components::extensions::toLabel(text, gdx::Color::WHITE, 14);
    label->setAlignment(gdx::Align::center);

    if (isAdoptedBranch) {
        label->setColor(policyColor(PolicyColors::BranchLabelAdopted));
    } else if (isPickable) {
        label->setColor(policyColor(PolicyColors::BranchLabelPickable));
    } else {
        label->setColor(policyColor(PolicyColors::BranchLabelNotPickable));
    }
    lockIcon->setVisible(!isPickable && !isAdoptedBranch);

    auto table = std::make_shared<AdoptButtonTable>(isAdoptedBranch, percentage);
    table->bgColor = isPickable
        ? policyColor(PolicyColors::ButtonBGPickable)
        : policyColor(PolicyColors::ButtonBGNotPickable);
    table->borderSize = 3.0f;

    table->add(std::move(label)).minHeight(30.0f).minWidth(150.0f).growX();
    table->addActor(lockIcon);
    table->pack();
    lockIcon->setPosition(
        table->getWidth(), table->getHeight() / 2.0f - lockIcon->getHeight() / 2.0f);

    const models::ruleset::PolicyBranch* branchPtr = &branch;
    components::input::onClick(*table, [this, branchPtr]() {
        if (isPolicyPickable(*branchPtr, viewingCiv, canChangeState)) {
            auto popup = std::make_shared<popups::ConfirmPopup>(
                *this,
                std::string("Are you sure you want to adopt [") + branchPtr->name + "]?",
                "Adopt",
                true,
                std::function<void()>{},
                [this, branchPtr]() {
                    viewingCiv.policies.adopt(*branchPtr, false);
                    getGame().replaceCurrentScreen([this]() { return recreate(); });
                });
            popup->open(true);
        }
    });

    return table;
}

std::shared_ptr<PolicyPickerScreen::PolicyButton> PolicyPickerScreen::getPolicyButton(
    const models::ruleset::Policy& policy) {
    auto button = std::make_shared<PolicyButton>(
        viewingCiv, canChangeState, policy, Sizes::iconSize);
    std::weak_ptr<PolicyButton> buttonWeak = button;
    button->onClick([this, buttonWeak]() {
        if (auto btn = buttonWeak.lock()) {
            pickPolicy(btn);
        }
    });
    if (isPolicyPickable(policy, viewingCiv, canChangeState)) {
        components::input::onDoubleClick(*button, models::UncivSound::Policy, [this]() {
            confirmAction();
        });
    }
    return button;
}

void PolicyPickerScreen::confirmAction() {
    if (!selectedPolicyButton_) {
        return;
    }
    const models::ruleset::Policy& policy = selectedPolicyButton_->policy;

    // Prevent double clicks from confusing the screen (#4977).
    if (!isPolicyPickable(policy, viewingCiv, canChangeState)) {
        return;
    }

    const models::ruleset::Policy* policyPtr = &policy;
    auto selfWeak = weak_from_this();

    // Don't accept more clicking anywhere.
    utils::Concurrency::run([this, selfWeak, policyPtr]() {
        components::InputDisabling::withInputDisabled([this, policyPtr]() {
            viewingCiv.policies.adopt(*policyPtr);
        });
        utils::Concurrency::runOnGLThread([this, selfWeak]() {
            auto selfStrong = selfWeak.lock();
            if (!selfStrong) {
                return;
            }
            // If we've moved to another screen in the meantime (great person pick, victory screen)
            // pop this screen instead of replacing it.
            auto currentScreen = getGame().getScreen();
            if (std::dynamic_pointer_cast<PolicyPickerScreen>(currentScreen) == nullptr) {
                getGame().popScreen();
            } else {
                getGame().replaceCurrentScreen([this]() { return recreate(); });
            }
        });
    });
}

std::shared_ptr<basescreen::BaseScreen> PolicyPickerScreen::recreate() {
    std::optional<std::string> selectedName;
    if (selectedPolicyButton_) {
        selectedName = selectedPolicyButton_->policy.name;
    }
    auto newScreen =
        std::make_shared<PolicyPickerScreen>(viewingCiv, canChangeState, selectedName);

    const float maxX = scrollPane->getMaxX();
    const float maxY = scrollPane->getMaxY();
    const float scrollPercentX = maxX > 0.0f ? (scrollPane->getScrollX() / maxX) : 0.0f;
    const float scrollPercentY = maxY > 0.0f ? (scrollPane->getScrollY() / maxY) : 0.0f;

    newScreen->scrollPane->setScrollX(newScreen->scrollPane->getMaxX() * scrollPercentX);
    newScreen->scrollPane->setScrollY(newScreen->scrollPane->getMaxY() * scrollPercentY);
    newScreen->scrollPane->updateVisualScroll();
    return newScreen;
}

} // namespace unciv::ui::screens::pickerscreens
