#include "unciv/ui/screens/overviewscreen/UnitOverviewTab.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/screens/overviewscreen/UnitOverviewTabHelpers.hpp"
#include "unciv/ui/screens/overviewscreen/UnitSupplyTable.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

namespace {

std::string sortDirectionToString(components::widgets::SortDirection dir) {
    switch (dir) {
        case components::widgets::SortDirection::None: return "None";
        case components::widgets::SortDirection::Ascending: return "Ascending";
        case components::widgets::SortDirection::Descending: return "Descending";
    }
    return "None";
}

components::widgets::SortDirection sortDirectionFromString(const std::string& str) {
    if (str == "Ascending") return components::widgets::SortDirection::Ascending;
    if (str == "Descending") return components::widgets::SortDirection::Descending;
    return components::widgets::SortDirection::None;
}

} // namespace

// ============================================================================
// UnitOverviewTab::BlinkRepeatAction
// ============================================================================

/**
 * Repeats `Actions::sequence({fadeOut(duration), fadeIn(duration)})` a fixed number of times,
 * mirroring `Actions.repeat(3, Actions.sequence(Actions.fadeOut(0.17f), Actions.fadeIn(0.17f)))`
 * with explicit cancellation support for `removeBlinkAction()`.
 */
class UnitOverviewTab::BlinkRepeatAction final : public gdx::Action {
public:
    BlinkRepeatAction(int repeatCount, float halfCycleDuration)
        : remainingCycles_(repeatCount), halfCycleDuration_(halfCycleDuration) {}

    void cancel() noexcept { cancelled_ = true; }

    bool act(float delta) override {
        if (cancelled_ || actor_ == nullptr || remainingCycles_ <= 0) {
            return true;
        }
        if (!currentCycle_) {
            currentCycle_ = gdx::Actions::sequence({
                gdx::Actions::fadeOut(halfCycleDuration_),
                gdx::Actions::fadeIn(halfCycleDuration_)
            });
            currentCycle_->setActor(actor_);
        }
        if (currentCycle_->act(delta)) {
            currentCycle_.reset();
            --remainingCycles_;
            if (remainingCycles_ <= 0) {
                return true;
            }
        }
        return false;
    }

private:
    int remainingCycles_ = 0;
    float halfCycleDuration_ = 0.17f;
    bool cancelled_ = false;
    std::shared_ptr<gdx::Action> currentCycle_;
};

// ============================================================================
// UnitOverviewTab::UnitTabPersistableData
// ============================================================================

nlohmann::json UnitOverviewTab::UnitTabPersistableData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (sortedBy != UnitOverviewTabColumn::Name) {
        j["sortedBy"] = UnitOverviewTabColumnProvider::columnName(sortedBy);
    }
    if (direction != SortDirection::None) {
        j["direction"] = sortDirectionToString(direction);
    }
    return j;
}

void UnitOverviewTab::UnitTabPersistableData::readFromJson(const nlohmann::json& j) {
    sortedBy = UnitOverviewTabColumn::Name;
    direction = SortDirection::None;
    if (!j.is_object()) {
        return;
    }
    if (j.contains("sortedBy") && j["sortedBy"].is_string()) {
        if (auto col = UnitOverviewTabColumnProvider::safeValueOf(j["sortedBy"].get<std::string>())) {
            sortedBy = *col;
        }
    }
    if (j.contains("direction") && j["direction"].is_string()) {
        direction = sortDirectionFromString(j["direction"].get<std::string>());
    }
}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
UnitOverviewTab::UnitTabPersistableData::clone() const {
    auto copy = std::make_shared<UnitTabPersistableData>(sortedBy, direction);
    copy->scrollY = scrollY;
    return copy;
}

bool UnitOverviewTab::UnitTabPersistableData::equals(
    const models::metadata::OverviewTabPersistableData& other) const {
    if (const auto* typed = dynamic_cast<const UnitTabPersistableData*>(&other)) {
        return sortedBy == typed->sortedBy && direction == typed->direction;
    }
    return models::metadata::OverviewTabPersistableData::equals(other);
}

// ============================================================================
// UnitOverviewTab
// ============================================================================

UnitOverviewTab::UnitOverviewTab(
    view::CivView viewingPlayerView,
    EmpireOverviewScreen* screen,
    std::shared_ptr<models::metadata::OverviewTabPersistableData> persistedData)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerView)),
      overviewScreen(screen),
      gameInfo(viewingPlayer.getCiv().gameInfo),
      fixedContent_(std::make_shared<gdx::Table>()) {
    if (auto typed = std::dynamic_pointer_cast<UnitTabPersistableData>(persistedData)) {
        persistableData = std::move(typed);
    } else {
        persistableData = std::make_shared<UnitTabPersistableData>();
        if (persistedData) {
            persistableData->readFromJson(persistedData->toJson());
        }
    }

    grid_ = std::make_shared<GridType>(
        UnitOverviewTabColumnProvider::entriesVector(),
        viewingPlayer.getUnits(),
        this,
        persistableData,
        /*iconSize=*/20.0f,
        /*paddingVert=*/5.0f,
        /*paddingHorz=*/8.0f,
        /*separateHeader=*/true,
        &viewingPlayer,
        [this](gdx::Table& header, gdx::Table& details, gdx::Table& totals) {
            components::extensions::equalizeColumns({&details, &header, &totals});
            if (header.getWidth() < getWidth()) {
                header.setWidth(getWidth());
            }
            validate();
        });

    const float supplyTableWidth = (std::max)(resolveStageWidth() * 0.25f, 240.0f);
    auto unitSupplyTable = UnitSupplyTable::create(
        overviewScreen, *this, viewingPlayer.getCiv(), supplyTableWidth);
    fixedContent_->add(std::move(unitSupplyTable)).align(gdx::Align::top).padBottom(10.0f).row();
    fixedContent_->add(grid_->getHeader()).grow();
    top();
    add(grid_);
}

float UnitOverviewTab::resolveStageWidth() const {
    const auto hooks = UnitOverviewTabHelpers::getRuntimeHooks();
    if (hooks.getOverviewScreenStage && overviewScreen != nullptr) {
        if (gdx::Stage* st = hooks.getOverviewScreenStage(*overviewScreen)) {
            return st->getWidth();
        }
    }
    if (gdx::Stage* st = getStage()) {
        return st->getWidth();
    }
    return 1280.0f;
}

void UnitOverviewTab::removeBlinkAction() {
    if (!blinkAction_) {
        blinkActor_.reset();
        return;
    }
    blinkAction_->cancel();
    if (auto actor = blinkActor_.lock()) {
        actor->clearActions();
    }
    blinkAction_.reset();
    blinkActor_.reset();
}

std::shared_ptr<gdx::Actor> UnitOverviewTab::getFixedContent() {
    return fixedContent_;
}

void UnitOverviewTab::activated(int index,
                                const std::string& caption,
                                components::widgets::TabbedPager& pager) {
    if (persistableData && persistableData->scrollY.has_value()) {
        pager.setPageScrollY(index, *persistableData->scrollY);
    }

    if (caption.empty()) {
        return; // Called from EmpireOverviewScreen.resume()
    }
    const auto& categories = models::metadata::allOverviewCategories();
    if (index < 0 || static_cast<std::size_t>(index) >= categories.size()) {
        return;
    }
    const auto category = categories[static_cast<std::size_t>(index)];
    const auto hooks = UnitOverviewTabHelpers::getRuntimeHooks();
    if (hooks.setPersistStateLast && overviewScreen != nullptr) {
        hooks.setPersistStateLast(*overviewScreen, category);
    } else if (UncivGame::isCurrentInitialized()) {
        UncivGame::current().settings.overview.last = category;
    }
}

void UnitOverviewTab::deactivated(int index,
                                  const std::string& /*caption*/,
                                  components::widgets::TabbedPager& pager) {
    if (persistableData) {
        persistableData->scrollY = pager.getPageScrollY(index);
    }
    removeBlinkAction();
}

void UnitOverviewTab::update(bool unitsChanged) {
    if (!grid_) {
        return;
    }
    if (unitsChanged) {
        grid_->update(viewingPlayer.getUnits());
    }
    grid_->update();
}

std::optional<float> UnitOverviewTab::select(const std::string& selection) {
    if (!grid_ || !grid_->details) {
        return std::nullopt;
    }
    gdx::Cell* cell = grid_->findCell<images::IconTextButton>("unit-" + selection);
    if (cell == nullptr || !cell->actor) {
        return std::nullopt;
    }

    // Compute per-row heights and find the row index containing `cell`
    std::vector<float> rowHeights;
    int cellRow = -1;
    int currentRow = 0;
    float currentRowHeight = 0.0f;
    bool rowHasCells = false;

    for (const auto& candidate : grid_->details->getCells()) {
        if (!candidate) {
            continue;
        }
        rowHasCells = true;
        if (candidate.get() == cell) {
            cellRow = currentRow;
        }
        float cellH = candidate->height_.value_or(
            candidate->actor ? candidate->actor->getPrefHeight() : 0.0f);
        if (candidate->minHeight_.has_value()) {
            cellH = (std::max)(cellH, *candidate->minHeight_);
        }
        if (candidate->maxHeight_.has_value()) {
            cellH = (std::min)(cellH, *candidate->maxHeight_);
        }
        cellH += candidate->padTop_ + candidate->padBottom_;
        currentRowHeight = (std::max)(currentRowHeight, cellH);

        if (candidate->endRow_) {
            rowHeights.push_back(currentRowHeight);
            currentRowHeight = 0.0f;
            rowHasCells = false;
            ++currentRow;
        }
    }
    if (rowHasCells) {
        rowHeights.push_back(currentRowHeight);
    }

    if (cellRow < 0 || static_cast<std::size_t>(cellRow) >= rowHeights.size()) {
        return std::nullopt;
    }

    float precedingHeight = 0.0f;
    for (int r = 0; r < cellRow; ++r) {
        precedingHeight += rowHeights[static_cast<std::size_t>(r)];
    }
    const float parentHeight = getParent() != nullptr ? getParent()->getHeight() : 0.0f;
    const float scrollY =
        precedingHeight - (parentHeight - rowHeights[static_cast<std::size_t>(cellRow)]) / 2.0f;

    removeBlinkAction();
    blinkAction_ = std::make_shared<BlinkRepeatAction>(3, 0.17f);
    blinkActor_ = cell->actor;
    cell->actor->addAction(blinkAction_);
    return scrollY;
}

} // namespace unciv::ui::screens::overviewscreen
