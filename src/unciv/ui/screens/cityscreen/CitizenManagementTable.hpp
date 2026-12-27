#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/view/CityView.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::components::widgets {
class ExpanderTab;
} // namespace unciv::ui::components::widgets

namespace unciv::ui::screens::cityscreen {

class CityScreen;

/**
 * Citizen management controls table inside `CityScreen`:
 * Reset Citizens, Avoid Growth toggle, and Citizen Focus buttons.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CitizenManagementTable` 1:1.
 */
class CitizenManagementTable : public gdx::Table {
public:
    CityScreen& cityScreen;

    explicit CitizenManagementTable(CityScreen& cityScreenRef);
    ~CitizenManagementTable() override = default;

    void update();

    std::shared_ptr<components::widgets::ExpanderTab> asExpander(
        std::function<void()> onChange = nullptr);

private:
    static constexpr int numCol_ = 4;

    view::CityView cityView_;
};

} // namespace unciv::ui::screens::cityscreen
