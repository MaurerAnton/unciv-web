#include "unciv/ui/screens/pickerscreens/ReligiousBeliefsPickerScreen.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/popups/AskTextPopup.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

namespace {

bool beliefsEqual(const models::ruleset::Belief* lhs, const models::ruleset::Belief* rhs) {
    if (lhs == rhs) {
        return true;
    }
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    return lhs->name == rhs->name;
}

float cellPrefWidth(const gdx::Cell& cell) {
    float width = 0.0f;
    if (cell.width_.has_value()) {
        width = *cell.width_;
    } else if (cell.actor) {
        width = cell.actor->getPrefWidth();
    }
    if (cell.minWidth_.has_value() && width < *cell.minWidth_) {
        width = *cell.minWidth_;
    }
    if (cell.maxWidth_.has_value() && width > *cell.maxWidth_) {
        width = *cell.maxWidth_;
    }
    return width;
}

} // namespace

ReligiousBeliefsPickerScreen::ReligiousBeliefsPickerScreen(
    logic::civilization::Civilization& choosingCivRef,
    const models::Counter<models::ruleset::BeliefType>& numberOfBeliefsCanChoose,
    bool pickIconAndName)
    : ReligionPickerScreenCommon(choosingCivRef, true),
      topReligionIcons_(std::make_shared<gdx::Table>()),
      leftChosenBeliefs_(std::make_shared<gdx::Table>()),
      leftScrollPane_(std::make_shared<components::widgets::AutoScrollPane>(leftChosenBeliefs_)),
      rightBeliefsToChoose_(std::make_shared<gdx::Table>()),
      rightScrollPane_(std::make_shared<components::widgets::AutoScrollPane>(rightBeliefsToChoose_)),
      middlePanes_(std::make_shared<gdx::Table>()) {
    for (const auto& [beliefType, count] : numberOfBeliefsCanChoose) {
        for (int i = 0; i < count; ++i) {
            beliefsToChoose_.emplace_back(beliefType);
        }
    }

    if (choosingCiv.religionManager.religion != nullptr) {
        currentReligion_ = choosingCiv.religionManager.religion;
    } else {
        fallbackReligion_.emplace("None", gameInfo, choosingCiv, gameInfo.turns);
        currentReligion_ = &(*fallbackReligion_);
    }

    leftChosenBeliefs_->defaults().right().pad(10.0f).fillX();
    rightBeliefsToChoose_->defaults().left().pad(10.0f).fillX();

    if (pickIconAndName) {
        setupChoosableReligionIcons();
    } else {
        setupVisibleReligionIcons();
    }

    updateLeftTable();

    middlePanes_->add(leftScrollPane_);
    components::extensions::addSeparatorVertical(*middlePanes_);
    middlePanes_->add(rightScrollPane_);

    topTable->add(topReligionIcons_).minHeight(topReligionIcons_->getPrefHeight()).row();
    components::extensions::addSeparator(*topTable);
    topTable->add(middlePanes_);

    const std::string okText =
        pickIconAndName
            ? std::string("Choose a Religion")
            : (std::string("Enhance [") + currentReligion_->getReligionDisplayName() + "]");

    setOKAction(okText, [this](logic::civilization::managers::ReligionManager& religionManager) {
        if (religionManager.civInfo != nullptr &&
            religionManager.civInfo->religionManager.religionState() ==
                logic::civilization::managers::ReligionState::FoundingReligion) {
            religionManager.civInfo->religionManager.foundReligion(
                displayName_.value_or(""), religionName_.value_or(""));
        }
        std::vector<const models::ruleset::Belief*> chosenBeliefs;
        chosenBeliefs.reserve(beliefsToChoose_.size());
        for (const auto& entry : beliefsToChoose_) {
            if (entry.belief != nullptr) {
                chosenBeliefs.push_back(entry.belief);
            }
        }
        religionManager.chooseBeliefs(chosenBeliefs, religionManager.usingFreeBeliefs());
    });
}

void ReligiousBeliefsPickerScreen::checkAndEnableRightSideButton() {
    if (!religionName_.has_value() || !displayName_.has_value()) {
        return;
    }
    for (const auto& entry : beliefsToChoose_) {
        if (entry.belief == nullptr) {
            return;
        }
    }
    components::extensions::enable(*rightSideButton);
}

void ReligiousBeliefsPickerScreen::setupChoosableReligionIcons() {
    auto descLabel = toLabel("Choose an Icon and name for your Religion");

    auto changeDisplayedReligionName = [this, descLabel](const std::string& newReligionName) {
        displayName_ = newReligionName;
        if (auto label = rightSideButton->getLabel()) {
            label->getStyle() = defaultLabelStyle;
        }
        rightSideButton->setText(
            models::translations::tr(std::string("Found [") + newReligionName + "]"));
        descLabel->setText(models::translations::tr(newReligionName));
    };

    auto pencilImage = images::ImageGetter::getImage("OtherIcons/Pencil");
    pencilImage->setColor(images::ImageGetter::charcoal());
    auto pencilCircle = components::extensions::surroundWithCircle(pencilImage, 30.0f);
    auto changeReligionNameButton = std::make_shared<gdx::Button>(defaultButtonStyle);
    changeReligionNameButton->add(pencilCircle);
    changeReligionNameButton->pack();

    addIconsScroll([this, changeDisplayedReligionName, changeReligionNameButton](
                       const std::shared_ptr<gdx::Button>& button,
                       const std::string& selectedReligionName) {
        onClickSelect(
            button,
            iconSelection_,
            nullptr,
            [this, changeDisplayedReligionName, changeReligionNameButton, selectedReligionName]() {
                changeDisplayedReligionName(selectedReligionName);
                religionName_ = selectedReligionName;
                components::extensions::enable(*changeReligionNameButton);
                checkAndEnableRightSideButton();
            });
    });

    auto labelTable = std::make_shared<gdx::Table>();
    labelTable->add(descLabel).pad(5.0f);
    labelTable->add(changeReligionNameButton).pad(5.0f).row();
    topReligionIcons_->add(labelTable).center().pad(5.0f).row();

    components::input::onClick(*changeReligionNameButton, [this, changeDisplayedReligionName]() {
        if (!religionName_.has_value()) {
            return;
        }
        const std::string currentName = *religionName_;
        auto popup = std::make_shared<popups::AskTextPopup>(
            *this,
            "Choose a name for your religion",
            images::ImageGetter::getReligionPortrait(currentName, 80.0f),
            currentName,
            "Invalid input! Please enter a different string.",
            32,
            [this](const std::string& candidateName) {
                if (candidateName.empty() || candidateName == Constants::noReligionName) {
                    return false;
                }
                for (const auto& existingRulesetRel : ruleset.religions) {
                    if (existingRulesetRel == candidateName) {
                        return false;
                    }
                }
                for (const auto& [key, existingGameRel] : gameInfo.religions) {
                    (void)key;
                    if (existingGameRel.name == candidateName) {
                        return false;
                    }
                }
                return true;
            },
            [changeDisplayedReligionName](const std::string& chosenName) {
                changeDisplayedReligionName(chosenName);
            });
        popup->open();
    });
    components::extensions::disable(*changeReligionNameButton);
}

void ReligiousBeliefsPickerScreen::setupVisibleReligionIcons() {
    topReligionIcons_->clearChildren();
    religionName_ = currentReligion_->name;
    displayName_ = currentReligion_->getReligionDisplayName();
    auto descLabel = toLabel(*displayName_);
    addIconsScroll([](const std::shared_ptr<gdx::Button>& button, const std::string&) {
        components::extensions::disable(*button);
    });
    topReligionIcons_->add(descLabel).center().padBottom(15.0f);
}

void ReligiousBeliefsPickerScreen::addIconsScroll(
    const std::function<void(const std::shared_ptr<gdx::Button>&, const std::string&)>&
        buttonSetup) {
    float scrollTo = 0.0f;
    auto iconsTable = std::make_shared<gdx::Table>();
    iconsTable->align(gdx::Align::center);

    for (const auto& relName : ruleset.religions) {
        if (religionName_.has_value() && relName == *religionName_) {
            scrollTo = components::extensions::packIfNeeded(*iconsTable).getPrefWidth();
        }
        auto button = std::make_shared<gdx::Button>(defaultButtonStyle);
        button->add(images::ImageGetter::getReligionPortrait(relName, 60.0f));
        button->pack();

        if (buttonSetup) {
            buttonSetup(button, relName);
        }

        if (religionName_.has_value() && relName == *religionName_) {
            disableButton(*button, gdx::Color(greenDisableColor()));
        } else if (gameInfo.religions.contains(relName)) {
            disableButton(*button, redDisableColor());
        }
        iconsTable->add(button).pad(5.0f);
    }
    iconsTable->row();

    auto iconsScroll =
        std::make_shared<components::widgets::AutoScrollPane>(iconsTable, getSkin());
    iconsScroll->setScrollingDisabled(false, true);
    iconsScroll->setFadeScrollBars(false);
    topReligionIcons_->add(iconsScroll).padBottom(10.0f).row();
    iconsScroll->layout();
    // 70 = button width incl pad
    iconsScroll->setScrollX(scrollTo - (iconsScroll->getWidth() - 70.0f) / 2.0f);
}

void ReligiousBeliefsPickerScreen::updateLeftTable() {
    leftChosenBeliefs_->clearChildren();
    leftSelection_.clear();

    for (const models::ruleset::Belief* belief : currentReligion_->getAllBeliefsOrdered()) {
        auto beliefButton = getBeliefButton(belief);
        leftChosenBeliefs_->add(beliefButton).row();
        disableButton(*beliefButton, gdx::Color::GREEN);
    }

    for (std::size_t idx = 0; idx < beliefsToChoose_.size(); ++idx) {
        const auto& entry = beliefsToChoose_[idx];
        addChoosableBeliefButton(entry.belief, entry.type, static_cast<int>(idx));
    }

    equalizeAllButtons(*leftChosenBeliefs_);
}

void ReligiousBeliefsPickerScreen::loadRightTable(models::ruleset::BeliefType beliefType,
                                                  int leftButtonIndex) {
    float selectedButtonY = 0.0f;
    float selectedButtonHeight = 0.0f;
    rightBeliefsToChoose_->clearChildren();
    rightSelection_.clear();

    std::vector<const models::ruleset::Belief*> availableBeliefs;
    for (const auto& [name, belief] : ruleset.beliefs) {
        (void)name;
        if (belief.type == beliefType || beliefType == models::ruleset::BeliefType::Any) {
            availableBeliefs.push_back(&belief);
        }
    }

    auto& civReligionManager = currentReligion_->foundingCiv().religionManager;
    const auto slotIndex = static_cast<std::size_t>(leftButtonIndex);

    for (const models::ruleset::Belief* belief : availableBeliefs) {
        auto beliefButton = getBeliefButton(belief);

        const bool isAlreadyChosenInOtherSlot =
            std::any_of(beliefsToChoose_.begin(),
                        beliefsToChoose_.end(),
                        [belief](const BeliefToChoose& entry) {
                            return beliefsEqual(entry.belief, belief);
                        }) ||
            currentReligion_->hasBelief(belief->name);

        const models::Religion* existingOwner = civReligionManager.getReligionWithBelief(*belief);
        const bool isOwnedByAnotherReligion =
            existingOwner != nullptr && *existingOwner != *currentReligion_;

        bool blockedByOnlyAvailable = false;
        for (const auto* unique :
             belief->getMatchingUniques(models::ruleset::unique::UniqueType::OnlyAvailable,
                                        models::ruleset::unique::GameContext::ignoreConditionalsContext())) {
            if (unique != nullptr && !unique->conditionalsApply(choosingCiv.state)) {
                blockedByOnlyAvailable = true;
                break;
            }
        }

        const bool blockedByUnavailable =
            !belief->getMatchingUniques(models::ruleset::unique::UniqueType::Unavailable,
                                        choosingCiv.state)
                 .empty();

        if (slotIndex < beliefsToChoose_.size() &&
            beliefsEqual(beliefsToChoose_[slotIndex].belief, belief)) {
            selectedButtonY =
                components::extensions::packIfNeeded(*rightBeliefsToChoose_).getPrefHeight();
            selectedButtonHeight =
                components::extensions::packIfNeeded(*beliefButton).getPrefHeight() + 20.0f;
            rightSelection_.switchSelection(beliefButton);
        } else if (isAlreadyChosenInOtherSlot) {
            // The Belief button should be disabled because you already have it selected
            disableButton(*beliefButton, greenDisableColor());
        } else if (isOwnedByAnotherReligion) {
            // The Belief is not available because someone already has it
            disableButton(*beliefButton, redDisableColor());
        } else if (blockedByOnlyAvailable) {
            // The Belief is blocked
            disableButton(*beliefButton, redDisableColor());
        } else if (blockedByUnavailable) {
            // The Belief is blocked
            disableButton(*beliefButton, redDisableColor());
        } else {
            onClickSelect(beliefButton, rightSelection_, belief, [this, slotIndex, belief]() {
                if (slotIndex < beliefsToChoose_.size()) {
                    beliefsToChoose_[slotIndex].belief = belief;
                }
                updateLeftTable();
                checkAndEnableRightSideButton();
            });
        }

        rightBeliefsToChoose_->add(beliefButton).row();
    }

    equalizeAllButtons(*rightBeliefsToChoose_);

    if (rightSelection_.isEmpty()) {
        return;
    }
    rightScrollPane_->layout();
    rightScrollPane_->setScrollY(selectedButtonY -
                                 (rightScrollPane_->getHeight() - selectedButtonHeight) / 2.0f);
}

void ReligiousBeliefsPickerScreen::equalizeAllButtons(gdx::Table& table) {
    const auto& cells = table.getCells();
    if (cells.empty()) {
        return;
    }

    float maxPrefWidth = cellPrefWidth(*cells.front());
    for (std::size_t i = 1; i < cells.size(); ++i) {
        const float w = cellPrefWidth(*cells[i]);
        if (w > maxPrefWidth) {
            maxPrefWidth = w;
        }
    }

    for (const auto& buttonCell : cells) {
        if (buttonCell && dynamic_cast<gdx::Button*>(buttonCell->actor.get()) != nullptr) {
            buttonCell->minWidth(maxPrefWidth);
        }
    }
}

void ReligiousBeliefsPickerScreen::addChoosableBeliefButton(const models::ruleset::Belief* belief,
                                                            models::ruleset::BeliefType beliefType,
                                                            int index) {
    auto newBeliefButton = getBeliefButton(belief, beliefType);

    if (index == leftSelectedIndex_) {
        leftSelection_.switchSelection(newBeliefButton);
        leftScrollPane_->setScrollY(
            components::extensions::packIfNeeded(*leftChosenBeliefs_).getPrefHeight() -
            (leftScrollPane_->getHeight() - (newBeliefButton->getPrefHeight() + 20.0f)) / 2.0f);
        leftScrollPane_->updateVisualScroll();
    }
    leftChosenBeliefs_->add(newBeliefButton).row();

    onClickSelect(newBeliefButton, leftSelection_, belief, [this, beliefType, index]() {
        leftSelectedIndex_ = index;
        loadRightTable(beliefType, index);
    });
}

} // namespace unciv::ui::screens::pickerscreens
