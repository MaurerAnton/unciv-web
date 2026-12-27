#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::screens::cityscreen {

/**
 * Top-right expandable panel in the city screen displaying compact city stats,
 * detailed stats button, population/expansion/growth summaries, resistance/resource/WLTK rows,
 * citizen management, Great Person points, specialist allocation, religion, and built buildings.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityStatsTable` 1:1.
 */
class CityStatsTable : public gdx::Table {
public:
    /** Mirrors `CityScreen.posFromEdge` (`5f`). */
    static constexpr float kPosFromEdge = 5.0f;

    /**
     * Optional runtime callbacks decoupling `CityStatsTable` from not-yet-translated
     * `CityScreen`, `CitizenManagementTable`, and `CityReligionInfoTable`.
     */
    struct RuntimeHooks {
        /** Mirrors `&cityScreen.cityView`. */
        std::function<view::CityView*(CityScreen& cityScreen)> getCityView;

        /** Mirrors `cityScreen.stage`. */
        std::function<gdx::Stage*(CityScreen& cityScreen)> getStage;

        /** Mirrors `cityScreen.canChangeState`. */
        std::function<bool(const CityScreen& cityScreen)> canChangeState;

        /** Mirrors `cityScreen.canCityBeChanged()`. */
        std::function<bool(const CityScreen& cityScreen)> canCityBeChanged;

        /** Mirrors `cityScreen.isCrampedPortrait()`. */
        std::function<bool(const CityScreen& cityScreen)> isCrampedPortrait;

        /** Mirrors `cityScreen.updateAsync()`. */
        std::function<void(CityScreen& cityScreen)> updateAsync;

        /** Mirrors `cityScreen.updateWithoutConstructionAndMap()`. */
        std::function<void(CityScreen& cityScreen)> updateWithoutConstructionAndMap;

        /** Mirrors `cityScreen.openCivilopedia(link)`. */
        std::function<void(CityScreen& cityScreen, const std::string& link)> openCivilopedia;

        /** Mirrors `cityScreen.hasFreeBuilding(building)`. */
        std::function<bool(const CityScreen& cityScreen,
                           const models::ruleset::Building& building)>
            hasFreeBuilding;

        /** Mirrors `cityScreen.selectConstruction(construction)`. */
        std::function<void(CityScreen& cityScreen,
                           const models::ruleset::IConstruction& construction)>
            selectConstruction;

        /** Mirrors `CitizenManagementTable(cityScreen).asExpander { onChange() }`. */
        std::function<std::shared_ptr<components::widgets::ExpanderTab>(
            CityScreen& cityScreen,
            std::function<void()> onChange)>
            createCitizenManagementExpander;

        /** Mirrors `CityReligionInfoTable(cityView).asExpander { onChange() }`. */
        std::function<std::shared_ptr<components::widgets::ExpanderTab>(
            const view::CityView& cityView,
            std::function<void()> onChange)>
            createReligionInfoExpander;
    };

    explicit CityStatsTable(CityScreen& cityScreen);
    ~CityStatsTable() override = default;

    void update(float height);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    /** Compact top bar of stat icons and focus toggles inside the expander header. */
    class MiniStatsTable : public gdx::Table {
    public:
        MiniStatsTable(CityStatsTable& owner, std::optional<bool> wasOpen);
        ~MiniStatsTable() override = default;

        void update();

    private:
        void update(std::optional<bool> expanderIsOpen);

        CityStatsTable& owner_;
    };

    view::CityView* resolveCityView() const;
    gdx::Stage* resolveStage() const;
    bool canChangeState() const;
    bool canCityBeChanged() const;
    bool isCrampedPortrait() const;

    void onContentResize();
    void addText();
    void addCitizenManagement();
    void addSpecialistInfo();
    void addReligionInfo();
    void addBuildingsInfo();
    void addBuildingButton(const models::ruleset::Building& building,
                           gdx::Table& destinationTable);
    std::shared_ptr<components::widgets::ExpanderTab> addCategory(
        gdx::Table& targetTable,
        const std::string& category,
        std::shared_ptr<gdx::Table> showHideTable,
        components::input::KeyboardBinding toggleKey,
        bool startsOpened = true);
    void addGreatPersonPointInfo();

    CityScreen* cityScreen_ = nullptr;
    std::shared_ptr<components::widgets::ExpanderTab> expander_;
    std::shared_ptr<MiniStatsTable> miniStatsTable_;
    std::shared_ptr<gdx::Table> lowerTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> lowerPane_;
    gdx::Cell* lowerCell_ = nullptr;
    std::shared_ptr<gdx::TextButton> detailedStatsButton_;
};

} // namespace unciv::ui::screens::cityscreen
