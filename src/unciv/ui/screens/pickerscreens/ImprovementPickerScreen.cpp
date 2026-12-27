#include "unciv/ui/screens/pickerscreens/ImprovementPickerScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/ActivationTypes.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PickerPane.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

namespace {

std::string resolveLastTerrainName(const view::TileView& tile) {
    const auto terrains = tile.getAllTerrains();
    if (!terrains.empty() && terrains.back() != nullptr) {
        return terrains.back()->name;
    }
    return tile.baseTerrain();
}

} // namespace

// ============================================================================
// ImprovementPickerScreen::ProblemReport
// ============================================================================

void ImprovementPickerScreen::ProblemReport::addProposedSolution(
    std::string text,
    std::optional<std::string> link) {
    const std::pair<std::string, std::optional<std::string>> entry{
        std::move(text), std::move(link)};
    if (std::find(proposedSolutions.begin(), proposedSolutions.end(), entry) ==
        proposedSolutions.end()) {
        proposedSolutions.push_back(entry);
    }
}

// ============================================================================
// ImprovementPickerScreen
// ============================================================================

bool ImprovementPickerScreen::canReport(
    const gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem>& problems) {
    for (const auto problem : problems) {
        if (!logic::map::tile::ImprovementBuildingProblemUtil::reportable(problem)) {
            return false;
        }
    }
    return true;
}

bool ImprovementPickerScreen::canReport(
    const std::vector<logic::map::tile::ImprovementBuildingProblem>& problems) {
    for (const auto problem : problems) {
        if (!logic::map::tile::ImprovementBuildingProblemUtil::reportable(problem)) {
            return false;
        }
    }
    return true;
}

ImprovementPickerScreen::ImprovementPickerScreen(view::TileView tile,
                                                 view::MapUnitView unit,
                                                 std::function<void()> onAccept)
    : PickerScreen(),
      tile_(std::move(tile)),
      unit_(std::move(unit)),
      onAccept_(std::move(onAccept)),
      ruleset_(tile_.getRuleset()),
      currentPlayerCiv_(unit_.civ()),
      tileMarkedForCreatesOneImprovement_(tile_.isMarkedForCreatesOneImprovement()),
      lastTerrainName_(resolveLastTerrainName(tile_)),
      canRemoveLastTerrain_(
          ruleset_.tileImprovements.contains(std::string(Constants::remove) + lastTerrainName_)),
      maxErasForward_(
          ruleset_.modOptions.constants.maxImprovementTechErasForward < 0
              ? (std::numeric_limits<int>::max)()
              : ruleset_.modOptions.constants.maxImprovementTechErasForward) {
    setDefaultCloseAction();

    rightSideButton->setText(models::translations::tr("Pick improvement"));
    components::input::onClick(*rightSideButton, [this]() {
        accept(selectedImprovement_);
    });

    components::input::onActivation(*descriptionLabel, [this]() {
        const std::string link =
            selectedImprovement_ != nullptr ? selectedImprovement_->makeLink() : std::string();
        openCivilopedia(link);
    });
    components::input::keyShortcuts(*descriptionLabel).add(
        components::input::KeyboardBinding::Civilopedia);

    auto regularImprovements = std::make_shared<gdx::Table>();
    regularImprovements->defaults().pad(5.0f);

    for (const auto& [improvementName, improvement] : ruleset_.tileImprovements) {
        (void)improvementName;
        // canBuildImprovement() would allow e.g. great improvements thus we need to exclude them - except cancel
        if (improvement.turnsToBuild == -1 &&
            improvement.name != Constants::cancelImprovementOrder) {
            continue;
        }
        // Also checked by canImprovementBeBuiltHere, but after more expensive tests.
        if (tile_.improvement().has_value() && improvement.name == *tile_.improvement()) {
            continue;
        }
        if (!unit_.canBuildImprovement(improvement)) {
            continue;
        }
        const auto problemReport = getProblemReport(improvement);
        if (!problemReport.has_value()) {
            continue;
        }
        addImprovementRow(*regularImprovements, improvement, *problemReport);
    }

    auto ownerTable = std::make_shared<gdx::Table>();
    view::ForeignCivView* const owner = tile_.getOwner();
    if (owner == nullptr) {
        ownerTable->add(components::extensions::toLabel("Unowned tile")).pad(10.0f);
    } else if (owner->isOwnedByViewer()) {
        const auto cityOpt = tile_.getCity();
        const std::string cityName = cityOpt.has_value() ? cityOpt->name() : std::string();
        auto button = components::extensions::toTextButton(cityName, std::nullopt, true);
        components::input::onClick(*button, [this]() {
            const auto currentCity = tile_.getCity();
            if (!currentCity.has_value()) {
                return;
            }
            auto cityViewOpt = currentCity->tryGetCityView();
            if (!cityViewOpt.has_value()) {
                return;
            }
            view::TileView tileCopy = tile_;
            view::CityView cityViewCopy = std::move(*cityViewOpt);
            getGame().pushScreen(
                [cityViewCopy, tileCopy]() {
                    return std::make_shared<cityscreen::CityScreen>(
                        cityViewCopy, nullptr, tileCopy);
                });
        });
        auto label = components::extensions::toLabel(
            std::string("Tile owned by [") + owner->civName() + "] (You)");
        const std::string nationLink = owner->getNation().makeLink();
        components::input::onClick(*label, [this, nationLink]() {
            openCivilopedia(nationLink);
        });
        ownerTable->add(std::move(label));
        ownerTable->add(std::move(button)).padLeft(20.0f);
        // The button causes the label to have ample padding; unglue the button from the window border a little.
        ownerTable->pad(2.5f, 0.0f, 0.0f, 0.0f);
    } else {
        const auto cityOpt = tile_.getCity();
        const std::string cityName = cityOpt.has_value() ? cityOpt->name() : std::string();
        auto label = components::extensions::toLabel(
            std::string("Tile owned by [") + owner->civName() + "] - [" + cityName + "]");
        const std::string nationLink = owner->getNation().makeLink();
        components::input::onClick(*label, [this, nationLink]() {
            openCivilopedia(nationLink);
        });
        ownerTable->add(std::move(label)).pad(10.0f);
    }

    topTable->add(std::move(ownerTable));
    topTable->row();
    topTable->add(std::move(regularImprovements));
}

int ImprovementPickerScreen::getRequiredTechColumn(
    const models::ruleset::tile::TileImprovement& improvement) const {
    if (!improvement.techRequired.has_value()) {
        return -1;
    }
    const auto* techPtr = ruleset_.technologies.getPtr(*improvement.techRequired);
    if (techPtr == nullptr || *techPtr == nullptr || (*techPtr)->column == nullptr) {
        return -1;
    }
    return (*techPtr)->column->columnNumber;
}

void ImprovementPickerScreen::accept(
    const models::ruleset::tile::TileImprovement* improvement,
    const models::ruleset::tile::TileImprovement* secondImprovement) {
    if (improvement == nullptr || tileMarkedForCreatesOneImprovement_) {
        return;
    }
    if (improvement->name == Constants::cancelImprovementOrder) {
        unit_.tryStopWorkingOnImprovement();
        // No onAccept() - Worker can stay selected.
    } else {
        const auto inProgress = tile_.improvementInProgress();
        if (!inProgress.has_value() || *inProgress != improvement->name) {
            unit_.tryStartWorkingOnImprovement(*improvement, secondImprovement);
        }
        unit_.tryResetAction(); // Wake up the worker if it's sleeping.
        if (onAccept_) {
            onAccept_();
        }
    }
    getGame().popScreen();
}

void ImprovementPickerScreen::addImprovementRow(
    gdx::Table& targetTable,
    const models::ruleset::tile::TileImprovement& improvement,
    const ProblemReport& problemReport) {
    auto image = images::ImageGetter::getImprovementPortrait(improvement.name, 30.0f);

    // Allow multiple key mappings to technologically supersede each other.
    std::optional<char> shortcutKey = improvement.shortcutKey;
    if (shortcutKey.has_value()) {
        const int techLevel = getRequiredTechColumn(improvement);
        bool isSuperseded = false;
        for (const auto& [otherName, other] : ruleset_.tileImprovements) {
            (void)otherName;
            // *other* improvements with the same shortcutKey
            if (other.shortcutKey != improvement.shortcutKey || &other == &improvement) {
                continue;
            }
            // Civ can build it (checks tech researched)
            if (!tile_.getImprovementBuildingProblems(other, unit_).empty()) {
                continue;
            }
            // Technologically more advanced, or same tech with alphabetically earlier name
            // (tie-breaking prevents two improvements at the same tech level both registering
            // the same shortcut key, which would trigger accept() twice and cause a spurious
            // "exit game?" dialog).
            const int otherTechLevel = getRequiredTechColumn(other);
            if (otherTechLevel > techLevel ||
                (otherTechLevel == techLevel && other.name < improvement.name)) {
                isSuperseded = true;
                break;
            }
        }
        if (isSuperseded) {
            shortcutKey = std::nullopt;
        }
    }

    std::string labelText = models::translations::tr(improvement.name, true);
    const auto inProgress = tile_.improvementInProgress();
    const int turnsToBuild =
        (inProgress.has_value() && *inProgress == improvement.name)
            ? tile_.turnsToImprovement()
            : unit_.getTurnsToBuild(improvement);

    if (turnsToBuild > 0) {
        labelText += std::string(" - ") + std::to_string(turnsToBuild) +
                     components::fonts::Fonts::turnStr;
    }

    const models::ruleset::tile::TileResource* tileResource =
        tile_.getViewableResource(&currentPlayerCiv_);
    const bool provideResource =
        tileResource != nullptr && tileResource->isImprovedBy(improvement.name);
    if (provideResource) {
        labelText += std::string("\n") +
                     models::translations::tr(std::string("Provides [") + tileResource->name + "]");
    }

    const bool removeImprovement =
        !improvement.isRoad() &&
        !gdx::str::startsWith(improvement.name, Constants::remove) &&
        improvement.name != Constants::cancelImprovementOrder;
    if (tile_.improvement().has_value() && removeImprovement) {
        labelText += std::string("\n") +
                     models::translations::tr(std::string("Replaces [") + *tile_.improvement() + "]");
    }

    auto statIcons = getStatIconsTable(provideResource, removeImprovement);

    // Get benefits of the new improvement.
    models::stats::Stats stats =
        tile_.getStatDiffForAlternative(std::nullopt, false, &improvement);

    // Add per-turn maintenance costs as negative stats.
    stats.add(tile_.getImprovementMaintenance(improvement, currentPlayerCiv_));

    // Warn when the current improvement will increase a stat for the tile,
    // but the tile is outside of the range (> 3 tiles from any city center) that can be
    // worked by a city's population.
    if (tile_.owningCity().has_value() &&
        !improvement.isRoad() &&
        stats.max() > 0.0f &&
        !gdx::str::startsWith(improvement.name, Constants::remove)) {
        bool inCityWorkRange = false;
        const auto nearbyTiles =
            tile_.getExploredTilesInDistance(ruleset_.modOptions.constants.cityWorkRange);
        for (const view::TileView& nearby : nearbyTiles) {
            if (nearby.isCityCenter()) {
                const auto nearbyCity = nearby.getCity();
                if (nearbyCity.has_value() && nearbyCity->isOwnedByViewer()) {
                    inCityWorkRange = true;
                    break;
                }
            }
        }
        if (!inCityWorkRange) {
            labelText += std::string("\n") + models::translations::tr("Not in city work range");
        }
    }

    auto statsTable = getStatsTable(stats);
    statIcons->add(std::move(statsTable)).padLeft(13.0f);

    targetTable.add(std::move(statIcons)).align(gdx::Align::right);

    auto improvementButton = PickerPane::getPickerOptionButton(std::move(image), labelText);
    const models::ruleset::tile::TileImprovement* improvementPtr = &improvement;

    // This is onClick without ActivationTypes::Keystroke equivalence - keys should select *and* close.
    components::input::onActivation(
        *improvementButton,
        components::input::ActivationTypes::Tap,
        models::UncivSound::Click,
        true,
        true,
        Constants::DEFAULT_HALF_TAP_SQUARE_SIZE,
        [this, improvementPtr]() {
            setDescription(*improvementPtr, gdx::Color::WHITE);
            pick(models::translations::tr(improvementPtr->name));
        });

    if (inProgress.has_value() && improvement.name == *inProgress) {
        improvementButton->setColor(gdx::Color::GREEN);
    } else if (problemReport.isQueueable()) {
        // #a0ffa0 - brightened GREEN
        improvementButton->setColor(0.625f, 1.0f, 0.625f, 1.0f);
    }

    if (!problemReport.isEmpty() || tileMarkedForCreatesOneImprovement_) {
        components::extensions::disable(*improvementButton);
        // Backhanded trick: allow access to information on a disabled improvement.
        // isDisabled still prevents the Button class from firing its event, while our own
        // ClickListener bypasses that and is fired directly from Actor code.
        improvementButton->setTouchable(gdx::Touchable::enabled);
        improvementButton->addListener(std::make_shared<gdx::ClickListener>(
            [this, improvementPtr]() {
                setDescription(*improvementPtr, gdx::Color::LIGHT_GRAY);
                components::extensions::disable(*rightSideButton);
            }));
    } else {
        components::input::onDoubleClick(*improvementButton, [this, improvementPtr]() {
            accept(improvementPtr);
        });
        if (shortcutKey.has_value()) {
            // Shortcut keys trigger what onDoubleClick does, not equivalent to single click.
            components::input::keyShortcuts(*improvementButton).add(
                *shortcutKey, [this, improvementPtr]() { accept(improvementPtr); });
            components::addTooltip(*improvementButton, *shortcutKey);
            shortcutKey = std::nullopt; // So the explanation actor doesn't bind it again.
        }
    }

    targetTable.add(std::move(improvementButton));
    std::shared_ptr<gdx::Actor> explanation =
        getExplanationActor(improvement, problemReport, shortcutKey);
    targetTable.add(std::move(explanation)).padLeft(10.0f);
    targetTable.row();
}

void ImprovementPickerScreen::setDescription(
    const models::ruleset::tile::TileImprovement& improvement,
    const gdx::Color& color) {
    selectedImprovement_ = &improvement;
    descriptionLabel->setText(improvement.getDescription(ruleset_));
    descriptionLabel->setColor(color);
}

std::shared_ptr<gdx::Table> ImprovementPickerScreen::getStatIconsTable(
    bool provideResource,
    bool removeImprovement) {
    auto statIcons = std::make_shared<gdx::Table>();

    // Icon for adding the resource by improvement.
    if (provideResource && tile_.resource().has_value()) {
        const std::string& resourceName = *tile_.resource();
        auto resourceIcon = images::ImageGetter::getResourcePortrait(resourceName, 30.0f);
        if (const auto* resourceObj = ruleset_.tileResources.getPtr(resourceName)) {
            const std::string link = resourceObj->makeLink();
            if (!link.empty()) {
                components::input::onClick(*resourceIcon, [this, link]() {
                    openCivilopedia(link);
                });
            }
        }
        statIcons->add(std::move(resourceIcon)).pad(3.0f);
    }

    // Icon for removing the resource by replacing improvement.
    const models::ruleset::tile::TileResource* resource =
        tile_.getViewableResource(&currentPlayerCiv_);
    if (removeImprovement && tile_.improvement().has_value() && tile_.resource().has_value() &&
        resource != nullptr && resource->isImprovedBy(*tile_.improvement())) {
        auto resourceIcon = images::ImageGetter::getResourcePortrait(*tile_.resource(), 30.0f);
        statIcons->add(images::ImageGetter::getCrossedImage(std::move(resourceIcon), 30.0f));
    }

    return statIcons;
}

std::shared_ptr<gdx::Table> ImprovementPickerScreen::getStatsTable(
    const models::stats::Stats& stats) {
    auto statsTable = std::make_shared<gdx::Table>();
    for (const auto& [key, value] : stats) {
        const float statValue = static_cast<float>(std::lround(value * 10.0f)) * 0.1f;
        if (statValue == 0.0f) {
            continue;
        }

        statsTable->add(images::ImageGetter::getStatIcon(models::stats::statName(key)))
            .size(20.0f)
            .padRight(3.0f);

        auto valueLabel = components::extensions::toLabel(models::translations::tr(statValue));
        valueLabel->setColor(statValue < 0.0f ? gdx::Color::RED : gdx::Color::WHITE);

        statsTable->add(std::move(valueLabel)).padRight(13.0f);
    }
    return statsTable;
}

std::optional<ImprovementPickerScreen::ProblemReport> ImprovementPickerScreen::getProblemReport(
    const models::ruleset::tile::TileImprovement& improvement) const {
    return getProblemReport(improvement, canRemoveLastTerrain_);
}

std::optional<ImprovementPickerScreen::ProblemReport> ImprovementPickerScreen::getProblemReport(
    const models::ruleset::tile::TileImprovement& improvement,
    bool mayRemoveLastTerrain) const {
    using Problem = logic::map::tile::ImprovementBuildingProblem;

    ProblemReport report;
    auto unbuildableBecause = tile_.getImprovementBuildingProblems(improvement, unit_);
    if (!canReport(unbuildableBecause) && mayRemoveLastTerrain) {
        // Try after pretending to have removed the top terrain layer.
        unbuildableBecause = tile_.getImprovementBuildingProblems(improvement, unit_, true);
        if (!canReport(unbuildableBecause)) {
            return std::nullopt;
        }
        report.suggestRemoval = true;
    }
    if (!canReport(unbuildableBecause)) {
        return std::nullopt;
    }

    if (report.suggestRemoval) {
        const std::string removalName = std::string(Constants::remove) + lastTerrainName_;
        report.removalImprovement = ruleset_.tileImprovements.getPtr(removalName);
        if (report.removalImprovement != nullptr) {
            // Check for removals that need a tech that's not yet researched.
            const auto cannotRemoveReport = getProblemReport(*report.removalImprovement, false);
            if (cannotRemoveReport.has_value()) {
                for (const auto& solution : cannotRemoveReport->proposedSolutions) {
                    report.addProposedSolution(solution.first, solution.second);
                }
            }
            report.addProposedSolution(
                std::string(Constants::remove) + "[" + lastTerrainName_ + "] first",
                report.removalImprovement->makeLink());
        }
    }

    if (unbuildableBecause.contains(Problem::MissingTech)) {
        const int maxEraNumber =
            (maxErasForward_ == (std::numeric_limits<int>::max)())
                ? (std::numeric_limits<int>::max)()
                : currentPlayerCiv_.getEra().eraNumber;
        for (const models::ruleset::tech::Technology* tech :
             improvement.requiredTechnologies(ruleset_)) {
            if (tech == nullptr) {
                continue;
            }
            const models::ruleset::tech::Era* techEra = tech->era(ruleset_);
            if (techEra == nullptr) {
                continue;
            }
            if (currentPlayerCiv_.isResearched(tech->name)) {
                continue;
            }
            if (techEra->eraNumber > maxEraNumber) {
                return std::nullopt;
            }
            report.addProposedSolution(
                std::string("Research [") + tech->name + "] first", tech->makeLink());
        }
    }

    if (unbuildableBecause.contains(Problem::NotJustOutsideBorders)) {
        report.addProposedSolution("Have this tile close to your borders", std::nullopt);
    }
    if (unbuildableBecause.contains(Problem::OutsideBorders)) {
        report.addProposedSolution("Have this tile inside your empire", std::nullopt);
    }
    if (unbuildableBecause.contains(Problem::MissingResources)) {
        auto proposeMissingResource = [&](const std::string& resourceName, int amount) {
            if (currentPlayerCiv_.getResourceAmount(resourceName) >= amount) {
                return;
            }
            std::optional<std::string> link;
            if (const auto* res = ruleset_.tileResources.getPtr(resourceName)) {
                link = res->makeLink();
            }
            report.addProposedSolution(
                std::string("Acquire more [") + resourceName + "]", std::move(link));
        };
        for (const models::ruleset::unique::Unique* unique :
             improvement.getMatchingUniques(models::ruleset::unique::UniqueType::ConsumesResources)) {
            if (unique != nullptr && unique->params.size() >= 2) {
                const int amount = gdx::str::toIntOrNull(unique->params[0]).value_or(0);
                proposeMissingResource(unique->params[1], amount);
            }
        }
        const auto stockpiled = unit_.getStockpiledResourceRequirements(improvement);
        for (const auto& [resourceName, amount] : stockpiled) {
            proposeMissingResource(resourceName, amount);
        }
    }

    return report;
}

std::shared_ptr<gdx::Actor> ImprovementPickerScreen::getExplanationActor(
    const models::ruleset::tile::TileImprovement& improvement,
    const ProblemReport& report,
    std::optional<char> shortcutKey) {
    auto getPickNowButton = [shortcutKey](std::function<void()> action) {
        std::optional<gdx::TextButton::TextButtonStyle> style = components::SmallButtonStyle();
        auto btn = components::extensions::toTextButton("Pick now!", style);
        components::input::onActivation(*btn, std::move(action));
        if (shortcutKey.has_value()) {
            components::input::keyShortcuts(*btn).add(*shortcutKey);
            components::addTooltip(*btn, *shortcutKey);
        }
        return btn;
    };

    const models::ruleset::tile::TileImprovement* improvementPtr = &improvement;

    if (report.isEmpty()) {
        const auto inProgress = tile_.improvementInProgress();
        if (inProgress.has_value() && *inProgress == improvement.name) {
            return components::extensions::toLabel("Current construction");
        }
        if (tileMarkedForCreatesOneImprovement_) {
            return nullptr;
        }
        return getPickNowButton([this, improvementPtr]() { accept(improvementPtr); });
    }

    auto explanationTable = std::make_shared<gdx::Table>();
    explanationTable->defaults().center();
    for (const auto& [text, link] : report.proposedSolutions) {
        auto label = components::extensions::toLabel(text);
        if (link.has_value() && !link->empty()) {
            const std::string targetLink = *link;
            components::input::onClick(*label, [this, targetLink]() {
                openCivilopedia(targetLink);
            });
        }
        explanationTable->add(std::move(label)).padBottom(5.0f).row();
    }
    if (report.isQueueable()) {
        const models::ruleset::tile::TileImprovement* removalPtr = report.removalImprovement;
        explanationTable
            ->add(getPickNowButton([this, removalPtr, improvementPtr]() {
                accept(removalPtr, improvementPtr);
            }))
            .padTop(5.0f);
    }
    return explanationTable;
}

} // namespace unciv::ui::screens::pickerscreens
