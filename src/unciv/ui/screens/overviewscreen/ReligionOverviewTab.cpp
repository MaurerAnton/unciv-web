#include "unciv/ui/screens/overviewscreen/ReligionOverviewTab.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

// ============================================================================
// ReligionOverviewTab::ReligionTabPersistableData
// ============================================================================

ReligionOverviewTab::ReligionTabPersistableData::ReligionTabPersistableData(
    std::optional<std::string> selectedReligionVal)
    : selectedReligion(std::move(selectedReligionVal)) {}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
ReligionOverviewTab::ReligionTabPersistableData::clone() const {
    return std::make_shared<ReligionTabPersistableData>(selectedReligion);
}

// ============================================================================
// ReligionOverviewTab
// ============================================================================

ReligionOverviewTab::ReligionOverviewTab(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)
    : EmpireOverviewTab(std::move(viewingPlayerArg), overviewScreenRef),
      civStatsTable_(std::make_shared<gdx::Table>()),
      religionButtons_(std::make_shared<gdx::Table>()),
      religionButtonLabel_(
          components::extensions::toLabel("Click an icon to see the stats of this religion")),
      statsTable_(std::make_shared<gdx::Table>()),
      beliefsTable_(std::make_shared<gdx::Table>()),
      headerTable_(std::make_shared<gdx::Table>()) {
    if (auto typed = std::dynamic_pointer_cast<ReligionTabPersistableData>(persistedData)) {
        religionPersistableData = std::move(typed);
    } else {
        religionPersistableData = std::make_shared<ReligionTabPersistableData>();
    }
    persistableData = religionPersistableData;

    civStatsTable_->defaults().left().pad(5.0f);
    addCivSpecificStats(*civStatsTable_);

    headerTable_->defaults().pad(5.0f);
    headerTable_->align(gdx::Align::top);
    headerTable_->add(civStatsTable_).row();
    headerTable_->add(religionButtons_).row();
    headerTable_->add(religionButtonLabel_);
    components::extensions::addSeparator(*headerTable_);

    defaults().pad(5.0f);
    align(gdx::Align::top);
    loadReligionButtons();

    statsTable_->defaults().left().pad(5.0f);
    beliefsTable_->defaults().padBottom(20.0f);
    loadReligion(religionPersistableData->selectedReligion);
    add(statsTable_).row();
    add(beliefsTable_).pad(20.0f);
}

std::shared_ptr<gdx::Actor> ReligionOverviewTab::getFixedContent() {
    return headerTable_;
}

void ReligionOverviewTab::addCivSpecificStats(gdx::Table& targetTable) {
    const float stageThird =
        overviewScreen.stage ? overviewScreen.stage->getWidth() / 3.0f : 0.0f;
    const float labelPref = religionButtonLabel_ ? religionButtonLabel_->getPrefWidth() : 0.0f;
    const float minWidth = (labelPref > stageThird) ? labelPref : stageThird;

    const auto& viewerCiv = viewingPlayer.getCiv();
    const auto& manager = viewerCiv.religionManager;
    const std::string headerText =
        viewerCiv.shouldHideCivCount()
            ? std::string("Religions to be founded: [?]")
            : ("Religions to be founded: [" +
               std::to_string(manager.remainingFoundableReligions()) + "]");

    components::widgets::ExpanderTab::Config cfg;
    cfg.title = headerText;
    cfg.fontSize = 18;
    cfg.headerPad = 5.0f;
    cfg.startsOutOpened = false;
    cfg.defaultPad = 0.0f;
    cfg.expanderWidth = minWidth;
    cfg.onChange = [this]() { overviewScreen.resizePage(*this); };
    cfg.initContent = [&manager](gdx::Table& innerTable) {
        innerTable.defaults().padTop(10.0f);
        for (const auto& [text, num] : manager.remainingFoundableReligionsBreakdown()) {
            innerTable.add(components::extensions::toLabel(text));
            innerTable.add(components::extensions::toLabel(
                               models::translations::tr(num),
                               gdx::Color::WHITE,
                               Constants::defaultFontSize,
                               gdx::Align::right))
                .right()
                .row();
        }
    };

    auto religionCountExpander =
        std::make_shared<components::widgets::ExpanderTab>(std::move(cfg));
    targetTable.add(std::move(religionCountExpander)).colspan(2).growX().row();

    if (manager.canGenerateProphet(true)) {
        const auto* prophetUnit = manager.getGreatProphetEquivalent();
        const std::string prophetName = prophetUnit != nullptr ? prophetUnit->name : std::string();
        targetTable.add(components::extensions::toLabel(
            models::translations::fillPlaceholders(
                "Minimal Faith required for\nthe next [great prophet equivalent]:", prophetName)));
        targetTable.add(components::extensions::toLabel(manager.faithForNextGreatProphet() + 1))
            .right()
            .row();
    }

    targetTable.add(components::extensions::toLabel("Religious status:")).left();
    targetTable.add(components::extensions::toLabel(
                        logic::civilization::managers::ReligionStateUtil::toString(
                            manager.religionState())))
        .right()
        .row();
}

void ReligionOverviewTab::loadReligionButtons() {
    religionButtons_->clearChildren();

    std::vector<const models::Religion*> existingReligions;
    for (const auto& civPtr : getGameInfo().civilizations) {
        if (civPtr && civPtr->religionManager.religion != nullptr) {
            existingReligions.push_back(civPtr->religionManager.religion);
        }
    }
    std::stable_sort(existingReligions.begin(), existingReligions.end(),
                     [](const models::Religion* lhs, const models::Religion* rhs) {
                         return lhs->foundingTurn < rhs->foundingTurn;
                     });

    const auto& viewerCiv = viewingPlayer.getCiv();
    for (const models::Religion* religion : existingReligions) {
        if (religion == nullptr) {
            continue;
        }
        std::shared_ptr<gdx::Actor> image;
        if (religion->isPantheon()) {
            const auto* founder = religion->foundingCivPtr();
            if (founder != nullptr && (viewerCiv.knows(*founder) || &viewerCiv == founder)) {
                image = images::ImageGetter::getNationPortrait(founder->nation(), 60.0f);
            } else {
                image = images::ImageGetter::getRandomNationPortrait(60.0f);
            }
        } else {
            image = images::ImageGetter::getReligionPortrait(religion->getIconName(), 60.0f);
        }

        auto button = std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle);
        button->add(std::move(image));
        button->pack();

        const std::string religionName = religion->name;
        components::input::onClick(*button, [this, religionName]() {
            religionPersistableData->selectedReligion = religionName;
            loadReligionButtons();
            loadReligion(religionPersistableData->selectedReligion);
        });

        if (religionPersistableData->selectedReligion.has_value() &&
            *religionPersistableData->selectedReligion == religion->name) {
            components::extensions::disable(*button);
        }

        religionButtons_->add(std::move(button)).pad(5.0f);
    }
}

std::optional<float> ReligionOverviewTab::select(const std::string& selection) {
    religionPersistableData->selectedReligion = selection;
    loadReligionButtons(); // Highlight the selected religion icon
    loadReligion(religionPersistableData->selectedReligion);
    return std::nullopt;
}

void ReligionOverviewTab::loadReligion(const std::optional<std::string>& religionName) {
    if (!religionName.has_value()) {
        return;
    }
    const models::Religion* religion = getGameInfo().religions.getPtr(*religionName);
    if (religion == nullptr) {
        return;
    }
    loadReligion(*religion);
}

void ReligionOverviewTab::loadReligion(const models::Religion& religion) {
    statsTable_->clearChildren();
    beliefsTable_->clearChildren();

    religionButtonLabel_->setText(models::translations::tr(religion.getReligionDisplayName()));
    components::extensions::setFontSize(*religionButtonLabel_, Constants::headingFontSize);
    religionButtonLabel_->setColor(gdx::Color::CORAL);

    for (const models::ruleset::Belief* belief : religion.getAllBeliefsOrdered()) {
        if (belief != nullptr) {
            beliefsTable_->add(createBeliefDescription(*belief)).row();
        }
    }

    const auto& viewerCiv = viewingPlayer.getCiv();
    const auto* founder = religion.foundingCivPtr();

    statsTable_->add(components::extensions::toLabel(
        religion.isPantheon() ? "Pantheon Name:" : "Religion Name:"));
    statsTable_->add(components::extensions::toLabel(religion.getReligionDisplayName()))
        .right()
        .row();

    statsTable_->add(components::extensions::toLabel("Founding Civ:"));
    const std::string foundingCivName =
        (founder != nullptr && (viewerCiv.knows(*founder) || &viewerCiv == founder))
            ? religion.foundingCivName()
            : std::string(Constants::unknownNationName);
    statsTable_->add(components::extensions::toLabel(foundingCivName)).right().row();

    if (religion.isMajorReligion()) {
        const logic::city::City* holyCity = nullptr;
        for (const logic::city::City* city : getGameInfo().getCities()) {
            if (city != nullptr && city->isHolyCityOf(std::string_view(religion.name))) {
                holyCity = city;
                break;
            }
        }
        if (holyCity != nullptr) {
            statsTable_->add(components::extensions::toLabel("Holy City:"));
            const std::string cityName =
                viewerCiv.hasExplored(holyCity->getCenterTile())
                    ? holyCity->name
                    : std::string(Constants::unknownNationName);
            statsTable_->add(components::extensions::toLabel(
                                 cityName,
                                 gdx::Color::WHITE,
                                 Constants::defaultFontSize,
                                 gdx::Align::left,
                                 true))
                .right()
                .row();
        }
    }

    if (founder != nullptr) {
        const auto& manager = founder->religionManager;
        statsTable_->add(components::extensions::toLabel("Cities following this religion:"));
        statsTable_->add(components::extensions::toLabel(manager.numberOfCitiesFollowingThisReligion()))
            .right()
            .row();
        statsTable_->add(components::extensions::toLabel("Followers of this religion:"));
        statsTable_->add(components::extensions::toLabel(
                             manager.numberOfFollowersFollowingThisReligion("in all cities")))
            .right()
            .row();
    }

    const float statsW = statsTable_->getPrefWidth();
    const float beliefsW = beliefsTable_->getPrefWidth();
    const float minWidth = ((statsW > beliefsW) ? statsW : beliefsW) + 5.0f;

    statsTable_->setWidth(minWidth);
    for (const auto& cell : beliefsTable_->getCells()) {
        if (cell) {
            cell->minWidth(minWidth);
        }
    }

    // If wider than the container, center our ScrollPane horizontally.
    if (auto* scroll = dynamic_cast<gdx::ScrollPane*>(getParent())) {
        scroll->layout();
        scroll->setScrollX(scroll->getMaxX() / 2.0f);
        scroll->updateVisualScroll();
    }
}

std::shared_ptr<gdx::Table> ReligionOverviewTab::createBeliefDescription(
    const models::ruleset::Belief& belief) {
    const std::vector<nlohmann::json> rawLines = belief.getCivilopediaTextLines(true);
    std::vector<civilopediascreen::FormattedLine> lines;
    lines.reserve(rawLines.size());
    for (const nlohmann::json& rawLine : rawLines) {
        lines.push_back(civilopediascreen::FormattedLine::fromJson(rawLine));
    }

    auto rendered = civilopediascreen::MarkupRenderer::render(
        lines,
        0.0f,
        civilopediascreen::MarkupRenderer::defaultPadding,
        civilopediascreen::FormattedLine::IconDisplay::All,
        [this](const std::string& link) { overviewScreen.openCivilopedia(link); });
    if (rendered) {
        rendered->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
            "OverviewScreen/ReligionOverviewTab/BeliefDescription",
            std::nullopt,
            basescreen::BaseScreen::skinStrings.skinConfig.baseColor));
    }
    return rendered;
}

} // namespace unciv::ui::screens::overviewscreen
