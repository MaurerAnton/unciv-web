#include "unciv/ui/screens/overviewscreen/InternationalProjectsOverviewTab.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/InternationalProject.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ShadowedLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

bool hasAvailableInternationalProjects(const view::CivView& viewingPlayer) {
    const logic::civilization::Civilization& civ = viewingPlayer.getCiv();
    if (civ.gameInfo == nullptr) {
        return false;
    }
    for (const auto& [projectName, project] : civ.gameInfo->internationalProjects) {
        (void)projectName;
        if (project.isInternationalProjectAvailable(civ)) {
            return true;
        }
    }
    return false;
}

InternationalProjectsOverviewTab::InternationalProjectsOverviewTab(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef)
    : EmpireOverviewTab(std::move(viewingPlayerArg), overviewScreenRef),
      headerTable_(std::make_shared<gdx::Table>()),
      projectsTable_(std::make_shared<gdx::Table>()) {
    headerTable_->defaults().pad(5.0f);
    headerTable_->align(gdx::Align::top);
    headerTable_->add(components::extensions::toLabel(
                          "International Projects", gdx::Color::WHITE, Constants::headingFontSize))
        .row();
    components::extensions::addSeparator(*headerTable_);

    projectsTable_->defaults().pad(15.0f).align(gdx::Align::center);

    defaults().pad(5.0f);
    align(gdx::Align::top);
    add(projectsTable_).growX();
    updateProjectsTable();
}

std::shared_ptr<gdx::Actor> InternationalProjectsOverviewTab::getFixedContent() {
    return headerTable_;
}

void InternationalProjectsOverviewTab::updateProjectsTable() {
    projectsTable_->clearChildren();

    std::vector<const models::InternationalProject*> projects;
    const logic::civilization::Civilization& viewerCiv = viewingPlayer.getCiv();
    for (const auto& [projectName, project] : getGameInfo().internationalProjects) {
        (void)projectName;
        if (project.isInternationalProjectAvailable(viewerCiv)) {
            projects.push_back(&project);
        }
    }

    if (projects.empty()) {
        projectsTable_->add(components::extensions::toLabel("No international projects in this game."))
            .row();
    } else {
        const auto& buildings = viewingPlayer.ruleset().buildings;
        for (const models::InternationalProject* project : projects) {
            const models::ruleset::Building* building = buildings.getPtr(project->name);
            projectsTable_->add(createProjectTable(*project, building))
                .growX()
                .maxWidth(750.0f)
                .row();
        }
    }
}

std::shared_ptr<gdx::Table> InternationalProjectsOverviewTab::createProjectTable(
    const models::InternationalProject& project,
    const models::ruleset::Building* building) {
    auto projectTable = std::make_shared<gdx::Table>();
    projectTable->defaults().pad(12.0f);

    // Header row: Name + Status
    auto headerRow = std::make_shared<gdx::Table>();

    auto nameLabel = components::extensions::toLabel(
        project.name, gdx::Color::WHITE, Constants::headingFontSize);
    const std::string link =
        building != nullptr ? building->makeLink() : ("Building/" + project.name);
    components::input::onClick(*nameLabel, [this, link]() {
        overviewScreen.openCivilopedia(link);
    });
    headerRow->add(std::move(nameLabel)).expandX().left();

    const bool constructed = project.isConstructed();
    const std::string statusText = constructed ? "Completed" : "In Progress";
    auto statusLabel =
        components::extensions::toLabel(statusText, constructed ? gdx::Color::LIME : gdx::Color::YELLOW);
    headerRow->add(std::move(statusLabel)).right();

    components::extensions::addSeparator(*headerRow, gdx::Color::WHITE, 0, 2.0f);

    projectTable->add(std::move(headerRow)).growX().row();

    // Contributions breakdown with individual bar charts and notches
    projectTable->add(createContributionsTable(project, building))
        .growX()
        .padBottom(10.0f)
        .row();

    components::extensions::addSeparator(*projectTable, std::nullopt, 0, 2.0f);

    // Rewards / Effects
    if (building != nullptr && !building->uniqueObjects().empty()) {
        projectTable->add(createRewardsTable(*building)).growX().row();
    }

    return projectTable;
}

std::vector<float> InternationalProjectsOverviewTab::extractContributionGoals(
    const models::ruleset::Building& building) const {
    std::vector<float> goals;
    const auto& viewerState = viewingPlayer.getCiv().state;
    for (const models::ruleset::unique::Unique& unique : building.uniqueObjects()) {
        for (const models::ruleset::unique::Unique& conditional : unique.modifiers) {
            if (conditional.type !=
                models::ruleset::unique::UniqueType::ConditionalInternationalProjectContributionAbove) {
                continue;
            }
            if (conditional.params.empty()) {
                continue;
            }
            const std::optional<int> amount =
                models::ruleset::unique::CountablesUtil::getCountableAmount(
                    conditional.params.front(), viewerState);
            if (!amount.has_value()) {
                continue;
            }
            const float pct = std::clamp(static_cast<float>(*amount), 0.0f, 100.0f);
            goals.push_back(pct);
        }
    }
    return goals;
}

void InternationalProjectsOverviewTab::addContributionRow(
    gdx::Table& table,
    const std::string& labelName,
    int amount,
    const gdx::Color& color,
    int totalCost,
    const std::vector<float>& goals,
    const gdx::Color& labelColor,
    bool withNotches) {
    auto label = components::extensions::toLabel(
        labelName, labelColor, Constants::defaultFontSize, gdx::Align::left, true);

    auto civRow = std::make_shared<gdx::Table>();
    civRow->defaults().padRight(15.0f).align(gdx::Align::left);
    civRow->add(std::move(label)).width(160.0f).left();

    const float ratio =
        totalCost > 0 ? static_cast<float>(amount) / static_cast<float>(totalCost) : 0.0f;
    const float percentage = (ratio < 1.0f) ? ratio : 1.0f;
    const float barWidth = 320.0f;
    const float barHeight = 30.0f;
    auto progressBar =
        std::make_shared<images::ImageGetter::ProgressBar>(barWidth, barHeight, false);
    gdx::Color bgColor = images::ImageGetter::charcoal().cpy();
    bgColor.a = 0.9f;
    progressBar->setBackground(bgColor);
    progressBar->setProgress(color, percentage);

    auto shadowedLabel = std::make_shared<components::widgets::ShadowedLabel>(
        std::to_string(amount) + " / " + std::to_string(totalCost));
    progressBar->addActor(shadowedLabel);
    components::extensions::center(*shadowedLabel, *progressBar);
    shadowedLabel->toFront();

    // Add notches for contribution goals
    if (withNotches) {
        for (float goalPercent : goals) {
            auto notch = images::ImageGetter::getWhiteDot();
            notch->setColor(gdx::Color::GRAY);
            const float notchWidth = 4.0f;
            const float notchHeight = 8.0f;
            notch->setSize(notchWidth, notchHeight);
            const float notchX = (goalPercent / 100.0f) * barWidth - notchWidth / 2.0f;
            notch->setPosition(notchX, barHeight - notchHeight / 2.0f);
            progressBar->addActor(std::move(notch));
        }
    }

    civRow->add(std::move(progressBar)).left().row();
    table.add(std::move(civRow)).growX().left().row();
}

std::shared_ptr<gdx::Table> InternationalProjectsOverviewTab::createContributionsTable(
    const models::InternationalProject& project,
    const models::ruleset::Building* building) {
    auto contributionsTable = std::make_shared<gdx::Table>();
    contributionsTable->defaults().pad(6.0f).align(gdx::Align::left);

    const int totalCost = project.getCost();
    const std::vector<float> goals =
        building != nullptr ? extractContributionGoals(*building) : std::vector<float>{};

    std::vector<std::pair<std::string, int>> sortedContributions;
    sortedContributions.reserve(project.contributions.size());
    for (const auto& [civKey, amount] : project.contributions) {
        sortedContributions.emplace_back(civKey, amount);
    }
    std::stable_sort(sortedContributions.begin(), sortedContributions.end(),
                     [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });

    if (!project.isConstructed()) {
        std::vector<std::pair<std::string, int>> ownOnly;
        for (const auto& entry : sortedContributions) {
            if (entry.first == viewingPlayer.civID()) {
                ownOnly.push_back(entry);
            }
        }
        sortedContributions = std::move(ownOnly);
    }

    const auto& allCivs = getGameInfo().civilizations;
    for (const auto& [civName, amount] : sortedContributions) {
        const logic::civilization::Civilization* matchedCiv = nullptr;
        for (const auto& civPtr : allCivs) {
            if (civPtr && civPtr->civName == civName) {
                matchedCiv = civPtr.get();
                break;
            }
        }
        const gdx::Color civColor =
            matchedCiv != nullptr ? matchedCiv->nation().getOuterColor().toColor()
                                  : gdx::Color::WHITE;
        const std::string displayName = models::translations::tr(civName);
        addContributionRow(
            *contributionsTable, displayName, amount, civColor, totalCost, goals);
    }

    const int totalContributions = project.getTotalContributions();
    addContributionRow(*contributionsTable,
                       models::translations::tr("Total"),
                       totalContributions,
                       gdx::Color::WHITE,
                       totalCost,
                       goals,
                       gdx::Color::WHITE,
                       false);

    return contributionsTable;
}

std::shared_ptr<gdx::Table> InternationalProjectsOverviewTab::createRewardsTable(
    const models::ruleset::Building& building) {
    auto uniquesTable = std::make_shared<gdx::Table>();
    uniquesTable->defaults().pad(3.0f).align(gdx::Align::left);
    uniquesTable->add(components::extensions::toLabel("Rewards / Effects:", gdx::Color::LIGHT_GRAY))
        .row();
    for (const models::ruleset::unique::Unique& unique : building.uniqueObjects()) {
        // U+2022 BULLET in UTF-8.
        uniquesTable->add(components::extensions::toLabel("\xE2\x80\xA2 " + unique.text))
            .left()
            .row();
    }
    return uniquesTable;
}

} // namespace unciv::ui::screens::overviewscreen
