#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/view/ForeignCityView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::components::widgets {
class ExpanderTab;
} // namespace unciv::ui::components::widgets

namespace unciv::ui::images {
class Portrait;
} // namespace unciv::ui::images

namespace unciv::ui::screens::cityscreen {

/**
 * Displays majority religion, holy city status, follower counts, and incoming pressure
 * for a city, with clickable icons linking to the Religion overview or Civilopedia.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityReligionInfoTable` 1:1.
 */
class CityReligionInfoTable : public gdx::Table {
public:
    explicit CityReligionInfoTable(view::ForeignCityView cityView, bool showMajority = false);
    ~CityReligionInfoTable() override = default;

    std::shared_ptr<components::widgets::ExpanderTab> asExpander(
        std::function<void()> onChange = nullptr);

private:
    std::pair<std::string, std::string> getIconAndLabel(
        const std::optional<std::string>& religionName) const;
    std::pair<std::string, std::string> getIconAndLabel(const models::Religion* religion) const;

    std::shared_ptr<images::Portrait> linkedReligionIcon(
        const std::string& iconName,
        const std::optional<std::string>& religion) const;

    view::ForeignCityView cityView_;
};

} // namespace unciv::ui::screens::cityscreen
