#include "unciv/ui/screens/overviewscreen/CityOverviewTab.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

// ============================================================================
// CityOverviewTab::CityTabPersistableData
// ============================================================================

CityOverviewTab::CityTabPersistableData::CityTabPersistableData()
    : sortedBy(CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn)),
      direction(CityGrid::SortDirection::None) {}

CityOverviewColumnProviderPtr CityOverviewTab::CityTabPersistableData::getSortedBy() const {
    return sortedBy ? sortedBy
                    : CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn);
}

void CityOverviewTab::CityTabPersistableData::setSortedBy(CityOverviewColumnProviderPtr column) {
    sortedBy = column ? std::move(column)
                      : CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn);
    pendingSortedById_.clear();
}

CityOverviewTab::CityGrid::SortDirection
CityOverviewTab::CityTabPersistableData::getDirection() const {
    return direction;
}

void CityOverviewTab::CityTabPersistableData::setDirection(CityGrid::SortDirection dir) {
    direction = dir;
}

bool CityOverviewTab::CityTabPersistableData::isEmpty() const {
    const std::string id =
        !pendingSortedById_.empty() ? pendingSortedById_ : getSortedBy()->columnId();
    return id == CityOverviewTabColumn::kindName(CityOverviewTabColumn::Kind::CityColumn) &&
           direction != CityGrid::SortDirection::Descending;
}

nlohmann::json CityOverviewTab::CityTabPersistableData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    const std::string id =
        !pendingSortedById_.empty() ? pendingSortedById_ : getSortedBy()->columnId();
    j["sortedBy"] = id;
    j["direction"] = CityOverviewColumnProvider::sortDirectionName(direction);
    return j;
}

void CityOverviewTab::CityTabPersistableData::readFromJson(const nlohmann::json& j) {
    sortedBy = CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn);
    direction = CityGrid::SortDirection::None;
    pendingSortedById_.clear();

    if (!j.is_object()) {
        return;
    }

    if (j.contains("sortedBy") && j.at("sortedBy").is_string()) {
        const std::string colId = j.at("sortedBy").get<std::string>();
        if (const auto kind = CityOverviewTabColumn::kindFromName(colId)) {
            sortedBy = CityOverviewTabColumn::provider(*kind);
        } else if (colId.rfind("CityWideResourceColumn:", 0) == 0) {
            pendingSortedById_ = colId;
        } else {
            // Unknown enum constant: mirrors LibGDX SerializationException tolerance.
            throw std::invalid_argument("Unknown CityOverviewTabColumn: " + colId);
        }
    }

    if (j.contains("direction") && j.at("direction").is_string()) {
        direction = CityOverviewColumnProvider::sortDirectionFromName(
            j.at("direction").get<std::string>());
    }
}

std::shared_ptr<models::metadata::OverviewTabPersistableData>
CityOverviewTab::CityTabPersistableData::clone() const {
    auto copy = std::make_shared<CityTabPersistableData>();
    copy->sortedBy = sortedBy;
    copy->direction = direction;
    copy->pendingSortedById_ = pendingSortedById_;
    return copy;
}

bool CityOverviewTab::CityTabPersistableData::equals(
    const models::metadata::OverviewTabPersistableData& other) const {
    const auto* rhs = dynamic_cast<const CityTabPersistableData*>(&other);
    if (rhs == nullptr) {
        return false;
    }
    const std::string leftId =
        !pendingSortedById_.empty() ? pendingSortedById_ : getSortedBy()->columnId();
    const std::string rightId =
        !rhs->pendingSortedById_.empty() ? rhs->pendingSortedById_ : rhs->getSortedBy()->columnId();
    return leftId == rightId && direction == rhs->direction;
}

void CityOverviewTab::CityTabPersistableData::resolvePendingColumn(
    const std::vector<CityOverviewColumnProviderPtr>& columns) {
    if (!pendingSortedById_.empty()) {
        if (auto match = CityOverviewTabColumn::findColumnById(columns, pendingSortedById_)) {
            sortedBy = std::move(match);
        } else {
            sortedBy = CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn);
        }
        pendingSortedById_.clear();
        return;
    }
    if (sortedBy) {
        if (auto match = CityOverviewTabColumn::findColumnById(columns, sortedBy->columnId())) {
            sortedBy = std::move(match);
        } else {
            sortedBy = CityOverviewTabColumn::provider(CityOverviewTabColumn::Kind::CityColumn);
        }
    }
}

std::shared_ptr<CityOverviewTab::CityTabPersistableData>
CityOverviewTab::CityTabPersistableData::fromJson(const nlohmann::json& j) {
    auto result = std::make_shared<CityTabPersistableData>();
    result->readFromJson(j);
    return result;
}

// ============================================================================
// CityOverviewTab
// ============================================================================

CityOverviewTab::CityOverviewTab(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)
    : EmpireOverviewTab(std::move(viewingPlayerArg), overviewScreenRef) {
    if (auto typed = std::dynamic_pointer_cast<CityTabPersistableData>(persistedData)) {
        cityPersistableData = std::move(typed);
    } else {
        cityPersistableData = std::make_shared<CityTabPersistableData>();
        if (persistedData) {
            try {
                cityPersistableData->readFromJson(persistedData->toJson());
            } catch (const std::exception&) {
                cityPersistableData = std::make_shared<CityTabPersistableData>();
            }
        }
    }
    persistableData = cityPersistableData;

    auto columns = CityOverviewTabColumn::getColumns(viewingPlayer.getCiv());
    cityPersistableData->resolvePendingColumn(columns);

    grid_ = std::make_shared<CityGrid>(
        std::move(columns),
        viewingPlayer.getCiv().getCityPointers(),
        &overviewScreen,
        cityPersistableData,
        50.0f, // Setting iconSize too low risks misaligned tables
        5.0f,
        8.0f,
        true,
        &viewingPlayer,
        [this](gdx::Table& header, gdx::Table& details, gdx::Table& totals) {
            components::extensions::equalizeColumns({&details, &header, &totals});
            if (header.getWidth() < getWidth()) {
                header.setWidth(getWidth());
            }
            validate();
        });

    top();
    add(grid_);
}

std::shared_ptr<gdx::Actor> CityOverviewTab::getFixedContent() {
    return grid_ ? grid_->getHeader() : nullptr;
}

void CityOverviewTab::activated(int index,
                                const std::string& caption,
                                components::widgets::TabbedPager& pager) {
    EmpireOverviewTab::activated(index, caption, pager);
    // Being here can mean the user closed a CityScreen opened from the first column,
    // or the overview was just opened. An empty caption marks EmpireOverviewScreen::resume().
    if (caption.empty() && grid_) {
        grid_->updateDetails();
    }
}

} // namespace unciv::ui::screens::overviewscreen
