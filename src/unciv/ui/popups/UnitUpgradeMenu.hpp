#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/ui/popups/ScrollableAnimatedMenuPopup.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::popups {

/**
 * A popup menu showing info about a unit upgrade, with buttons to upgrade "this" unit or all
 * similar units.
 *
 * Mirrors `com.unciv.ui.popups.UnitUpgradeMenu` 1:1.
 */
class UnitUpgradeMenu : public ScrollableAnimatedMenuPopup {
public:
    /**
     * Optional runtime hook allowing `UiUnitActionType::Upgrade::uncivSound` to override
     * the default `UncivSound::Upgrade` once the worldscreen actions batch is linked.
     */
    struct RuntimeHooks {
        std::function<models::UncivSound()> getUpgradeSound;
    };

    /**
     * @param stage                  The stage this will be shown on.
     * @param positionNextTo         Actor used to align the popup position.
     * @param unit                   The unit ready to upgrade.
     * @param upgrade                Pre-calculated upgrade details (target unit, cost, resources).
     * @param enable                 Whether the single-unit Upgrade button is enabled.
     * @param callbackAfterAnimation If `true`, [onButtonClicked] is delayed until close animation ends.
     * @param onButtonClicked        Callback invoked after one or several upgrades have been performed.
     */
    UnitUpgradeMenu(gdx::Stage& stage,
                    const gdx::Actor& positionNextTo,
                    view::MapUnitView unit,
                    logic::map::mapunit::PossibleUpgrade upgrade,
                    bool enable,
                    bool callbackAfterAnimation = false,
                    std::function<void()> onButtonClicked = {});

    ~UnitUpgradeMenu() override = default;

    /**
     * Preferred shared-ownership factory scheduling menu display once the `std::shared_ptr`
     * control block is established.
     */
    static std::shared_ptr<UnitUpgradeMenu> create(
        gdx::Stage& stage,
        const gdx::Actor& positionNextTo,
        view::MapUnitView unit,
        logic::map::mapunit::PossibleUpgrade upgrade,
        bool enable,
        bool callbackAfterAnimation = false,
        std::function<void()> onButtonClicked = {});

    std::shared_ptr<gdx::Table> createScrollableContent() override;
    std::shared_ptr<gdx::Table> createFixedContent() override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    UnitUpgradeMenu(DeferShowTag tag,
                    gdx::Stage& stage,
                    const gdx::Actor& positionNextTo,
                    view::MapUnitView unit,
                    logic::map::mapunit::PossibleUpgrade upgrade,
                    bool enable,
                    bool callbackAfterAnimation,
                    std::function<void()> onButtonClicked);

    void initializeMenu();

    const models::ruleset::unit::BaseUnit& unitToUpgradeTo() const;
    std::vector<view::MapUnitView>& allUpgradableUnits();

    static std::string getInsufficientResourcesMessage(
        const models::Counter<std::string>& requiredResources,
        const view::CivView& civ);

    static models::UncivSound resolveUpgradeSound();

    void doUpgrade();
    void doAllUpgrade();

    view::MapUnitView unit_;
    logic::map::mapunit::PossibleUpgrade upgrade_;
    bool enable_ = false;
    bool callbackAfterAnimation_ = false;
    std::function<void()> onButtonClicked_;

    mutable const models::ruleset::unit::BaseUnit* unitToUpgradeToCache_ = nullptr;
    std::optional<std::vector<view::MapUnitView>> allUpgradableUnits_;
};

} // namespace unciv::ui::popups
