#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::view {
class CityConstructionsView;
class CityView;
} // namespace unciv::view

namespace unciv::ui::screens::cityscreen {

/**
 * Bottom-right table in the city screen showing the currently selected construction,
 * its description, purchase/sell buttons, missing-city requirement shortcuts, and saved-promotion toggle.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.ConstructionInfoTable` 1:1.
 */
class ConstructionInfoTable : public gdx::Table {
public:
    /**
     * Optional runtime callbacks decoupling `ConstructionInfoTable` from `CityScreen`,
     * `BuyButtonFactory`, and `WorldScreen` (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `&cityScreen.cityView`. */
        std::function<view::CityView*(CityScreen& cityScreen)> getCityView;

        /** Mirrors `cityScreen.stage`. */
        std::function<gdx::Stage*(CityScreen& cityScreen)> getStage;

        /** Mirrors `cityScreen.canChangeState`. */
        std::function<bool(const CityScreen& cityScreen)> canChangeState;

        /** Mirrors `cityScreen.isCrampedPortrait()`. */
        std::function<bool(const CityScreen& cityScreen)> isCrampedPortrait;

        /** Mirrors `cityScreen.openCivilopedia(link)`. */
        std::function<void(CityScreen& cityScreen, const std::string& link)> openCivilopedia;

        /** Mirrors `cityScreen.hasFreeBuilding(building)`. */
        std::function<bool(const CityScreen& cityScreen,
                           const models::ruleset::Building& building)>
            hasFreeBuilding;

        /** Mirrors `cityScreen.closeAllPopups()`. */
        std::function<void(CityScreen& cityScreen)> closeAllPopups;

        /** Mirrors `cityScreen.clearSelection()`. */
        std::function<void(CityScreen& cityScreen)> clearSelection;

        /** Mirrors `cityScreen.updateAsync()`. */
        std::function<void(CityScreen& cityScreen)> updateAsync;

        /** Mirrors `buyButtonFactory.hasBuyButtons(construction)`. */
        std::function<bool(CityScreen& cityScreen,
                           const models::ruleset::IConstruction& construction)>
            hasBuyButtons;

        /** Mirrors `buyButtonFactory.getBuyButtons(construction)`. */
        std::function<std::vector<std::shared_ptr<gdx::Actor>>(
            CityScreen& cityScreen,
            const models::ruleset::IConstruction& construction)>
            getBuyButtons;

        /** Mirrors `val otherCityView = cityView.gameView.getCityView(city); cityScreen.game.replaceCurrentScreen { CityScreen(otherCityView) }`. */
        std::function<void(CityScreen& cityScreen, logic::city::City& city)> jumpToCity;

        /**
         * Mirrors setting `worldScreen.notificationsScroll.oneTimeNotification = notification`,
         * calling `GUI.resetToWorldScreen()`, `notification.resetExecuteRoundRobin()`,
         * and `notification.execute(worldScreen)`.
         */
        std::function<void(CityScreen& cityScreen,
                           logic::civilization::Notification& notification)>
            showNotificationOnWorldScreen;
    };

    CityScreen* cityScreen = nullptr;

    explicit ConstructionInfoTable(CityScreen& cityScreenRef);
    ~ConstructionInfoTable() override = default;

    void update(const models::ruleset::IConstruction* selectedConstruction);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    view::CityView* resolveCityView() const;
    gdx::Stage& resolveStage() const;

    void updateSelectedConstructionTable(const models::ruleset::IConstruction& construction);
    void tryAddShowMissingCities(gdx::Table& targetTable,
                                 const view::CityConstructionsView& cityConstructions,
                                 const models::ruleset::INonPerpetualConstruction& construction);
    void jumpToCity(logic::city::City& city);
    void notifyMissingCities(const std::vector<logic::city::City*>& missingCities,
                             const std::string& requiredBuilding,
                             const models::ruleset::INonPerpetualConstruction& construction);
    void showSellButton(const models::ruleset::IConstruction& construction);
    void sellBuildingClicked(const models::ruleset::Building& construction,
                             const std::string& sellText);
    void sellBuildingConfirmed(const models::ruleset::Building& construction);

    std::shared_ptr<gdx::Table> selectedConstructionTable_;
};

} // namespace unciv::ui::screens::cityscreen
