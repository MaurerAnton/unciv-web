#include "unciv/ui/screens/pickerscreens/TechPickerScreen.hpp"

#include "gdx/Math.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/objectdescriptions/TechnologyDescriptions.hpp"
#include "unciv/ui/popups/ToastPopup.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

namespace {

models::ruleset::Ruleset& requireRuleset(logic::civilization::Civilization& civ) {
    if (civ.gameInfo == nullptr) {
        throw std::logic_error("TechPickerScreen requires civInfo.gameInfo to be set");
    }
    return civ.gameInfo->ruleset;
}

} // namespace

TechPickerScreen::DescriptionLabel::DescriptionLabel(
    std::string text,
    gdx::Label::LabelStyle style,
    components::widgets::AutoScrollPane* scrollPane)
    : gdx::Label(std::move(text), std::move(style)), scrollPane_(scrollPane) {}

void TechPickerScreen::DescriptionLabel::setText(std::string newText) {
    gdx::Label::setText(std::move(newText));
    if (scrollPane_ != nullptr) {
        scrollPane_->setScrollY(0.0f);
        scrollPane_->updateVisualScroll();
    }
}

void TechPickerScreen::TechTable::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    if (topTable_ != nullptr) {
        setCullingArea(topTable_->getCullingArea());
    }
    gdx::Table::draw(batch, parentAlpha);
}

TechPickerScreen::TechPickerScreen(logic::civilization::Civilization& civInfoRef,
                                   const models::ruleset::tech::Technology* centerOnTech)
    : BaseScreen(),
      civInfo(civInfoRef),
      freeTechPick_(civInfoRef.tech.freeTechs != 0),
      ruleset_(requireRuleset(civInfoRef)),
      civTech_(civInfoRef.tech),
      lines_(std::make_shared<components::NonTransformGroup>()),
      orderIndicators_(std::make_shared<components::NonTransformGroup>()),
      currentTechColor_(skinStrings.getUIColor(
          "TechPickerScreen/CurrentTechColor",
          components::extensions::colorFromRGB(72, 147, 175))),
      researchedTechColor_(skinStrings.getUIColor(
          "TechPickerScreen/ResearchedTechColor",
          components::extensions::colorFromRGB(255, 215, 0))),
      researchableTechColor_(skinStrings.getUIColor(
          "TechPickerScreen/ResearchableTechColor",
          components::extensions::colorFromRGB(28, 170, 0))),
      queuedTechColor_(skinStrings.getUIColor(
          "TechPickerScreen/QueuedTechColor",
          components::extensions::colorFromRGB(7 * 2, 46 * 2, 43 * 2))),
      researchedFutureTechColor_(skinStrings.getUIColor(
          "TechPickerScreen/ResearchedFutureTechColor",
          components::extensions::colorFromRGB(127, 50, 0))) {
    buildPickerPane();

    lines_->setTouchable(gdx::Touchable::disabled);
    orderIndicators_->setTouchable(gdx::Touchable::disabled);
    techTable_ = std::make_shared<TechTable>(topTable.get());

    // Precompute researchable tech set and turns-to-tech map to avoid repeated work on updates.
    for (const auto& [techName, techPtr] : ruleset_.technologies) {
        if (civTech_.canBeResearched(techName)) {
            researchableTechs_.insert(techName);
        }
        if (techPtr) {
            turnsToTech_[techPtr->name] = civTech_.turnsToTech(techPtr->name);
        }
    }

    setDefaultCloseAction();
    scrollPane->setOverscroll(false, false);

    components::input::onActivation(*descriptionLabel, [this]() {
        if (selectedTech_ != nullptr) {
            openCivilopedia(selectedTech_->makeLink());
        }
    });
    components::input::keyShortcuts(*descriptionLabel)
        .add(components::input::KeyboardBinding::Civilopedia);

    tempTechsToResearch_ = civTech_.techsToResearch;

    createTechTable();
    setButtonsInfo();
    techTable_->addActor(lines_);
    techTable_->addActor(orderIndicators_);
    topTable->add(techTable_);
    techTable_->setBackground(skinStrings.getUiBackground(
        "TechPickerScreen/Background", std::nullopt, skinStrings.skinConfig.clearColor));
    bottomTable->setBackground(skinStrings.getUiBackground(
        "TechPickerScreen/BottomTable", std::nullopt, skinStrings.skinConfig.clearColor));

    rightSideButton->setText(
        models::translations::tr(freeTechPick_ ? "Pick a free tech" : "Pick a tech"));
    components::input::onClick(*rightSideButton, models::UncivSound::Paper, [this]() {
        tryExit();
    });

    // By default show current/recent technology and possibly select it to show description,
    // which is helpful when just discovered and clicking the notification.
    const models::ruleset::tech::Technology* tech =
        centerOnTech != nullptr ? centerOnTech : civInfo.tech.currentTechnology();
    if (tech != nullptr) {
        // Select only if it does not disturb tempTechsToResearch.
        if (civInfo.tech.isResearched(tech->name) || civInfo.tech.techsToResearch.size() <= 1) {
            selectTechnology(tech, false, true);
        } else {
            centerOnTechnology(*tech);
        }
    } else {
        // Center on any possible technology ready for research right now.
        if (!researchableTechs_.empty()) {
            const std::string& firstAvailable = *researchableTechs_.begin();
            if (const auto* techPtr = ruleset_.technologies.getPtr(firstAvailable);
                techPtr != nullptr && *techPtr) {
                centerOnTechnology(**techPtr);
            }
        }
    }
}

void TechPickerScreen::buildPickerPane() {
    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);

    topTable = std::make_shared<CullingAwareTable>();
    bottomTable = std::make_shared<gdx::Table>();
    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    closeButton = components::extensions::toTextButton(Constants::close);

    descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>();
    descriptionLabel =
        std::make_shared<DescriptionLabel>("", defaultLabelStyle, descriptionScroll.get());
    descriptionLabel->setWrap(true);

    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll->setActor(descriptionWithPad);

    rightSideGroup = std::make_shared<gdx::Table>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->add(rightSideButton);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage->addActor(pickerPane);
    pickerPane->validate();
}

void TechPickerScreen::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        getGame().popScreen();
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
}

void TechPickerScreen::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

void TechPickerScreen::pick(const std::string& rightButtonText) {
    if (GUI::isMyTurn()) {
        components::extensions::enable(*rightSideButton);
    }
    rightSideButton->setText(rightButtonText);
}

models::ruleset::Ruleset TechPickerScreen::getCivilopediaRuleset() {
    return ruleset_;
}

void TechPickerScreen::tryExit() {
    if (freeTechPick_) {
        if (selectedTech_ == nullptr) {
            return;
        }
        const std::string& freeTech = selectedTech_->name;
        // Guard against fast-clicking to pick an unresearchable tech (#4977).
        if (!researchableTechs_.contains(freeTech)) {
            return;
        }
        civTech_.getFreeTechnology(freeTech);
    } else {
        civTech_.techsToResearch = tempTechsToResearch_;
    }

    civTech_.updateResearchProgress();

    getGame().settings.addCompletedTutorialTask("Pick technology");

    getGame().popScreen();
}

void TechPickerScreen::createTechTable() {
    for (const auto& label : eraLabels_) {
        if (label) {
            label->remove();
        }
    }
    eraLabels_.clear();

    // Computed once for all techs instead of per-TechButton (#15641).
    const auto techIconsIndex =
        objectdescriptions::TechnologyDescriptions::buildTechIconsIndex(ruleset_, civInfo);

    std::vector<const models::ruleset::tech::Technology*> allTechs;
    allTechs.reserve(ruleset_.technologies.size());
    for (const auto& [name, techPtr] : ruleset_.technologies) {
        (void)name;
        if (techPtr && techPtr->column != nullptr) {
            allTechs.push_back(techPtr.get());
        }
    }
    if (allTechs.empty()) {
        return;
    }

    int maxColumn = 0;
    int maxRow = 0;
    for (const auto* technology : allTechs) {
        maxColumn = (std::max)(maxColumn, technology->column->columnNumber);
        maxRow = (std::max)(maxRow, technology->row);
    }
    const int columns = maxColumn + 1;
    const int rows = maxRow + 1;

    // Divided into columns, then rows
    std::vector<std::vector<const models::ruleset::tech::Technology*>> techMatrix(
        static_cast<std::size_t>(columns),
        std::vector<const models::ruleset::tech::Technology*>(static_cast<std::size_t>(rows),
                                                            nullptr));

    for (const auto* technology : allTechs) {
        const int colIdx = technology->column->columnNumber;
        const int rowIdx = technology->row - 1;
        if (colIdx >= 0 && colIdx < columns && rowIdx >= 0 && rowIdx < rows) {
            techMatrix[static_cast<std::size_t>(colIdx)][static_cast<std::size_t>(rowIdx)] =
                technology;
        }
    }

    gdx::OrderedMap<std::string, std::vector<int>> erasNamesToColumns;
    for (const auto* tech : allTechs) {
        const std::string eraName = tech->era();
        auto* eraCols = erasNamesToColumns.getPtr(eraName);
        if (eraCols == nullptr) {
            erasNamesToColumns.put(eraName, std::vector<int>{});
            eraCols = erasNamesToColumns.getPtr(eraName);
        }
        const int columnNumber = tech->column->columnNumber;
        if (std::find(eraCols->begin(), eraCols->end(), columnNumber) == eraCols->end()) {
            eraCols->push_back(columnNumber);
        }
    }

    for (const auto& [era, eraColumns] : erasNamesToColumns) {
        const int columnSpan = static_cast<int>(eraColumns.size());
        const auto* eraObj = ruleset_.eras.getPtr(era);
        const bool isPastEra = eraObj != nullptr && eraObj->eraNumber < civTech_.era.eraNumber;

        gdx::Color color;
        if (civTech_.era.name == era) {
            color = queuedTechColor_;
        } else if (isPastEra) {
            color = components::extensions::colorFromRGB(255, 175, 0);
        } else {
            color = images::ImageGetter::charcoal().cpy();
        }

        auto table1 = std::make_shared<gdx::Table>();
        table1->pad(1.0f);
        auto table2 = std::make_shared<gdx::Table>();

        table1->setBackground(
            skinStrings.getUiBackground("General/Border", std::nullopt, gdx::Color::WHITE));
        table2->setBackground(skinStrings.getUiBackground("General/Border", std::nullopt, color));

        auto label = components::extensions::toLabel(era);
        label->setAlignment(gdx::Align::center);
        if (isPastEra) {
            label->setColor(components::extensions::colorFromRGB(120, 46, 16));
        }

        eraLabels_.push_back(label);

        table2->add(label).growX();
        table1->add(table2).growX();

        techTable_->add(table1).fill().colspan(columnSpan);
    }

    const auto* currentEraCols = erasNamesToColumns.getPtr(civTech_.era.name);

    for (int rowIndex = 0; rowIndex < rows; ++rowIndex) {
        techTable_->row();

        for (int columnIndex = 0; columnIndex < columns; ++columnIndex) {
            const models::ruleset::tech::Technology* tech =
                techMatrix[static_cast<std::size_t>(columnIndex)]
                          [static_cast<std::size_t>(rowIndex)];

            auto table = std::make_shared<gdx::Table>();
            table->pad(rowIndex == 0 ? 7.0f : 2.0f, 20.0f, 2.0f, 60.0f);

            if (currentEraCols != nullptr &&
                std::find(currentEraCols->begin(), currentEraCols->end(), columnIndex) !=
                    currentEraCols->end()) {
                table->setBackground(skinStrings.getUiBackground(
                    "TechPickerScreen/Background",
                    std::nullopt,
                    components::extensions::darken(queuedTechColor_, 0.5f)));
            }

            if (tech == nullptr) {
                techTable_->add(table).fill();
            } else {
                auto techButton =
                    std::make_shared<TechButton>(tech->name, civTech_, false, &techIconsIndex);
                table->add(techButton);
                techNameToButton_[tech->name] = techButton;

                components::input::onClick(*techButton, [this, tech]() {
                    selectTechnology(tech, false, false);
                });
                components::input::onRightClick(*techButton, [this, tech]() {
                    selectTechnology(tech, true, false);
                });
                components::input::onDoubleClick(*techButton, models::UncivSound::Paper, [this]() {
                    tryExit();
                });

                techTable_->add(table).fillX();
            }
        }
    }
}

void TechPickerScreen::setButtonsInfo() {
    for (const auto& [techName, techButton] : techNameToButton_) {
        const bool isResearched = civTech_.isResearched(techName);
        const bool isFirstQueued =
            !tempTechsToResearch_.empty() && tempTechsToResearch_.front() == techName;
        const bool isQueued = std::find(tempTechsToResearch_.begin(),
                                        tempTechsToResearch_.end(),
                                        techName) != tempTechsToResearch_.end();

        gdx::Color buttonColor;
        if (isResearched && techName != Constants::futureTech) {
            buttonColor = researchedTechColor_;
        } else if (isResearched) {
            buttonColor = researchedFutureTechColor_;
        } else if (isFirstQueued && !freeTechPick_) {
            // If picking a free tech, show the current tech like other researchables so choices are obvious.
            buttonColor = currentTechColor_;
        } else if (researchableTechs_.contains(techName)) {
            buttonColor = researchableTechColor_;
        } else if (isQueued) {
            buttonColor = queuedTechColor_;
        } else {
            buttonColor = images::ImageGetter::charcoal().cpy();
        }
        techButton->setButtonColor(buttonColor);

        if (isResearched && techName != Constants::futureTech) {
            techButton->text->setColor(components::extensions::colorFromRGB(154, 98, 16));
        }

        if (!isResearched || techName == Constants::futureTech) {
            const auto turnsIt = turnsToTech_.find(techName);
            const std::string turnsStr = turnsIt != turnsToTech_.end() ? turnsIt->second : "";
            techButton->turns->setText(
                turnsStr + models::translations::tr(components::fonts::Fonts::turnStr));
        }

        techButton->text->setText(models::translations::tr(techName, true));
    }

    addConnectingLines();
    addOrderIndicators();
}

void TechPickerScreen::addConnectingLines() {
    // Pack required so button positions are computed and stageToLocalCoordinates is accurate.
    techTable_->pack();
    scrollPane->updateVisualScroll();

    lines_->clearChildren();

    for (const auto& eraLabel : eraLabels_) {
        if (!eraLabel) {
            continue;
        }
        gdx::Vector2 coords(0.0f, 0.0f);
        coords = eraLabel->localToStageCoordinates(coords);
        coords = techTable_->stageToLocalCoordinates(coords);

        auto line = images::ImageGetter::getLine(
            coords.x - 1.0f, coords.y, coords.x - 1.0f, coords.y - 1000.0f, 1.0f);
        gdx::Color lineColor = gdx::Color::GRAY.cpy();
        lineColor.a = 0.6f;
        line->setColor(lineColor);
        lines_->addActor(line);
        line->toBack();
    }

    for (const auto& [techKey, techPtr] : ruleset_.technologies) {
        (void)techKey;
        if (!techPtr) {
            continue;
        }
        const auto& tech = *techPtr;
        const auto techBtnIt = techNameToButton_.find(tech.name);
        if (techBtnIt == techNameToButton_.end()) {
            popups::ToastPopup::create(
                std::string("Tech ") + tech.name +
                    " appears to be missing - perhaps two techs have the same row & column",
                *this);
            continue;
        }
        const auto& techButton = techBtnIt->second;

        for (const auto& prerequisite : tech.prerequisites) {
            const auto prereqBtnIt = techNameToButton_.find(prerequisite);
            if (prereqBtnIt == techNameToButton_.end()) {
                popups::ToastPopup::create(
                    std::string("Tech ") + prerequisite + ". prerequisite of " + tech.name +
                        ", appears to be missing - perhaps two techs have the same row & column",
                    *this);
                continue;
            }
            const auto& prerequisiteButton = prereqBtnIt->second;

            gdx::Vector2 techButtonCoords(0.0f, techButton->getHeight() / 2.0f);
            techButtonCoords = techButton->localToStageCoordinates(techButtonCoords);
            techButtonCoords = techTable_->stageToLocalCoordinates(techButtonCoords);

            gdx::Vector2 prerequisiteCoords(prerequisiteButton->getWidth(),
                                            prerequisiteButton->getHeight() / 2.0f);
            prerequisiteCoords = prerequisiteButton->localToStageCoordinates(prerequisiteCoords);
            prerequisiteCoords = techTable_->stageToLocalCoordinates(prerequisiteCoords);

            const bool isQueued = std::find(tempTechsToResearch_.begin(),
                                            tempTechsToResearch_.end(),
                                            tech.name) != tempTechsToResearch_.end();

            gdx::Color lineColor;
            if (civTech_.isResearched(tech.name) && !tech.isContinuallyResearchable()) {
                lineColor = gdx::Color::WHITE.cpy();
            } else if (civTech_.isResearched(prerequisite)) {
                lineColor = researchableTechColor_;
            } else if (isQueued) {
                lineColor = currentTechColor_;
            } else {
                lineColor = gdx::Color::WHITE.cpy();
            }

            const float lineSize =
                (isQueued && !civTech_.isResearched(prerequisite)) ? 4.0f : 2.0f;

            if (techButtonCoords.y != prerequisiteCoords.y) {
                const float r = 6.0f;

                const float deltaX = techButtonCoords.x - prerequisiteCoords.x;
                const float deltaY = techButtonCoords.y - prerequisiteCoords.y;
                const float halfLength = deltaX / 2.0f;

                auto line = images::ImageGetter::getWhiteDot();
                line->setWidth(halfLength - r - lineSize / 2.0f);
                line->setHeight(lineSize);
                line->setX(prerequisiteCoords.x);
                line->setY(prerequisiteCoords.y - lineSize / 2.0f);

                auto line1 = images::ImageGetter::getWhiteDot();
                line1->setWidth(halfLength - r - lineSize / 2.0f);
                line1->setHeight(lineSize);
                line1->setX(techButtonCoords.x - line1->getWidth());
                line1->setY(techButtonCoords.y - lineSize / 2.0f);

                auto line2 = images::ImageGetter::getWhiteDot();
                line2->setWidth(lineSize);
                line2->setHeight(std::abs(deltaY) - 2.0f * r - lineSize);
                line2->setX(techButtonCoords.x - halfLength - lineSize / 2.0f);
                line2->setY(techButtonCoords.y +
                            (deltaY > 0.0f ? (-line2->getHeight() - r - lineSize / 2.0f)
                                           : (r + lineSize / 2.0f)));

                std::shared_ptr<gdx::Image> line3;
                std::shared_ptr<gdx::Image> line4;

                if (deltaY < 0.0f) {
                    // Upper-left to lower-right corner bevels
                    line3 = images::ImageGetter::getLine(
                        line2->getX() + lineSize / 2.0f + 0.3f,
                        line2->getY() + line2->getHeight() - lineSize / 2.0f,
                        line->getX() + line->getWidth() - lineSize / 2.0f,
                        line->getY() + lineSize / 2.0f + 0.3f,
                        lineSize);
                    line4 = images::ImageGetter::getLine(
                        line2->getX() + lineSize / 2.0f - 0.3f,
                        line2->getY() + lineSize / 2.0f,
                        line1->getX() + lineSize / 2.0f,
                        line1->getY() + lineSize / 2.0f - 0.3f,
                        lineSize);
                } else {
                    // Lower-left to upper-right corner bevels
                    line3 = images::ImageGetter::getLine(
                        line2->getX() + lineSize / 2.0f + 0.3f,
                        line2->getY() + lineSize / 2.0f,
                        line->getX() + line->getWidth() - lineSize / 2.0f,
                        line->getY() + lineSize / 2.0f - 0.3f,
                        lineSize);
                    line4 = images::ImageGetter::getLine(
                        line2->getX() + lineSize / 2.0f - 0.3f,
                        line2->getY() + line2->getHeight() - lineSize / 2.0f,
                        line1->getX() + lineSize / 2.0f,
                        line1->getY() + lineSize / 2.0f + 0.3f,
                        lineSize);
                }

                line->setColor(lineColor);
                line1->setColor(lineColor);
                line2->setColor(lineColor);
                line3->setColor(lineColor);
                line4->setColor(lineColor);

                lines_->addActor(line);
                lines_->addActor(line1);
                lines_->addActor(line2);
                lines_->addActor(line3);
                lines_->addActor(line4);
            } else {
                auto line = images::ImageGetter::getWhiteDot();
                line->setWidth(techButtonCoords.x - prerequisiteCoords.x);
                line->setHeight(lineSize);
                line->setX(prerequisiteCoords.x);
                line->setY(prerequisiteCoords.y - lineSize / 2.0f);
                line->setColor(lineColor);

                lines_->addActor(line);
            }
        }
    }

    const gdx::Color whiteCopy = gdx::Color::WHITE.cpy();
    std::vector<std::shared_ptr<gdx::Actor>> frontLines;
    for (const auto& child : lines_->getChildren()) {
        if (child && child->getColor() == currentTechColor_ && child->getColor() != whiteCopy) {
            frontLines.push_back(child);
        }
    }
    for (const auto& child : frontLines) {
        child->toFront();
    }

    lines_->setSize(techTable_->getWidth(), techTable_->getHeight());
}

void TechPickerScreen::addOrderIndicators() {
    orderIndicators_->clearChildren();
    for (const auto& [techName, techButton] : techNameToButton_) {
        gdx::Vector2 techButtonCoords(0.0f, techButton->getHeight() / 2.0f);
        techButtonCoords = techButton->localToStageCoordinates(techButtonCoords);
        techButtonCoords = techTable_->stageToLocalCoordinates(techButtonCoords);

        const auto it =
            std::find(tempTechsToResearch_.begin(), tempTechsToResearch_.end(), techName);
        if (it != tempTechsToResearch_.end() && tempTechsToResearch_.size() > 1) {
            const int index = static_cast<int>(it - tempTechsToResearch_.begin()) + 1;
            auto indexLabel = components::extensions::toLabel(
                models::translations::tr(index), gdx::Color::WHITE, 18);
            indexLabel->setAlignment(gdx::Align::center);

            auto innerCircle = components::extensions::surroundWithCircle(
                indexLabel, 28.0f, true, skinStrings.skinConfig.baseColor);
            auto orderIndicator =
                components::extensions::surroundWithCircle(innerCircle, 30.0f, false);
            orderIndicator->setPosition(
                techButtonCoords.x - orderIndicator->getWidth(),
                techButtonCoords.y - orderIndicator->getHeight() / 2.0f);
            orderIndicators_->addActor(orderIndicator);
        }
    }
    orderIndicators_->toFront();
    orderIndicators_->setSize(techTable_->getWidth(), techTable_->getHeight());
}

void TechPickerScreen::selectTechnology(const models::ruleset::tech::Technology* tech,
                                        bool queue,
                                        bool center,
                                        bool switchFromWorldScreen) {
    const models::ruleset::tech::Technology* previousSelectedTech = selectedTech_;
    selectedTech_ = tech;
    descriptionLabel->setText(tech != nullptr ? tech->getDescription(civInfo) : "");

    if (!switchFromWorldScreen) {
        return;
    }

    if (tech == nullptr) {
        return;
    }

    if (center) {
        centerOnTechnology(*tech);
    }

    if (freeTechPick_) {
        selectTechnologyForFreeTech(*tech);
        setButtonsInfo();
        return;
    }

    if (civInfo.gameInfo != nullptr && civInfo.gameInfo->gameParameters.godMode &&
        !civInfo.tech.isResearched(tech->name) && selectedTech_ == previousSelectedTech) {
        civInfo.tech.addTechnology(tech->name);
    }

    if (civTech_.isResearched(tech->name) && !tech->isContinuallyResearchable()) {
        rightSideButton->setText(models::translations::tr("Pick a tech"));
        components::extensions::disable(*rightSideButton);
        setButtonsInfo();
        return;
    }

    if (!GUI::isAllowedChangeState()) {
        components::extensions::disable(*rightSideButton);
        return;
    }

    const auto pathToTech = civTech_.getRequiredTechsToDestination(*tech);
    for (const auto* requiredTech : pathToTech) {
        if (requiredTech == nullptr) {
            continue;
        }
        for (const auto& unique : requiredTech->uniqueObjects()) {
            const bool isUnavailable =
                (unique.type == models::ruleset::unique::UniqueType::OnlyAvailable &&
                 !unique.conditionalsApply(civInfo.state)) ||
                (unique.type == models::ruleset::unique::UniqueType::Unavailable &&
                 unique.conditionalsApply(civInfo.state));
            if (isUnavailable) {
                rightSideButton->setText(models::translations::tr(unique.getDisplayText()));
                components::extensions::disable(*rightSideButton);
                return;
            }
        }
    }

    if (queue) {
        for (const auto* pathTech : pathToTech) {
            if (pathTech == nullptr) {
                continue;
            }
            if (std::find(tempTechsToResearch_.begin(),
                          tempTechsToResearch_.end(),
                          pathTech->name) == tempTechsToResearch_.end()) {
                tempTechsToResearch_.push_back(pathTech->name);
            }
        }
    } else {
        tempTechsToResearch_.clear();
        tempTechsToResearch_.reserve(pathToTech.size());
        for (const auto* pathTech : pathToTech) {
            if (pathTech != nullptr) {
                tempTechsToResearch_.push_back(pathTech->name);
            }
        }
    }

    if (!tempTechsToResearch_.empty()) {
        const std::string label =
            models::translations::tr(std::string("Research [") + tempTechsToResearch_[0] + "]");
        const std::string techProgression = getTechProgressLabel(tempTechsToResearch_);
        pick(label + "\n" + techProgression);
    } else {
        rightSideButton->setText(models::translations::tr("Unavailable"));
        components::extensions::disable(*rightSideButton);
    }
    setButtonsInfo();
}

std::string TechPickerScreen::getTechProgressLabel(const std::vector<std::string>& techs) const {
    int progress = civTech_.getOverflowScience();
    int techCost = 0;
    for (const auto& techName : techs) {
        progress += civTech_.researchOfTech(techName);
        techCost += civInfo.tech.costOfTech(techName);
    }
    return std::string("(") + std::to_string(progress) + "/" + std::to_string(techCost) + ")";
}

void TechPickerScreen::centerOnTechnology(const models::ruleset::tech::Technology& tech) {
    const std::string techName = tech.name;
    utils::Concurrency::runOnGLThread([this, techName]() {
        const auto it = techNameToButton_.find(techName);
        if (it == techNameToButton_.end() || !it->second) {
            return;
        }
        gdx::Group* parent = it->second->getParent();
        if (parent != nullptr) {
            scrollPane->scrollTo(parent->getX(),
                                 parent->getY(),
                                 parent->getWidth(),
                                 parent->getHeight(),
                                 true,
                                 true);
            scrollPane->updateVisualScroll();
        }
    });
}

void TechPickerScreen::selectTechnologyForFreeTech(const models::ruleset::tech::Technology& tech) {
    if (researchableTechs_.contains(tech.name)) {
        const std::string label =
            models::translations::tr(std::string("Pick [") + tech.name + "] as free tech");
        const std::string techProgression = getTechProgressLabel({tech.name});
        pick(label + "\n" + techProgression);
    } else {
        rightSideButton->setText(models::translations::tr("Pick a free tech"));
        components::extensions::disable(*rightSideButton);
    }
}

void TechPickerScreen::registerRuntimeHooks() {
    basescreen::BaseScreen::registerRuntimeHooks();

    auto notifHooks = logic::civilization::NotificationAction::getRuntimeHooks();
    if (!notifHooks.openTechPicker) {
        notifHooks.openTechPicker = [](worldscreen::WorldScreen& worldScreen,
                                       const std::string& techName) {
            auto guiHooks = GUI::getRuntimeHooks();
            if (!guiHooks.getWorldScreenSelectedCiv) {
                return;
            }
            logic::civilization::Civilization* selectedCiv =
                guiHooks.getWorldScreenSelectedCiv(worldScreen);
            if (selectedCiv == nullptr || selectedCiv->gameInfo == nullptr) {
                return;
            }
            const models::ruleset::tech::Technology* tech = nullptr;
            if (const auto* techPtr = selectedCiv->gameInfo->ruleset.technologies.getPtr(techName);
                techPtr != nullptr && *techPtr) {
                tech = techPtr->get();
            }
            GUI::pushScreen([selectedCiv, tech]() -> std::shared_ptr<basescreen::BaseScreen> {
                return std::make_shared<TechPickerScreen>(*selectedCiv, tech);
            });
        };
        logic::civilization::NotificationAction::setRuntimeHooks(std::move(notifHooks));
    }
}

} // namespace unciv::ui::screens::pickerscreens
