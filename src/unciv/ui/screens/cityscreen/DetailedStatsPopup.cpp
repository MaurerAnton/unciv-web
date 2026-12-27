#include "unciv/ui/screens/cityscreen/DetailedStatsPopup.hpp"

#include "gdx/Input.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::cityscreen {

namespace {

std::mutex& detailedStatsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DetailedStatsPopup::RuntimeHooks& detailedStatsHooksSlot() {
    static DetailedStatsPopup::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage& fallbackDetailedStatsStage() {
    static gdx::Stage stage;
    return stage;
}

std::string repeatPrefix(const std::string& unit, int count) {
    if (count <= 0) {
        return {};
    }
    std::string out;
    out.reserve(unit.size() * static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        out += unit;
    }
    return out;
}

UncivGame* resolveGame(CityScreen& cityScreen, const DetailedStatsPopup::RuntimeHooks& hooks) {
    if (hooks.getGame) {
        if (UncivGame* game = hooks.getGame(cityScreen)) {
            return game;
        }
    }
    return UncivGame::currentOrNull();
}

} // namespace

void DetailedStatsPopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(detailedStatsHooksMutex());
    detailedStatsHooksSlot() = std::move(hooks);
}

DetailedStatsPopup::RuntimeHooks DetailedStatsPopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(detailedStatsHooksMutex());
    return detailedStatsHooksSlot();
}

void DetailedStatsPopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(detailedStatsHooksMutex());
    detailedStatsHooksSlot() = RuntimeHooks{};
}

gdx::Stage& DetailedStatsPopup::resolveStage(CityScreen& cityScreen) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage) {
        if (gdx::Stage* st = hooks.getStage(cityScreen)) {
            return *st;
        }
    }
    return fallbackDetailedStatsStage();
}

float DetailedStatsPopup::getColumnWidth(const gdx::Table& table, int column) {
    float width = 0.0f;
    int col = 0;
    for (const auto& cell : table.getCells()) {
        if (!cell) {
            continue;
        }
        const int span = (std::max)(1, cell->colspan_);
        float cellW = cell->width_.value_or(cell->actor ? cell->actor->getPrefWidth() : 0.0f);
        if (cell->minWidth_.has_value()) {
            cellW = (std::max)(cellW, *cell->minWidth_);
        }
        if (cell->maxWidth_.has_value()) {
            cellW = (std::min)(cellW, *cell->maxWidth_);
        }
        const float totalW = cellW + cell->padLeft_ + cell->padRight_;
        if (span == 1 && col == column) {
            width = (std::max)(width, totalW);
        }
        col += span;
        if (cell->endRow_) {
            col = 0;
        }
    }
    return width;
}

DetailedStatsPopup::DetailedStatsPopup(CityScreen& cityScreen)
    : Popup(resolveStage(cityScreen), Scrollability::None),
      cityScreen_(&cityScreen),
      headerTable_(std::make_shared<gdx::Table>()),
      totalTable_(std::make_shared<gdx::Table>()),
      colorTotal_(components::extensions::brighten(gdx::Color::BLUE, 0.5f)),
      colorSelector_(components::extensions::darken(gdx::Color::GREEN, 0.5f)) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (UncivGame* game = resolveGame(cityScreen, hooks)) {
        const std::string percentPattern = game->settings.getCurrentPercentPattern();
        percentFormatter_ = game->settings.getAndModifyCurrentNumberFormat(
            [&percentPattern](models::metadata::DecimalFormat& fmt) {
                fmt.applyPattern(percentPattern);
                fmt.positivePrefix = "+";
                fmt.multiplier = 1;
                fmt.maximumFractionDigits = 1;
            });
        decimalFormatter_ = game->settings.getAndModifyCurrentNumberFormat(
            [](models::metadata::DecimalFormat& fmt) {
                fmt.maximumFractionDigits = 1;
            });
    } else {
        const models::metadata::Locale defaultLocale = models::metadata::Locale::getDefault();
        percentFormatter_ = models::metadata::DecimalFormat::forLocale(defaultLocale);
        percentFormatter_.applyPattern(
            models::metadata::DecimalFormat::percentInstance(defaultLocale).toPattern());
        percentFormatter_.positivePrefix = "+";
        percentFormatter_.multiplier = 1;
        percentFormatter_.maximumFractionDigits = 1;

        decimalFormatter_ = models::metadata::DecimalFormat::forLocale(defaultLocale);
        decimalFormatter_.maximumFractionDigits = 1;
    }

    components::extensions::pad(headerTable_->defaults(), 3.0f, 0.0f);
    add(headerTable_).padBottom(0.0f).row();

    components::extensions::pad(totalTable_->defaults(), 3.0f, 0.0f);

    auto scrollPane = std::make_shared<components::widgets::AutoScrollPane>(totalTable_);
    scrollPane->setOverscroll(false, false);
    gdx::Cell& scrollPaneCell = add(scrollPane).padTop(0.0f);
    scrollPaneCell.maxHeight(stageToShowOn.getHeight() * 3.0f / 4.0f);

    row();
    addCloseButton(Constants::close,
                   std::optional<components::input::KeyCharAndCode>(
                       components::input::KeyCharAndCode::SPACE));
    update();

    showListeners.push_back([this]() {
        const RuntimeHooks currentHooks = getRuntimeHooks();
        if (currentHooks.setPauseFireworks && cityScreen_ != nullptr) {
            currentHooks.setPauseFireworks(*cityScreen_, true);
        }
    });
    closeListeners.push_back([this]() {
        const RuntimeHooks currentHooks = getRuntimeHooks();
        if (currentHooks.setPauseFireworks && cityScreen_ != nullptr) {
            currentHooks.setPauseFireworks(*cityScreen_, false);
        }
    });
}

void DetailedStatsPopup::update() {
    headerTable_->clearChildren();
    headerTable_->clearListeners();
    totalTable_->clearChildren();
    totalTable_->clearListeners();

    const RuntimeHooks hooks = getRuntimeHooks();
    const view::CityView* cityView =
        (hooks.getCityView && cityScreen_ != nullptr) ? hooks.getCityView(*cityScreen_) : nullptr;
    if (cityView == nullptr) {
        return;
    }

    const bool showFaith = cityView->viewingCiv().isReligionEnabled();

    std::vector<models::stats::Stat> stats;
    if (onlyWithStat_.has_value()) {
        stats.push_back(*onlyWithStat_);
    } else {
        for (models::stats::Stat s : models::stats::StatUtil::entries()) {
            if (!showFaith && s == models::stats::Stat::Faith) {
                continue;
            }
            stats.push_back(s);
        }
    }

    const int columnCount = static_cast<int>(stats.size()) + 1;
    const float statColMinWidth = onlyWithStat_.has_value() ? 150.0f : 110.0f;

    headerTable_->add(getToggleButton(isDetailed_)).minWidth(150.0f).grow();

    for (models::stats::Stat stat : stats) {
        auto label = components::extensions::toLabel(models::stats::StatUtil::name(stat));
        components::input::onClick(*label, [this, stat]() {
            onlyWithStat_ = onlyWithStat_.has_value()
                                ? std::nullopt
                                : std::optional<models::stats::Stat>(stat);
            update();
        });
        const std::optional<gdx::Color> highlight =
            (onlyWithStat_ == stat) ? std::optional<gdx::Color>(colorSelector_) : std::nullopt;
        headerTable_->add(wrapInTable(std::move(label), highlight))
            .minWidth(statColMinWidth)
            .grow();
    }
    headerTable_->row();
    components::extensions::addSeparator(*headerTable_).padBottom(2.0f);

    auto makeSectionHeader = [](const std::string& title) {
        auto lbl = components::extensions::toLabel(title);
        lbl->setAlignment(gdx::Align::center);
        return lbl;
    };

    totalTable_->add(makeSectionHeader("Base values")).colspan(columnCount).growX().row();
    components::extensions::addSeparator(*totalTable_, std::nullopt, columnCount).padTop(2.0f);
    traverseTree(*totalTable_, stats, cityView->getBaseStatTree(), /*mergeHappiness=*/true,
                 /*percentage=*/false);

    components::extensions::addSeparator(*totalTable_).padBottom(2.0f);
    totalTable_->add(makeSectionHeader("Bonuses")).colspan(columnCount).growX().row();
    components::extensions::addSeparator(*totalTable_).padTop(2.0f);
    traverseTree(*totalTable_, stats, cityView->getStatPercentBonusTree(), /*mergeHappiness=*/false,
                 /*percentage=*/true);

    components::extensions::addSeparator(*totalTable_).padBottom(2.0f);
    totalTable_->add(makeSectionHeader("Final")).colspan(columnCount).growX().row();
    components::extensions::addSeparator(*totalTable_).padTop(2.0f);

    std::map<models::stats::Stat, float> finalTotals;
    std::map<std::string, models::stats::Stats> sortedMap;
    for (const auto& [source, statVals] : cityView->getFinalStatList()) {
        sortedMap.emplace(source, statVals);
    }

    for (const auto& [key, value] : cityView->getHappinessList()) {
        auto it = sortedMap.find(key);
        if (it == sortedMap.end()) {
            models::stats::Stats::Values vals;
            vals.happiness = value;
            sortedMap.emplace(key, models::stats::Stats(vals));
        } else if (it->second[models::stats::Stat::Happiness] == 0.0f) {
            it->second[models::stats::Stat::Happiness] = value;
        }
    }

    for (const auto& [source, finalStats] : sortedMap) {
        if (finalStats.isEmpty()) {
            continue;
        }
        if (onlyWithStat_.has_value() && finalStats[*onlyWithStat_] == 0.0f) {
            continue;
        }

        auto label = components::extensions::toLabel(
            source, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true);
        label->setAlignment(gdx::Align::left);
        components::input::onClick(*label, [this, source]() {
            sourceHighlighted_ = (sourceHighlighted_ == source)
                                     ? std::nullopt
                                     : std::optional<std::string>(source);
            update();
        });

        const std::optional<gdx::Color> color =
            (sourceHighlighted_ == source) ? std::optional<gdx::Color>(colorSelector_)
                                           : std::nullopt;
        totalTable_->add(wrapInTable(std::move(label), color, gdx::Align::left)).grow();

        for (models::stats::Stat stat : stats) {
            const float value = finalStats[stat];
            std::shared_ptr<gdx::Label> cell =
                (value == 0.0f) ? components::extensions::toLabel("-") : toOneDecimalLabel(value);
            totalTable_->add(wrapInTable(std::move(cell), color)).grow();

            finalTotals[stat] += value;
        }
        totalTable_->row();
    }

    totalTable_->add(wrapInTable(components::extensions::toLabel("Total"), colorTotal_)).grow();
    for (models::stats::Stat stat : stats) {
        const auto it = finalTotals.find(stat);
        std::shared_ptr<gdx::Label> totalLabel =
            (it != finalTotals.end()) ? toOneDecimalLabel(it->second) : nullptr;
        totalTable_->add(wrapInTable(std::move(totalLabel), colorTotal_))
            .minWidth(statColMinWidth)
            .grow();
    }
    totalTable_->row();

    // Mini version of Scene2dExtensions::equalizeColumns - number columns work via statColMinWidth
    components::extensions::packIfNeeded(*headerTable_);
    components::extensions::packIfNeeded(*totalTable_);
    const float firstColumnWidth =
        (std::max)(getColumnWidth(*totalTable_, 0), getColumnWidth(*headerTable_, 0));
    if (!headerTable_->getCells().empty() && headerTable_->getCells().front()) {
        headerTable_->getCells().front()->minWidth(firstColumnWidth);
    }
    if (!totalTable_->getCells().empty() && totalTable_->getCells().front()) {
        totalTable_->getCells().front()->minWidth(firstColumnWidth);
    }
    headerTable_->invalidate();
    totalTable_->invalidate();
}

std::shared_ptr<gdx::Group> DetailedStatsPopup::getToggleButton(bool showDetails) {
    auto label = components::extensions::toLabel(showDetails ? "-" : "+");
    label->setAlignment(gdx::Align::center);
    auto innerCircle = components::extensions::surroundWithCircle(
        std::move(label), 25.0f, true, basescreen::BaseScreen::skinStrings.skinConfig.baseColor);
    auto button = components::extensions::surroundWithCircle(std::move(innerCircle), 27.0f, false);
    components::input::onActivation(
        *button, components::input::KeyboardBinding::ShowStatDetails, [this]() {
            isDetailed_ = !isDetailed_;
            update();
        });
    components::input::keyShortcuts(*button).add(gdx::Input::Keys::PLUS);
    return button;
}

void DetailedStatsPopup::traverseTree(gdx::Table& table,
                                      const std::vector<models::stats::Stat>& stats,
                                      const logic::city::StatTreeNode& statTreeNode,
                                      bool mergeHappiness,
                                      bool percentage,
                                      int indentation) {
    std::map<models::stats::Stat, float> total;
    std::map<std::string, logic::city::StatTreeNode> sortedMap;
    for (const auto& [childName, childNode] : statTreeNode.children) {
        sortedMap.emplace(childName, childNode);
    }

    if (mergeHappiness) {
        const RuntimeHooks hooks = getRuntimeHooks();
        const view::CityView* cityView =
            (hooks.getCityView && cityScreen_ != nullptr) ? hooks.getCityView(*cityScreen_) : nullptr;
        if (cityView != nullptr) {
            for (const auto& [key, value] : cityView->getHappinessList()) {
                auto it = sortedMap.find(key);
                if (it == sortedMap.end()) {
                    logic::city::StatTreeNode node;
                    node.setInnerStat(models::stats::Stat::Happiness, value);
                    sortedMap.emplace(key, std::move(node));
                } else if (it->second.totalStats().happiness == 0.0f) {
                    it->second.setInnerStat(models::stats::Stat::Happiness, value);
                }
            }
        }
    }

    for (const auto& [name, child] : sortedMap) {
        const std::string text =
            repeatPrefix("- ", indentation) + models::translations::tr(name);
        const models::stats::Stats childStats = child.totalStats();

        if (childStats.isEmpty()) {
            table.row();
            continue;
        }
        if (onlyWithStat_.has_value() && childStats[*onlyWithStat_] == 0.0f) {
            table.row();
            continue;
        }

        auto label = components::extensions::toLabel(
            text, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true);
        label->setAlignment(gdx::Align::left);
        components::input::onClick(*label, [this, text]() {
            sourceHighlighted_ = (sourceHighlighted_ == text)
                                     ? std::nullopt
                                     : std::optional<std::string>(text);
            update();
        });

        const std::optional<gdx::Color> color =
            (sourceHighlighted_ == text) ? std::optional<gdx::Color>(colorSelector_) : std::nullopt;

        table.add(wrapInTable(std::move(label), color, gdx::Align::left)).fill().left();

        for (models::stats::Stat stat : stats) {
            const float value = childStats[stat];
            std::shared_ptr<gdx::Label> cell;
            if (value == 0.0f) {
                cell = components::extensions::toLabel("-");
            } else if (percentage) {
                cell = toPercentLabel(value);
            } else {
                cell = toOneDecimalLabel(value);
            }

            table.add(wrapInTable(std::move(cell), color)).grow();

            if (indentation == 0) {
                total[stat] += value;
            }
        }

        table.row();
        if (isDetailed_) {
            traverseTree(table, stats, child, /*mergeHappiness=*/false, percentage,
                         indentation + 1);
        }
    }

    if (indentation == 0) {
        table.add(wrapInTable(components::extensions::toLabel("Total"), colorTotal_)).grow();
        for (models::stats::Stat stat : stats) {
            const auto it = total.find(stat);
            std::shared_ptr<gdx::Label> totalLbl;
            if (it != total.end()) {
                totalLbl = percentage ? toPercentLabel(it->second) : toOneDecimalLabel(it->second);
            }
            table.add(wrapInTable(std::move(totalLbl), colorTotal_)).grow();
        }
        table.row();
    }
}

std::shared_ptr<gdx::Table> DetailedStatsPopup::wrapInTable(
    std::shared_ptr<gdx::Label> label,
    const std::optional<gdx::Color>& color,
    int align) const {
    auto tbl = std::make_shared<gdx::Table>();
    if (label) {
        label->setAlignment(align);
    }
    if (color.has_value()) {
        tbl->setBackground(
            basescreen::BaseScreen::skinStrings.getUiBackground("General/Border", std::nullopt,
                                                                *color));
    }
    tbl->add(std::shared_ptr<gdx::Actor>(std::move(label))).growX();
    return tbl;
}

std::shared_ptr<gdx::Label> DetailedStatsPopup::toPercentLabel(float value) const {
    return components::extensions::toLabel(percentFormatter_.format(static_cast<double>(value)));
}

std::shared_ptr<gdx::Label> DetailedStatsPopup::toOneDecimalLabel(float value) const {
    return components::extensions::toLabel(decimalFormatter_.format(static_cast<double>(value)));
}

} // namespace unciv::ui::screens::cityscreen
