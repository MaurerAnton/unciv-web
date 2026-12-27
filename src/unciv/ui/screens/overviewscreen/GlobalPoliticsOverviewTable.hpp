#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::overviewscreen {

/**
 * Politics tab for `EmpireOverviewScreen`, supporting both the tabular Global Politics view
 * and the interactive spider-net Diplomatic Diagram ("Ball of Yarn") view.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.GlobalPoliticsOverviewTable` 1:1.
 */
class GlobalPoliticsOverviewTable : public EmpireOverviewTab {
public:
    /**
     * Optional runtime callbacks decoupling `GlobalPoliticsOverviewTable` from `WorldScreen`'s
     * map holder and `DiplomacyScreen` navigation.
     */
    struct RuntimeHooks {
        /**
         * Mirrors:
         * `val worldScreen = UncivGame.Current.resetToWorldScreen()`
         * `worldScreen.mapHolder.setCenterPosition(position)`
         */
        std::function<void(const logic::map::HexCoord& position)> focusMapOnTile;

        /**
         * Mirrors:
         * `UncivGame.Current.pushScreen { DiplomacyScreen(viewingPlayer, foreignCivView) }`
         */
        std::function<void(const view::CivView& viewingPlayer,
                           const view::ForeignCivView& foreignCivView)>
            openDiplomacyScreen;
    };

    /**
     * Persisted UI toggles for the Politics tab (`showDiagram`, `includeCityStates`).
     *
     * Mirrors `GlobalPoliticsOverviewTable.DiplomacyTabPersistableData` 1:1.
     */
    class DiplomacyTabPersistableData : public EmpireOverviewTabPersistableData {
    public:
        bool showDiagram = false;
        bool includeCityStates = false;

        DiplomacyTabPersistableData() = default;
        DiplomacyTabPersistableData(bool showDiagramVal, bool includeCityStatesVal);
        ~DiplomacyTabPersistableData() override = default;

        bool isEmpty() const override;

        nlohmann::json toJson() const override;
        void readFromJson(const nlohmann::json& j) override;
        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
        bool equals(const models::metadata::OverviewTabPersistableData& other) const override;

        static std::shared_ptr<DiplomacyTabPersistableData> fromJson(const nlohmann::json& j);
    };

    std::shared_ptr<DiplomacyTabPersistableData> diplomacyPersistableData;

    GlobalPoliticsOverviewTable(
        view::CivView viewingPlayerArg,
        EmpireOverviewScreen& overviewScreenRef,
        std::shared_ptr<EmpireOverviewTabPersistableData> persistedData = nullptr);
    ~GlobalPoliticsOverviewTable() override = default;

    std::shared_ptr<gdx::Actor> getFixedContent() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct WonderSummaryEntry {
        std::string name;
        logic::civilization::Civilization* civ = nullptr;
        const logic::map::tile::Tile* location = nullptr;
    };

    // Politics Table View
    void updatePoliticsTable();
    void createGlobalPoliticsHeader();
    void createGlobalPoliticsTable();
    std::shared_ptr<gdx::Table> getCivInfoTable(logic::civilization::Civilization& civ);
    std::shared_ptr<gdx::Table> getPoliciesTable(logic::civilization::Civilization& civ);
    std::shared_ptr<gdx::Table> getWondersOfCivTable(logic::civilization::Civilization& civ);
    std::vector<WonderSummaryEntry> collectWonderInfo(
        const logic::civilization::Civilization& viewer) const;
    bool isNaturalWonderKnownFromQuest(const logic::civilization::Civilization& viewer,
                                       const std::string& wonderName) const;
    std::string getCivName(const logic::civilization::Civilization& otherCiv) const;
    std::shared_ptr<gdx::Table> getPoliticsOfCivTable(logic::civilization::Civilization& civ);

    // Diagram View ("Ball of Yarn")
    void updateDiagram();
    bool hideCityStateCount(const logic::civilization::Civilization& civ) const;
    void updateCivTable(int columns);
    std::shared_ptr<gdx::Table> getCivMiniTable(logic::civilization::Civilization& civInfo);
    void addTitleInfo(gdx::Table& table, int columns);
    void addCivsCategory(gdx::Table& table,
                         int columns,
                         const std::string& aliveOrDefeated,
                         const std::vector<logic::civilization::Civilization*>& civs);
    float civTableMinWidth() const;

    // Widgets kept between updates
    std::shared_ptr<gdx::Table> fixedContent_;
    std::shared_ptr<gdx::Table> civTable_;

    // Reusable collections for displayed civilizations
    std::vector<logic::civilization::Civilization*> undefeatedCivs_;
    std::vector<logic::civilization::Civilization*> defeatedCivs_;

    std::string relevantCivsCount_ = "?";
    bool showDiplomacyGroup_ = false;
    bool portraitMode_ = false;
};

} // namespace unciv::ui::screens::overviewscreen
