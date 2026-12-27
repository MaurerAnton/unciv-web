#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::screens::cityscreen {

/**
 * Interactive table in the city screen displaying specialist slots, assign/unassign controls,
 * auto/manual specialist mode toggle, and specialist stat/GPP yields.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.SpecialistAllocationTable` 1:1.
 */
class SpecialistAllocationTable : public gdx::Table {
public:
    /**
     * Optional runtime callbacks decoupling `SpecialistAllocationTable` from `CityScreen`
     * (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `&cityScreen.cityView`. */
        std::function<view::CityView*(CityScreen& cityScreen)> getCityView;

        /** Mirrors `cityScreen.canChangeState`. */
        std::function<bool(const CityScreen& cityScreen)> canChangeState;

        /** Mirrors `cityScreen.canCityBeChanged()`. */
        std::function<bool(const CityScreen& cityScreen)> canCityBeChanged;

        /** Mirrors `cityScreen.updateAsync()`. */
        std::function<void(CityScreen& cityScreen)> updateAsync;
    };

    explicit SpecialistAllocationTable(CityScreen& cityScreen);
    ~SpecialistAllocationTable() override = default;

    void update();

    std::shared_ptr<components::widgets::ExpanderTab> asExpander(
        std::function<void()> onChange = nullptr);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    view::CityView* resolveCityView() const;
    bool canChangeState() const;
    bool canCityBeChanged() const;

    std::shared_ptr<gdx::Table> getAllocationTable(int assignedSpecialists,
                                                   int maxSpecialists,
                                                   const std::string& specialistName) const;
    std::shared_ptr<gdx::Actor> getAssignButton(int assignedSpecialists,
                                                int maxSpecialists,
                                                const std::string& specialistName);
    std::shared_ptr<gdx::Actor> getUnassignButton(int assignedSpecialists,
                                                  const std::string& specialistName);
    std::shared_ptr<gdx::Table> getSpecialistStatsTable(const std::string& specialistName) const;

    CityScreen* cityScreen_ = nullptr;
    components::SmallButtonStyle smallButtonStyle_;
};

} // namespace unciv::ui::screens::cityscreen
