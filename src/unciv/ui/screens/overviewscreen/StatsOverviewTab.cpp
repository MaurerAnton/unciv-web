#include "unciv/ui/screens/overviewscreen/StatsOverviewTab.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::mutex& statsTabHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

StatsOverviewTab::RuntimeHooks& statsTabHooksSlot() {
    static StatsOverviewTab::RuntimeHooks hooks;
    return hooks;
}

int roundToInt(float value) {
    return static_cast<int>(std::floor(value + 0.5f));
}

bool isAllowedChangeStateSafe() {
    if (!GUI::isWorldLoaded()) {
        return true;
    }
    try {
        return GUI::isAllowedChangeState();
    } catch (const std::exception&) {
        return true;
    }
}

std::shared_ptr<gdx::Table> renderUniqueLinesFallback(
    const std::vector<models::ruleset::unique::Unique>& uniques,
    float labelWidth) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(2.5f).align(gdx::Align::left);
    for (const auto& unique : uniques) {
        auto label = components::extensions::toLabel(
            unique.getDisplayText(),
            gdx::Color::WHITE,
            Constants::defaultFontSize,
            gdx::Align::left);
        label->setWrap(true);
        if (labelWidth > 0.0f) {
            table->add(std::move(label)).width(labelWidth).align(gdx::Align::left).row();
        } else {
            table->add(std::move(label)).align(gdx::Align::left).row();
        }
    }
    return table;
}

} // namespace

void StatsOverviewTab::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(statsTabHooksMutex());
    statsTabHooksSlot() = std::move(hooks);
}

StatsOverviewTab::RuntimeHooks StatsOverviewTab::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(statsTabHooksMutex());
    return statsTabHooksSlot();
}

void StatsOverviewTab::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(statsTabHooksMutex());
    statsTabHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// StatsOverviewTab::UnhappinessTable
// ============================================================================

StatsOverviewTab::UnhappinessTable::UnhappinessTable(StatsOverviewTab& owner)
    : gdx::Table(), owner_(owner) {
    defaults().pad(5.0f);

    const std::array<models::ruleset::unique::UniqueType, 3> conditionalTypes = {
        models::ruleset::unique::UniqueType::ConditionalWhenAboveAmountStatResource,
        models::ruleset::unique::UniqueType::ConditionalWhenBetweenStatResource,
        models::ruleset::unique::UniqueType::ConditionalWhenBelowAmountStatResource,
    };

    for (models::ruleset::unique::UniqueType conditionalType : conditionalTypes) {
        std::vector<const models::ruleset::unique::Unique*> matched;
        for (const auto* u : owner_.viewingPlayer.getMatchingUniques(conditionalType)) {
            if (u != nullptr && !u->params.empty() && u->params.back() == "Happiness") {
                matched.push_back(u);
            }
        }
        // Deterministic ordering independent of hash map iteration order
        std::stable_sort(
            matched.begin(),
            matched.end(),
            [](const models::ruleset::unique::Unique* lhs,
               const models::ruleset::unique::Unique* rhs) {
                if (!lhs->type.has_value() && !rhs->type.has_value()) {
                    return false;
                }
                if (!lhs->type.has_value()) {
                    return true;
                }
                if (!rhs->type.has_value()) {
                    return false;
                }
                return static_cast<int>(*lhs->type) < static_cast<int>(*rhs->type);
            });

        for (const auto* u : matched) {
            if (u->isHiddenToUsers()) {
                continue;
            }
            const bool alreadyPresent = std::any_of(
                uniques_.begin(), uniques_.end(),
                [u](const models::ruleset::unique::Unique& existing) { return existing == *u; });
            if (!alreadyPresent) {
                uniques_.push_back(*u);
            }
        }
    }

    show = !uniques_.empty();
}

void StatsOverviewTab::UnhappinessTable::update() {
    add(images::ImageGetter::getStatIcon("Malcontent"))
        .size(static_cast<float>(Constants::headingFontSize))
        .right()
        .padRight(1.0f);
    add(components::extensions::toLabel("Unhappiness", gdx::Color::WHITE,
                                        Constants::headingFontSize))
        .left();
    components::extensions::addSeparator(*this);

    const float gpWidth = owner_.greatPeopleTable_ ? owner_.greatPeopleTable_->getWidth() : 0.0f;
    const float labelWidth = (std::max)(owner_.resolveStageWidth() * 0.25f, gpWidth * 0.8f);
    const RuntimeHooks hooks = StatsOverviewTab::getRuntimeHooks();
    std::shared_ptr<gdx::Table> rendered =
        hooks.renderUniqueLines ? hooks.renderUniqueLines(uniques_, labelWidth)
                                : renderUniqueLinesFallback(uniques_, labelWidth);
    add(std::move(rendered)).colspan(2);
}

// ============================================================================
// StatsOverviewTab
// ============================================================================

StatsOverviewTab::StatsOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerView)),
      overviewScreen(screen),
      gameInfo(viewingPlayer.getCiv().gameInfo),
      persistableData(std::make_shared<models::metadata::OverviewTabPersistableData>()),
      happinessTable_(std::make_shared<gdx::Table>()),
      goldAndSliderTable_(std::make_shared<gdx::Table>()),
      goldTable_(std::make_shared<gdx::Table>()),
      scienceTable_(std::make_shared<gdx::Table>()),
      cultureTable_(std::make_shared<gdx::Table>()),
      faithTable_(std::make_shared<gdx::Table>()),
      greatPeopleTable_(std::make_shared<gdx::Table>()),
      scoreTable_(std::make_shared<gdx::Table>()),
      isReligionEnabled_(viewingPlayer.isReligionEnabled()) {
    unhappinessTable_ = std::make_shared<UnhappinessTable>(*this);

    constexpr float tablePadding = 30.0f; // Padding around each of the stat tables
    defaults().pad(tablePadding).top();

    happinessTable_->defaults().pad(5.0f);
    goldTable_->defaults().pad(5.0f);
    scienceTable_->defaults().pad(5.0f);
    cultureTable_->defaults().pad(5.0f);
    faithTable_->defaults().pad(5.0f);
    greatPeopleTable_->defaults().pad(5.0f);
    scoreTable_->defaults().pad(5.0f);
    unhappinessTable_->update();

    goldAndSliderTable_->add(goldTable_).row();
    if (viewingPlayer.ruleset().modOptions.hasUnique(
            models::ruleset::unique::UniqueType::ConvertGoldToScience)) {
        addGoldSlider(*goldAndSliderTable_);
    }

    update();

    std::vector<std::shared_ptr<gdx::Table>> allStatTables;
    allStatTables.push_back(happinessTable_);
    if (unhappinessTable_->show) {
        allStatTables.push_back(unhappinessTable_);
    }
    allStatTables.push_back(goldAndSliderTable_);
    allStatTables.push_back(scienceTable_);
    allStatTables.push_back(cultureTable_);
    if (isReligionEnabled_) {
        allStatTables.push_back(faithTable_);
    }
    allStatTables.push_back(greatPeopleTable_);
    allStatTables.push_back(scoreTable_);

    const float stageWidth = resolveStageWidth();
    int optimumColumns = 1;
    for (int numColumns = static_cast<int>(allStatTables.size()); numColumns >= 1; --numColumns) {
        std::vector<float> colMaxWidths(static_cast<std::size_t>(numColumns), 0.0f);
        std::vector<bool> colHasEntries(static_cast<std::size_t>(numColumns), false);
        for (std::size_t idx = 0; idx < allStatTables.size(); ++idx) {
            const std::size_t col = idx % static_cast<std::size_t>(numColumns);
            const float w = allStatTables[idx]->getPrefWidth() + tablePadding * 2.0f;
            if (!colHasEntries[col] || w > colMaxWidths[col]) {
                colMaxWidths[col] = w;
                colHasEntries[col] = true;
            }
        }
        float totalWidth = 0.0f;
        for (std::size_t col = 0; col < colMaxWidths.size(); ++col) {
            if (colHasEntries[col]) {
                totalWidth += colMaxWidths[col];
            }
        }
        if (totalWidth < stageWidth) {
            optimumColumns = numColumns;
            break;
        }
    }

    for (std::size_t idx = 0; idx < allStatTables.size(); ++idx) {
        if (idx % static_cast<std::size_t>(optimumColumns) == 0) {
            row();
        }
        add(allStatTables[idx]);
    }
}

void StatsOverviewTab::activated(int index,
                                 const std::string& caption,
                                 components::widgets::TabbedPager& /*pager*/) {
    if (UncivGame* game = resolveGame()) {
        game->settings.addCompletedTutorialTask("See your stats breakdown");
    }

    if (caption.empty()) {
        return; // Called from EmpireOverviewScreen.resume()
    }
    const auto& categories = models::metadata::allOverviewCategories();
    if (index < 0 || static_cast<std::size_t>(index) >= categories.size()) {
        return;
    }
    const auto category = categories[static_cast<std::size_t>(index)];
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setPersistStateLast && overviewScreen != nullptr) {
        hooks.setPersistStateLast(*overviewScreen, category);
    } else if (UncivGame* game = resolveGame()) {
        game->settings.overview.last = category;
    }
}

std::optional<float> StatsOverviewTab::select(const std::string& /*selection*/) {
    return std::nullopt;
}

float StatsOverviewTab::resolveStageWidth() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage && overviewScreen != nullptr) {
        if (gdx::Stage* st = hooks.getStage(*overviewScreen)) {
            return st->getWidth();
        }
    }
    if (gdx::Stage* st = getStage()) {
        return st->getWidth();
    }
    return 1280.0f;
}

UncivGame* StatsOverviewTab::resolveGame() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGame && overviewScreen != nullptr) {
        if (UncivGame* g = hooks.getGame(*overviewScreen)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

void StatsOverviewTab::update() {
    const models::stats::StatMap statMap = viewingPlayer.getStatMapForNextTurn();
    updateHappinessTable();
    updateStatTable(*goldTable_, models::stats::Stat::Gold, statMap);
    updateStatTable(*scienceTable_, models::stats::Stat::Science, statMap);
    updateStatTable(*cultureTable_, models::stats::Stat::Culture, statMap);
    if (isReligionEnabled_) {
        updateStatTable(*faithTable_, models::stats::Stat::Faith, statMap);
    }
    updateGreatPeopleTable();
    updateScoreTable();
}

void StatsOverviewTab::addHeading(gdx::Table& table, const std::string& label) {
    table.clearChildren();
    table.clearListeners();
    table.add(components::extensions::toLabel(label, gdx::Color::WHITE, Constants::headingFontSize))
        .colspan(2)
        .row();
    components::extensions::addSeparator(table);
}

void StatsOverviewTab::addLabeledValue(gdx::Table& table, const std::string& label, float value) {
    const int roundedValue = roundToInt(value);
    if (roundedValue == 0) {
        return;
    }
    table.add(components::extensions::toLabel(label, gdx::Color::WHITE, Constants::defaultFontSize,
                                              gdx::Align::left, /*hideIcons=*/true))
        .left();
    table.add(components::extensions::toLabel(roundedValue)).right().row();
}

void StatsOverviewTab::addTotal(gdx::Table& table, float value) {
    table.add(components::extensions::toLabel("Total")).left();
    table.add(components::extensions::toLabel(roundToInt(value))).right();
    table.pack();
}

void StatsOverviewTab::updateHappinessTable() {
    addHeading(*happinessTable_, "Happiness");
    const auto happinessBreakdown = viewingPlayer.getHappinessBreakdown();
    float sum = 0.0f;
    for (const auto& [key, value] : happinessBreakdown) {
        addLabeledValue(*happinessTable_, key, value);
        sum += value;
    }
    addTotal(*happinessTable_, sum);
}

void StatsOverviewTab::updateStatTable(gdx::Table& table,
                                       models::stats::Stat stat,
                                       const models::stats::StatMap& statMap) {
    addHeading(table, models::stats::StatUtil::name(stat));
    float total = 0.0f;
    for (const auto& [source, stats] : statMap) {
        const float value = stats[stat];
        addLabeledValue(table, source, value);
        total += value;
    }
    addTotal(table, total);
}

void StatsOverviewTab::addGoldSlider(gdx::Table& targetTable) {
    components::extensions::addSeparator(targetTable);
    auto sliderTable = std::make_shared<gdx::Table>();
    sliderTable->add(components::extensions::toLabel("Convert gold to science")).row();

    auto slider = std::make_shared<components::widgets::UncivSlider>(
        0.0f,
        1.0f,
        0.1f,
        /*vertical=*/false,
        /*plusMinus=*/true,
        viewingPlayer.getGoldPercentConvertedToScience(),
        models::UncivSound::Slider,
        components::widgets::UncivSlider::TipType::Permanent,
        &components::widgets::UncivSlider::formatPercent,
        [this](float value) {
            viewingPlayer.trySetGoldPercentConvertedToScience(value);
            viewingPlayer.tryUpdateAllCityStats();
            update();
        });
    slider->setDisabled(!isAllowedChangeStateSafe());

    sliderTable->add(std::move(slider)).padTop(15.0f);
    targetTable.add(std::move(sliderTable)).colspan(2);
}

void StatsOverviewTab::updateGreatPeopleTable() {
    greatPeopleTable_->clearChildren();
    greatPeopleTable_->clearListeners();

    auto greatPeopleHeader = std::make_shared<gdx::Table>();
    auto greatPeopleIcon = images::ImageGetter::getStatIcon("Specialist");
    greatPeopleIcon->setColor(gdx::Color::ROYAL);
    greatPeopleHeader->add(std::move(greatPeopleIcon))
        .padRight(1.0f)
        .size(static_cast<float>(Constants::headingFontSize));
    greatPeopleHeader->add(components::extensions::toLabel("Great person points", gdx::Color::WHITE,
                                                           Constants::headingFontSize));
    greatPeopleTable_->add(std::move(greatPeopleHeader)).colspan(3).row();
    components::extensions::addSeparator(*greatPeopleTable_);

    greatPeopleTable_->add();
    greatPeopleTable_->add(components::extensions::toLabel("Current points"));
    greatPeopleTable_->add(components::extensions::toLabel("Points per turn")).row();

    const auto& greatPersonPoints = viewingPlayer.getGreatPersonPointsCounter();
    const auto greatPersonPointsPerTurn = viewingPlayer.getGreatPersonPointsForNextTurn();
    for (const auto& [greatPerson, points] : greatPersonPoints) {
        const int pointsToGreatPerson = viewingPlayer.getPointsRequiredForGreatPerson(greatPerson);
        greatPeopleTable_->add(components::extensions::toLabel(greatPerson)).left();
        greatPeopleTable_->add(components::extensions::toLabel(
            std::to_string(points) + "/" + std::to_string(pointsToGreatPerson)));
        greatPeopleTable_->add(components::extensions::toLabel(
                                   greatPersonPointsPerTurn.get(greatPerson)))
            .right()
            .row();
    }

    const auto& greatGeneralPoints = viewingPlayer.getGreatGeneralPointsCounter();
    const auto& pointsForNextGreatGeneral = viewingPlayer.getPointsForNextGreatGeneralCounter();
    for (const auto& [unit, points] : greatGeneralPoints) {
        const int pointsToGreatGeneral = pointsForNextGreatGeneral.get(unit);
        greatPeopleTable_->add(components::extensions::toLabel(unit)).left();
        greatPeopleTable_->add(components::extensions::toLabel(
                                   std::to_string(points) + "/" +
                                   std::to_string(pointsToGreatGeneral)))
            .row();
    }

    greatPeopleTable_->pack();
}

void StatsOverviewTab::updateScoreTable() {
    scoreTable_->clearChildren();
    scoreTable_->clearListeners();

    auto scoreHeader = std::make_shared<gdx::Table>();
    auto scoreIcon = images::ImageGetter::getImage("OtherIcons/Score");
    scoreIcon->setColor(gdx::Color::FIREBRICK);
    scoreHeader->add(std::move(scoreIcon))
        .padRight(1.0f)
        .size(static_cast<float>(Constants::headingFontSize));
    scoreHeader->add(components::extensions::toLabel("Score", gdx::Color::WHITE,
                                                     Constants::headingFontSize));
    scoreTable_->add(std::move(scoreHeader)).colspan(2).row();
    components::extensions::addSeparator(*scoreTable_);

    const auto scoreBreakdown = viewingPlayer.calculateScoreBreakdown();
    double sum = 0.0;
    for (const auto& [label, value] : scoreBreakdown) {
        addLabeledValue(*scoreTable_, label, static_cast<float>(value));
        sum += value;
    }
    addTotal(*scoreTable_, static_cast<float>(sum));
}

} // namespace unciv::ui::screens::overviewscreen
